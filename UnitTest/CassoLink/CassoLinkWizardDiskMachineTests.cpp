#include "Pch.h"

#include "../EhmTestHelper.h"
#include "../EmuTests/FakeDiskFileIo.h"
#include "../NetworkTests/FakeHostNetwork.h"
#include "../UiTests/InMemoryFileSystem.h"
#include "CassoExplorer/CassoExplorerBrowser.h"
#include "CassoExplorer/Actions/ActionsLinkDisk.h"
#include "CassoExplorer/Model/CassoLinkConnections.h"
#include "CassoExplorer/Model/CassoLinkConnectionText.h"
#include "CassoExplorer/Model/CassoLinkShimBuilder.h"
#include "CassoExplorer/Model/LinkBootstrapChoices.h"
#include "CassoExplorer/Model/LinkWizardChecklist.h"
#include "CassoExplorer/Model/LinkWizardRoutes.h"
#include "CassoLink/LinkProgram.h"
#include "Core/TextEncoding.h"
#include "Machines/Apple2/Common/BlockBootBuilder.h"
#include "Machines/Apple2/Common/NibbleFormat.h"
#include "Machines/Apple2/Common/WozLoader.h"
#include "Seams/ILinkAnnouncements.h"
#include "Seams/Win32NetworkAdapters.h"
#include "CassoLinkWizardRig.h"
#include "VirtualTimeRig.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





////////////////////////////////////////////////////////////////////////////////
//
//  CassoLinkWizardDiskMachineTests
//
//  The CassoLink wizard's disks on emulated Apples, on one virtual clock
//  (VirtualTimeRig), from a checklist to a link at Ready. A saved disk is made
//  as the Save page makes it, with a fixed PC name and a fixed adapter in place
//  of the PC's, and booted in the closest emulated hardware. The Write page's
//  disk is written by the Apple, over the link, and then booted.
//
////////////////////////////////////////////////////////////////////////////////

