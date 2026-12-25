#include "Pch.h"

#include "DeferredDiskIoQueue.h"
#include "DiskLossBench.h"

#include "../EhmTestHelper.h"
#include "Machines/Apple2/Common/NibbleFormat.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





////////////////////////////////////////////////////////////////////////////////
//
//  SharedImageTableTests
//
//  Sequences of guest writes, outside changes, failed saves, bay changes and
//  answers. DiskLossBench checks after every step that no guest write was
//  lost, and at the end what is in the drive and how many questions were put.
//
//  To add a case, add a row: a label, the disk, the steps, the end state of
//  the drive, and the number of questions. A row with a mark is expected to
//  fail; see RowMark.
//
////////////////////////////////////////////////////////////////////////////////

TEST_CLASS (SharedImageTableTests)
{
public:

    using enum BenchStep;

    //  Runs for each notice, in a test that installs it.
    static inline std::function<void()>  s_onNotice;

    static constexpr BenchDisk   kDsk     = BenchDisk::Dsk;
    static constexpr BenchDisk   kNib     = BenchDisk::Nib;
    static constexpr BenchDisk   kWoz     = BenchDisk::Woz;
    static constexpr BenchDrive  kGuest   = BenchDrive::GuestDisk;
    static constexpr BenchDrive  kOutside = BenchDrive::OutsideDisk;
    static constexpr BenchDrive  kOther   = BenchDrive::OtherDisk;
    static constexpr BenchDrive  kEmpty   = BenchDrive::Empty;



    TEST_METHOD (ADiskPutBackAfterAWrite_HasTheWrite)
    {
        DiskLossBench::RunRows (
        {
            { L"reset",                           kDsk, { Write, Reset },                               kGuest, 0 },
            { L"reset during a write",            kDsk, { OpenWrite, Reset },                           kGuest, 0 },
            { L"reset, write, save, and eject",   kDsk, { Write, Reset, Write, MotorStop, Eject },      kEmpty, 0 },
            { L"insert the same file",            kDsk, { Write, InsertSame, Write, MotorStop, Eject }, kEmpty, 0 },
            { L"power cycle",                     kDsk, { Write, PowerCycle },                          kGuest, 0 },
        });
    }



    TEST_METHOD (ANibOrWozPutBackAfterAWrite_HasTheWrite)
    {
        DiskLossBench::RunRows (
        {
            { L"reset a .nib",                    kNib, { Write, Reset },                               kGuest, 0 },
            { L"reset after a flux write",        kWoz, { FluxWrite, Reset },                           kGuest, 0 },
            { L"reset during a flux write",       kWoz, { OpenFluxWrite, Reset },                       kGuest, 0 },
            { L"reset during a half track write", kWoz, { OpenHalfTrackWrite, Reset },                  kGuest, 0 },
        });
    }



    TEST_METHOD (ADiskThatCannotBeSaved_IsNotEjected)
    {
        DiskLossBench::RunRows (
        {
            { L"eject",                           kDsk, { SavesFail, Write, Eject },                               kGuest, 1 },
            { L"eject during a write",            kDsk, { SavesFail, OpenWrite, Eject },                           kGuest, 1 },
            { L"eject during a flux write",       kWoz, { SavesFail, OpenFluxWrite, Eject },                       kGuest, 1 },
            { L"eject during a half track write", kWoz, { SavesFail, OpenHalfTrackWrite, Eject },                  kGuest, 1 },
            { L"eject after the motor stops",     kDsk, { SavesFail, Write, MotorStop, Eject },                    kGuest, 2 },
            { L"eject with nobody to ask",        kDsk, { NobodyIsThere, SavesFail, Write, Eject },                kGuest, 1 },
            { L"eject twice",                     kDsk, { SavesFail, Write, Eject, Eject },                        kGuest, 1 },
        });
    }



    TEST_METHOD (AnEjectThatWaitsForAnAnswer_EndsWithTheAnswer)
    {
        DiskLossBench::RunRows (
        {
            { L"eject, save as",                  kDsk, { SavesFail, Write, Eject, SaveAs },                       kEmpty, 1 },
            { L"eject, write, save as",           kDsk, { SavesFail, Write, Eject, Write, SaveAs },                kEmpty, 1 },
            { L"eject, discard",                  kDsk, { SavesFail, Write, Eject, Discard },                      kEmpty, 1 },
            { L"eject, save as twice",
              kDsk, { SavesFail, Write, Eject, CopiesFail, SaveAs, CopiesWork, SaveAs },                           kEmpty, 2 },
        });
    }



    //  The eject ends with its question, so the answer to a later question
    //  doesn't eject the disk.
    TEST_METHOD (AnEjectWhoseQuestionIsGone_IsOver)
    {
        DiskLossBench::RunRows (
        {
            { L"save as after a later question",
              kDsk, { SavesFail, Write, Eject, NobodyIsThere, CopiesFail, SaveAs, SomebodyIsThere,
                      ChangeFile, MotorStop, CopiesWork, SaveAs },                                                 kGuest, 3 },
        });
    }



    TEST_METHOD (ADiskThatCannotBeSaved_IsNotReplacedByAnInsert)
    {
        DiskLossBench::RunRows (
        {
            { L"insert",                          kDsk, { SavesFail, Write, InsertOther },                         kGuest, 1 },
            { L"insert, save as, insert",         kDsk, { SavesFail, Write, InsertOther, SaveAs, InsertOther },    kOther, 1 },
            { L"insert, dismiss, insert",         kDsk, { SavesFail, Write, InsertOther, Dismiss, InsertOther },   kGuest, 2 },
        });
    }





    TEST_METHOD (ADiskThatCannotBeSaved_IsNotReplacedBeforeADiscard)
    {
        DiskLossBench::RunRows (
        {
            { L"insert, discard",                 kDsk, { SavesFail, Write, InsertOther, Discard },                kOther, 1 },
            { L"insert, discard during a write",  kDsk, { SavesFail, Write, InsertOther, OpenWrite, Discard, EndWrite }, kOther, 1 },
        });
    }





    TEST_METHOD (ADiskThatCannotBeSaved_IsNotReplacedBeforeItIsSaved)
    {
        DiskLossBench::RunRows (
        {
            { L"insert twice",                    kDsk, { SavesFail, Write, InsertOther, InsertOther },            kGuest, 1 },
            { L"insert once saving works",        kDsk, { SavesFail, Write, InsertOther, SavesWork, InsertOther }, kOther, 1 },
        });
    }



    //  The infobar is up once for the disk, and a later dialog or a declined
    //  insert replaces it.
    TEST_METHOD (AFailedSave_ThenAMotorStop_IsReportedOnce)
    {
        DiskLossBench::RunRows (
        {
            { L"motor stop twice",         kDsk, { SavesFail, Write, MotorStop, Write, MotorStop },                kGuest, 1 },
            { L"motor stop, save as",      kDsk, { SavesFail, Write, MotorStop, SaveAs, Write, MotorStop },        kGuest, 1 },
            { L"dismiss, motor stop",      kDsk, { SavesFail, Write, MotorStop, Dismiss, Write, MotorStop },       kGuest, 1 },
        });
    }





    TEST_METHOD (AFailedSave_ThenAReset_IsReportedOnce)
    {
        DiskLossBench::RunRows (
        {
            { L"dismiss, reset",           kDsk, { SavesFail, Write, MotorStop, Dismiss, Reset },                  kGuest, 1 },
            { L"motor stop, reset",        kDsk, { SavesFail, Write, MotorStop, Reset },                           kGuest, 1 },
        });
    }





    TEST_METHOD (AFailedSave_ThenAnAnswer_IsReportedOnce)
    {
        DiskLossBench::RunRows (
        {
            { L"insert, discard",          kDsk, { SavesFail, Write, MotorStop, InsertOther, Discard },            kOther, 2 },
            { L"save as fails, save as",   kDsk, { SavesFail, Write, MotorStop, CopiesFail, SaveAs,
                                                   CopiesWork, SaveAs },                                           kGuest, 2 },
            { L"a .woz",                   kWoz, { SavesFail, FluxWrite, MotorStop, SaveAs },                      kGuest, 1 },
            { L"the file changes",         kDsk, { SavesFail, Write, MotorStop, ChangeFile, Settle, Keep },        kGuest, 2 },
        });
    }



    TEST_METHOD (AFailedSave_IsAnInfobarWithOneButton)
    {
        DiskLossBench  bench (kDsk);



        for (BenchStep step : { SavesFail, Write, MotorStop })
        {
            bench.Do (step);
        }

        Assert::AreEqual ((size_t) 1, bench.rig.questions.size());

        const ChangePrompt  & prompt = bench.rig.questions.front();

        Assert::IsTrue   (prompt.isInfobar);
        Assert::AreEqual ((size_t) 2, prompt.answers.size());
        Assert::AreEqual (std::wstring (L"Save as..."), prompt.answers[0].label);
        Assert::IsTrue   (prompt.answers[prompt.safeAnswer].action == ChangeAction::Ignore);
        Assert::IsTrue   (prompt.message.starts_with (L"Changes to \"Loader.dsk\" couldn't be saved: "), prompt.message.c_str());
        Assert::IsTrue   (prompt.message.ends_with (L" They are in memory only. Save the disk to a new file to keep them."), prompt.message.c_str());
    }



    TEST_METHOD (ADeclinedInsert_IsAnInfobarWithTwoButtons)
    {
        DiskLossBench              bench (kDsk);
        MountDiagnosis             diagnosis;
        const MountedImageState  * state     = nullptr;
        HRESULT                    hr        = S_OK;



        bench.Do (SavesFail);
        bench.Do (Write);

        hr    = bench.rig.store.Mount (SharedImageRig::kSlot, SharedImageRig::kDrive, DiskLossBench::kOtherPath, diagnosis);
        state = bench.rig.store.GetSharedState (SharedImageRig::kSlot, SharedImageRig::kDrive);

        Assert::IsTrue   (FAILED (hr));
        Assert::IsTrue   (diagnosis.failure == MountFailure::UnsavedWrites);
        Assert::IsFalse  (diagnosis.ShouldReport(), L"the infobar is the report");
        Assert::IsTrue   (state->GetQuestion().IsOpen());
        Assert::IsFalse  (state->GetQuestion().IsBlocking());

        Assert::AreEqual ((size_t) 1, bench.rig.questions.size());

        const ChangePrompt  & prompt = bench.rig.questions.front();

        Assert::IsTrue   (prompt.isInfobar);
        Assert::AreEqual ((size_t) 3, prompt.answers.size());
        Assert::AreEqual (std::wstring (L"Save as..."),      prompt.answers[0].label);
        Assert::AreEqual (std::wstring (L"Discard changes"), prompt.answers[1].label);
        Assert::IsTrue   (prompt.answers[prompt.safeAnswer].action == ChangeAction::Ignore);
        Assert::IsTrue   (prompt.message.starts_with (L"\"Other.dsk\" wasn't inserted, since changes to \"Loader.dsk\" couldn't be saved: "), prompt.message.c_str());
        Assert::IsTrue   (prompt.message.ends_with (L" Save that disk to a new file, or discard its changes to insert \"Other.dsk\"."), prompt.message.c_str());
    }



    //  The other disk's file is read before the changes are dropped.
    TEST_METHOD (ADiscardForAFileThatIsGone_DropsNothing)
    {
        DiskLossBench  bench (kDsk);



        for (BenchStep step : { SavesFail, Write, InsertOther })
        {
            bench.Do (step);
        }

        bench.rig.files.erase (DiskLossBench::kOtherPath);
        bench.Do (Discard);

        Assert::AreEqual (bench.rig.imagePath, bench.rig.store.GetSourcePath (SharedImageRig::kSlot, SharedImageRig::kDrive));
        Assert::IsTrue   (bench.rig.store.GetImage (SharedImageRig::kSlot, SharedImageRig::kDrive)->IsDirty());
    }



    //  A disk its format can't store is copied to a WOZ file. After a write that
    //  follows the question, the copy is in a report.
    TEST_METHOD (TheCopyOfAHalfTrackDisk_IsInTheQuestionOrAReport)
    {
        const std::vector<std::vector<BenchStep>>  kRows = { { HalfTrackWrite, ChangeFile, Settle, Insert }, { Write, ChangeFile, Settle, HalfTrackWrite, Insert } };



        for (const std::vector<BenchStep> & steps : kRows)
        {
            DiskLossBench         bench (kDsk);
            std::wstring          text;
            std::wstring          name;



            for (BenchStep step : steps)
            {
                bench.Do (step);
            }

            for (const std::vector<ChangePrompt> * prompts : { &bench.rig.questions, &bench.rig.reports })
            {
                for (const ChangePrompt & prompt : *prompts)
                {
                    text += prompt.message + L"\n";
                }
            }

            for (const auto & [path, bytes] : bench.rig.files)
            {
                name = path.ends_with (".woz") ? fs::path (path).filename().wstring() : name;
            }

            Assert::IsFalse (name.empty(), L"the copy is a WOZ file");
            Assert::IsTrue  (text.contains (name), (name + L" isn't in: " + text).c_str());
        }
    }



    //  The motor stops during the read of the other disk's file.
    TEST_METHOD (DiscardedChanges_AreNotSavedDuringTheInsert)
    {
        DiskLossBench        bench (kDsk);
        DeferredDiskIoQueue  queue;
        std::vector<Byte>    before = bench.rig.files[bench.rig.imagePath];



        for (BenchStep step : { SavesFail, Write, InsertOther, SavesWork })
        {
            bench.Do (step);
        }

        bench.rig.store.SetIoQueue (&queue);
        bench.Do (Discard);
        bench.Do (MotorStop);
        queue.RunAll();
        bench.rig.store.SetIoQueue (nullptr);

        Assert::AreEqual (std::string (DiskLossBench::kOtherPath), bench.rig.store.GetSourcePath (SharedImageRig::kSlot, SharedImageRig::kDrive));
        Assert::IsTrue   (before == bench.rig.files[bench.rig.imagePath], L"the discarded changes aren't in the file");
    }



    TEST_METHOD (AnInfobar_ClosesOnceItsDiskIsSavedOrGone)
    {
        const std::vector<std::vector<BenchStep>>  kEnds = { { SavesWork, MotorStop }, { SavesWork, Eject }, { SavesWork, InsertOther } };



        for (const std::vector<BenchStep> & end : kEnds)
        {
            DiskLossBench              bench (kDsk);
            const MountedImageState  * state  = bench.rig.store.GetSharedState (SharedImageRig::kSlot, SharedImageRig::kDrive);
            int                        closed = 0;



            bench.rig.store.SetQuestionOverSink ([&closed] (int, int) { closed++; });

            for (BenchStep step : { SavesFail, Write, InsertOther })
            {
                bench.Do (step);
            }

            Assert::IsTrue   (state->GetQuestion().IsOpen());
            Assert::AreEqual (0, closed);

            for (BenchStep step : end)
            {
                bench.Do (step);
            }

            Assert::IsFalse (state->GetQuestion().IsOpen());
            Assert::IsTrue  (closed > 0);

            bench.rig.store.SetQuestionOverSink (nullptr);
        }
    }



    TEST_METHOD (ADiskThatCannotBeSaved_IsNotReadAgain)
    {
        DiskLossBench::RunRows (
        {
            { L"reset",                           kDsk, { SavesFail, Write, Reset },                               kGuest, 1 },
            { L"reset during a flux write",       kWoz, { SavesFail, OpenFluxWrite, Reset },                       kGuest, 1 },
            { L"power cycle",                     kDsk, { SavesFail, Write, PowerCycle },                          kGuest, 1 },
            { L"reset twice",                     kDsk, { SavesFail, Write, Reset, Reset },                        kGuest, 1 },
            { L"reset, dismiss, reset",           kDsk, { SavesFail, Write, Reset, Dismiss, Reset },               kGuest, 1 },
            { L"power cycle, save as, eject",     kDsk, { SavesFail, Write, PowerCycle, SaveAs, Eject },           kEmpty, 1 },
            { L"shut down",                       kDsk, { SavesFail, Write, ShutDown, Eject },                     kEmpty, 0 },
        });
    }



    TEST_METHOD (ADiskSavedToAnotherFile_IsWholeInThatFile)
    {
        DiskLossBench::RunRows (
        {
            { L"a .nib after an outside change",
              kNib, { Write, ChangeFile, CopiesFail, MotorStop, CopiesWork, SaveAs, Write, MotorStop, Eject }, kEmpty, 1 },
            { L"a .nib whose file is gone",
              kNib, { DeleteFile, Settle, Write, SaveAs, Write, MotorStop, Eject },                            kEmpty, 1 },
            { L"a .dsk after an outside change",
              kDsk, { Write, ChangeFile, CopiesFail, MotorStop, CopiesWork, SaveAs, Write, MotorStop, Eject }, kEmpty, 1 },
            { L"a .dsk written again after its copy",
              kDsk, { ChangeFile, Settle, Write, MotorStop, Write, Keep, Eject },                              kEmpty, 1 },
        });
    }



    TEST_METHOD (ADiskSavedToAnotherFileAfterAFailure_IsWholeInThatFile)
    {
        DiskLossBench::RunRows (
        {
            { L"a second Save as after one that failed",
              kDsk, { Write, ChangeFile, CopiesFail, MotorStop, SaveAs, CopiesWork, SaveAs, Write, MotorStop, Eject }, kEmpty, 2 },
            { L"a second Save as for a file that is gone",
              kDsk, { DeleteFile, Settle, CopiesFail, SaveAs, CopiesWork, SaveAs, Write, MotorStop, Eject },   kEmpty, 2 },
            { L"a .nib whose save failed",
              kNib, { SavesFail, Write, Eject, SaveAs },                                                       kEmpty, 1 },
        });
    }



    TEST_METHOD (InsertingTheModifiedDisk_OnADsk_SavesTheGuestsWritesFirst)
    {
        DiskLossBench::RunRows (
        {
            { L"a clean disk",             kDsk, { ChangeFile, Settle, Insert },                          kOutside, 1 },
            { L"a write",                  kDsk, { ChangeFile, Settle, Write, Insert },                   kOutside, 1 },
            { L"an open write",            kDsk, { ChangeFile, Settle, OpenWrite, Insert, EndWrite },     kOutside, 1 },
        });
    }





    TEST_METHOD (InsertingTheModifiedDisk_OnAWoz_SavesTheGuestsWritesFirst)
    {
        DiskLossBench::RunRows (
        {
            { L"an open flux write",       kWoz, { ChangeFile, Settle, OpenFluxWrite, Insert, EndWrite }, kOutside, 1 },
            { L"an open half track write", kWoz, { ChangeFile, Settle, OpenHalfTrackWrite, Insert, EndWrite }, kOutside, 1 },
        });
    }





    TEST_METHOD (InsertingTheModifiedDisk_WithACopyMadeOrFailed_SavesTheGuestsWritesFirst)
    {
        DiskLossBench::RunRows (
        {
            { L"a write after a copy",     kDsk, { ChangeFile, Settle, Write, MotorStop, Write, Insert }, kOutside, 1 },
            { L"a copy that fails",        kDsk, { ChangeFile, Settle, CopiesFail, Write, Insert },       kGuest,   2 },
            { L"a copy that fails, save as",
              kDsk, { ChangeFile, Settle, CopiesFail, Write, Insert, CopiesWork, SaveAs, Eject },         kEmpty,   2 },
        });
    }



    //  A write between two tracks has no place in a .dsk.
    TEST_METHOD (ADiskItsFormatCannotStore_IsSavedAsAWoz)
    {
        DiskLossBench::RunRows (
        {
            { L"eject",                          kDsk, { HalfTrackWrite, Eject },                                      kEmpty,   0 },
            { L"eject during the write",         kDsk, { OpenHalfTrackWrite, Eject },                                  kEmpty,   0 },
            { L"reset",                          kDsk, { HalfTrackWrite, Reset, Eject },                               kEmpty,   0 },
        });
    }



    TEST_METHOD (ADiskItsFormatCannotStore_AfterAnOutsideChange)
    {
        DiskLossBench::RunRows (
        {
            { L"outside change, motor stop",     kDsk, { HalfTrackWrite, ChangeFile, MotorStop, Eject },               kEmpty,   1 },
            { L"outside change, eject",          kDsk, { HalfTrackWrite, ChangeFile, Eject },                          kEmpty,   0 },
            { L"outside change, pickup, insert", kDsk, { HalfTrackWrite, ChangeFile, Settle, Insert },                 kOutside, 1 },
            { L"outside change, pickup, keep",   kDsk, { HalfTrackWrite, ChangeFile, Settle, Keep, Eject },            kEmpty,   1 },
            { L"change, write, insert",          kDsk, { ChangeFile, Settle, HalfTrackWrite, Insert },                 kOutside, 1 },
            { L"change, write, keep",            kDsk, { ChangeFile, Settle, HalfTrackWrite, MotorStop, Keep, Eject }, kEmpty,   1 },
        });
    }



    TEST_METHOD (ADiskItsFormatCannotStore_AfterAFailedSave)
    {
        DiskLossBench::RunRows (
        {
            { L"save as after a failed copy",
              kDsk, { HalfTrackWrite, ChangeFile, CopiesFail, MotorStop, CopiesWork, SaveAs, Eject },                  kEmpty,   1 },
            { L"save as after a failed eject",
              kNib, { CopiesFail, HalfTrackWrite, Eject, CopiesWork, SaveAs },                                         kEmpty,   1 },
        });
    }



    //  The disk is a WOZ once it is in a .woz.
    TEST_METHOD (ADiskItsFormatCannotStore_IsSavedToItsWozFromThenOn)
    {
        DiskLossBench::RunRows (
        {
            { L"keep, write",                kDsk, { ChangeFile, Settle, HalfTrackWrite, Keep, HalfTrackWrite, MotorStop, Eject },    kEmpty, 1 },
            { L"file gone, save as, write",  kDsk, { DeleteFile, Settle, HalfTrackWrite, SaveAs, HalfTrackWrite, MotorStop, Eject },  kEmpty, 1 },
        });
    }



    //  The deleted file comes back with the question about it open. The disk is
    //  in a .woz by then, and no WOZ is written to the .dsk.
    TEST_METHOD (ADiskItsFormatCannotStore_IsNotSavedToItsRestoredFile)
    {
        DiskLossBench  bench (kDsk);
        vector<Byte>   file     = bench.rig.files[bench.rig.imagePath];
        ImageIdentity  identity = bench.rig.identities[bench.rig.imagePath];



        for (BenchStep step : { DeleteFile, Settle, HalfTrackWrite, MotorStop, Write })
        {
            bench.Do (step);
        }

        bench.rig.files[bench.rig.imagePath]      = file;
        bench.rig.identities[bench.rig.imagePath] = identity;

        bench.Do (MotorStop);

        Assert::IsTrue   (bench.rig.files[bench.rig.imagePath] == file, L"the restored file is as it was");
        Assert::AreEqual (std::wstring(), bench.FindLoss());
    }



    TEST_METHOD (ADiskItsFormatCannotStore_IsSavedOnceForEachChange)
    {
        DiskLossBench  bench (kDsk);



        bench.Do (HalfTrackWrite);
        bench.Do (MotorStop);
        bench.Do (MotorStop);
        bench.Do (MotorStop);

        Assert::AreEqual ((size_t) 1, bench.CountCopies (".recovered"), L"one file for the disk, however often the motor stops");

        bench.Do (HalfTrackWrite);
        bench.Do (MotorStop);
        bench.Do (MotorStop);

        Assert::AreEqual ((size_t) 2, bench.CountCopies (".recovered"), L"another file once the disk changes");

        bench.Do (ChangeFile);
        bench.Do (MotorStop);

        Assert::AreEqual ((size_t) 2, bench.CountCopies (".recovered"), L"an outside change alone is not a reason for a new file");
        Assert::AreEqual (std::wstring(), bench.FindDriveMismatch (kGuest));
    }



    //  The dialog of a question can be on the screen after the question has
    //  ended and another one is open for the same drive.
    TEST_METHOD (AnAnswerToAnEarlierQuestion_DoesNothing)
    {
        DiskLossBench::RunRows (
        {
            { L"discard",
              kDsk, { SavesFail, Write, Eject, SavesWork, Eject, InsertSame, SavesFail, Write, Eject, LateDiscard }, kGuest, 2 },
            { L"insert",
              kDsk, { ChangeFile, Settle, Eject, InsertSame, ChangeFile, Settle, Write, LateInsert },                kGuest, 2 },
            { L"discard, and then the last question's answer",
              kDsk, { SavesFail, Write, Eject, SavesWork, Eject, InsertSame, SavesFail, Write, Eject, LateDiscard,
                      SaveAs },                                                                                      kEmpty, 2 },
        });
    }



    //  The motor stops, and the disk is saved, before the quiet period of the
    //  change is over.
    TEST_METHOD (AStatedReload_OrRestart_HappensWhenASaveFindsTheChangeFirst)
    {
        DiskLossBench::RunRows (
        {
            { L"reload",            kDsk, { Write, ChangeFile, StateReload, MotorStop, Tick },                    kOutside, 0 },
            { L"restart",           kDsk, { Write, ChangeFile, StateRestart, MotorStop, Tick },                   kOutside, 0 },
            { L"writes after that", kDsk, { Write, ChangeFile, StateReload, MotorStop, Write, MotorStop, Tick },  kOutside, 0 },
        });
    }





    TEST_METHOD (NoReload_HappensAfterAFailedCopyAnEjectOrNoStatedIntent)
    {
        DiskLossBench::RunRows (
        {
            { L"copies fail",       kDsk, { Write, ChangeFile, StateReload, CopiesFail, MotorStop, Tick },        kGuest,   1 },
            { L"ejected first",     kDsk, { Write, ChangeFile, StateReload, MotorStop, Eject },                   kEmpty,   0 },
            { L"no stated intent",  kDsk, { Write, ChangeFile, MotorStop, Tick },                                 kGuest,   1 },
        });
    }



    //  The drive is on a copy with the guest's writes by then, and the reload
    //  is for the file the disk came from.
    TEST_METHOD (AReloadStatedAfterTheDiskWasSavedToACopy_LosesNothing)
    {
        DiskLossBench::RunRows (
        {
            { L"a save moved it",           kDsk, { Write, ChangeFile, MotorStop, StateReload, Tick },                   kGuest, 1 },
            { L"a save moved it, restart",  kDsk, { Write, ChangeFile, MotorStop, StateRestart, Tick },                  kGuest, 1 },
            { L"a newer version",           kDsk, { Write, ChangeFile, MotorStop, ChangeFile, StateReload, Tick },       kGuest, 1 },
            { L"writes after the move",     kDsk, { Write, ChangeFile, MotorStop, Write, StateReload, Tick, MotorStop }, kGuest, 1 },
            { L"the user kept the disk",    kDsk, { Write, ChangeFile, Settle, Keep, StateReload, Tick },                kGuest, 1 },
            { L"the user picked a file",    kDsk, { Write, DeleteFile, Settle, SaveAs, ChangeFile, StateReload, Tick },  kGuest, 1 },
        });
    }



    //  Keeping the disk once its file is gone puts the question about the file.
    TEST_METHOD (AnAnswerOnceTheFileIsGone_AsksAboutTheFile)
    {
        DiskLossBench::RunRows (
        {
            { L"the file is deleted before the answer",
              kDsk, { ChangeFile, Settle, DeleteFile, Keep },                                        kGuest, 2 },
            { L"a write, and the file is deleted",
              kDsk, { ChangeFile, Settle, Write, DeleteFile, Keep, Eject },                          kEmpty, 2 },
            { L"insert, and the file is deleted",
              kDsk, { ChangeFile, Settle, Write, DeleteFile, Insert },                               kGuest, 2 },
            { L"insert, the file is deleted, save as",
              kDsk, { ChangeFile, Settle, Write, DeleteFile, Insert, SaveAs, Eject },                kEmpty, 2 },
        });
    }



    //  A question that nobody got goes up again once somebody is there.
    TEST_METHOD (AQuestionThatCannotBePut_IsPutLater)
    {
        DiskLossBench::RunRows (
        {
            { L"which version", kDsk, { NobodyIsThere, ChangeFile, Settle, SomebodyIsThere, Tick, Keep },       kGuest, 2 },
            { L"a file that is gone",
              kDsk, { NobodyIsThere, DeleteFile, Settle, SomebodyIsThere, Tick, SaveAs },                       kGuest, 2 },
            { L"a file that is gone when it is inserted",
              kDsk, { ChangeFile, Settle, DeleteFile, NobodyIsThere, Insert, SomebodyIsThere, Tick, SaveAs },   kGuest, 3 },
        });
    }



    //  The change is picked up in the middle of a sector, with the motor on.
    TEST_METHOD (AChangeDuringAWrite_IsActedOnAfterIt)
    {
        DiskLossBench::RunRows (
        {
            { L"reload",               kDsk, { ChangeFile, StateReload, OpenPartialWrite, Tick, EndWrite },              kOutside, 0 },
            { L"reload, dirty disk",   kDsk, { Write, ChangeFile, StateReload, OpenPartialWrite, Tick, EndWrite },       kOutside, 0 },
            { L"restart",              kDsk, { ChangeFile, StateRestart, OpenPartialWrite, Tick, EndWrite },             kOutside, 0 },
            { L"reload a .nib",        kNib, { ChangeFile, StateReload, OpenPartialWrite, Tick, EndWrite },              kOutside, 0 },
            { L"reload a flux track",  kWoz, { ChangeFile, StateReload, OpenFluxWrite, Tick, EndWrite },                 kOutside, 0 },
        });
    }



    TEST_METHOD (AQuestionAboutAChangeDuringAWrite_IsPutAfterIt)
    {
        DiskLossBench::RunRows (
        {
            { L"keep",                 kDsk, { ChangeFile, OpenPartialWrite, Settle, EndWrite, Keep },                   kGuest,   1 },
            { L"keep, eject",          kDsk, { ChangeFile, OpenPartialWrite, Settle, EndWrite, Keep, Eject },            kEmpty,   1 },
            { L"dirty disk, insert",   kDsk, { Write, ChangeFile, OpenPartialWrite, Settle, EndWrite, Insert },          kOutside, 1 },
            { L"file gone, save as",   kDsk, { DeleteFile, OpenPartialWrite, Settle, EndWrite, SaveAs },                 kGuest,   1 },
            { L"copy fails",           kDsk, { ChangeFile, CopiesFail, OpenPartialWrite, Settle, EndWrite },             kGuest,   1 },
            { L"the write never ends, eject",
              kDsk, { ChangeFile, StateReload, OpenWrite, Tick, Eject },                                                 kEmpty,   0 },
        });
    }



    TEST_METHOD (AnAnswerDuringAWrite_AboutAChangedFile_IsAppliedAfterIt)
    {
        DiskLossBench::RunRows (
        {
            { L"insert",                 kDsk, { ChangeFile, Settle, OpenPartialWrite, Insert, EndWrite },               kOutside, 1 },
            { L"keep",                   kDsk, { ChangeFile, Settle, OpenPartialWrite, Keep, EndWrite },                 kGuest,   1 },
            { L"keep, eject",            kDsk, { ChangeFile, Settle, OpenPartialWrite, Keep, EndWrite, Eject },          kEmpty,   1 },
            { L"dismiss",                kDsk, { ChangeFile, Settle, OpenPartialWrite, Dismiss, EndWrite },              kGuest,   1 },
        });
    }





    TEST_METHOD (AnAnswerDuringAWrite_AboutALostFileOrAFailedEject_IsAppliedAfterIt)
    {
        DiskLossBench::RunRows (
        {
            { L"file gone, save as",     kDsk, { DeleteFile, Settle, OpenPartialWrite, SaveAs, EndWrite },               kGuest,   1 },
            { L"file gone, discard",     kDsk, { DeleteFile, Settle, OpenPartialWrite, Discard, EndWrite },              kEmpty,   1 },
            { L"eject, save as",         kDsk, { SavesFail, Write, Eject, OpenPartialWrite, SaveAs, EndWrite },          kEmpty,   1 },
            { L"eject, discard",         kDsk, { SavesFail, Write, Eject, OpenPartialWrite, Discard, EndWrite },         kEmpty,   1 },
        });
    }





    TEST_METHOD (AnAnswerDuringAWrite_OfAFluxTrackOrUntilAMotorStop_IsAppliedAfterIt)
    {
        DiskLossBench::RunRows (
        {
            { L"insert a flux track",    kWoz, { ChangeFile, Settle, OpenFluxWrite, Insert, EndWrite },                  kOutside, 1 },
            { L"the motor stops",        kDsk, { ChangeFile, Settle, OpenWrite, Insert, MotorStop },                     kOutside, 1 },
        });
    }



    //  The answer is to a question about the disk that is about to go.
    TEST_METHOD (AnAnswerDuringAWrite_AtAnEjectOrAnInsert_IsAppliedBeforeTheDiskGoes)
    {
        DiskLossBench::RunRows (
        {
            { L"keep, eject",                kDsk, { ChangeFile, Settle, OpenWrite, Keep, Eject },                          kEmpty,   1 },
            { L"insert, eject",              kDsk, { ChangeFile, Settle, OpenWrite, Insert, Eject },                        kEmpty,   1 },
            { L"keep, insert another disk",  kDsk, { ChangeFile, Settle, OpenWrite, Keep, InsertOther },                    kOther,   1 },
        });
    }





    TEST_METHOD (AnAnswerDuringAWrite_AtARestartOrAShutdown_IsAppliedBeforeTheDiskGoes)
    {
        DiskLossBench::RunRows (
        {
            { L"keep, reset",                kDsk, { ChangeFile, Settle, OpenWrite, Keep, Reset, Tick },                    kGuest,   1 },
            { L"insert, power cycle",        kDsk, { ChangeFile, Settle, OpenWrite, Insert, PowerCycle, Tick },             kOutside, 1 },
            { L"keep, shut down",            kDsk, { ChangeFile, Settle, OpenWrite, Keep, ShutDown, Eject },                kEmpty,   1 },
        });
    }



    TEST_METHOD (AnAnswerAboutALostFileDuringAWrite_IsAppliedBeforeTheDiskGoes)
    {
        DiskLossBench::RunRows (
        {
            { L"file gone, save as, eject",  kDsk, { DeleteFile, Settle, OpenWrite, SaveAs, Eject },                        kEmpty,   1 },
            { L"file gone, discard, eject",  kDsk, { DeleteFile, Settle, OpenWrite, Discard, Eject },                       kEmpty,   1 },
            { L"file gone, discard, insert another disk",
              kDsk, { DeleteFile, Settle, OpenWrite, Discard, InsertOther },                                                kOther,   1 },
            { L"file gone, save as fails, eject",
              kDsk, { DeleteFile, Settle, OpenWrite, CopiesFail, SaveAs, Eject },                                           kGuest,   2 },
            { L"file gone, save as, shut down",
              kDsk, { DeleteFile, Settle, OpenWrite, SaveAs, ShutDown, Eject },                                             kEmpty,   1 },
            { L"eject, save as, eject",      kDsk, { SavesFail, Write, Eject, OpenWrite, SaveAs, Eject },                   kEmpty,   1 },
            { L"insert another, dismiss, insert another",
              kDsk, { SavesFail, Write, InsertOther, OpenWrite, Dismiss, InsertOther },                                     kGuest,   2 },
        });
    }



    //  Half a sector can't be saved to a .dsk, so a save in the middle of one
    //  puts the disk in a .recovered.woz and an error on the screen.
    TEST_METHOD (AChangeDuringASectorWrite_IsNotASaveFailure)
    {
        std::wstring  failures;



        for (BenchStep intent : { StateReload, StateRestart, ChangeFile })
        {
            const wchar_t  * label = (intent == StateReload) ? L"a reload during a sector write" : (intent == StateRestart) ? L"a restart during a sector write" : L"a change during a sector write";
            DiskLossBench    bench (kDsk);
            std::wstring     problem;

            bench.Do (Write);
            bench.Do (ChangeFile);
            bench.Do (intent);
            bench.Do (OpenPartialWrite);
            bench.Do (intent == ChangeFile ? Settle : Tick);
            bench.Do (EndWrite);

            problem = bench.FindLoss();

            if (problem.empty() && bench.CountCopies (".recovered") != 0)
            {
                problem = L"a copy for a disk that can't be saved was written";
            }

            if (problem.empty() && bench.rig.restarts != (intent == StateRestart ? 1 : 0))
            {
                problem = std::format (L"{} restarts", bench.rig.restarts);
            }

            failures += DiskLossBench::JudgeRow (label, RowMark::None, problem);
        }

        Assert::IsTrue (failures.empty(), failures.c_str());
    }



    //  Write protection is a flag in the file, so turning it on writes the file.
    TEST_METHOD (WriteProtectingADiskWhoseFileChanged_FindsTheChange)
    {
        DiskLossBench::RunRows (
        {
            { L"insert",                    kWoz, { ChangeFile, ProtectImage, Tick, Insert },                  kOutside, 1 },
            { L"keep",                      kWoz, { ChangeFile, ProtectImage, Tick, Keep },                    kGuest,   1 },
            { L"a write first",             kWoz, { FluxWrite, ChangeFile, ProtectImage, Tick },               kGuest,   1 },
            { L"a stated reload",           kWoz, { ChangeFile, StateReload, ProtectImage, Tick },             kOutside, 0 },
            { L"a write, a stated reload",  kWoz, { FluxWrite, ChangeFile, StateReload, ProtectImage, Tick },  kOutside, 0 },
            { L"a question open",           kWoz, { ChangeFile, Settle, ProtectImage, Insert },                kOutside, 1 },
            { L"file gone",                 kWoz, { DeleteFile, ProtectImage, Tick, SaveAs },                  kGuest,   1 },
        });
    }



    //  Write protection is about later writes. The ones before it are saved.
    TEST_METHOD (WriteProtectingADrive_WithNoQuestion_SavesItsDiskFirst)
    {
        DiskLossBench::RunRows (
        {
            { L"the motor stops",           kDsk, { Write, ProtectDrive, MotorStop, Eject },                                kEmpty, 0 },
            { L"eject",                     kDsk, { Write, ProtectDrive, Eject },                                           kEmpty, 0 },
            { L"a flux write",              kWoz, { FluxWrite, ProtectDrive, Eject },                                       kEmpty, 0 },
        });
    }





    TEST_METHOD (WriteProtectingADrive_WhenTheSaveFails_SavesItsDiskFirst)
    {
        DiskLossBench::RunRows (
        {
            { L"the save fails",            kDsk, { SavesFail, Write, ProtectDrive, MotorStop, SavesWork, Eject },          kEmpty, 1 },
            { L"the save fails, eject",     kDsk, { SavesFail, Write, ProtectDrive, Eject },                                kGuest, 2 },
        });
    }





    TEST_METHOD (WriteProtectingADrive_AfterAnOutsideChange_SavesItsDiskFirst)
    {
        DiskLossBench::RunRows (
        {
            { L"the file changed",          kDsk, { Write, ChangeFile, ProtectDrive, MotorStop },                           kGuest, 1 },
            { L"copies fail, save as",  kDsk, { Write, ChangeFile, CopiesFail, ProtectDrive, MotorStop, CopiesWork, SaveAs }, kGuest, 1 },
            { L"a question open, insert",   kDsk, { ChangeFile, Settle, Write, ProtectDrive, MotorStop, Insert },           kOutside, 1 },
        });
    }



    //  Protection in the middle of a sector would cut off the rest of it.
    TEST_METHOD (WriteProtectingADriveDuringASectorWrite_IsNotASaveFailure)
    {
        std::wstring  failures;



        for (BenchDisk disk : { kDsk, kNib })
        {
            DiskLossBench  bench (disk);
            std::wstring   problem;

            bench.Do (Write);
            bench.Do (OpenPartialWrite);
            bench.Do (ProtectDrive);
            bench.Do (EndWrite);

            problem = bench.FindLoss();

            if (problem.empty() && bench.CountCopies (".recovered") != 0)
            {
                problem = L"a copy for a disk that can't be saved was written";
            }

            if (problem.empty())
            {
                problem = bench.FindDriveMismatch (kGuest);
            }

            if (problem.empty() && !bench.rig.store.GetImage (SharedImageRig::kSlot, SharedImageRig::kDrive)->IsWriteProtected())
            {
                problem = L"the disk isn't write protected";
            }

            bench.Do (MotorStop);
            bench.Do (Eject);

            if (problem.empty())
            {
                problem = bench.FindLoss();
            }

            failures += DiskLossBench::JudgeRow (disk == kDsk ? L"protecting a .dsk during a sector write" : L"protecting a .nib during a sector write",
                                                 RowMark::None, problem);
        }

        Assert::IsTrue (failures.empty(), failures.c_str());
    }



    TEST_METHOD (WriteProtectingAWozDuringAWrite_SavesTheWrite)
    {
        DiskLossBench::RunRows (
        {
            { L"write protect",            kWoz, { OpenFluxWrite, ProtectImage, EndWrite, Eject },                        kEmpty,   0 },
            { L"file changed",             kWoz, { ChangeFile, OpenFluxWrite, ProtectImage, EndWrite, Eject },            kEmpty,   1 },
            { L"never ends, eject",        kWoz, { OpenFluxWrite, ProtectImage, Eject },                                  kEmpty,   0 },
        });
    }



    //  Two drives with one file would each save over the other's disk.
    TEST_METHOD (SaveAsOntoTheOtherDrivesFile_AsksAgain)
    {
        constexpr int           kOtherDrive = 1;
        constexpr const char *  kSavePath   = "C:\\elsewhere\\Saved.dsk";

        SharedImageRig  rig;
        vector<Byte>    other;
        std::wstring    problem;



        rig.WriteImage (SharedImageRig::kImagePath, 0x11);
        rig.WriteImage (DiskLossBench::kOtherPath,  0x22);
        other = rig.files[DiskLossBench::kOtherPath];
        AssertSucceeded (rig.store.Mount (SharedImageRig::kSlot, SharedImageRig::kDrive, SharedImageRig::kImagePath));
        AssertSucceeded (rig.store.Mount (SharedImageRig::kSlot, kOtherDrive, DiskLossBench::kOtherPath));

        rig.files.erase   (SharedImageRig::kImagePath);
        rig.Stamp         (SharedImageRig::kImagePath);
        rig.FireAndSettle (SharedImageRig::kImagePath);
        rig.Answer        (ChangeAction::PreserveCopy, "c:/work/OTHER.DSK");

        problem = (rig.files[DiskLossBench::kOtherPath] != other)                                                          ? L"the other drive's file was written over"
                : (rig.store.GetSourcePath (SharedImageRig::kSlot, SharedImageRig::kDrive) != SharedImageRig::kImagePath) ? L"the drive must be on the first file"
                : (rig.questions.size() != 2)                                                                              ? L"there must be another question"
                                                                                                                           : L"";

        if (problem.empty())
        {
            rig.Answer (ChangeAction::PreserveCopy, kSavePath);

            Assert::AreEqual (std::string (kSavePath), rig.store.GetSourcePath (SharedImageRig::kSlot, SharedImageRig::kDrive));
            Assert::AreEqual ((size_t) 1, rig.files.count (kSavePath));
        }

        problem = DiskLossBench::JudgeRow (L"save as onto the other drive's file", RowMark::None, problem);
        Assert::IsTrue (problem.empty(), problem.c_str());
    }





    TEST_METHOD (SaveAsOntoTheOtherDrivesFileAtShutdown_AsksAgain)
    {
        constexpr int           kOtherDrive = 1;
        constexpr const char *  kSavePath   = "C:\\elsewhere\\Saved.dsk";

        DiskLossBench  bench (kDsk);
        vector<Byte>   other   = bench.rig.files[DiskLossBench::kOtherPath];
        std::wstring   problem;
        int            asks    = 0;
        int            notes   = 0;



        AssertSucceeded (bench.rig.store.Mount (SharedImageRig::kSlot, kOtherDrive, DiskLossBench::kOtherPath));
        bench.drive.SetDiskImage (bench.rig.store.GetImage (SharedImageRig::kSlot, SharedImageRig::kDrive));

        s_onNotice = [&] () { notes++; };
        SetNotifyFunction ([] (const wchar_t *) { s_onNotice(); });

        bench.rig.store.SetRescueSink ([&] (const std::string &, std::string & outPath)
        {
            asks++;
            bench.rig.refusePreserve = false;
            outPath                  = (asks == 1) ? DiskLossBench::kOtherPath : kSavePath;

            return true;
        });

        for (BenchStep step : { SavesFail, CopiesFail, Write, ShutDown })
        {
            bench.Do (step);
        }

        problem = (bench.rig.files[DiskLossBench::kOtherPath] != other) ? L"the other drive's file was written over"
                : (asks != 2 || notes != 1)                             ? std::format (L"{} dialogs and {} notices", asks, notes)
                : (bench.rig.files.count (kSavePath) != 1)              ? std::wstring (L"the disk must be in the second file")
                                                                        : bench.FindLoss();

        problem = DiskLossBench::JudgeRow (L"save as onto the other drive's file at shutdown", RowMark::None, problem);
        Assert::IsTrue (problem.empty(), problem.c_str());
    }





    //  A disk its format cannot store is saved as a .woz, with a notice. The
    //  notice is a message box, so another program has time to change the file.
    TEST_METHOD (ASavedFileChangedDuringItsNotice_IsNotOverwritten)
    {
        DiskLossBench  bench (kDsk);
        std::string    path;
        vector<Byte>   outside (NibbleFormat::kImageByteSize, 0x77);



        s_onNotice = [&] ()
        {
            if (!bench.rig.preserved.empty())
            {
                path                  = bench.rig.preserved.back();
                bench.rig.files[path] = outside;
                bench.rig.Stamp (path);
            }
        };

        for (BenchStep step : { HalfTrackWrite, DeleteFile, Settle })
        {
            bench.Do (step);
        }

        SetNotifyFunction ([] (const wchar_t *) { s_onNotice(); });
        bench.Do          (SaveAs);
        SetNotifyFunction ([] (const wchar_t *) {});

        //  This store has no save that moves the disk to a .woz with a notice.
        if (path.empty())
        {
            Logger::WriteMessage (L"ROW|not portable|-|a saved file changed during its notice|no save moves the disk to a .woz with a notice\n");
            return;
        }

        Assert::AreEqual (path, bench.rig.store.GetSourcePath (SharedImageRig::kSlot, SharedImageRig::kDrive));

        bench.Do (Write);
        bench.Do (MotorStop);

        Assert::IsTrue (bench.rig.files[path] == outside, L"the other program's version was written over");
    }





    TEST_METHOD (AnOpenQuestion_IsNotBypassedByAnotherDisk)
    {
        DiskLossBench::RunRows (
        {
            { L"insert another disk",        kDsk, { ChangeFile, Settle, InsertOther },                    kOther,   1 },
            { L"write, insert another disk", kDsk, { ChangeFile, Settle, Write, InsertOther },             kOther,   1 },
            { L"insert, and copies fail",    kDsk, { ChangeFile, Settle, CopiesFail, Write, InsertOther }, kGuest,   1 },
        });
    }





    TEST_METHOD (AnOpenQuestion_IsNotBypassedByAReset)
    {
        DiskLossBench::RunRows (
        {
            { L"reset",                      kDsk, { ChangeFile, Settle, Write, Reset },                   kGuest,   1 },
            { L"reset, insert",              kDsk, { ChangeFile, Settle, Reset, Insert },                  kOutside, 1 },
            { L"reset, keep",                kDsk, { ChangeFile, Settle, Write, Reset, Keep },             kGuest,   1 },
            { L"reset, file gone, save as",  kDsk, { DeleteFile, Settle, Write, Reset, SaveAs },           kGuest,   1 },
        });
    }





    TEST_METHOD (AnOpenQuestion_IsNotBypassedByAPowerCycleOrAnEject)
    {
        DiskLossBench::RunRows (
        {
            { L"power cycle, keep",          kDsk, { ChangeFile, Settle, Write, PowerCycle, Keep },        kGuest,   1 },
            { L"eject",                      kDsk, { ChangeFile, Settle, Write, Eject },                   kEmpty,   1 },
        });
    }
};
