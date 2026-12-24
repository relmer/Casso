#include "Pch.h"

#include "../../EhmTestHelper.h"
#include "../ProgramRig.h"
#include "CassoExplorer/Model/DriveSpeedFeed.h"
#include "CassoExplorer/Model/DriveSuiteSteps.h"
#include "CassoExplorer/Model/DriveTestPrompt.h"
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

    static constexpr const char  * kUnreadableText = "Casso can't read this disk. It may be unformatted or copy-protected. Erase the disk and continue?";


    //  A machine with drive 1's disk unformatted, or with no disk, and a
    //  prompt whose answer is `answer`.
    struct Rig
    {
        ProgramRig                rig;
        DriveTestPrompt           prompt;
        std::vector<std::string>  prompts;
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
                    prompts.push_back (request.text);
                    prompt.Answer (answer);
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
        DriveSpeedFeed    feed;
        CassoLinkStatus   status;
        DiskCheckOutcome  outcome = DiskCheckOutcome::CheckFailed;
        HRESULT           hr      = S_OK;



        leave.leaveFormat = VerifyLeaveFormat::ProDos;
        leave.volumeName  = "BLANK";
        rig.isCanceling   = true;

        hr = DriveTestRuns::RunLeavePass (*rig.rig.host, 1, DriveTestRuns::kFirstLaterPass, true, DriveTestRuns::MakeDiskId(), leave, rig.prompt, feed, rig.GetReport(), status, outcome);

        IGNORE_RETURN_VALUE (hr, S_OK);

        Assert::IsTrue (outcome == DiskCheckOutcome::Go, L"the format goes ahead");
        Assert::IsTrue (rig.prompts.empty(), L"no confirmation");
    }
};
