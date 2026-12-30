#include "Pch.h"

#include "../EhmTestHelper.h"
#include "Devices/Disk/DiskIoQueue.h"
#include "Devices/Disk/Store/BayFileAccess.h"
#include "Devices/Disk/Store/BayQuestionPoster.h"
#include "Devices/Disk/Store/ChangeInbox.h"
#include "Devices/Disk/Store/DiskBayTable.h"
#include "Devices/Disk/Store/DiskFlusher.h"
#include "Devices/Disk/Store/DiskStoreHooks.h"
#include "Devices/Disk/Store/DiskStoreInterfaces.h"
#include "Devices/Disk/Store/ExternalChangeActions.h"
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
//  ExternalChangeActionsTests
//
//  Each action and each answer on a bay table filled directly. Fakes replace
//  the store's repoint, eject and reload, and the hooks capture
//  every write, report and question.
//
////////////////////////////////////////////////////////////////////////////////

TEST_CLASS (ExternalChangeActionsTests)
{
public:

    static constexpr int           kSlot       = 6;
    static constexpr int           kDrive      = 0;
    static constexpr uint64_t      kQuestionId = 41;
    static constexpr const char *  kImagePath  = "C:\\disks\\Work.dsk";



    struct FakeStore : public IBayRepoint, public IBayLifecycle, public IDriveBlock
    {
        vector<string>  repointed;
        vector<string>  inserted;
        int             ejects       = 0;
        int             lostEjects   = 0;
        int             reloads      = 0;
        HRESULT         reloadResult = S_OK;

        HRESULT RepointBayToFile (int, int, const string & newPath, const ImageIdentity &) override
        {
            repointed.push_back (newPath);
            return S_OK;
        }

        void Eject (int, int, EjectDone done) override
        {
            ejects++;

            if (done)
            {
                done (true);
            }
        }

        void EjectLostImage (int, int) override
        {
            lostEjects++;
        }

        void InsertAfterDiscard (int, int, const string & path) override
        {
            inserted.push_back (path);
        }

        HRESULT MountExternallyModifiedDisk (int, int, const vector<Byte> &, const ImageIdentity &) override
        {
            reloads++;
            return reloadResult;
        }

        void TakeOutOfDrive (int, int) override {}
        void PutBackInDrive (int, int) override {}
    };


    struct Rig
    {
        DiskStoreHooks                    hooks;
        DiskBayTable                      bays;
        BayFileAccess                     files   { hooks };
        FakeStore                         store;
        ChangeInbox                       inbox;
        BayQuestionPoster                 poster    { bays, hooks };
        WriteEndQueue                     writeEnds { bays, hooks };
        DiskChangesInFlight               changes   { bays, hooks, writeEnds };
        NoFileWriteNotes                  writeNotes;
        DiskFlusher                       flusher { bays, hooks, files, inbox, poster, store, writeEnds, writeNotes, changes };
        ExternalChangeActions             actions { bays, hooks, files, flusher, poster, store, store, store, writeEnds };
        FakeDiskFileIo                    fileIo;
        InlineDiskIoQueue                 ioQueue;
        std::map<string, vector<Byte>>    written;
        vector<ChangePrompt>              reports;
        vector<ChangePrompt>              questions;
        int                               restarts = 0;

        Rig()
        {
            hooks.fileIo          = &fileIo;
            hooks.ioQueue         = &ioQueue;
            hooks.timestamp       = [] () { return (time_t) 1700000000; };
            hooks.restartCallback = [this] () { restarts++; };
            hooks.flushSink       = [this] (const string & path, const vector<Byte> & bytes) -> HRESULT
                                    {
                                        written[path] = bytes;
                                        return S_OK;
                                    };
            hooks.reportSink      = [this] (int, int, const ChangePrompt & prompt)
                                    {
                                        reports.push_back (prompt);
                                    };
            hooks.askSink         = [this] (int, int, const ChangePrompt & prompt)
                                    {
                                        questions.push_back (prompt);
                                        return true;
                                    };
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

            return bay;
        }
    };


    TEST_METHOD (ReloadInPlace_ReloadsAndReports)
    {
        Rig  rig;



        rig.Mount();
        rig.actions.CarryOutChangeAction (kSlot, kDrive, ChangeAction::ReloadInPlace,
                                          vector<Byte> (4, 0), ChangeAuthor::AnotherProgram, ImageIdentity());

        Assert::AreEqual (1, rig.store.reloads);
        Assert::AreEqual (0, rig.restarts);
        Assert::AreEqual ((size_t) 1, rig.reports.size());
    }


    //  The disk log's row has the drive, the file's time, and what was done.
    TEST_METHOD (ReloadInPlace_CallsTheFileChangeSink)
    {
        Rig             rig;
        ImageIdentity   identity;
        ChangeAction    done     = ChangeAction::Ignore;
        uint64_t        time     = 0;
        string          changed;



        identity.recorded           = true;
        identity.stamp.modifiedUnix = 1234;

        rig.Mount();
        rig.hooks.fileChangeSink = [&] (int, int, const string & path, uint64_t modified, ChangeAction action)
        {
            changed = path;
            time    = modified;
            done    = action;
        };

        rig.actions.CarryOutChangeAction (kSlot, kDrive, ChangeAction::ReloadInPlace, vector<Byte> (4, 0), ChangeAuthor::AnotherProgram, identity);

        Assert::AreEqual (string (kImagePath), changed);
        Assert::AreEqual<uint64_t> (1234, time);
        Assert::IsTrue (done == ChangeAction::ReloadInPlace);
    }


    TEST_METHOD (Restart_ReloadsAndRestartsTheMachine)
    {
        Rig  rig;



        rig.Mount();
        rig.actions.CarryOutChangeAction (kSlot, kDrive, ChangeAction::Restart,
                                          vector<Byte> (4, 0), ChangeAuthor::CassoCli, ImageIdentity());

        Assert::AreEqual (1, rig.store.reloads);
        Assert::AreEqual (1, rig.restarts);
    }


    TEST_METHOD (Restart_FailedReload_DoesNotRestart)
    {
        Rig  rig;



        rig.Mount();
        rig.store.reloadResult = E_FAIL;

        rig.actions.CarryOutChangeAction (kSlot, kDrive, ChangeAction::Restart,
                                          vector<Byte> (4, 0), ChangeAuthor::CassoCli, ImageIdentity());

        Assert::AreEqual (1, rig.store.reloads);
        Assert::AreEqual (0, rig.restarts, L"a disk that did not reload is not restarted on");
    }


    TEST_METHOD (KeepHeld_WritesACopyAndMovesTheBayOntoIt)
    {
        Rig        rig;
        DiskBay  & bay = rig.Mount();



        rig.actions.CarryOutChangeAction (kSlot, kDrive, ChangeAction::KeepHeld,
                                          vector<Byte>(), ChangeAuthor::AnotherProgram, ImageIdentity());

        Assert::AreEqual ((size_t) 1, rig.written.size());
        Assert::AreEqual ((size_t) 1, rig.store.repointed.size());
        Assert::AreEqual (rig.written.begin()->first, rig.store.repointed[0]);
        Assert::AreEqual (0, rig.store.reloads, L"keeping the disk does not reload it");
        Assert::IsFalse (bay.image->IsDirty());
    }


    TEST_METHOD (Resolve_WithNoQuestionOutstanding_DoesNothing)
    {
        Rig  rig;



        rig.Mount();
        rig.actions.ResolvePendingChange (kSlot, kDrive, kQuestionId, ChangeAction::Discard);

        Assert::AreEqual (0, rig.store.ejects);
        Assert::AreEqual (0, rig.store.lostEjects);
        Assert::AreEqual (0, rig.store.reloads);
    }


    TEST_METHOD (Resolve_WithTheIdOfAnEarlierQuestion_DoesNothing)
    {
        Rig        rig;
        DiskBay  & bay = rig.Mount();



        bay.sharedState.GetQuestion() = BayQuestion { kQuestionId + 1, QuestionKind::LostFile, ChangeAction::Deleted };

        rig.actions.ResolvePendingChange (kSlot, kDrive, kQuestionId, ChangeAction::Discard);

        Assert::AreEqual (0, rig.store.lostEjects);
        Assert::IsTrue (bay.sharedState.GetQuestion().IsOpen());
    }




    TEST_METHOD (Resolve_DiscardForALostFile_EjectsWithoutFlushing)
    {
        Rig        rig;
        DiskBay  & bay = rig.Mount();



        bay.sharedState.GetQuestion() = BayQuestion { kQuestionId, QuestionKind::LostFile, ChangeAction::Deleted };

        rig.actions.ResolvePendingChange (kSlot, kDrive, kQuestionId, ChangeAction::Discard);

        Assert::AreEqual (1, rig.store.lostEjects);
        Assert::AreEqual (0, rig.store.ejects);
        Assert::IsFalse (bay.sharedState.GetQuestion().IsOpen());
    }


    TEST_METHOD (Resolve_SaveAsForALostFile_KeepsTheDiskOnTheChosenFile)
    {
        Rig        rig;
        DiskBay  & bay = rig.Mount();



        bay.sharedState.GetQuestion() = BayQuestion { kQuestionId, QuestionKind::LostFile, ChangeAction::Deleted };

        rig.actions.ResolvePendingChange (kSlot, kDrive, kQuestionId, ChangeAction::PreserveCopy, "C:\\saved\\Work.dsk");

        Assert::AreEqual ((size_t) 1, rig.written.count ("C:\\saved\\Work.dsk"));
        Assert::AreEqual ((size_t) 1, rig.store.repointed.size());
        Assert::AreEqual (string ("C:\\saved\\Work.dsk"), rig.store.repointed[0]);
        Assert::AreEqual (0, rig.store.lostEjects, L"a disk with a file to live in stays in the drive");
    }


    TEST_METHOD (Resolve_DiscardDuringAnEject_FinishesTheEject)
    {
        Rig        rig;
        DiskBay  & bay = rig.Mount();



        bay.image->WriteBit (0, 0, static_cast<uint8_t> (bay.image->ReadBit (0, 0) ^ 1));
        bay.sharedState.GetQuestion() = BayQuestion { kQuestionId, QuestionKind::SaveFailure, ChangeAction::Ignore, SaveFailureCause::Ejecting, true };

        rig.actions.ResolvePendingChange (kSlot, kDrive, kQuestionId, ChangeAction::Discard);

        Assert::AreEqual (1, rig.store.ejects);
        Assert::IsFalse (bay.image->IsDirty(), L"the discarded writes go with the disk");
        Assert::IsFalse (bay.sharedState.GetQuestion().isEjecting);
    }


    //  The disk is saved to another file while the guest is writing. The file
    //  must have the cells written so far, and the erased stretch beside them.
    static void CheckSaveDuringAWrite (ChangeAction asked, QuestionKind kind)
    {
        for (int quarterTrack : { GuestWriteFixtures::kWozFluxQt, GuestWriteFixtures::kWozHalfQt })
        {
            Rig                rig;
            DiskBay          & bay   = rig.Mount();
            string             path  = "C:\\saved\\Work.woz";
            vector<Byte>       woz   = GuestWriteFixtures::MakeFluxAndHalfTrackWoz (0xFF);
            DiskImage          ended;
            DiskImage          saved;
            Disk2NibbleEngine  drive;
            Disk2NibbleEngine  other;

            AssertSucceeded (WozLoader::Load (woz, ended));
            GuestWriteFixtures::StartWrite (other, ended, quarterTrack);
            other.SetWriteMode (false);

            bay.image->LoadFromBytes (DiskFormat::Woz, woz, path);
            bay.format = DiskFormat::Woz;
            GuestWriteFixtures::StartWrite (drive, *bay.image, quarterTrack);

            if (asked == ChangeAction::KeepHeld)
            {
                rig.actions.CarryOutChangeAction (kSlot, kDrive, asked, vector<Byte>(), ChangeAuthor::AnotherProgram, ImageIdentity());
                Assert::AreEqual ((size_t) 1, rig.written.size());
                path = rig.written.begin()->first;
            }
            else
            {
                bay.sharedState.GetQuestion() = BayQuestion { kQuestionId, kind, asked };
                rig.actions.ResolvePendingChange (kSlot, kDrive, kQuestionId, ChangeAction::PreserveCopy, path);
            }

            Assert::AreEqual ((size_t) 1, rig.written.count (path));
            AssertSucceeded (WozLoader::Load (rig.written[path], saved));
            GuestWriteFixtures::AssertSameTracks (ended, saved);

            drive.SetWriteMode (false);
            Assert::IsFalse (bay.image->IsDirty(), L"the file has every cell of the write");
        }
    }


    TEST_METHOD (Resolve_SaveAsAfterAFailedCopy_SavesAnOpenWrite)
    {
        CheckSaveDuringAWrite (ChangeAction::Conflict, QuestionKind::SaveFailure);
    }


    TEST_METHOD (Resolve_SaveAsForALostFile_SavesAnOpenWrite)
    {
        CheckSaveDuringAWrite (ChangeAction::Deleted, QuestionKind::LostFile);
    }


    TEST_METHOD (KeepHeld_SavesAnOpenWrite)
    {
        CheckSaveDuringAWrite (ChangeAction::KeepHeld, QuestionKind::None);
    }
};
