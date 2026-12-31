#include "Pch.h"

#include "../EhmTestHelper.h"
#include "../CassoLink/FakeApple.h"
#include "../CassoLink/InMemoryCassoLinkFolder.h"
#include "../EmuTests/FakeDiskFileIo.h"
#include "CassoLink/CassoLinkCodec.h"
#include "CassoExplorer/CassoLinkActivityDialog.h"
#include "CassoExplorer/CassoExplorerDragOut.h"
#include "CassoExplorer/Model/CassoLinkConnections.h"
#include "CassoExplorer/Model/CassoLinkConnectionText.h"
#include "CassoExplorer/Model/DiskMessageText.h"
#include "CassoLink/CassoLinkSession.h"
#include "Core/TextEncoding.h"
#include "Machines/Apple2/Common/Dos33Skeleton.h"
#include "Machines/Apple2/Common/Dos33Volume.h"
#include "Machines/Apple2/Common/NibbleFormat.h"
#include "Machines/Apple2/Common/ProDosSkeleton.h"
#include "Net/FirewallMonitor.h"
#include "Seams/ILinkAnnouncements.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





////////////////////////////////////////////////////////////////////////////////
//
//  CassoLinkConnectionsTests
//
//  Casso Explorer's links over FakeApple: a request starts its link and
//  returns at once, the result arrives later, and the tree's entries follow
//  the link's state, including ADTPro's own client on the line.
//
////////////////////////////////////////////////////////////////////////////////

