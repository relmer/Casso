#include "Pch.h"

#include "../EhmTestHelper.h"
#include "../EmuTests/FakeDiskFileIo.h"
#include "../EmuTests/GuestProgramRig.h"
#include "../EmuTests/GuestSession.h"
#include "../EmuTests/KeystrokeInjector.h"
#include "../EmuTests/TestMachine.h"
#include "../NetworkTests/FakeHostNetwork.h"
#include "InMemoryCassoLinkFolder.h"
#include "MachineSocketStream.h"
#include "CassoLink/CassoLinkHost.h"
#include "CassoLink/CassoLinkProDosDisk.h"
#include "CassoLink/LinkAnnouncement.h"
#include "CassoLink/LinkProgram.h"
#include "CassoLink/Host/CassoLinkVirtualDrives.h"
#include "Core/TextEncoding.h"
#include "Machines/Apple2/Common/NibbleFormat.h"
#include "Machines/Apple2/Common/ProDosSkeleton.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





////////////////////////////////////////////////////////////////////////////////
//
//  UthernetVirtualDriveTests
//
//  The CassoLink ProDOS disk, with ProDOS from the committed Merlin Pro disk,
//  booted on an emulated enhanced //e with an Uthernet II. The PC connects to
//  the card's socket during the installer's ten seconds and serves an image
//  as drive 1: the installer prints the drives' slot, CAT lists the drive's
//  volume, and a program saved to it is in the image on the PC. One disk has
//  the connection's address typed into it, and the others are made for a
//  serial connection and get an address by DHCP.
//
//  MachineSocketStream runs the machine while ServeOne has no byte to read,
//  so each guest step below runs inside ServeOne calls on the test's thread.
//
////////////////////////////////////////////////////////////////////////////////

