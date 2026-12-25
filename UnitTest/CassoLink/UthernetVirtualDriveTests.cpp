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
//  The CassoLink ProDOS disk made for an Uthernet II, with ProDOS from the
//  committed Merlin Pro disk, booted on an emulated enhanced //e with the card
//  in slot 3. The PC connects to the card's
//  socket during the installer's ten seconds and serves an image as drive 1:
//  the installer prints the drives' slot, CAT lists the drive's volume, and
//  a program saved to it is in the image on the PC.
//
//  MachineSocketStream runs the machine while ServeOne has no byte to read,
//  so each guest step below runs inside ServeOne calls on the test's thread.
//
////////////////////////////////////////////////////////////////////////////////

TEST_CLASS (UthernetVirtualDriveTests)
{
public:

    static constexpr const char *  kDrive1      = "C:\\link\\One.dsk";
    static constexpr uint16_t      kPort        = 26504;
    static constexpr int           kCardSlot    = 3;
    static constexpr uint64_t      kListenCap   = 100'000'000ULL;   // ProDOS's boot, then the installer's listen
    static constexpr uint64_t      kStepCap     = 100'000'000ULL;   // each step, enough for a call sent four times
    static constexpr DWORD         kServeMs     = 20;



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


    TEST_METHOD (AProgramSavedToAVirtualDrive_IsInItsImageOnThePc)
    {
        FakeHostNetwork                   network;
        FakeDiskFileIo                    io;
        CassoLinkVirtualDrives            drives { io };
        InMemoryCassoLinkFolder           folder;
        std::vector<Byte>                 volume (NibbleFormat::kImageByteSize, 0);
        std::vector<Byte>                 disk;
        std::vector<Byte>                 saved;
        std::shared_ptr<FakeSocketState>  listener;
        std::shared_ptr<FakeSocketState>  connection;
        std::unique_ptr<CassoLinkHost>    host;
        LinkShimOptions                   options;
        uint64_t                          spent    = 0;
        int                               slot     = 0;
        Byte                              fileType = 0;
        Word                              auxType  = 0;



        TestMachine  machine ("Apple2eEnhanced", TestMachine::Slots::AsShipped, [&network] (MachineConfig & config, MachineBuildServices & services)
        {
            for (SlotConfig & cardSlot : config.slots)
            {
                if (cardSlot.device == "uthernet2")
                {
                    cardSlot.enabled = true;
                }
            }

            services.hostNetwork = &network;
        });

        Assert::IsNotNull (machine.GetRefs().uthernet, L"the card must be installed");

        AssertSucceeded (ProDosSkeleton::Write (volume, "ONE"));
        io.files[kDrive1]  = volume;
        io.stamps[kDrive1] = FileStamp { volume.size(), 1 };
        drives.SetImage (1, kDrive1);

        options.chip            = LinkChip::W5100;
        options.slot            = kCardSlot;
        options.network.address = { 127, 0, 0, 1 };
        options.network.port    = kPort;
        AssertSucceeded (CassoLinkProDosDisk::Make (GuestProgramRig::OpenFixture (GuestProgramRig::kProDosFixture), "Users.dsk", options, CassoLinkProDosDisk::k140KBlocks, disk));

        GuestSession::Mount (machine, disk);

        for (listener = network.FindBound (HostSocketKind::Tcp, kPort);
             !(listener && listener->listening && !listener->destroyed) && spent < kListenCap;
             listener = network.FindBound (HostSocketKind::Tcp, kPort))
        {
            machine.GetRunner().RunCycles (MachineSocketStream::kStepCycles);
            spent += MachineSocketStream::kStepCycles;
        }

        Assert::IsTrue (listener && listener->listening, L"The installer listens on the card");

        connection = network.OfferConnection (listener, HostEndpoint { FakeHostNetwork::kLoopback, 50000 });
        host       = std::make_unique<CassoLinkHost> (std::make_shared<MachineSocketStream> (machine, connection), folder, [] () { return std::array<Byte, 4> {}; });

        host->SetVirtualDrives (&drives);

        //  During the installer's wait, the screen has a bare prompt from
        //  STARTUP's line, so the installer's report is checked for first.
        Assert::IsTrue (ServeUntil (machine, *host, [&machine] () { return IsOnScreen (machine, "CASSOLINK DRIVES IN SLOT"); }, kStepCap), L"The installer reports the drives' slot");
        Assert::IsTrue (ServeUntil (machine, *host, [&machine] () { return GuestSession::IsAtBarePrompt (machine); }, kStepCap), L"BASIC.SYSTEM's prompt after the installer");
        Assert::IsFalse (IsOnScreen (machine, "ISN'T CONNECTED"), L"The installer's status call has the PC's reply");

        slot = FindSlot (machine);
        Assert::IsTrue (slot >= 1 && slot <= 7, L"The installer reports the drives' slot");

        TypeAndServe (machine, *host, std::format ("CAT ,S{},D1", slot));
        Assert::IsTrue (IsOnScreen (machine, "/ONE"), L"Drive 1 is the image's volume");

        TypeAndServe (machine, *host, "10 PRINT 42");
        TypeAndServe (machine, *host, "SAVE /ONE/FIRST");
        Assert::IsFalse (IsOnScreen (machine, "I/O ERROR"), L"The save has no error");

        AssertSucceeded (ProDosReader::ExtractFile (io.files[kDrive1], "FIRST", saved, fileType, auxType));
        Assert::AreEqual ((Byte) CassoLinkProDosDisk::kBasicType, fileType, L"The image has the program saved to drive 1");
    }
};