TEST_CLASS (CassoLinkConnectionsTests)
{
public:

    struct Rig
    {
        FakeApple                              apple;
        FakeAppleFactory                       factory { apple };
        InMemoryCassoLinkFolder                folder;
        FakeDiskFileIo                         fileIo;
        std::unique_ptr<CassoLinkConnections>  links;

        Rig()
        {
            std::vector<Byte>  buffer (NibbleFormat::kImageByteSize, 0);
            std::vector<Byte>  next;
            FilePayload        payload;
            CassoLinkSettings  settings;

            AssertSucceeded (Dos33Skeleton::Write (buffer, 200));

            payload.type           = Dos33Volume::kTypeBinary;
            payload.loadAddress    = 0x2000;
            payload.hasLoadAddress = true;
            payload.bytes.assign (700, 0x5A);

            AssertSucceeded (Dos33Volume (buffer).Write (FilePath::Parse ("HELLO"), payload, next));
            apple.drives[0] = next;
            apple.drives[1] = std::vector<Byte> (NibbleFormat::kImageByteSize, 0);

            settings.name      = "Test";
            settings.transport = LinkTransport::Emulated;
            settings.address   = "127.0.0.1:6502";

            links = std::make_unique<CassoLinkConnections> (factory, folder, fileIo);
            links->SetLinks ({ settings });
        }

        ~Rig()
        {
            links.reset();
        }

        //  TryGetListing, repeated until the listing arrives.
        bool  WaitForListing (int drive, VolumeListing & outListing, HRESULT & outResult)
        {
            VolumeKind   kind    = VolumeKind::Unknown;
            std::string  message;
            auto         until   = std::chrono::steady_clock::now() + std::chrono::seconds (20);

            while (std::chrono::steady_clock::now() < until)
            {
                if (links->TryGetListing ("Test", drive, std::string(), outListing, kind, outResult, message))
                {
                    return true;
                }

                std::this_thread::yield();
            }

            return false;
        }
    };




    //  A drive read again lists what it last read until the new listing
    //  arrives, so the list's rows stay in place.
    TEST_METHOD (Invalidate_ListsTheLastListingUntilTheNewOneArrives)
    {
        Rig            rig;
        VolumeListing  listing;
        VolumeListing  again;
        VolumeKind     kind    = VolumeKind::Unknown;
        HRESULT        result  = E_FAIL;
        std::string    message;



        Assert::IsTrue (rig.WaitForListing (1, listing, result));
        AssertSucceeded (result);

        rig.links->Invalidate ("Test", 1);

        Assert::IsTrue (rig.links->TryGetListing ("Test", 1, std::string(), again, kind, result, message));
        AssertSucceeded (result);
        Assert::AreEqual (listing.entries.size(), again.entries.size());
    }



    //  An entry deleted from a drive is removed from its listing before the
    //  drive is read again.
    TEST_METHOD (RemoveListed_TakesADeletedEntryOutOfTheListing)
    {
        Rig            rig;
        VolumeListing  listing;
        VolumeKind     kind    = VolumeKind::Unknown;
        HRESULT        result  = E_FAIL;
        std::string    message;
        auto           hello   = [] (const FileEntry & entry) { return entry.name == "HELLO"; };



        Assert::IsTrue (rig.WaitForListing (1, listing, result));
        Assert::IsTrue (std::any_of (listing.entries.begin(), listing.entries.end(), hello));

        rig.links->RemoveListed ("Test", 1, std::string(), "HELLO");
        rig.links->Invalidate ("Test", 1);

        Assert::IsTrue (rig.links->TryGetListing ("Test", 1, std::string(), listing, kind, result, message));
        Assert::IsFalse (std::any_of (listing.entries.begin(), listing.entries.end(), hello));
    }



    //  Newest first; an operation's row has its start and end times, any
    //  other entry's the time it was logged.
    TEST_METHOD (ActivityDialog_ListsOperationsWithTheirStartAndEnd)
    {
        std::vector<CassoLinkConnections::Activity>  log (2);
        std::vector<std::vector<DxuiListView::Cell>>  rows;



        log[0].time       = SYSTEMTIME { 2026, 10, 4, 29, 9, 0, 0, 0 };
        log[0].connection = L"Test";
        log[0].text       = L"Connected to the computer";
        log[1].started    = SYSTEMTIME { 2026, 10, 4, 29, 9, 1, 0, 0 };
        log[1].time       = SYSTEMTIME { 2026, 10, 4, 29, 9, 2, 30, 0 };
        log[1].operation  = true;
        log[1].connection = L"Test";
        log[1].text       = L"Read disk 1: done";

        rows = CassoLinkActivityDialog::BuildRows (log);

        Assert::AreEqual ((size_t) 2, rows.size());
        Assert::AreEqual (std::wstring (L"2026-10-29 09:01:00"), rows[0][0].text);
        Assert::AreEqual (std::wstring (L"2026-10-29 09:02:30"), rows[0][1].text);
        Assert::AreEqual (std::wstring (L"Read disk 1: done"),   rows[0][3].text);
        Assert::AreEqual (std::wstring (L"2026-10-29 09:00:00"), rows[1][0].text);
        Assert::IsTrue   (rows[1][1].text.empty());
    }



    //  A link any window has as its location is viewed, so another window
    //  going elsewhere does not stop it.
    TEST_METHOD (ALink_IsViewedWhileAnyWindowShowsIt)
    {
        Rig        rig;
        const int  first  = 1;
        const int  second = 2;

        rig.links->SetViewing (&first,  "Apple");
        rig.links->SetViewing (&second, "Apple");
        Assert::IsTrue  (rig.links->IsViewed ("Apple"));

        rig.links->SetViewing (&first, std::string());
        Assert::IsTrue  (rig.links->IsViewed ("Apple"), L"it is the second window's location");

        rig.links->SetViewing (&second, "Other");
        Assert::IsFalse (rig.links->IsViewed ("Apple"));
    }


    TEST_METHOD (AStoppedLink_HasItsStateInPlaceOfDrives)
    {
        Rig                         rig;
        std::vector<LinkTreeEntry>  entries = rig.links->BuildTreeEntries();

        Assert::AreEqual ((size_t) 1, entries.size());
        Assert::IsFalse  (entries[0].replying);
        Assert::IsFalse  (entries[0].status.empty());
        Assert::IsFalse  (rig.links->IsStarted ("Test"));
        Assert::AreEqual (0, rig.factory.connections.load(), L"no port is open until the link is used");
    }




    TEST_METHOD (AListing_StartsTheLink_AndArrivesLater)
    {
        Rig            rig;
        VolumeListing  listing;
        VolumeKind     kind    = VolumeKind::Unknown;
        HRESULT        result  = S_OK;
        std::string    message;

        Assert::IsFalse (rig.links->TryGetListing ("Test", 1, std::string(), listing, kind, result, message), L"the first call returns at once");
        Assert::IsTrue  (rig.links->IsStarted ("Test"));

        Assert::IsTrue  (rig.WaitForListing (1, listing, result));
        AssertSucceeded (result);
        Assert::AreEqual ((size_t) 1, listing.entries.size());
        Assert::AreEqual (std::string ("HELLO"), listing.entries[0].name);
        Assert::IsTrue   (rig.links->TakeChanged(), L"a change was posted");
    }




    TEST_METHOD (TreeEntries_ListTheDrives_WithTheirVolumes)
    {
        Rig                         rig;
        VolumeListing               listing;
        HRESULT                     result = S_OK;
        std::vector<LinkTreeEntry>  entries;

        Assert::IsTrue (rig.WaitForListing (1, listing, result));
        Assert::IsTrue (rig.WaitForListing (2, listing, result));

        entries = rig.links->BuildTreeEntries();

        Assert::IsTrue   (entries[0].replying);
        Assert::AreEqual ((size_t) 2, entries[0].drives.size());
        Assert::AreEqual (std::wstring (L"DOS 3.3 volume 200"), entries[0].drives[0].volume);
        Assert::IsTrue   (entries[0].drives[1].volume.empty(), L"an unformatted disk has no volume");
    }



    //  A drive being read again is listed with the volume last read, so its
    //  node stays in the tree and stays selected.
    TEST_METHOD (TreeEntries_ListADriveBeingReadAgain)
    {
        Rig                         rig;
        VolumeListing               listing;
        HRESULT                     result = S_OK;
        std::vector<LinkTreeEntry>  entries;



        Assert::IsTrue (rig.WaitForListing (1, listing, result));
        Assert::IsTrue (rig.WaitForListing (2, listing, result));

        rig.links->Invalidate ("Test", 1);
        entries = rig.links->BuildTreeEntries();

        Assert::AreEqual ((size_t) 2, entries[0].drives.size());
        Assert::AreEqual (1, entries[0].drives[0].drive);
        Assert::AreEqual (std::wstring (L"DOS 3.3 volume 200"), entries[0].drives[0].volume);
    }




    //  An empty drive is listed with no disk while it is read again, so its
    //  node stays in the tree too.
    TEST_METHOD (TreeEntries_ListAnEmptyDriveBeingReadAgain)
    {
        Rig                         rig;
        VolumeListing               listing;
        HRESULT                     result = S_OK;
        std::vector<LinkTreeEntry>  entries;



        for (int track = 0; track < 35; track++)
        {
            for (int sector = 0; sector < 16; sector++)
            {
                rig.apple.badSectors.insert ({ track, sector });
            }
        }

        Assert::IsTrue (rig.WaitForListing (1, listing, result));
        Assert::IsTrue (rig.WaitForListing (2, listing, result));
        Assert::IsTrue (FAILED (result), L"the empty drive can't be read");

        rig.links->Invalidate ("Test", 2);
        entries = rig.links->BuildTreeEntries();

        Assert::AreEqual ((size_t) 2, entries[0].drives.size(), L"both drives are listed");
        Assert::AreEqual (2,          entries[0].drives[1].drive);
        Assert::IsTrue   (entries[0].drives[1].empty);
    }




    //  A connected Apple's drives are read without being opened, and a drive
    //  is listed only once its catalog has arrived; until then the link has
    //  that it is reading them.
    TEST_METHOD (AConnectedApple_HasItsDrivesProbed_AndEachListedOnceRead)
    {
        Rig                         rig;
        std::vector<LinkTreeEntry>  entries;
        auto                        until = std::chrono::steady_clock::now() + std::chrono::seconds (20);

        AssertSucceeded (rig.links->Start ("Test"));

        do
        {
            entries = rig.links->BuildTreeEntries();
            std::this_thread::yield();
        }
        while (!entries[0].replying && std::chrono::steady_clock::now() < until);

        Assert::IsTrue  (entries[0].replying);
        Assert::IsTrue  (entries[0].probing, L"no drive is listed before its catalog is read");
        Assert::IsTrue  (entries[0].drives.empty());
        Assert::IsTrue  (entries[0].status.starts_with (L"Reading the drives on"));

        rig.links->ProbeDrives();

        do
        {
            entries = rig.links->BuildTreeEntries();
            std::this_thread::yield();
        }
        while (entries[0].drives.size() < 2 && std::chrono::steady_clock::now() < until);

        Assert::AreEqual ((size_t) 2, entries[0].drives.size(), L"both drives, read with no listing requested");
        Assert::IsFalse  (entries[0].probing);
        Assert::AreEqual (std::wstring (L"DOS 3.3 volume 200"), entries[0].drives[0].volume);
    }




    //  A connected Apple's block devices are listed after its drives, each a
    //  row from drive 3 with its slot, unit, size and volume.
    TEST_METHOD (AConnectedApple_HasItsBlockDevicesListed_AfterItsDrives)
    {
        Rig                         rig;
        std::vector<LinkTreeEntry>  entries;
        std::vector<Byte>           volume (1600 * 512, 0);
        auto                        until = std::chrono::steady_clock::now() + std::chrono::seconds (20);

        AssertSucceeded (ProDosSkeleton::Write (volume, "BIGDISK"));
        rig.apple.blockDisk = volume;

        AssertSucceeded (rig.links->Start ("Test"));

        do
        {
            entries = rig.links->BuildTreeEntries();
            std::this_thread::yield();
        }
        while (!entries[0].replying && std::chrono::steady_clock::now() < until);

        rig.links->ProbeDrives();

        do
        {
            entries = rig.links->BuildTreeEntries();
            std::this_thread::yield();
        }
        while ((entries[0].drives.size() < 3 || entries[0].drives.back().volume.empty()) && std::chrono::steady_clock::now() < until);

        Assert::AreEqual ((size_t) 3, entries[0].drives.size(), L"the two drives and the block device");

        const LinkTreeEntry::Drive  & device = entries[0].drives[2];

        Assert::IsTrue   (device.isBlockDevice);
        Assert::AreEqual (7, device.slot);
        Assert::AreEqual (CassoLinkBlockDevices::kFirstDrive, device.drive);
        Assert::AreEqual (std::wstring (L"HARD DISK (800K) S7,D1: /BIGDISK"), TreeModel::GetLinkDriveLabel (device));
    }




    //  A blank disk put in a block device in place of a ProDOS one has no
    //  volume once the device's catalog is read again, though the device
    //  list read at the start has the old disk's name.
    TEST_METHOD (ABlockDeviceGivenABlankDisk_LosesTheOldVolumeOnTheNextRead)
    {
        Rig                         rig;
        std::vector<LinkTreeEntry>  entries;
        std::vector<Byte>           volume (1600 * 512, 0);
        VolumeListing               listing;
        VolumeKind                  kind   = VolumeKind::Unknown;
        HRESULT                     result = S_OK;
        std::string                 message;
        bool                        read   = false;
        auto                        until  = std::chrono::steady_clock::now() + std::chrono::seconds (20);

        AssertSucceeded (ProDosSkeleton::Write (volume, "OLDDISK"));
        rig.apple.blockDisk = volume;

        AssertSucceeded (rig.links->Start ("Test"));

        do
        {
            rig.links->ProbeDrives();
            entries = rig.links->BuildTreeEntries();
            read    = entries[0].drives.size() >= 3 && rig.links->TryGetListing ("Test", CassoLinkBlockDevices::kFirstDrive, std::string(), listing, kind, result, message);
            std::this_thread::yield();
        }
        while (!read && std::chrono::steady_clock::now() < until);

        //  The catalog is read before the disk is changed, so no read of the
        //  old disk runs after the drive is invalidated.
        Assert::IsTrue   (read);
        Assert::AreEqual (std::wstring (L"/OLDDISK"), rig.links->BuildTreeEntries()[0].drives.back().volume);

        //  The bytes are cleared in place, as the session may read them.
        std::fill (rig.apple.blockDisk.begin(), rig.apple.blockDisk.end(), (Byte) 0);
        rig.links->Invalidate ("Test", CassoLinkBlockDevices::kFirstDrive);
        until = std::chrono::steady_clock::now() + std::chrono::seconds (20);

        do
        {
            rig.links->ProbeDrives();
            entries = rig.links->BuildTreeEntries();
            std::this_thread::yield();
        }
        while (!entries[0].drives.back().volume.empty() && std::chrono::steady_clock::now() < until);

        Assert::IsTrue (entries[0].drives.back().volume.empty(), L"the blank disk has no volume");
    }




    //  A block device with no disk is labeled so, and its listing fails as
    //  a drive with no disk, which the pane reports in those words.
    TEST_METHOD (ABlockDeviceWithNoDisk_IsListedWithNoDisk)
    {
        Rig                         rig;
        std::vector<LinkTreeEntry>  entries;
        VolumeListing               listing;
        VolumeKind                  kind   = VolumeKind::Unknown;
        HRESULT                     result = S_OK;
        std::string                 message;
        auto                        until  = std::chrono::steady_clock::now() + std::chrono::seconds (20);

        rig.apple.blockDisk.assign (1600 * 512, 0);
        rig.apple.blockOffline = true;

        AssertSucceeded (rig.links->Start ("Test"));

        do
        {
            rig.links->ProbeDrives();
            entries = rig.links->BuildTreeEntries();
            std::this_thread::yield();
        }
        while ((entries[0].drives.size() < 3 || !entries[0].drives.back().empty) && std::chrono::steady_clock::now() < until);

        Assert::AreEqual ((size_t) 3, entries[0].drives.size());
        Assert::AreEqual (std::wstring (L"HARD DISK (800K) S7,D1 (no disk)"), TreeModel::GetLinkDriveLabel (entries[0].drives[2]));

        Assert::IsTrue   (rig.links->TryGetListing ("Test", CassoLinkBlockDevices::kFirstDrive, std::string(), listing, kind, result, message));
        Assert::IsTrue   (result == HRESULT_FROM_WIN32 (ERROR_NOT_READY));
        Assert::AreEqual (std::wstring (L"There's no disk in this drive."), DiskMessageText::FormatLinkError (result, message));
    }




    //  An Apple ///'s device is labeled with its SOS name, not its SOS
    //  device number.
    TEST_METHOD (AnAppleIIIsDevice_IsLabeledWithItsSosName)
    {
        LinkTreeEntry::Drive  device;

        device.isBlockDevice = true;
        device.slot          = 1;
        device.blocks        = 280;
        device.device        = L".D1";
        device.volume        = L"/UTILITIES";

        Assert::AreEqual (std::wstring (L".D1, 140K: /UTILITIES"), TreeModel::GetLinkDriveLabel (device));
    }




    TEST_METHOD (Stop_ClosesTheLink_AndInvalidate_ReadsAgain)
    {
        Rig            rig;
        VolumeListing  listing;
        HRESULT        result = S_OK;

        Assert::IsTrue (rig.WaitForListing (1, listing, result));
        Assert::AreEqual (0, rig.apple.sectorsWritten.load());

        rig.links->Invalidate ("Test", 1);
        Assert::IsTrue (rig.WaitForListing (1, listing, result), L"read again after Invalidate");

        rig.links->Stop ("Test");
        Assert::IsFalse (rig.links->IsStarted ("Test"));
        Assert::IsFalse (rig.links->BuildTreeEntries()[0].replying);
    }




    //  ADTPro's client is served by an ADTPro-compatible server, which lists
    //  no drives, and not by any other connection.
    TEST_METHOD (SharesPort_MatchesOneComPort_AndAnyPortOnlyWithOnePortOnThePc)
    {
        CassoLinkSettings  com3;
        CassoLinkSettings  com4;
        CassoLinkSettings  any;
        CassoLinkSettings  tcp;

        com3.port      = "COM3";
        com4.port      = "COM4";
        tcp.transport  = LinkTransport::Uthernet;
        tcp.address    = "127.0.0.1:6502";

        Assert::IsTrue  (CassoLinkConnections::SharesPort (com3, com3, 2));
        Assert::IsFalse (CassoLinkConnections::SharesPort (com3, com4, 2));
        Assert::IsTrue  (CassoLinkConnections::SharesPort (any,  com3, 1));
        Assert::IsFalse (CassoLinkConnections::SharesPort (any,  com3, 2));
        Assert::IsFalse (CassoLinkConnections::SharesPort (tcp,  com3, 1));
    }

    TEST_METHOD (StartIfFree_LeavesAPortWithItsConnection_AndStart_TakesIt)
    {
        Rig                         rig;
        CassoLinkSettings           serial;
        CassoLinkSettings           server;
        std::vector<LinkTreeEntry>  entries;

        serial.port      = "COM3";
        serial.name      = CassoLinkSettings::MakeName (serial);
        server.transport = LinkTransport::AdtProServer;
        server.port      = "COM3";
        server.name      = CassoLinkSettings::MakeName (server);

        rig.links->SetLinks ({ serial, server });

        AssertSucceeded (rig.links->Start (serial.name));
        AssertSucceeded (rig.links->StartIfFree (server.name));

        Assert::IsTrue  (rig.links->IsStarted (serial.name));
        Assert::IsFalse (rig.links->IsStarted (server.name));
        Assert::IsTrue  (rig.links->IsHeld (server.name));
        Assert::IsFalse (rig.links->IsHeldByUser (server.name), L"the port was taken, and the user didn't disconnect it");

        AssertSucceeded (rig.links->Start (server.name));

        Assert::IsTrue  (rig.links->IsStarted (server.name));
        Assert::IsFalse (rig.links->IsStarted (serial.name));
        Assert::IsFalse (rig.links->IsHeldByUser (serial.name));

        entries = rig.links->BuildTreeEntries();

        auto  loser = std::find_if (entries.begin(), entries.end(), [&serial] (const LinkTreeEntry & entry) { return entry.name == TextEncoding::NarrowToWide (serial.name); });

        Assert::IsTrue (loser != entries.end());
        Assert::IsTrue (loser->status.find (TextEncoding::NarrowToWide (server.name)) != std::wstring::npos, loser->status.c_str());
    }

    TEST_METHOD (TheEthernetServersText_WithNoAddress_IsThisPcsAddress)
    {
        CassoLinkSettings  server;

        server.transport = LinkTransport::AdtProUdp;
        server.folder    = L"C:\\Disks";
        server.name      = CassoLinkSettings::MakeName (server);

        Assert::AreEqual (std::wstring (L"Serving ADTPro's client from C:\\Disks.\nStart ADTPro's Ethernet client on the computer, and set SERVER IP ADDR in its configuration to this PC's address."),
                          CassoLinkConnectionText::DescribeState (LinkState::Opening, server, L"pc"));
        Assert::AreEqual (std::wstring (L"Serving ADTPro's client from C:\\Disks.\nStart ADTPro's Ethernet client on the computer, and set SERVER IP ADDR in its configuration to 10.0.0.5."),
                          CassoLinkConnectionText::DescribeState (LinkState::Opening, server, L"pc", false, std::wstring(), L"10.0.0.5"));
    }

    TEST_METHOD (Disconnect_IsHeldByTheUser)
    {
        Rig  rig;

        AssertSucceeded (rig.links->Start ("Test"));

        rig.links->Disconnect ("Test");

        Assert::IsTrue (rig.links->IsHeldByUser ("Test"));
    }

    TEST_METHOD (AnAdtProServer_ServesAdtProsClient_AndNoOtherConnectionDoes)
    {
        Rig                                   rig;
        CassoLinkSettings                     ordinary = rig.links->GetLinks()[0];
        CassoLinkSettings                     server;
        std::vector<Byte>                     wire;
        std::vector<LinkTreeEntry>            entries;
        auto                                  until    = std::chrono::steady_clock::now() + std::chrono::seconds (10);
        bool                                  logged   = false;
        std::shared_ptr<InProcessByteStream>  ended;

        server.transport = LinkTransport::AdtProServer;
        server.address   = "127.0.0.1:6502";
        server.name      = CassoLinkSettings::MakeName (server);

        //  A Directory request, as ADTPro's client sends for its Dir command.
        AssertSucceeded (CassoLinkCodec::Encode (CassoLinkCodec::kDirectory, std::vector<Byte> { 0 }, wire));

        rig.factory.answer = false;
        AssertSucceeded (rig.links->Start ("Test"));

        while (rig.factory.GetUnansweredEnd() == nullptr && std::chrono::steady_clock::now() < until)
        {
            std::this_thread::yield();
        }

        //  The session has read the whole request.
        rig.factory.GetUnansweredEnd()->Write (wire.data(), wire.size());

        while (!rig.factory.GetUnansweredEnd()->IsFarDrained() && std::chrono::steady_clock::now() < until)
        {
            std::this_thread::yield();
        }

        for (const CassoLinkConnections::Activity & activity : rig.links->GetActivity())
        {
            Assert::IsFalse (activity.text.starts_with (L"ADTPro:"), L"an ordinary connection ignores ADTPro's request");
        }

        rig.links->Stop ("Test");
        rig.links->SetLinks ({ ordinary, server });
        ended = rig.factory.GetUnansweredEnd();
        AssertSucceeded (rig.links->Start (server.name));

        //  The server's line, once it opens. The stopped link doesn't open another.
        while (rig.factory.GetUnansweredEnd() == ended && std::chrono::steady_clock::now() < until)
        {
            std::this_thread::yield();
        }

        rig.factory.GetUnansweredEnd()->Write (wire.data(), wire.size());

        while (!logged && std::chrono::steady_clock::now() < until)
        {
            for (const CassoLinkConnections::Activity & activity : rig.links->GetActivity())
            {
                logged = logged || (activity.connection == TextEncoding::NarrowToWide (server.name) && activity.text.starts_with (L"ADTPro: listed the folder"));
            }

            std::this_thread::yield();
        }

        Assert::IsTrue (logged, L"the server's request is in the activity log");

        entries = rig.links->BuildTreeEntries();
        Assert::IsTrue (entries[1].drives.empty(), L"a server lists no drives");
        Assert::IsTrue (entries[1].status.find (L"ADTPro") != std::wstring::npos);
    }



    TEST_METHOD (Connecting_IsInTheActivityLog)
    {
        Rig   rig;
        auto  until = std::chrono::steady_clock::now() + std::chrono::seconds (10);

        AssertSucceeded (rig.links->Start ("Test"));

        while (rig.links->GetActivity().empty() && std::chrono::steady_clock::now() < until)
        {
            std::this_thread::yield();
        }

        Assert::IsFalse (rig.links->GetActivity().empty());
        Assert::IsTrue  (rig.links->GetActivity().front().text.starts_with (L"Connected to"));
    }



    TEST_METHOD (RunningCassos_AreRoots_UnlessASavedLinkHasTheirAddress)
    {
        Rig                         rig;
        RunningCasso                second;
        RunningCasso                covered;
        RunningCasso                portOne;
        std::vector<LinkTreeEntry>  entries;

        second.pid  = 7;   second.machine  = "Apple //c"; second.serialPort  = 2; second.address  = "127.0.0.1:6600";
        covered.pid = 8;   covered.machine = "Apple //c"; covered.serialPort = 2; covered.address = "127.0.0.1:6502";
        portOne.pid = 9;   portOne.machine = "Apple //c"; portOne.serialPort = 1; portOne.address = "127.0.0.1:6700";

        rig.links->SetRunning ({ second, covered, portOne });
        entries = rig.links->BuildTreeEntries();

        Assert::AreEqual ((size_t) 3, entries.size(), L"the saved link, then two running Cassos; the one at the saved link's address is left out");
        Assert::AreEqual (std::wstring (L"Test"),                    entries[0].name);
        Assert::AreEqual (std::wstring (L"Casso on port 6600"),   entries[1].name);
        Assert::AreEqual (std::wstring (L"Casso on port 6700"),   entries[2].name);
        Assert::IsTrue   (entries[2].status.find (L"port 2") == std::wstring::npos, L"port 1 is usable, as the shim finds its port");

        Assert::IsTrue  (rig.links->IsDiscovered ("Casso on port 6600"));
        Assert::IsFalse (rig.links->IsDiscovered ("Test"));
    }




    //  An ADTPro server at a running Casso's port has that port, so the
    //  Casso is not listed as well: a second connection to the one serial
    //  line would wait for good on it.
    TEST_METHOD (ARunningCasso_AtAnAdtProServersAddress_IsLeftOut)
    {
        Rig                         rig;
        RunningCasso                running;
        CassoLinkSettings           test;
        CassoLinkSettings           server;
        std::vector<LinkTreeEntry>  entries;

        test.name      = "Test";
        test.transport = LinkTransport::Emulated;
        test.address   = "127.0.0.1:6502";

        server.transport = LinkTransport::AdtProServer;
        server.address   = "127.0.0.1:6600";
        server.folder    = L"C:\\ADTPro";
        server.name      = CassoLinkSettings::MakeName (server);

        rig.links->SetLinks ({ test, server });

        running.pid = 7; running.machine = "Apple //e"; running.serialPort = 2; running.address = "127.0.0.1:6600";
        rig.links->SetRunning ({ running });
        entries = rig.links->BuildTreeEntries();

        Assert::IsTrue (std::none_of (entries.begin(), entries.end(), [] (const LinkTreeEntry & entry) { return entry.name == L"Casso on port 6600"; }));
        Assert::AreEqual ((size_t) 2, entries.size(), L"the two saved connections only");
    }




    //  A card in any slot is usable, since the shim finds the slot.
    TEST_METHOD (ARunningCassosCard_IsARootForItsSlot)
    {
        Rig                         rig;
        RunningCasso                card;
        std::vector<LinkTreeEntry>  entries;
        bool                        found = false;

        card.pid = 7;   card.machine = "Apple //e";   card.serialPort = 5;   card.onCard = true;   card.address = "127.0.0.1:6505";

        rig.links->SetRunning ({ card });
        entries = rig.links->BuildTreeEntries();

        Assert::AreEqual ((size_t) 2, entries.size());
        Assert::IsTrue   (entries[1].status.find (L"port 2") == std::wstring::npos, L"no reason for a card");

        for (const CassoLinkSettings & settings : rig.links->GetLinks())
        {
            found = found || settings.name == "Casso on port 6505";
        }

        Assert::IsTrue (found, L"the card's Casso is a root");
    }




    //  The listener's state, as CassoLinkConnections sets it.
    class FakeAnnouncements : public ILinkAnnouncements
    {
    public:
        HRESULT                        SetListening (bool listening) override { opened += (listening && !this->listening) ? 1 : 0; this->listening = listening; return S_OK; }
        std::vector<LinkAnnouncement>  GetAnnounced() const override          { return {}; }
        uint32_t                       GetChangeCount() const override        { return 0; }

        bool  listening = false;
        int   opened    = 0;
    };


    static CassoLinkSettings MakeSearch()
    {
        CassoLinkSettings  search;

        search.transport = LinkTransport::Uthernet;
        search.name      = CassoLinkSettings::MakeName (search);

        return search;
    }


    static LinkAnnouncement MakeAnnouncement()
    {
        LinkAnnouncement  apple;

        apple.address = { 192, 168, 1, 77 };
        apple.port    = 6502;
        apple.mac     = { 0x00, 0x08, 0xDC, 0x01, 0x02, 0x03 };

        return apple;
    }


    //  Links that no announcement serves open no listener, so nothing is
    //  bound beyond the loopback address.
    TEST_METHOD (LinksWithNoSearch_OpenNoListener)
    {
        Rig                 rig;
        FakeAnnouncements   announcements;
        CassoLinkSettings   serial;
        CassoLinkSettings   uthernet;

        serial.transport   = LinkTransport::Serial;
        serial.name        = CassoLinkSettings::MakeName (serial);
        uthernet.transport = LinkTransport::Uthernet;
        uthernet.address   = "192.168.1.50:6502";
        uthernet.name      = CassoLinkSettings::MakeName (uthernet);

        rig.links->SetAnnouncements (&announcements);
        rig.links->SetLinks ({ serial, uthernet });

        Assert::AreEqual (0, announcements.opened, L"an Uthernet II with an address dials out");
    }


    //  An Uthernet II with no address opens the listener, and removing it
    //  closes the listener.
    TEST_METHOD (ASearch_OpensTheListenerWhileItIsSaved)
    {
        Rig                 rig;
        FakeAnnouncements   announcements;

        rig.links->SetAnnouncements (&announcements);
        rig.links->SetLinks ({ MakeSearch() });

        Assert::IsTrue   (announcements.listening);
        Assert::AreEqual (std::string ("Uthernet II (any address)"), MakeSearch().name);

        rig.links->SetLinks ({});
        Assert::IsFalse  (announcements.listening);
    }


    //  A firewall with no rules on a public network, which blocks every port.
    class FakeFirewall : public IHostFirewall
    {
    public:
        HRESULT  Read (FirewallSnapshot & outSnapshot) override { outSnapshot = snapshot; return S_OK; }

        FirewallSnapshot  snapshot;
    };


    static std::vector<LinkTreeEntry> BuildWithFirewall (const std::vector<CassoLinkSettings> & links, FirewallProfile active)
    {
        Rig              rig;
        FakeFirewall     firewall;
        FirewallMonitor  monitor (firewall, nullptr, FirewallProgram());

        firewall.snapshot.active = active;
        monitor.Update();

        rig.links->SetFirewall (&monitor);
        rig.links->SetLinks (links);

        return rig.links->BuildTreeEntries();
    }


    //  For a search whose port the firewall blocks, the listener stays closed,
    //  so no Windows Firewall prompt appears for it. The listener opens once
    //  the port is admitted and the verdicts are applied again.
    TEST_METHOD (ABlockedSearch_OpensTheListenerOnlyOnceAdmitted)
    {
        Rig                 rig;
        FakeAnnouncements   announcements;
        FakeFirewall        firewall;
        FirewallProgram     program;
        FirewallMonitor     monitor (firewall, nullptr, program);
        FirewallRule        rule;

        firewall.snapshot.active = FirewallProfile::Private;

        rig.links->SetAnnouncements (&announcements);
        rig.links->SetFirewall (&monitor);
        rig.links->SetLinks ({ MakeSearch() });

        Assert::IsFalse (announcements.listening, L"no listener on a port the firewall blocks");

        rule.anyProtocol = false;
        rule.protocol    = HostSocketKind::Udp;
        rule.localPorts  = L"6510";
        rule.profiles    = FirewallProfile::Private;
        firewall.snapshot.rules = { rule };

        monitor.Invalidate();
        monitor.Update();
        rig.links->ApplyFirewall();

        Assert::IsTrue (announcements.listening, L"the listener opens once admitted");
    }


    //  The firewall's cause comes first in the entry, and on a public
    //  network the entry offers making the network private.
    TEST_METHOD (ABlockedSearch_HasTheCauseInItsEntry)
    {
        std::vector<LinkTreeEntry>  entries = BuildWithFirewall ({ MakeSearch() }, FirewallProfile::Public);

        Assert::AreEqual ((size_t) 1, entries.size());
        Assert::IsTrue   (entries[0].firewall.find (L"UDP port 6510") != std::wstring::npos, entries[0].firewall.c_str());
        Assert::IsTrue   (entries[0].firewallPublic);
        Assert::IsTrue   (entries[0].status.starts_with (entries[0].firewall));
        Assert::IsTrue   (entries[0].status.find (L"announcement") == std::wstring::npos, L"no instructions that can't work until the port is allowed");
    }


    TEST_METHOD (ABlockedWifiModem_OnAPrivateNetwork_OffersNoCategoryChange)
    {
        CassoLinkSettings           modem;
        std::vector<LinkTreeEntry>  entries;

        modem.transport = LinkTransport::WifiModem;
        modem.name      = CassoLinkSettings::MakeName (modem);
        entries         = BuildWithFirewall ({ modem }, FirewallProfile::Private);

        Assert::IsTrue  (entries[0].firewall.find (L"TCP port 6400") != std::wstring::npos, entries[0].firewall.c_str());
        Assert::IsFalse (entries[0].firewallPublic);
    }


    //  A connection that dials out or is on a cable is never reported
    //  blocked, whatever the firewall has.
    TEST_METHOD (AConnectionReachedFromNowhere_IsNeverBlocked)
    {
        CassoLinkSettings  serial;
        CassoLinkSettings  uthernet;
        CassoLinkSettings  tcp;

        serial.transport   = LinkTransport::Serial;
        serial.name        = CassoLinkSettings::MakeName (serial);
        uthernet.transport = LinkTransport::Uthernet;
        uthernet.address   = "192.168.1.50:6502";
        uthernet.name      = CassoLinkSettings::MakeName (uthernet);
        tcp.transport      = LinkTransport::Tcp;
        tcp.address        = "192.168.1.5:6502";
        tcp.name           = CassoLinkSettings::MakeName (tcp);

        for (const LinkTreeEntry & entry : BuildWithFirewall ({ serial, uthernet, tcp }, FirewallProfile::Public))
        {
            Assert::IsTrue (entry.firewall.empty(), entry.name.c_str());
        }
    }


    //  A search connects to nothing, so starting it opens no stream.
    TEST_METHOD (ASearch_StartsNoSession)
    {
        Rig  rig;

        rig.links->SetLinks ({ MakeSearch() });

        AssertSucceeded (rig.links->Start (MakeSearch().name));
        Assert::IsFalse (rig.links->IsStarted (MakeSearch().name));
    }


    //  Announcements are listed only while a search is saved.
    TEST_METHOD (AnAnnouncedApple_IsListedOnlyWithASearch)
    {
        Rig  rig;

        rig.links->SetAnnounced ({ MakeAnnouncement() });
        Assert::AreEqual ((size_t) 1, rig.links->BuildTreeEntries().size());
    }


    //  An announcement's Apple is an Uthernet II root at the announcement's
    //  address, never saved.
    TEST_METHOD (AnAnnouncedApple_IsAnUthernetRoot)
    {
        Rig                         rig;
        std::vector<LinkTreeEntry>  entries;
        bool                        found = false;

        rig.links->SetLinks ({ MakeSearch() });
        rig.links->SetAnnounced ({ MakeAnnouncement() });
        entries = rig.links->BuildTreeEntries();

        Assert::AreEqual ((size_t) 2, entries.size());
        Assert::AreEqual (std::wstring (L"Uthernet II at 192.168.1.77:6502"), entries[1].name);
        Assert::IsTrue   (rig.links->IsDiscovered ("Uthernet II at 192.168.1.77:6502"));

        for (const CassoLinkSettings & settings : rig.links->GetLinks())
        {
            found = found || (settings.transport == LinkTransport::Uthernet && settings.address == "192.168.1.77:6502");
        }

        Assert::IsTrue (found);
    }


    //  A disk made for an Apple from an announcement has no address, because
    //  the Apple's address can be from DHCP.
    TEST_METHOD (GetDiskSettings_ForAnAnnouncedApple_HasNoAddress)
    {
        Rig                rig;
        CassoLinkSettings  settings;

        rig.links->SetLinks ({ MakeSearch() });
        rig.links->SetAnnounced ({ MakeAnnouncement() });
        settings = rig.links->GetDiskSettings ("Uthernet II at 192.168.1.77:6502");

        Assert::IsTrue (settings.transport == LinkTransport::Uthernet);
        Assert::IsTrue (settings.address.empty());
    }


    //  The wizard's search connects at the announcement's address, and a disk
    //  made for it has no address.
    TEST_METHOD (GetDiskSettings_ForAWizardSearch_HasNoAddress)
    {
        Rig                rig;
        CassoLinkSettings  search = MakeSearch();

        rig.links->SetWizardLink (&search);
        rig.links->SetAnnounced ({ MakeAnnouncement() });

        Assert::AreEqual (std::string ("192.168.1.77:6502"), rig.links->GetLinks().back().address);
        Assert::IsTrue   (rig.links->GetDiskSettings (search.name).address.empty());
    }


    //  A static address set by the user, in a saved connection or in the
    //  wizard's, is on the disk.
    TEST_METHOD (GetDiskSettings_ForAStaticAddress_HasTheAddress)
    {
        Rig                rig;
        CassoLinkSettings  fixed;

        fixed.transport = LinkTransport::Uthernet;
        fixed.address   = "192.168.1.50:6502";
        fixed.name      = CassoLinkSettings::MakeName (fixed);

        rig.links->SetWizardLink (&fixed);
        Assert::AreEqual (fixed.address, rig.links->GetDiskSettings (fixed.name).address, L"the wizard's connection");

        rig.links->SetWizardLink (nullptr);
        rig.links->SetLinks ({ fixed });
        Assert::AreEqual (fixed.address, rig.links->GetDiskSettings (fixed.name).address, L"a saved connection");
    }


    //  An Apple an announcement lists is connected to as soon as it is
    //  listed, so it is connected again after the link drops or Casso
    //  Explorer restarts.
    TEST_METHOD (AnAnnouncedApple_IsConnectedToWhenListed)
    {
        Rig  rig;

        rig.links->SetLinks ({ MakeSearch() });
        rig.links->SetAnnounced ({ MakeAnnouncement() });

        Assert::IsTrue  (rig.links->IsStarted ("Uthernet II at 192.168.1.77:6502"));
        Assert::IsFalse (rig.links->IsStarted (MakeSearch().name), L"the search itself connects to nothing");
    }


    TEST_METHOD (AnAnnouncedAppleTheUserDisconnected_IsLeftDisconnected)
    {
        Rig  rig;

        rig.links->SetLinks ({ MakeSearch() });
        rig.links->SetAnnounced ({ MakeAnnouncement() });
        rig.links->Disconnect ("Uthernet II at 192.168.1.77:6502");
        rig.links->SetAnnounced ({ MakeAnnouncement() });

        Assert::IsFalse (rig.links->IsStarted ("Uthernet II at 192.168.1.77:6502"));
    }


    //  A wizard's search opens the listener while it is the wizard's
    //  connection, with no search saved, and clearing it closes the listener.
    TEST_METHOD (AWizardSearch_OpensTheListenerWhileItIsTheWizardLink)
    {
        Rig                 rig;
        FakeAnnouncements   announcements;
        CassoLinkSettings   search = MakeSearch();

        rig.links->SetAnnouncements (&announcements);
        rig.links->SetLinks ({});
        rig.links->SetWizardLink (&search);

        Assert::IsTrue (announcements.listening, L"the wizard's search listens");

        rig.links->SetWizardLink (nullptr);
        Assert::IsFalse (announcements.listening, L"no listener once the wizard's search is cleared");
    }


    //  A wizard's search whose port the firewall blocks opens no listener.
    TEST_METHOD (ABlockedWizardSearch_OpensNoListener)
    {
        Rig                 rig;
        FakeAnnouncements   announcements;
        FakeFirewall        firewall;
        FirewallMonitor     monitor (firewall, nullptr, FirewallProgram());
        CassoLinkSettings   search = MakeSearch();

        firewall.snapshot.active = FirewallProfile::Private;

        rig.links->SetAnnouncements (&announcements);
        rig.links->SetFirewall (&monitor);
        rig.links->SetLinks ({});
        rig.links->SetWizardLink (&search);

        Assert::IsFalse (announcements.listening, L"no listener on a port the firewall blocks");
    }


    //  An announced Apple becomes the wizard's connection under the wizard's
    //  name, is connected to, and is not listed as a separate link.
    TEST_METHOD (AWizardSearch_ConnectsToTheAnnouncedAppleUnderItsName)
    {
        Rig                 rig;
        CassoLinkSettings   search = MakeSearch();
        bool                found  = false;

        rig.links->SetLinks ({});
        rig.links->SetWizardLink (&search);
        AssertSucceeded (rig.links->Start (search.name));
        Assert::IsFalse (rig.links->IsStarted (search.name), L"nothing to connect to before an announcement");

        rig.links->SetAnnounced ({ MakeAnnouncement() });

        Assert::IsTrue  (rig.links->IsStarted (search.name), L"the wizard's connection connects to the Apple");
        Assert::IsFalse (rig.links->IsStarted ("Uthernet II at 192.168.1.77:6502"), L"no second connection to the Apple");

        for (const CassoLinkSettings & settings : rig.links->GetLinks())
        {
            found = found || (settings.name == search.name && settings.address == "192.168.1.77:6502" && settings.transport == LinkTransport::Uthernet);
        }

        Assert::IsTrue (found, L"the wizard's connection has the announced address");
    }


    //  Clearing the wizard's search stops its connection, and with no search
    //  saved, the Apple is not listed.
    TEST_METHOD (AWizardSearchCleared_StopsItsConnection)
    {
        Rig                 rig;
        CassoLinkSettings   search = MakeSearch();

        rig.links->SetLinks ({});
        rig.links->SetWizardLink (&search);
        rig.links->SetAnnounced ({ MakeAnnouncement() });
        Assert::IsTrue (rig.links->IsStarted (search.name));

        rig.links->SetWizardLink (nullptr);

        Assert::IsFalse (rig.links->IsStarted (search.name));
        Assert::IsFalse (rig.links->IsDiscovered ("Uthernet II at 192.168.1.77:6502"), L"no search saved");
    }




    TEST_METHOD (ARunningCassoThatExits_StopsItsLink)
    {
        Rig           rig;
        RunningCasso  running;

        running.pid        = 7;
        running.machine    = "Apple //c";
        running.serialPort = 2;
        running.address    = "127.0.0.1:6600";

        rig.links->SetRunning ({ running });
        AssertSucceeded (rig.links->Start ("Casso on port 6600"));
        Assert::IsTrue (rig.links->IsStarted ("Casso on port 6600"));

        rig.links->SetRunning ({});
        Assert::IsFalse (rig.links->IsStarted ("Casso on port 6600"));
        Assert::AreEqual ((size_t) 1, rig.links->GetLinks().size());
    }



    TEST_METHOD (AWifiModemLink_ListsTheAddressToDial)
    {
        CassoLinkSettings  modem;

        modem.transport = LinkTransport::WifiModem;
        modem.address   = "0.0.0.0:6400";

        Assert::AreEqual (std::wstring (L"Dial ATDT relmer-pc.local:6400 from the modem."), CassoLinkConnectionText::DescribeDial (L"relmer-pc", modem));
    }



    //  With the CassoLink ProDOS disk's driver on the line, the page has
    //  the model in place of the search's text, and a drive with no image is
    //  "no image".
    TEST_METHOD (TheDriversText_ListsTheVirtualDrives)
    {
        CassoLinkSettings  link;

        link.name                 = "Serial (any port)";
        link.virtualDrives.drive1 = L"C:\\Disks\\Blank ProDOS 1.po";

        Assert::AreEqual (std::wstring (L"The computer is using the virtual drives."), CassoLinkConnectionText::DescribeState (LinkState::WaitingForReady, link, L"pc", true));
        Assert::AreEqual (std::wstring (L"The Apple //c is using the virtual drives."), CassoLinkConnectionText::DescribeState (LinkState::WaitingForReady, link, L"pc", true, L"Apple //c"));
        Assert::AreEqual (std::wstring (L"Blank ProDOS 1.po"), CassoLinkConnectionText::DescribeDriveImage (link.virtualDrives.drive1));
        Assert::AreEqual (std::wstring (L"no image"), CassoLinkConnectionText::DescribeDriveImage (link.virtualDrives.drive2));
        Assert::AreEqual (std::wstring (L"Connected."), CassoLinkConnectionText::DescribeState (LinkState::Ready, link, L"pc", true), L"Casso's program, not the driver");
        Assert::AreEqual (std::wstring (L"Click Serial (any port) to connect."), CassoLinkConnectionText::DescribeState (LinkState::Closed, link, L"pc", true));
    }



    TEST_METHOD (TheWaitingText_NamesTheMachine_AndWhatToDo)
    {
        CassoLinkSettings  link;

        link.name = "My //c";
        link.port = "COM3";

        Assert::AreEqual (std::wstring (L"Searching for My //c on COM3 at 115,200 baud.\nBoot a CassoLink disk on the computer, or choose Bootstrap the computer from My //c's menu."),
                          CassoLinkConnectionText::DescribeState (LinkState::Disconnected, link, L"pc"));

        link.transport = LinkTransport::Emulated;
        link.address   = "127.0.0.1:6502";
        Assert::AreEqual (std::wstring (L"Waiting for My //c on 127.0.0.1:6502.\nBoot a CassoLink disk in that Casso to connect."),
                          CassoLinkConnectionText::DescribeState (LinkState::WaitingForReady, link, L"pc"));

        link.transport = LinkTransport::WifiModem;
        link.address   = "0.0.0.0:6400";
        Assert::AreEqual (std::wstring (L"Waiting for My //c to dial relmer-pc.local:6400.\nBoot that computer from a CassoLink disk saved from My //c."),
                          CassoLinkConnectionText::DescribeState (LinkState::Opening, link, L"relmer-pc"));

        Assert::AreEqual (std::wstring (L"Click My //c to connect."), CassoLinkConnectionText::DescribeState (LinkState::Closed, link, L"pc"));
        Assert::AreEqual (std::wstring (L"1,200"), CassoLinkConnectionText::FormatBaud (1200));
    }



    //  Only an Apple on a serial card can be started from the PC, so a
    //  network card's link and an ADTPro server offer no bootstrap.
    TEST_METHOD (OnlyALinkOverASerialCard_CanBootstrap)
    {
        CassoLinkSettings  link;

        for (LinkTransport transport : { LinkTransport::Serial, LinkTransport::Tcp, LinkTransport::Emulated, LinkTransport::WifiModem })
        {
            link.transport = transport;
            Assert::IsTrue (link.CanBootstrap());
        }

        for (LinkTransport transport : { LinkTransport::Uthernet, LinkTransport::AdtProServer })
        {
            link.transport = transport;
            Assert::IsFalse (link.CanBootstrap());
        }
    }



    //  A name made from the settings already ends in the address, so the
    //  waiting text does not say it twice.
    TEST_METHOD (TheWaitingText_SaysTheAddressOnce)
    {
        CassoLinkSettings  link;

        link.transport = LinkTransport::Uthernet;
        link.address   = "127.0.0.1:6502";
        link.name      = CassoLinkSettings::MakeName (link);

        Assert::AreEqual (std::wstring (L"Connecting to Uthernet II at 127.0.0.1:6502.\nBoot that computer from a CassoLink disk saved from Uthernet II at 127.0.0.1:6502."),
                          CassoLinkConnectionText::DescribeState (LinkState::Opening, link, L"pc"));

        link.name = "Lab //e";
        Assert::AreEqual (std::wstring (L"Connecting to Lab //e at 127.0.0.1:6502.\nBoot that computer from a CassoLink disk saved from Lab //e."),
                          CassoLinkConnectionText::DescribeState (LinkState::Opening, link, L"pc"), L"a name of its own still gets the address");

        link.transport = LinkTransport::Emulated;
        link.name      = "Casso on port 6502";
        Assert::AreEqual (std::wstring (L"Waiting for Casso on port 6502.\nBoot a CassoLink disk in that Casso to connect."),
                          CassoLinkConnectionText::DescribeState (LinkState::WaitingForReady, link, L"pc"));

        Assert::IsFalse (CassoLinkConnectionText::NamesItsPort (L"Port 65020", L"127.0.0.1:6502"), L"the digits must stand alone");
    }



    //  A serial link set to any port displays the port it opened; one
    //  set to a port, or not connected, displays its name.
    TEST_METHOD (DescribeName_ShowsTheOpenPortOfAnAnyPortLink)
    {
        CassoLinkSettings  link;

        link.transport = LinkTransport::Serial;
        link.name      = CassoLinkSettings::MakeName (link);

        Assert::AreEqual (std::wstring (L"Serial (COM3)"),     CassoLinkConnectionText::DescribeName (link, L"COM3"));
        Assert::AreEqual (std::wstring (L"Serial (any port)"), CassoLinkConnectionText::DescribeName (link, std::wstring()), L"not connected");

        link.name = "My //c";
        Assert::AreEqual (std::wstring (L"My //c (COM3)"), CassoLinkConnectionText::DescribeName (link, L"COM3"), L"a name the user typed");

        link.port = "COM4";
        Assert::AreEqual (std::wstring (L"My //c"), CassoLinkConnectionText::DescribeName (link, L"COM4"), L"a link set to a port");
    }



    //  A link connected again reads its drives again, so a disk changed while
    //  it was gone has its volume on the drive's row. The disk is changed
    //  before the line drops: the session reconnects at once, and could read
    //  the drive before a change made after the drop.
    TEST_METHOD (ALinkConnectedAgain_ReadsItsDrivesAgain)
    {
        Rig                         rig;
        std::vector<LinkTreeEntry>  entries;
        std::vector<Byte>           other (NibbleFormat::kImageByteSize, 0);
        std::wstring                volume;
        auto                        until = std::chrono::steady_clock::now() + std::chrono::seconds (30);

        auto  volumeOf = [&rig, &entries] () -> std::wstring
        {
            rig.links->ProbeDrives();
            entries = rig.links->BuildTreeEntries();
            return entries[0].drives.empty() ? std::wstring() : entries[0].drives[0].volume;
        };

        AssertSucceeded (rig.links->Start ("Test"));

        while (volumeOf() != L"DOS 3.3 volume 200" && std::chrono::steady_clock::now() < until)
        {
            std::this_thread::yield();
        }

        Assert::AreEqual (std::wstring (L"DOS 3.3 volume 200"), volumeOf());

        AssertSucceeded (Dos33Skeleton::Write (other, 201));
        rig.apple.drives[0] = other;
        rig.apple.Detach();

        //  The session reconnects at once, so the time with no reply can be
        //  too short to poll on a loaded machine. Volume 201 appears only
        //  after a read on the new connection.
        do
        {
            volume = volumeOf();
            std::this_thread::yield();
        }
        while (volume != L"DOS 3.3 volume 201" && std::chrono::steady_clock::now() < until);

        Assert::AreEqual (std::wstring (L"DOS 3.3 volume 201"), volume, L"the drive read again once connected again");
    }




    //  The line drops and connects again with no ProbeDrives call in between,
    //  so every call finds the link connected.
    TEST_METHOD (ALinkConnectedAgainBetweenProbes_ReadsItsDrivesAgain)
    {
        Rig                         rig;
        std::vector<LinkTreeEntry>  entries;
        std::vector<Byte>           other (NibbleFormat::kImageByteSize, 0);
        CassoLinkSession          * session = nullptr;
        std::wstring                volume;
        auto                        until   = std::chrono::steady_clock::now() + std::chrono::seconds (30);

        auto  volumeOf = [&rig, &entries] () -> std::wstring
        {
            rig.links->ProbeDrives();
            entries = rig.links->BuildTreeEntries();
            return entries[0].drives.empty() ? std::wstring() : entries[0].drives[0].volume;
        };

        AssertSucceeded (rig.links->Start ("Test"));

        while (volumeOf() != L"DOS 3.3 volume 200" && std::chrono::steady_clock::now() < until)
        {
            std::this_thread::yield();
        }

        Assert::AreEqual (std::wstring (L"DOS 3.3 volume 200"), volumeOf());

        session = rig.links->GetSession ("Test");
        Assert::IsNotNull (session);
        Assert::AreEqual (1u, session->GetConnectionCount());

        AssertSucceeded (Dos33Skeleton::Write (other, 201));
        rig.apple.drives[0] = other;
        rig.apple.Detach();

        while (session->GetConnectionCount() < 2 && std::chrono::steady_clock::now() < until)
        {
            std::this_thread::yield();
        }

        Assert::AreEqual (2u, session->GetConnectionCount(), L"connected again");

        do
        {
            volume = volumeOf();
            std::this_thread::yield();
        }
        while (volume != L"DOS 3.3 volume 201" && std::chrono::steady_clock::now() < until);

        Assert::AreEqual (std::wstring (L"DOS 3.3 volume 201"), volume, L"the drive read again after a drop between calls");
    }




    //  A link is busy, and the PC kept awake, from a job's queuing until the
    //  job ends. The Apple stops partway through the read, so the read can't
    //  end before the test checks the link.
    TEST_METHOD (AJob_KeepsTheLinksBusy_UntilItEnds)
    {
        Rig                             rig;
        std::shared_ptr<LinkOperation>  read;
        auto                            until = std::chrono::steady_clock::now() + std::chrono::seconds (30);



        AssertSucceeded (rig.links->Start ("Test"));

        while (!rig.links->BuildTreeEntries()[0].replying && std::chrono::steady_clock::now() < until)
        {
            std::this_thread::yield();
        }

        Assert::IsFalse (rig.links->IsAnyBusy(), L"idle once connected");

        rig.apple.holdAt = 1;

        AssertSucceeded (rig.links->Submit ("Test", [&read] (CassoLinkSession & session)
        {
            read = session.ReadDisk (1, "C:\\Images\\Drive 1.dsk", false);
            return read;
        }, nullptr));

        Assert::IsTrue (rig.links->IsAnyBusy(), L"busy once queued");

        rig.apple.WaitHeld();
        Assert::IsTrue (rig.links->IsAnyBusy(), L"busy during the read");

        rig.apple.Release();

        while (rig.links->IsAnyBusy() && std::chrono::steady_clock::now() < until)
        {
            std::this_thread::yield();
        }

        Assert::IsTrue  (read->state == LinkOperationState::Done);
        Assert::IsFalse (rig.links->IsAnyBusy(), L"idle once the read ends");
    }




    TEST_METHOD (AFailure_FromALostLine_GivesTheReason)
    {
        LinkOperation  operation;

        operation.drive  = 2;
        operation.result = HRESULT_FROM_WIN32 (ERROR_BROKEN_PIPE);
        Assert::AreEqual (std::wstring (L"Drive 2: the connection to the computer closed."), CassoLinkConnectionText::DescribeFailure (operation));

        operation.result = HRESULT_FROM_WIN32 (ERROR_TIMEOUT);
        Assert::AreEqual (std::wstring (L"Drive 2: the computer stopped answering."), CassoLinkConnectionText::DescribeFailure (operation));

        operation.result = HRESULT_FROM_WIN32 (ERROR_INVALID_DATA);
        Assert::AreEqual (std::wstring (L"Drive 2: replies from the computer arrived damaged on every attempt. Check the cable and the port's speed."), CassoLinkConnectionText::DescribeFailure (operation));
    }




    TEST_METHOD (ALostLine_IsDescribedInWords)
    {
        Assert::AreEqual (std::string ("the connection closed"), CassoLinkSession::DescribeLineFailure (HRESULT_FROM_WIN32 (ERROR_BROKEN_PIPE)));
        Assert::AreEqual (std::string ("no reply"),              CassoLinkSession::DescribeLineFailure (HRESULT_FROM_WIN32 (ERROR_TIMEOUT)));
        Assert::IsTrue   (CassoLinkSession::DescribeLineFailure (E_ACCESSDENIED).starts_with ("the line failed: access is denied"));
    }




    TEST_METHOD (AFailedCopy_SaysWhy)
    {
        Assert::IsTrue (CassoExplorerDragOut::DescribeCopyFailure (CLIPBRD_E_CANT_OPEN).starts_with (L"the clipboard could not be opened."));
        Assert::IsTrue (CassoExplorerDragOut::DescribeCopyFailure (HRESULT_FROM_WIN32 (ERROR_BROKEN_PIPE)).starts_with (L"the computer stopped answering"));
        Assert::AreEqual (std::wstring (L"access is denied."), CassoExplorerDragOut::DescribeCopyFailure (E_ACCESSDENIED));
    }




    //  The wizard's connection starts like a saved one, but isn't in the
    //  saved links or the tree's entries.
    TEST_METHOD (TheWizardLink_Starts_AndIsntSavedOrInTheTree)
    {
        Rig                         rig;
        CassoLinkSettings           wizard;
        std::vector<LinkTreeEntry>  entries;

        wizard.name      = "Wizard";
        wizard.transport = LinkTransport::Emulated;
        wizard.address   = "127.0.0.1:6502";

        rig.links->SetWizardLink (&wizard);
        AssertSucceeded (rig.links->Start ("Wizard"));

        entries = rig.links->BuildTreeEntries();

        Assert::IsTrue   (rig.links->IsStarted ("Wizard"));
        Assert::IsTrue   (rig.links->IsWizardLink ("Wizard"));
        Assert::IsFalse  (rig.links->IsDiscovered ("Wizard"), L"not a running Casso's or an announcement's");
        Assert::AreEqual ((size_t) 1, entries.size(), L"the saved link alone");
        Assert::AreEqual (std::wstring (L"Test"), entries[0].name);
        Assert::AreEqual ((size_t) 2, rig.links->BuildTreeEntries (true).size(), L"listed when asked for");

        //  Setting the saved links again doesn't stop the wizard's connection.
        rig.links->SetLinks ({ rig.links->GetLinks()[0] });
        Assert::IsTrue (rig.links->IsStarted ("Wizard"));
    }




    TEST_METHOD (ClearingTheWizardLink_StopsIt)
    {
        Rig                rig;
        CassoLinkSettings  wizard;

        wizard.name      = "Wizard";
        wizard.transport = LinkTransport::Emulated;
        wizard.address   = "127.0.0.1:6502";

        rig.links->SetWizardLink (&wizard);
        AssertSucceeded (rig.links->Start ("Wizard"));
        rig.links->SetWizardLink (nullptr);

        Assert::IsFalse (rig.links->IsStarted ("Wizard"));
        Assert::IsFalse (rig.links->IsWizardLink ("Wizard"));
        Assert::IsTrue  (std::none_of (rig.links->GetLinks().begin(), rig.links->GetLinks().end(), [] (const CassoLinkSettings & settings) { return settings.name == "Wizard"; }));
    }




    //  The wizard's connection is saved before the wizard link is cleared, so
    //  a saved connection with the same settings takes over the session and
    //  the port stays open. A saved connection with other settings stops it.
    TEST_METHOD (SavingTheWizardLink_KeepsItsSession_UnlessTheSettingsDiffer)
    {
        Rig                             rig;
        CassoLinkSettings               wizard;
        CassoLinkSettings               saved;
        std::vector<CassoLinkSettings>  links;

        wizard.name      = "Wizard";
        wizard.transport = LinkTransport::Emulated;
        wizard.address   = "127.0.0.1:6502";

        saved          = wizard;
        saved.lastPort = "COM3";
        saved.lastUsed = 3;

        rig.links->SetWizardLink (&wizard);
        AssertSucceeded (rig.links->Start ("Wizard"));

        links = { rig.links->GetLinks()[0], saved };

        rig.links->SetLinks (links);
        rig.links->SetWizardLink (nullptr);
        Assert::IsTrue (rig.links->IsStarted ("Wizard"), L"the saved connection has the session");

        links.back().address = "127.0.0.1:6503";
        rig.links->SetLinks (links);
        Assert::IsFalse (rig.links->IsStarted ("Wizard"), L"another address stops it");
    }




    //  Finish reuses a saved connection with the settings' name, and saves
    //  the settings only when none has it.
    TEST_METHOD (FindOrAddSaved_ReusesASavedConnectionWithTheSameName)
    {
        std::vector<CassoLinkSettings>  saved;
        CassoLinkSettings               existing;
        CassoLinkSettings               same;
        CassoLinkSettings               other;

        existing.port = "COM3";
        existing.name = CassoLinkSettings::MakeName (existing);
        same.port     = "COM3";
        same.name     = CassoLinkSettings::MakeName (same);
        other.port    = "COM4";
        other.name    = CassoLinkSettings::MakeName (other);
        saved.push_back (existing);

        Assert::AreEqual (existing.name, CassoLinkConnections::FindOrAddSaved (saved, same));
        Assert::AreEqual ((size_t) 1, saved.size(), L"no second connection");
        Assert::IsTrue   (saved[0] == existing, L"the saved one as it was");

        Assert::AreEqual (other.name, CassoLinkConnections::FindOrAddSaved (saved, other));
        Assert::AreEqual ((size_t) 2, saved.size());
    }




    //  An offered disk's progress starts at no blocks sent, and withdrawing
    //  the disk clears it.
    TEST_METHOD (AnOfferedDisk_HasProgress_UntilWithdrawn)
    {
        Rig                rig;
        LinkOfferProgress  progress;

        AssertSucceeded (rig.links->OfferDisk ("Test", "CASSOLINK.DSK", std::vector<Byte> (143360, 0)));

        progress = rig.links->GetOfferProgress ("Test");
        Assert::IsTrue   (rig.links->IsStarted ("Test"), L"offering starts the link");
        Assert::AreEqual (std::string ("CASSOLINK.DSK"), progress.fileName);
        Assert::AreEqual (280, progress.totalBlocks);
        Assert::AreEqual (0,   progress.blocksSent);
        Assert::IsFalse  (progress.isDone);

        rig.links->WithdrawDisk ("Test");
        Assert::IsTrue (rig.links->GetOfferProgress ("Test").fileName.empty());
    }




    //  A disk offered on a connection whose port the firewall blocks has the
    //  connection's open failure in its progress.
    TEST_METHOD (AnOfferedDisk_OnABlockedPort_HasTheOpenFailure)
    {
        Rig                rig;
        FakeFirewall       firewall;
        FirewallMonitor    monitor (firewall, nullptr, FirewallProgram());
        CassoLinkSettings  modem;
        LinkOfferProgress  progress;
        auto               until = std::chrono::steady_clock::now() + std::chrono::seconds (20);

        firewall.snapshot.active = FirewallProfile::Public;
        monitor.Update();

        modem.transport = LinkTransport::WifiModem;
        modem.name      = CassoLinkSettings::MakeName (modem);

        rig.links->SetFirewall (&monitor);
        rig.links->SetLinks ({ modem });

        AssertSucceeded (rig.links->OfferDisk (modem.name, "CASSOLINK.DSK", std::vector<Byte> (143360, 0)));

        do
        {
            progress = rig.links->GetOfferProgress (modem.name);
            std::this_thread::yield();
        }
        while (progress.openFailure.empty() && std::chrono::steady_clock::now() < until);

        Assert::IsFalse  (progress.openFailure.empty(), L"the open failure");
        Assert::AreEqual ((size_t) 0, progress.bytesReceived);
        Assert::AreEqual ((size_t) 0, progress.requestsReceived);
    }




    //  A quiet write's failure goes to GetWriteProgress, not to the window's
    //  messages, and is kept until the next quiet write starts.
    TEST_METHOD (AQuietWritesFailure_IsReadFromItsProgress_NotShown)
    {
        Rig                              rig;
        std::shared_ptr<LinkOperation>   write    = std::make_shared<LinkOperation>();
        std::vector<std::wstring>        messages;
        LinkWriteProgress                progress;

        write->kind   = LinkOperationKind::WriteDisk;
        write->drive  = 1;
        write->result = HRESULT_FROM_WIN32 (ERROR_NOT_READY);
        write->state  = LinkOperationState::Done;

        rig.links->SetQuietWrite ("Test");
        AssertSucceeded (rig.links->Submit ("Test", [write] (CassoLinkSession &) { return write; },
                                            [] (const LinkOperation &) { return std::wstring (L"shown"); }));

        messages = rig.links->RunCompletions();
        progress = rig.links->GetWriteProgress ("Test");

        Assert::IsTrue   (messages.empty(), L"no message for the window");
        Assert::IsTrue   (progress.state == LinkWriteProgress::State::Failed);
        Assert::IsFalse  (progress.message.empty(), L"the failure's text");

        rig.links->SetQuietWrite ("Test");
        Assert::IsTrue (rig.links->GetWriteProgress ("Test").state == LinkWriteProgress::State::None, L"cleared by the next write");

        rig.links->FailWrite ("Test", L"not submitted");
        Assert::AreEqual (std::wstring (L"not submitted"), rig.links->GetWriteProgress ("Test").message);
    }
};