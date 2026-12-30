#include "Pch.h"

#include "../EhmTestHelper.h"
#include "Devices/Disk/DiskIoQueue.h"
#include "Devices/Disk/MountedImageState.h"
#include "Devices/Disk/Store/BayFileAccess.h"
#include "Devices/Disk/Store/BayQuestionPoster.h"
#include "Devices/Disk/Store/ChangeInbox.h"
#include "Devices/Disk/Store/DiskBayTable.h"
#include "Devices/Disk/Store/DiskFlusher.h"
#include "Devices/Disk/Store/DiskStoreHooks.h"
#include "Devices/Disk/Store/DiskStoreInterfaces.h"
#include "Devices/Disk/Store/ExternalChangeMonitor.h"
#include "Devices/Disk/Store/DiskChangesInFlight.h"
#include "Devices/Disk/Store/WriteEndQueue.h"
#include "Machines/Apple2/Common/Disk2NibbleEngine.h"
#include "Machines/Apple2/Common/NibbleFormat.h"
#include "Machines/Apple2/Common/Nibblizer.h"
#include "Machines/Apple2/Common/WozLoader.h"
#include "FakeDiskFileIo.h"
#include "NoFileWriteNotes.h"
#include "GuestWriteFixtures.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





////////////////////////////////////////////////////////////////////////////////
//
//  ExternalChangeMonitorTests
//
//  Recording a change and deciding what it leads to, on a bay table filled
//  directly. The clock, the file reads and the stat are hooks, and a fake
//  collects each action passed to CarryOutChangeAction.
//
////////////////////////////////////////////////////////////////////////////////

