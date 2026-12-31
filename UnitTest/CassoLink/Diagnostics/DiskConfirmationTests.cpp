#include "Pch.h"

#include "../../EhmTestHelper.h"
#include "../ProgramRig.h"
#include "CassoExplorer/Model/DriveSpeedFeed.h"
#include "CassoExplorer/Model/DriveSuiteSteps.h"
#include "CassoExplorer/Model/DriveTestPrompt.h"
#include "CassoLink/Diagnostics/DiagnosticCatalogModel.h"
#include "CassoLink/Diagnostics/TestDiskId.h"
#include "Machines/Apple2/Common/NibbleFormat.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





////////////////////////////////////////////////////////////////////////////////
//
//  DiskConfirmationTests
//
//  The confirmations of a disk with no readable address field, through the
//  suite's steps and the runs of the drive test page, on an emulated //c.
//  Each run has one confirmation, and nothing is written without it.
//
////////////////////////////////////////////////////////////////////////////////

TEST_CLASS (DiskConfirmationTests)
{
public:

    static constexpr const char  * kUnreadableText = "Casso Drive Test can't read this disk. It may be unformatted or copy-protected. Erase it and run the test?";


    //  A machine with drive 1's disk unformatted, or with no disk, and a
    //  prompt whose answer is `answer`.
    struct Rig
    {
        ProgramRig                rig;
        DriveTestPrompt           prompt;
        std::vector<std::string>  prompts;
        std::string               pickedId;
        int                       choices     = 0;
        bool                      answer      = true;
        bool                      isCanceling = false;


        explicit Rig (bool hasDisk) : rig (hasDisk ? std::vector<Byte> (NibbleFormat::kImageByteSize, 0) : std::vector<Byte>())
        {
            if (hasDisk)
            {
                EraseTracks();
            }
        }


        void  EraseTracks()
        {
            DiskImage  * image = rig.machine.GetDiskStore().GetImage (ProgramRig::kSlot, 0);



            for (int track = 0; track < NibbleFormat::kTrackCount; track++)
            {
                std::vector<Byte>  & bits = image->GetTrackBitsForWrite (track);

                std::fill (bits.begin(), bits.end(), (Byte) 0);
            }
        }


        std::vector<Byte>  GetTrackBits (int track)
        {
            return rig.machine.GetDiskStore().GetImage (ProgramRig::kSlot, 0)->GetTrackBitsForWrite (track);
        }


        DriveTestRuns::ReportFn  GetReport()
        {
            return [this] (int)
            {
                DriveTestPrompt::Request  request;
                bool                      isTaken = false;
                HRESULT                   hr      = S_OK;



                while (prompt.TryTakeRequest (request))
                {
                    if (request.kind == DriveTestPrompt::Kind::WhichDisk)
                    {
                        choices++;
                        prompt.AnswerDisk ({ true, pickedId });
                    }
                    else
                    {
                        prompts.push_back (request.text);
                        prompt.Answer (answer);
                    }

                    isTaken = true;
                }

                if (isCanceling && !isTaken)
                {
                    hr = rig.host->Cancel();
                    IGNORE_RETURN_VALUE (hr, S_OK);
                }
            };
        }
    };


    //  The settings of a suite of track 0 alone, one pass of each pattern.
    static DriveSuiteSettings  MakeSettings()
    {
        DriveSuiteSettings  settings;



        settings.passes          = 1;
        settings.isNeighborCheck = false;
        settings.firstTrack      = 0;
        settings.lastTrack       = 0;
        return settings;
    }


    //  Runs the suite's steps `kinds` on drive 1, in order, until one ends
    //  the suite.
    static DriveSuiteStepEnd  RunSteps (Rig & rig, const std::vector<DriveSuiteStepKind> & kinds)
    {
        DriveSuiteSteps::FeedList  feeds;
        DriveSuiteSettings         settings = MakeSettings();
        DriveSuiteStepResult       result;



        for (size_t index = 0; index < kinds.size(); index++)
        {
            feeds.push_back (std::make_shared<DriveSpeedFeed>());
        }

        DriveSuiteSteps  steps (*rig.rig.host, 1, settings, rig.prompt, feeds, rig.GetReport(), nullptr);

        for (size_t index = 0; index < kinds.size() && result.end == DriveSuiteStepEnd::Done; index++)
        {
            AssertSucceeded (steps.RunStep (index, { kinds[index], 0 }, result));
        }

        return result.end;
    }


    TEST_METHOD (Suite_OnAnUnformattedDisk_ConfirmsOnce)
    {
        Rig                rig (true);
        DriveSuiteStepEnd  end = DriveSuiteStepEnd::Canceled;



        end = RunSteps (rig, { DriveSuiteStepKind::CheckAndFormat, DriveSuiteStepKind::Verify });

        Assert::IsTrue (end == DriveSuiteStepEnd::Done, L"every step runs");
        Assert::IsTrue (rig.prompts == std::vector<std::string> { kUnreadableText }, L"one confirmation in the suite");
    }


    TEST_METHOD (Suite_Declined_StopsAndWritesNothing)
    {
        Rig                rig (true);
        std::vector<Byte>  before = rig.GetTrackBits (0);
        DriveSuiteStepEnd  end    = DriveSuiteStepEnd::Done;



        rig.answer = false;

        end = RunSteps (rig, { DriveSuiteStepKind::CheckAndFormat, DriveSuiteStepKind::Stepper });

        Assert::IsTrue (end == DriveSuiteStepEnd::DiskStopped, L"the suite stops");
        Assert::IsTrue (rig.prompts == std::vector<std::string> { kUnreadableText }, L"one confirmation");
        Assert::IsTrue (before == rig.GetTrackBits (0), L"nothing is written");
    }


    //  An empty drive has no address fields either, so its check ends in the
    //  same confirmation, and Cancel ends the test.
    TEST_METHOD (EmptyDrive_HasTheSameConfirmation)
    {
        Rig                rig (false);
        DriveSuiteStepEnd  end = DriveSuiteStepEnd::Done;



        rig.answer = false;

        end = RunSteps (rig, { DriveSuiteStepKind::CheckAndFormat });

        Assert::IsTrue (end == DriveSuiteStepEnd::DiskStopped, L"the suite stops");
        Assert::IsTrue (rig.prompts == std::vector<std::string> { kUnreadableText }, L"the confirmation");
    }


    //  The format after the stepper test, for the empty volume, is a later
    //  pass of the run, so an unreadable disk has no second confirmation.
    TEST_METHOD (StepperTestsFinalFormat_HasNoSecondConfirmation)
    {
        Rig               rig (true);
        VerifyFindings    leave;
        TestDiskId        disk;
        DriveSpeedFeed    feed;
        HRESULT           hr = S_OK;

        DriveTestRuns::Ending  ending;



        leave.leaveFormat = VerifyLeaveFormat::ProDos;
        leave.volumeName  = "BLANK";
        rig.isCanceling   = true;

        rig.prompt.SetOnRequest ([&rig] () { rig.GetReport() (0); });

        hr = DriveTestRuns::RunLeavePass (*rig.rig.host, 1, DriveTestRuns::kFirstLaterPass, true, disk, leave, rig.prompt, feed, rig.GetReport(), ending);

        IGNORE_RETURN_VALUE (hr, S_OK);

        Assert::IsTrue (ending.outcome == DiskCheckOutcome::Go, L"the format goes ahead");
        Assert::IsTrue (rig.prompts.empty(), L"no confirmation");
    }


    //  A run that formats track 0. Returns the ID the run wrote, as text.
    static std::string  FormatTrack0 (Rig & rig)
    {
        TestDiskId             disk;
        DriveSpeedFeed         feed;
        DriveTestRuns::Ending  ending;



        rig.prompt.SetOnRequest ([&rig] () { rig.GetReport() (0); });

        AssertSucceeded (DriveTestRuns::RunFormatTrack0 (*rig.rig.host, 1, false, disk, rig.prompt, feed, rig.GetReport(), ending));
        Assert::IsFalse (ending.isDone, L"the format ends with no error");

        return disk.GetText();
    }


    //  A second run on the same disk writes its ID again, and a test that
    //  writes nothing reads it.
    TEST_METHOD (Reformat_WritesTheSameId)
    {
        Rig             rig (true);
        DriveSpeedFeed  feed;
        std::string     first = FormatTrack0 (rig);



        Assert::AreEqual (TestDisk::kIdHexLength, first.size(), L"the first run's ID");
        Assert::AreEqual (first, FormatTrack0 (rig), L"the second run's ID");
        Assert::AreEqual ((size_t) 1, rig.prompts.size(), L"the unreadable disk's confirmation");
        Assert::AreEqual (1, rig.choices, L"the choice of disk, before it has an ID");

        DriveTestRuns::ReadDiskId (*rig.rig.host, S_OK, 1, feed);

        Assert::AreEqual (first, feed.GetDiskId(), L"the ID on the disk");
    }


    //  A disk with an ID that no longer reads has it written again when the
    //  user picks that disk.
    TEST_METHOD (UnreadableDisk_Picked_HasItsIdWrittenAgain)
    {
        Rig             rig (true);
        DriveSpeedFeed  before;
        DriveSpeedFeed  after;
        std::string     id = "A1B2C3D4E5F60718293A4B5C6D7E8F90";



        rig.pickedId = id;

        DriveTestRuns::ReadDiskId (*rig.rig.host, S_OK, 1, before);

        Assert::IsTrue (before.GetDiskId().empty(), L"an unformatted disk has no ID");
        Assert::AreEqual (id, FormatTrack0 (rig), L"the run's ID");
        Assert::AreEqual ((size_t) 1, rig.prompts.size(), L"the erase confirmation");
        Assert::AreEqual (1, rig.choices, L"the choice of disk");

        DriveTestRuns::ReadDiskId (*rig.rig.host, S_OK, 1, after);

        Assert::AreEqual (id, after.GetDiskId(), L"the ID on the disk");
    }
};