TEST_CLASS (UthernetVirtualDriveTests)
{
public:

    static constexpr const char *  kDrive1      = "C:\\link\\One.dsk";
    static constexpr const char *  kDhcpAddress = "10.0.65.15";
    static constexpr uint16_t      kPort        = 26504;
    static constexpr int           kCardSlot    = 3;
    static constexpr int           kOtherSlot   = 4;
    static constexpr uint64_t      kListenCap   = 100'000'000ULL;   // ProDOS's boot, then the installer's listen
    static constexpr uint64_t      kStepCap     = 100'000'000ULL;   // each step, enough for a call sent four times
    static constexpr DWORD         kServeMs     = 20;



    //  The machine with the card in a slot, the disk booted, and the PC's
    //  drive 1, a volume called ONE.
    struct Rig
    {
        FakeHostNetwork                   network;
        FakeDiskFileIo                    io;
        CassoLinkVirtualDrives            drives { io };
        InMemoryCassoLinkFolder           folder;
        TestMachine                       machine;
        std::shared_ptr<FakeSocketState>  connection;
        std::unique_ptr<CassoLinkHost>    host;

        //  Without `serial`, slot 2's Super Serial Card is taken out. A card
        //  already in `cardSlot` is too.
        Rig (const LinkShimOptions & options, int cardSlot, bool serial)
            : machine ("Apple2eEnhanced", TestMachine::Slots::AsShipped, [this, cardSlot, serial] (MachineConfig & config, MachineBuildServices & services)
                       {
                           std::erase_if (config.slots, [cardSlot, serial] (const SlotConfig & slot)
                           {
                               bool  taken = slot.slot == cardSlot && slot.device != "uthernet2";

                               return taken || (!serial && slot.device == kpszSuperSerialCardDevice);
                           });

                           for (SlotConfig & slot : config.slots)
                           {
                               if (slot.device == "uthernet2")
                               {
                                   slot.enabled = true;
                                   slot.slot    = cardSlot;
                               }
                           }

                           services.hostNetwork = &network;
                       })
        {
            std::vector<Byte>  volume (NibbleFormat::kImageByteSize, 0);
            std::vector<Byte>  disk;



            Assert::IsNotNull (machine.GetRefs().uthernet, L"the card must be installed");

            AssertSucceeded (ProDosSkeleton::Write (volume, "ONE"));
            io.files[kDrive1]  = volume;
            io.stamps[kDrive1] = FileStamp { volume.size(), 1 };
            drives.SetImage (1, kDrive1);

            AssertSucceeded (CassoLinkProDosDisk::Make (GuestProgramRig::OpenFixture (GuestProgramRig::kProDosFixture), "Users.dsk", options, CassoLinkProDosDisk::k140KBlocks, disk));

            GuestSession::Mount (machine, disk);
        }

        //  The PC's connection to the card, once it listens on `port`.
        void  Connect (uint16_t port)
        {
            std::shared_ptr<FakeSocketState>  listener;
            uint64_t                          spent = 0;



            for (listener = network.FindBound (HostSocketKind::Tcp, port);
                 !(listener && listener->listening && !listener->destroyed) && spent < kListenCap;
                 listener = network.FindBound (HostSocketKind::Tcp, port))
            {
                machine.RunCycles (MachineSocketStream::kStepCycles);
                spent += MachineSocketStream::kStepCycles;
            }

            Assert::IsTrue (listener && listener->listening && !listener->destroyed, L"The card listens");

            connection = network.OfferConnection (listener, HostEndpoint { FakeHostNetwork::kLoopback, 50000 });
            host       = std::make_unique<CassoLinkHost> (std::make_shared<MachineSocketStream> (machine, connection), folder, [] () { return std::array<Byte, 4> {}; });

            host->SetVirtualDrives (&drives);
        }

        //  The PC's end of the connection closed.
        void  Disconnect()
        {
            connection->inboundEof = true;
            host.reset();
        }

        //  The announcements the card has broadcast, in order.
        std::vector<LinkAnnouncement>  GetAnnouncements()
        {
            std::vector<LinkAnnouncement>  found;
            LinkAnnouncement               announcement;



            for (const auto & socket : network.GetSockets())
            {
                for (const auto & datagram : socket->sentDatagrams)
                {
                    if (datagram.peer.port == LinkProgram::kAnnouncePort && LinkAnnouncement::Parse (datagram.bytes, announcement))
                    {
                        found.push_back (announcement);
                    }
                }
            }

            return found;
        }
    };


    //  ServeOne until `done` or `cycleCap` of the machine's cycles pass.
    static bool  ServeUntil (TestMachine & machine, CassoLinkHost & host, const std::function<bool()> & done, uint64_t cycleCap)
    {
        uint64_t  start  = machine.GetCpu()->GetTotalCycles();
        bool      isDone = done();



        while (!isDone && machine.GetCpu()->GetTotalCycles() - start < cycleCap)
        {
            AssertSucceeded (host.ServeOne (kServeMs));
            isDone = done();
        }

        return isDone;
    }


    static bool  IsOnScreen (TestMachine & machine, const std::string & needle)
    {
        std::vector<std::string>  rows;



        GuestSession::CollectRows (machine, rows);

        return GuestSession::AnyRowContains (rows, needle);
    }


    //  The slot in the installer's report, or 0.
    static int  FindSlot (TestMachine & machine)
    {
        static constexpr const char *  kReport = "CASSOLINK DRIVES IN SLOT ";

        std::vector<std::string>  rows;



        GuestSession::CollectRows (machine, rows);

        for (const std::string & row : rows)
        {
            size_t  at = row.find (kReport);

            if (at != std::string::npos && at + strlen (kReport) < row.size())
            {
                return row[at + strlen (kReport)] - '0';
            }
        }

        return 0;
    }


    //  A line typed at BASIC.SYSTEM's prompt, served until the prompt is
    //  back.
    static void  TypeAndServe (TestMachine & machine, CassoLinkHost & host, const std::string & line)
    {
        KeystrokeInjector::InjectLine (machine, line);

        Assert::IsTrue (ServeUntil (machine, host, [&machine] () { return GuestSession::IsAtBarePrompt (machine); }, kStepCap),
                        TextEncoding::NarrowToWide ("the prompt after " + line).c_str());
    }


    //  The installer's report and BASIC.SYSTEM's prompt after it, with the PC
    //  serving. The drives' slot.
    static int  ServeTheInstaller (Rig & rig)
    {
        int  slot = 0;



        //  During the installer's wait, the screen has a bare prompt from
        //  STARTUP's line, so the installer's report is checked for first.
        Assert::IsTrue (ServeUntil (rig.machine, *rig.host, [&rig] () { return IsOnScreen (rig.machine, "CASSOLINK DRIVES IN SLOT"); }, kStepCap), L"The installer reports the drives' slot");
        Assert::IsTrue (ServeUntil (rig.machine, *rig.host, [&rig] () { return GuestSession::IsAtBarePrompt (rig.machine); }, kStepCap), L"BASIC.SYSTEM's prompt after the installer");
        Assert::IsFalse (IsOnScreen (rig.machine, "ISN'T CONNECTED"), L"The installer's status call has the PC's reply");

        slot = FindSlot (rig.machine);
        Assert::IsTrue (slot >= 1 && slot <= 7, L"The installer reports the drives' slot");
        return slot;
    }


    //  A disk made for a serial connection, on a machine with an Uthernet II
    //  in `cardSlot` and no serial card: the installer's lines, an
    //  announcement of the DHCP address, and drive 1's volume. The drives'
    //  slot.
    static int  ServeASerialDiskOnAnUthernetII (Rig & rig, int cardSlot)
    {
        const uint16_t                 port = LinkNetworkConfig().port;
        std::vector<LinkAnnouncement>  announced;
        int                            slot = 0;



        rig.Connect (port);

        slot      = ServeTheInstaller (rig);
        announced = rig.GetAnnouncements();

        Assert::IsTrue (IsOnScreen (rig.machine, std::format ("CASSOLINK: UTHERNET II, SLOT {}", cardSlot)), L"the card's slot");
        Assert::IsTrue (IsOnScreen (rig.machine, "CASSOLINK: GETTING AN ADDRESS"));
        Assert::IsTrue (IsOnScreen (rig.machine, std::format ("CASSOLINK: {}:{}", kDhcpAddress, port)), L"the address from DHCP");

        Assert::IsFalse  (announced.empty(), L"an announcement");
        Assert::AreEqual (std::format ("{}:{}", kDhcpAddress, port), announced.front().GetAddressText());

        TypeAndServe (rig.machine, *rig.host, std::format ("CAT ,S{},D1", slot));
        Assert::IsTrue (IsOnScreen (rig.machine, "/ONE"), L"Drive 1 is the image's volume");
        return slot;
    }


    TEST_METHOD (AProgramSavedToAVirtualDrive_IsInItsImageOnThePc)
    {
        LinkShimOptions       options;
        std::vector<Byte>     saved;
        int                   slot     = 0;
        Byte                  fileType = 0;
        Word                  auxType  = 0;



        options.chip            = LinkChip::W5100;
        options.network.address = { 127, 0, 0, 1 };
        options.network.port    = kPort;

        Rig  rig (options, kCardSlot, true);

        rig.Connect (kPort);
        slot = ServeTheInstaller (rig);

        Assert::IsTrue  (IsOnScreen (rig.machine, std::format ("CASSOLINK: 127.0.0.1:{}", kPort)), L"the address typed into the connection");
        Assert::IsFalse (IsOnScreen (rig.machine, "GETTING AN ADDRESS"), L"no DHCP");

        TypeAndServe (rig.machine, *rig.host, std::format ("CAT ,S{},D1", slot));
        Assert::IsTrue (IsOnScreen (rig.machine, "/ONE"), L"Drive 1 is the image's volume");

        TypeAndServe (rig.machine, *rig.host, "10 PRINT 42");
        TypeAndServe (rig.machine, *rig.host, "SAVE /ONE/FIRST");
        Assert::IsFalse (IsOnScreen (rig.machine, "I/O ERROR"), L"The save has no error");

        AssertSucceeded (ProDosReader::ExtractFile (rig.io.files[kDrive1], "FIRST", saved, fileType, auxType));
        Assert::AreEqual ((Byte) CassoLinkProDosDisk::kBasicType, fileType, L"The image has the program saved to drive 1");
    }


    //  After the PC disconnects, a call to the drive sends an announcement,
    //  and the PC that connects to its address serves the drive.
    TEST_METHOD (ASerialDisk_OnAnUthernetII_GetsAnAddressByDhcp_AndIsFoundAgain)
    {
        Rig       rig (LinkShimOptions(), kCardSlot, false);
        int       slot   = ServeASerialDiskOnAnUthernetII (rig, kCardSlot);
        size_t    before = 0;
        uint64_t  start  = 0;



        rig.Disconnect();
        before = rig.GetAnnouncements().size();
        start  = rig.machine.GetCpu()->GetTotalCycles();

        KeystrokeInjector::InjectLine (rig.machine, std::format ("CAT ,S{},D1", slot));

        while (rig.GetAnnouncements().size() == before && rig.machine.GetCpu()->GetTotalCycles() - start < kStepCap)
        {
            rig.machine.RunCycles (MachineSocketStream::kStepCycles);
        }

        Assert::IsTrue   (rig.GetAnnouncements().size() > before, L"an announcement from the driver");
        Assert::AreEqual (rig.GetAnnouncements().front().GetAddressText(), rig.GetAnnouncements().back().GetAddressText());

        rig.Connect (LinkNetworkConfig().port);
        Assert::IsTrue (ServeUntil (rig.machine, *rig.host, [&rig] () { return GuestSession::IsAtBarePrompt (rig.machine); }, kStepCap), L"the prompt after CAT");

        TypeAndServe (rig.machine, *rig.host, "HOME");
        TypeAndServe (rig.machine, *rig.host, std::format ("CAT ,S{},D1", slot));
        Assert::IsTrue (IsOnScreen (rig.machine, "/ONE"), L"Drive 1 over the second connection");
    }


    TEST_METHOD (ASerialDisk_FindsAnUthernetII_InAnotherSlot)
    {
        Rig  rig (LinkShimOptions(), kOtherSlot, false);



        ServeASerialDiskOnAnUthernetII (rig, kOtherSlot);
    }
};