TEST_CLASS (ExternalChangeMonitorTests)
{
public:

    static constexpr int           kSlot      = 6;
    static constexpr int           kDrive     = 0;
    static constexpr const char *  kImagePath = "C:\\disks\\Work.dsk";
    static constexpr const char *  kWozPath   = "C:\\disks\\Work.woz";
    static constexpr int64_t       kSettledMs = 60 * 1000;



    struct FakeActions : public IChangeActions
    {
        vector<ChangeAction>  actions;
        vector<ChangeAuthor>  authors;

        void CarryOutChangeAction (int, int, ChangeAction action, const vector<Byte> &, ChangeAuthor author,
                                   const ImageIdentity &) override
        {
            actions.push_back (action);
            authors.push_back (author);
        }
    };


    struct NoRepoint : public IBayRepoint
    {
        HRESULT RepointBayToFile (int, int, const string &, const ImageIdentity &) override  { return S_OK; }
    };


    struct FakeDrive : public IDriveBlock
    {
        int  outs  = 0;
        int  backs = 0;

        void TakeOutOfDrive (int, int) override  { outs++; }
        void PutBackInDrive (int, int) override  { backs++; }
    };


    struct Rig
    {
        DiskStoreHooks         hooks;
        DiskBayTable           bays;
        BayFileAccess          files     { hooks };
        NoRepoint              repoint;
        ChangeInbox            inbox;
        BayQuestionPoster      poster    { bays, hooks };
        WriteEndQueue          writeEnds { bays, hooks };
        DiskChangesInFlight    changes   { bays, hooks, writeEnds };
        NoFileWriteNotes       writeNotes;
        DiskFlusher            flusher   { bays, hooks, files, inbox, poster, repoint, writeEnds, writeNotes, changes };
        FakeActions            actions;
        FakeDrive              drive;
        ExternalChangeMonitor  monitor   { bays, hooks, files, flusher, inbox, poster, actions, drive, writeEnds };
        FakeDiskFileIo         fileIo;
        InlineDiskIoQueue      ioQueue;
        int64_t                nowMs     = 1000;
        uint64_t               fileSize  = 100;
        int                    questions = 0;

        Rig()
        {
            hooks.fileIo         = &fileIo;
            hooks.ioQueue        = &ioQueue;
            hooks.clock          = [this] () { return nowMs; };
            hooks.identityReader = [this] (const string &) { return MakeIdentity (fileSize); };
            hooks.imageReader    = [] (const string &, vector<Byte> & out) -> HRESULT
                                   {
                                       out.assign (NibbleFormat::kImageByteSize, 0x42);
                                       return S_OK;
                                   };
            hooks.askSink        = [this] (int, int, const ChangePrompt &)
                                   {
                                       questions++;
                                       return true;
                                   };

            fileIo.files[kImagePath] = vector<Byte> (1, 0);
        }

        DiskBay & Mount()
        {
            DiskBay       & bay     = bays.GetBay (kSlot, kDrive);
            vector<Byte>    sectors (NibbleFormat::kImageByteSize, 0x24);



            bay.image   = make_unique<DiskImage>();
            bay.path    = kImagePath;
            bay.format  = DiskFormat::Dsk;
            bay.mounted = true;

            AssertSucceeded (Nibblizer::NibblizeDsk (sectors, *bay.image));
            bay.image->SetSourceFormat (DiskFormat::Dsk);
            bay.sharedState.Mount (MakeIdentity (fileSize));

            return bay;
        }
    };


    static ImageIdentity MakeIdentity (uint64_t size)
    {
        ImageIdentity  identity;



        identity.recorded        = true;
        identity.stamp.sizeBytes = size;

        return identity;
    }


    TEST_METHOD (NoteExternalChange_OnAPathNoBayHas_RecordsNothing)
    {
        Rig        rig;
        DiskBay  & bay = rig.Mount();



        rig.monitor.NoteExternalChange ("C:\\disks\\Other.dsk", ExternalChangeIntent::ReloadInPlace);

        Assert::IsFalse (bay.sharedState.GetPending().seen);
    }


    TEST_METHOD (ApplyPendingReload_BeforeTheQuietPeriod_DoesNothing)
    {
        Rig  rig;



        rig.Mount();
        rig.fileSize = 200;
        rig.monitor.NoteExternalChange (kImagePath, ExternalChangeIntent::ReloadInPlace);

        rig.monitor.ApplyPendingReload();

        Assert::AreEqual ((size_t) 0, rig.actions.actions.size());
    }


    TEST_METHOD (ApplyPendingReload_StatedReload_CarriesItOutForTheCli)
    {
        Rig  rig;



        rig.Mount();
        rig.fileSize = 200;
        rig.monitor.NoteExternalChange (kImagePath, ExternalChangeIntent::ReloadInPlace);
        rig.nowMs += kSettledMs;

        rig.monitor.ApplyPendingReload();

        Assert::AreEqual ((size_t) 1, rig.actions.actions.size());
        Assert::IsTrue (rig.actions.actions[0] == ChangeAction::ReloadInPlace);
        Assert::IsTrue (rig.actions.authors[0] == ChangeAuthor::CassoCli);
    }


    TEST_METHOD (ApplyPendingReload_FromCassoExplorer_CreditsCassoExplorer)
    {
        Rig  rig;



        rig.Mount();
        rig.fileSize = 200;
        rig.monitor.NoteExternalChange (kImagePath, ExternalChangeIntent::ReloadInPlace, true);
        rig.nowMs += kSettledMs;

        rig.monitor.ApplyPendingReload();

        Assert::AreEqual ((size_t) 1, rig.actions.authors.size());
        Assert::IsTrue (rig.actions.authors[0] == ChangeAuthor::CassoExplorer);
    }


    TEST_METHOD (ApplyPendingReload_IdentityUnchanged_DropsTheChange)
    {
        Rig        rig;
        DiskBay  & bay = rig.Mount();



        rig.monitor.NoteExternalChange (kImagePath, ExternalChangeIntent::ReloadInPlace);
        rig.nowMs += kSettledMs;

        rig.monitor.ApplyPendingReload();

        Assert::AreEqual ((size_t) 0, rig.actions.actions.size());
        Assert::IsFalse (bay.sharedState.GetPending().seen, L"a change that changed nothing is cleared");
    }


    TEST_METHOD (ApplyPendingReload_WhileAQuestionStands_Waits)
    {
        Rig        rig;
        DiskBay  & bay = rig.Mount();



        bay.sharedState.GetQuestion().id = 1;
        rig.fileSize = 200;
        rig.monitor.NoteExternalChange (kImagePath, ExternalChangeIntent::ReloadInPlace);
        rig.nowMs += kSettledMs;

        rig.monitor.ApplyPendingReload();

        Assert::AreEqual ((size_t) 0, rig.actions.actions.size());
        Assert::IsTrue (bay.sharedState.GetPending().seen, L"the change waits behind the answer");
    }


    TEST_METHOD (ApplyPendingReload_WithGuestWrites_CopiesThemWithTheDiskOutOfTheDrive)
    {
        Rig        rig;
        DiskBay  & bay          = rig.Mount();
        int        outsAtWrite  = -1;
        int        backsAtWrite = -1;



        rig.hooks.flushSink = [&rig, &outsAtWrite, &backsAtWrite] (const string &, const vector<Byte> &)
                              {
                                  outsAtWrite  = rig.drive.outs;
                                  backsAtWrite = rig.drive.backs;
                                  return S_OK;
                              };

        bay.image->WriteBit (0, 0, static_cast<uint8_t> (bay.image->ReadBit (0, 0) ^ 1));
        rig.fileSize = 200;
        rig.monitor.NoteExternalChange (kImagePath, ExternalChangeIntent::ReloadInPlace);
        rig.nowMs += kSettledMs;

        rig.monitor.ApplyPendingReload();

        Assert::AreEqual (1, outsAtWrite,     L"the disk is out of the drive at the write");
        Assert::AreEqual (0, backsAtWrite);
        Assert::AreEqual (1, rig.drive.backs, L"and back after it");
        Assert::AreEqual ((size_t) 1, rig.actions.actions.size());
        Assert::IsTrue   (rig.actions.actions[0] == ChangeAction::ReloadInPlace);
    }


    TEST_METHOD (ApplyPendingReload_UnstatedChange_PutsAQuestion)
    {
        Rig                        rig;
        std::vector<ChangeAction>  found;



        rig.Mount();
        rig.hooks.fileChangeSink = [&found] (int, int, const string &, uint64_t, ChangeAction action) { found.push_back (action); };

        rig.fileSize = 200;
        rig.monitor.NoteExternalChange (kImagePath, ExternalChangeIntent::Unstated);
        rig.nowMs += kSettledMs;

        rig.monitor.ApplyPendingReload();

        Assert::AreEqual (1, rig.questions);
        Assert::AreEqual ((size_t) 0, rig.actions.actions.size(), L"nothing is done until it is answered");
        Assert::AreEqual ((size_t) 1, found.size(), L"the disk log has the change");
        Assert::IsTrue (found[0] == ChangeAction::Ask);
    }


    //  A write to a flux track doesn't set the dirty bit until it ends. The
    //  copy of the guest's version must have it.
    TEST_METHOD (ApplyPendingReload_DuringAWriteToAnUnwrittenDisk_SavesACopyWithTheWrite)
    {
        for (int quarterTrack : { GuestWriteFixtures::kWozFluxQt, GuestWriteFixtures::kWozHalfQt })
        {
            Rig                             rig;
            DiskBay                       & bay     = rig.Mount();
            vector<Byte>                    woz     = GuestWriteFixtures::MakeFluxAndHalfTrackWoz (0xFF);
            std::map<string, vector<Byte>>  written;
            DiskImage                       ended;
            DiskImage                       saved;
            Disk2NibbleEngine               drive;
            Disk2NibbleEngine               other;

            rig.hooks.timestamp   = [] () { return (time_t) 1700000000; };
            rig.hooks.imageReader = [] (const string &, vector<Byte> & out) -> HRESULT
                                    {
                                        out = GuestWriteFixtures::MakeFluxAndHalfTrackWoz (0xAA);
                                        return S_OK;
                                    };
            rig.hooks.flushSink   = [&written] (const string & path, const vector<Byte> & bytes) -> HRESULT
                                    {
                                        written[path] = bytes;
                                        return S_OK;
                                    };

            AssertSucceeded (WozLoader::Load (woz, ended));
            GuestWriteFixtures::StartWrite (other, ended, quarterTrack);
            other.SetWriteMode (false);

            bay.image->LoadFromBytes (DiskFormat::Woz, woz, kWozPath);
            bay.path   = kWozPath;
            bay.format = DiskFormat::Woz;
            Assert::IsFalse (bay.image->IsDirty());
            GuestWriteFixtures::StartWrite (drive, *bay.image, quarterTrack);

            rig.fileSize = 200;
            rig.monitor.NoteExternalChange (kWozPath, ExternalChangeIntent::ReloadInPlace);
            rig.nowMs += kSettledMs;
            rig.monitor.ApplyPendingReload();

            Assert::AreEqual ((size_t) 1, written.size(), L"the guest's version must be in a copy");
            AssertSucceeded (WozLoader::Load (written.begin()->second, saved));
            GuestWriteFixtures::AssertSameTracks (ended, saved);
        }
    }


    //  Called sixty times a second, it does no more than read the clock once
    //  while no change is pending, with every bay mounted.
    TEST_METHOD (ApplyPendingReload_WithNothingPending_OnlyReadsTheClock)
    {
        Rig  rig;
        int  clockReads    = 0;
        int  identityReads = 0;
        int  imageReads    = 0;



        for (int slot = 0; slot < DiskBayTable::kSlotCount; slot++)
        {
            for (int drive = 0; drive < DiskBayTable::kDriveCount; drive++)
            {
                DiskBay  & bay = rig.bays.GetBay (slot, drive);

                bay.image   = make_unique<DiskImage>();
                bay.path    = kImagePath;
                bay.mounted = true;
                bay.sharedState.Mount (MakeIdentity (rig.fileSize));
            }
        }

        rig.hooks.clock          = [&] () { clockReads++; return rig.nowMs; };
        rig.hooks.identityReader = [&] (const string &) { identityReads++; return MakeIdentity (rig.fileSize); };
        rig.hooks.imageReader    = [&] (const string &, vector<Byte> &) -> HRESULT { imageReads++; return E_FAIL; };

        rig.monitor.ApplyPendingReload();

        Assert::AreEqual (1, clockReads,    L"one clock reading for every bay");
        Assert::AreEqual (0, identityReads, L"no file's identity is read");
        Assert::AreEqual (0, imageReads,    L"and no image");
        Assert::AreEqual (0, rig.fileIo.wholeReads);
        Assert::AreEqual ((size_t) 0, rig.actions.actions.size());

        //  A change just made is pending in every bay, and not yet settled.
        rig.monitor.NoteExternalChange (kImagePath, ExternalChangeIntent::ReloadInPlace);
        clockReads = 0;

        rig.monitor.ApplyPendingReload();

        Assert::AreEqual (1, clockReads,    L"one clock reading with a change in each bay");
        Assert::AreEqual (0, identityReads, L"no file's identity is read before the change settles");
        Assert::AreEqual (0, imageReads);
    }
};