TEST_CLASS (CassoLinkWizardDiskMachineTests)
{
public:

    using Medium  = VirtualTimeRig::Medium;
    using Options = VirtualTimeRig::Options;
    using Wizard  = CassoLinkWizardRig;

    static constexpr uint64_t         kReadyMs     = 4 * 60 * 1000;
    static constexpr uint64_t         kWriteMs     = 10 * 60 * 1000;
    static constexpr uint64_t         kAnnounceMs  = 60 * 1000;
    static constexpr int              kOtherPort   = 1;
    static constexpr int              kWriteDrive  = 2;
    static constexpr const wchar_t *  kFile140     = L"casso-link.dsk";
    static constexpr const wchar_t *  kFile800     = L"casso-link.po";
    static constexpr const wchar_t *  kPcName      = L"CASSO-PC";
    static constexpr const char *     kDial        = "ATDT CASSO-PC.local:6400";
    static constexpr const wchar_t *  kCardAddress = L"192.168.1.60:6502";

    //  What CassoLinkShimBuilder::MakeShimOptions returns for the settings on
    //  a PC with this name and adapter. A search has no address, and gets the
    //  default network.
    static LinkShimOptions  MakeShimOptions (const CassoLinkSettings & settings)
    {
        LinkShimOptions  options;
        NetworkAdapter   adapter;



        if (settings.transport != LinkTransport::Uthernet)
        {
            return CassoLinkShimBuilder::MakeShimOptions (kPcName, settings);
        }

        adapter.address = { 192, 168, 1, 50 };
        adapter.mask    = { 255, 255, 255, 0 };
        adapter.gateway = { 192, 168, 1, 1 };

        options.chip = LinkChip::W5100;
        options.baud = settings.baud;
        options.slot = CassoLinkShimBuilder::kUthernetSlot;

        if (!settings.IsSearch())
        {
            AssertSucceeded (CassoLinkShimBuilder::MakeNetworkConfig (settings, { adapter }, options.network));
        }

        return options;
    }

    //  The disk the Save page saves for the checklist, as
    //  ActionsLinkDisk::SaveLinkDiskImage makes it.
    static std::vector<Byte>  MakeSavedDisk (const LinkWizardChecklist & checklist, const CassoLinkSettings & settings, LinkDiskChoices::Size size)
    {
        std::vector<LinkWizardRoute>  routes = LinkWizardRoutes::GetRoutes (checklist);
        LinkShimOptions               shim   = MakeShimOptions (settings);
        bool                          is35   = size == LinkDiskChoices::Size::Disk35;
        std::vector<Byte>             disk;
        std::vector<Byte>             file;
        HRESULT                       hr     = is35 ? LinkProgram::BuildUniversalBlockBootDisk (shim, BlockBootBuilder::k800KBlocks, disk)
                                                    : LinkProgram::BuildUniversalBootDisk (shim, disk);



        AssertSucceeded (hr);
        Assert::IsTrue (std::ranges::find (routes, LinkWizardRoute::SaveToDevice) != routes.end(), L"the checklist allows the saved disk's route");
        Assert::IsTrue (LinkWizardRoutes::GetDiskKind (checklist) == LinkDiskChoices::Kind::AppleIIBoot, L"the Apple II boot disk");
        Assert::IsTrue (LinkWizardRoutes::GetDiskSize (checklist, LinkWizardRoute::SaveToDevice) == size, is35 ? L"an 800K disk" : L"a 140K disk");

        AssertSucceeded (ActionsLinkDisk::WrapLinkDisk (disk, is35 ? kFile800 : kFile140, file));
        return file;
    }

    //  The session started with the checklist's settings on a machine turned
    //  on with the disk in, and the link at Ready.
    static void  AssertDiskEndsReady (VirtualTimeRig & rig)
    {
        rig.StartSession (false, kReadyMs);
        Wizard::AssertThat (rig, rig.isReady, "the disk's link is Ready");
    }



    //  The saved disk of a floppy emulator and a serial cable, on a Disk II or
    //  a //c's internal drive.
    static void  RunFloppyEmulatorDisk (AppleModel model, const char * machineId)
    {
        LinkWizardChecklist  checklist = Wizard::MakeCableChecklist (model, VirtualTimeLine::kPort);



        checklist.hasFloppyEmulator = true;

        VirtualTimeRig  rig (Wizard::MakeOptions (machineId, Medium::Serial, checklist, Wizard::MakeFields()));

        rig.BootDisk (MakeSavedDisk (checklist, *rig.options.settings, LinkDiskChoices::Size::Disk525));
        AssertDiskEndsReady (rig);
    }



    TEST_METHOD (TheFloppyEmulatorDisk_EndsReady_OnAnApple2eWithACard)
    {
        RunFloppyEmulatorDisk (AppleModel::AppleIIe, Wizard::kEnhanced);
    }



    TEST_METHOD (TheFloppyEmulatorDisk_EndsReady_OnAnApple2c)
    {
        RunFloppyEmulatorDisk (AppleModel::AppleIIc, Wizard::kIIc);
    }



    //  The 800K saved disk in the machine's first 3.5-inch drive, booted with
    //  no 5.25-inch disk.
    static void  RunBlockDisk (const LinkWizardChecklist & checklist, const char * machineId)
    {
        Options            options = Wizard::MakeOptions (machineId, Medium::Serial, checklist, Wizard::MakeFields());
        std::vector<Byte>  disk    = MakeSavedDisk (checklist, *options.settings, LinkDiskChoices::Size::Disk35);



        Assert::AreEqual (BlockBootBuilder::k800KBlocks * BlockBootBuilder::kBlockSize, disk.size(), L"the disk is 800K, in block order");
        options.volumes     = { disk };
        options.hasDiskCard = false;

        VirtualTimeRig  rig (std::move (options));

        AssertDiskEndsReady (rig);
    }



    //  A storage card's 800K block image, booted from a UniDisk 3.5 on an
    //  interface card in slot 5: no storage card is emulated, and this is the
    //  nearest block device that boots on a //e.
    TEST_METHOD (TheStorageCardDisk_EndsReady_OnAnApple2eWithACard)
    {
        LinkWizardChecklist  checklist = Wizard::MakeCableChecklist (AppleModel::AppleIIe, VirtualTimeLine::kPort);



        checklist.hasStorageCard = true;
        Assert::IsTrue (LinkWizardRoutes::UsesStorageCard (checklist), L"the disk goes to the storage card");
        RunBlockDisk (checklist, Wizard::kEnhanced);
    }



    //  A //c Plus with a floppy emulator and only 3.5-inch disks: the 800K
    //  disk in its internal drive.
    TEST_METHOD (TheFloppyEmulatorDisk_EndsReady_OnAnApple2cPlus)
    {
        LinkWizardChecklist  checklist = Wizard::MakeCableChecklist (AppleModel::AppleIIcPlus, VirtualTimeLine::kPort);



        checklist.hasBlank525       = false;
        checklist.hasBlank35        = true;
        checklist.hasFloppyEmulator = true;
        RunBlockDisk (checklist, Wizard::kIIcPlus);
    }



    //  The saved disk of a Wi-Fi modem: its program dials the PC once booted,
    //  and the session listening for the modem is Ready. The program dials on
    //  the card in the highest slot, so a //e has only one. A //c's port 1 has a
    //  line too, and nothing goes out on it.
    static void  RunModemDisk (AppleModel model, const char * machineId)
    {
        LinkWizardChecklist                   checklist = Wizard::MakeModemChecklist (model);
        Options                               options   = Wizard::MakeOptions (machineId, Medium::Modem, checklist, Wizard::MakeFields());
        bool                                  isIIc     = Wizard::IsIIcFamily (model);
        std::shared_ptr<InProcessByteStream>  port1End;
        std::shared_ptr<InProcessByteStream>  port1Line;



        checklist.hasFloppyEmulator = true;
        options.hasOtherCard        = false;

        VirtualTimeRig             rig      (std::move (options));
        const CassoLinkSettings  & settings = *rig.options.settings;

        if (isIIc)
        {
            InProcessByteStream::CreatePair (port1End, port1Line);
            AssertSucceeded (rig.machine.AttachSerialStream (kOtherPort, port1End));
        }

        Assert::IsTrue (settings.transport == LinkTransport::WifiModem, L"MakeSettings returns a Wi-Fi modem connection");
        rig.BootDisk (MakeSavedDisk (checklist, settings, LinkDiskChoices::Size::Disk525));
        AssertDiskEndsReady (rig);

        Assert::AreEqual (std::string (kDial), rig.modem.dialed, L"the disk's program dials the PC");
        Assert::AreEqual<uint16_t> (CassoLinkSettings::kModemPort, rig.streams.listenPort, L"the session listens on the port the disk's program dials");
        Assert::AreEqual<size_t> (0, isIIc ? port1Line->GetReadableCount() : 0, L"nothing goes out on port 1");
    }



    TEST_METHOD (TheModemDisk_DialsAndEndsReady_OnAnApple2eWithACard)
    {
        RunModemDisk (AppleModel::AppleIIe, Wizard::kEnhanced);
    }



    TEST_METHOD (TheModemDisk_DialsOnPort2AndEndsReady_OnAnApple2c)
    {
        RunModemDisk (AppleModel::AppleIIc, Wizard::kIIc);
    }



    //  The PC's announcement listener on the fake network: each datagram the
    //  card sent to the announcement port, read only while the listener is
    //  open. The card's datagrams come from this PC, so each Apple's address
    //  is 127.0.0.1, as Win32LinkAnnouncements stores it.
    struct NetworkAnnouncements : ILinkAnnouncements
    {
        FakeHostNetwork  & network;
        bool               isListening = false;

        explicit NetworkAnnouncements (FakeHostNetwork & onNetwork) : network (onNetwork) {}

        HRESULT   SetListening (bool listening) override  { isListening = listening; return S_OK; }
        uint32_t  GetChangeCount() const override         { return (uint32_t) GetAnnounced().size(); }

        std::vector<LinkAnnouncement>  GetAnnounced() const override
        {
            std::vector<LinkAnnouncement>  announced;
            LinkAnnouncement               apple;



            for (const std::shared_ptr<FakeSocketState> & socket : network.GetSockets())
            {
                for (const FakeSocketState::Datagram & datagram : socket->sentDatagrams)
                {
                    bool  isParsed = isListening && datagram.peer.port == LinkProgram::kAnnouncePort && LinkAnnouncement::Parse (datagram.bytes, apple);

                    apple.address = { 127, 0, 0, 1 };

                    if (isParsed && std::ranges::find (announced, apple) == announced.end())
                    {
                        announced.push_back (apple);
                    }
                }
            }

            return announced;
        }
    };

    //  The machine run until the listener has an announcement, and the
    //  announcements passed to the connections as the explorer's drive poll
    //  does. No session has started yet, so this thread moves the clock.
    static void  DeliverAnnouncements (VirtualTimeRig & rig, NetworkAnnouncements & announcements, CassoLinkConnections & connections)
    {
        for (uint64_t spent = 0; announcements.GetAnnounced().empty() && spent < kAnnounceMs; spent += VirtualTimeRig::kWaitStepMs)
        {
            rig.line.Advance (VirtualTimeRig::kWaitStepMs * VirtualTimeRig::kUsPerMs);
        }

        Wizard::AssertThat (rig, !announcements.GetAnnounced().empty(), "an announcement from the card arrives");
        connections.SetAnnounced (announcements.GetAnnounced());
    }

    static bool  IsReady (CassoLinkConnections & connections, const std::string & name)
    {
        CassoLinkSession  * session = connections.GetSession (name);



        return session != nullptr && session->GetState() == LinkState::Ready;
    }

    //  An Uthernet II in `slot` with a floppy emulator: the saved disk booted
    //  from drive 1, and the connection started as the wizard starts it, with
    //  CassoLinkConnections::SetWizardLink and Start. The card gets an address
    //  from the emulated network's DHCP server, and listens on the port on the
    //  disk.
    static void  RunUthernetDisk (const std::wstring & address, int slot)
    {
        LinkWizardChecklist         checklist;
        LinkWizardConnectionFields  fields;
        Options                     options;



        checklist.model             = AppleModel::AppleIIe;
        checklist.hasUthernet2      = true;
        checklist.uthernet2Slot     = slot;
        checklist.hasFloppyEmulator = true;
        LinkWizardRoutes::ApplyModel (checklist);
        fields.address = address;

        options              = Wizard::MakeOptions (Wizard::kEnhanced, Medium::Network, checklist, fields);
        options.uthernetSlot = slot;

        VirtualTimeRig               rig           (std::move (options));
        const CassoLinkSettings    & settings      = *rig.options.settings;
        NetworkAnnouncements         announcements (rig.network);
        CassoLinkConnections         connections   (rig.streams, rig.folder, rig.fileIo);
        VirtualTimeRig::LineRelease  release       { rig.line };
        bool                         isReady       = false;

        Assert::IsTrue (settings.transport == LinkTransport::Uthernet, L"MakeSettings returns an Uthernet II connection");
        Assert::AreEqual (address.empty(), settings.IsSearch(), L"only a connection with no address is a search");
        Assert::IsNotNull (rig.machine.GetRefs().uthernet, L"the card is installed");

        rig.BootDisk (MakeSavedDisk (checklist, settings, LinkDiskChoices::Size::Disk525));
        connections.SetAnnouncements (&announcements);
        connections.SetWizardLink (&settings);
        AssertSucceeded (connections.Start (settings.name));
        Assert::AreEqual (settings.IsSearch(), announcements.isListening, L"only a search opens the announcement listener");

        if (settings.IsSearch())
        {
            DeliverAnnouncements (rig, announcements, connections);
        }

        Wizard::AssertThat (rig, connections.IsStarted (settings.name), "the wizard's connection is started");
        isReady = rig.line.RunUntil ([&connections, &settings] () { return IsReady (connections, settings.name); }, kReadyMs);

        Wizard::AssertThat (rig, isReady, "the wizard's link is Ready, connected to " + rig.streams.connectedTo);
        Assert::AreEqual (address.empty() ? std::string ("127.0.0.1:6502") : TextEncoding::WideToNarrow (address), rig.streams.connectedTo, L"the address the PC connects to");
    }



    TEST_METHOD (TheUthernetDisk_EndsReady_WithAnAddress)
    {
        RunUthernetDisk (kCardAddress, LinkWizardChecklist::kDefaultUthernetSlot);
    }



    TEST_METHOD (TheUthernetDisk_EndsReady_WithAnAddress_InSlot4)
    {
        RunUthernetDisk (kCardAddress, Wizard::kOtherSlot);
    }



    //  With the address empty, MakeSettings returns a search, and the wizard's
    //  connection gets the Apple's address from its announcement.
    TEST_METHOD (TheUthernetDisk_EndsReady_WithNoAddress)
    {
        RunUthernetDisk (std::wstring(), LinkWizardChecklist::kDefaultUthernetSlot);
    }



    //  Whether the tree's entries, which the Write page lists, have the
    //  connection's drive in slot 6, drive 2.
    static bool  HasWriteDrive (const CassoLinkConnections & connections, const std::string & link)
    {
        std::wstring  name    = TextEncoding::NarrowToWide (link);
        bool          isFound = false;



        for (const LinkTreeEntry & entry : connections.BuildTreeEntries (true))
        {
            for (const LinkTreeEntry::Drive & drive : entry.drives)
            {
                isFound = isFound || (entry.name == name && !drive.isBlockDevice && drive.slot == VirtualTimeRig::kDiskSlot && drive.drive == kWriteDrive);
            }
        }

        return isFound;
    }



    //  The Write page's write to a blank disk in drive 2, as
    //  CassoLinkDriveManager::StartLinkDiskWrite makes it for the wizard, once
    //  the explorer's poll has listed the drives. The run ends when the first
    //  `tracks` tracks, which have all of the disk's data, are written. Returns
    //  the disk as a WOZ file.
    static std::vector<Byte>  WriteTracks (VirtualTimeRig & rig, size_t tracks)
    {
        const CassoLinkSettings    & settings    = *rig.options.settings;
        double                       done        = (double) (tracks + 1) / (double) NibbleFormat::kTrackCount;
        InMemoryFileSystem           fs;
        CassoExplorerBrowser         browser     (fs, rig.fileIo);
        ActionsLinkDisk              disks       (browser);
        CassoLinkConnections         connections (rig.streams, rig.folder, rig.fileIo);
        VirtualTimeRig::LineRelease  release     { rig.line };
        ActionsTypes::Outcome        outcome;
        LinkWriteProgress            progress;
        std::vector<Byte>            written;
        std::atomic<bool>            noDisk      = false;
        bool                         isMet       = false;



        browser.SetLinks (&connections);
        connections.SetWizardLink (&settings);
        AssertSucceeded (connections.Start (settings.name));

        isMet = rig.WaitFor ([&connections, &settings] ()
        {
            connections.ProbeDrives();
            connections.RunCompletions();
            return IsReady (connections, settings.name) && HasWriteDrive (connections, settings.name);
        }, kReadyMs);

        Wizard::AssertThat (rig, isMet, "the wizard's link is Ready with drive 2 listed");

        connections.SetQuietWrite (settings.name);
        outcome = disks.SaveLinkToDisk (settings.name, kWriteDrive, [&noDisk] () { noDisk = true; });
        Assert::IsTrue (outcome.Succeeded(), outcome.message.c_str());

        rig.WaitFor ([&connections, &settings, &progress, &noDisk, done] ()
        {
            connections.RunCompletions();
            progress = connections.GetWriteProgress (settings.name);
            return noDisk || progress.state != LinkWriteProgress::State::Running || progress.progress >= done;
        }, kWriteMs);

        browser.SetLinks (nullptr);
        Assert::IsFalse (noDisk.load(), L"the blank disk is in drive 2");
        Wizard::AssertThat (rig, progress.state == LinkWriteProgress::State::Running && progress.progress >= done, std::format ("the Write page's write is past the data's tracks: {} {}", progress.progress, TextEncoding::WideToNarrow (progress.message)));

        AssertSucceeded (WozLoader::Serialize (*rig.machine.GetDiskStore().GetImage (VirtualTimeRig::kDiskSlot, kWriteDrive - 1), written));
        return written;
    }



    //  The Write page on an enhanced //e with a Super Serial Card and the link
    //  program running. The written disk then boots from drive 1 of a second
    //  machine, and the wizard's connection gets to Ready.
    TEST_METHOD (TheWritePage_WritesADiskThatEndsReady_OnAnApple2eWithACard)
    {
        static constexpr size_t  kTrackBytes = NibbleFormat::kSectorsPerTrack * NibbleFormat::kSectorByteSize;

        LinkWizardChecklist  checklist = Wizard::MakeCableChecklist (AppleModel::AppleIIe, VirtualTimeLine::kPort);
        Options              options   = Wizard::MakeOptions (Wizard::kEnhanced, Medium::Serial, checklist, Wizard::MakeFields());
        VirtualTimeRig       reader    (options);
        std::vector<Byte>    disk;
        std::vector<Byte>    written;
        size_t               used      = 0;



        Assert::IsTrue (LinkWizardRoutes::GetDiskKind (checklist) == LinkDiskChoices::Kind::AppleIIBoot, L"the Apple II boot disk");
        AssertSucceeded (LinkProgram::BuildUniversalBootDisk (MakeShimOptions (*options.settings), disk));

        used          = (size_t) (std::find_if (disk.rbegin(), disk.rend(), [] (Byte b) { return b != 0; }).base() - disk.begin());
        options.start = VirtualTimeRig::Start::Loaded;
        options.disk  = VirtualTimeRig::MakeBlankDos33();
        options.disk2.assign (NibbleFormat::kImageByteSize, 0);

        {
            VirtualTimeRig  writer (std::move (options));

            written = WriteTracks (writer, (used + kTrackBytes - 1) / kTrackBytes);
        }

        reader.BootDisk (written, DiskFormat::Woz);
        AssertDiskEndsReady (reader);
    }
};
