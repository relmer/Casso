#pragma once

#include "Pch.h"

#include "../../EhmTestHelper.h"
#include "CassoExplorer/Model/DriveSpeedFeed.h"
#include "CassoExplorer/Model/DriveSuiteRun.h"
#include "CassoExplorer/Model/DriveSuiteSteps.h"
#include "../ProgramRig.h"
#include "../SteppedByteStream.h"
#include "Core/TextEncoding.h"
#include "Machines/Apple2/Common/Disk2Controller.h"
#include "Machines/Apple2/Common/DriveFaultModel.h"
#include "Machines/Apple2/Common/NibbleFormat.h"





////////////////////////////////////////////////////////////////////////////////
//
//  DriveSuiteRunRig
//
//  The full suite run in an emulated //c over the link through the real host,
//  on a blank disk, with each confirmation from the disk check confirmed. The
//  faults are set on the emulated drive. A run is limited in the //c's cycles.
//
////////////////////////////////////////////////////////////////////////////////

struct DriveSuiteRunRig
{
    using Assert = Microsoft::VisualStudio::CppUnitTestFramework::Assert;
    using Logger = Microsoft::VisualStudio::CppUnitTestFramework::Logger;


    static constexpr uint64_t  kRunCycles    = 900'000'000;    // about fifteen minutes of the //c's time
    static constexpr int       kShortStepAt  = 66;
    static constexpr int       kBadSpotTrack = 17;
    static constexpr size_t    kBadSpotBit   = 20'000;
    static constexpr size_t    kBadSpotCount = 3'000;
    static constexpr double    kMsPerMinute  = 60'000.0;
    static constexpr double    kSpeedRedRpm  = 285.0;
    static constexpr int       kOnePass      = 0;              // the index of 1 in the passes choices


    //  What a run covers. A default-constructed SuiteScope has the suite's
    //  default settings.
    struct SuiteScope
    {
        int                firstTrack   = DriveTestPageModel::kFirstTrack;
        int                lastTrack    = DriveTestPageModel::kLastTrack;
        int                passIndex    = -1;   // -1 leaves the default passes
        std::set<size_t>   realSteps;   // empty for every step
        DriveSuiteKind     kind         = DriveSuiteKind::Full;
        bool               hasAlignment = false;   // the full suite's last step
        std::vector<bool>  swapAnswers;   // the answers to the requests for another disk; Skip after them
    };


    //  Runs the steps in `real` through the suite's steps, and passes the rest
    //  with no work on the Apple.
    class SomeSteps : public IDriveSuiteSteps
    {
    public:
        SomeSteps (IDriveSuiteSteps & inner, const std::set<size_t> & real) : m_inner (inner), m_real (real) {}

        HRESULT  RunStep (size_t index, const DriveSuiteStep & step, DriveSuiteStepResult & outResult) override
        {
            outResult = {};

            return m_real.contains (index) ? m_inner.RunStep (index, step, outResult) : S_OK;
        }

    private:
        IDriveSuiteSteps  & m_inner;
        std::set<size_t>    m_real;
    };


    struct SuiteOutcome
    {
        DriveSuiteRun             run;
        DiagnosticRun             saved;
        std::vector<uint64_t>     startCycles;
        std::vector<uint64_t>     endCycles;
        std::vector<std::string>  swapTexts;                  // each request for another disk
        uint64_t                  totalCycles = 0;
        HRESULT                   hr          = S_OK;
    };


    static constexpr size_t  kCheck   = 0;
    static constexpr size_t  kSpeed   = 1;
    static constexpr size_t  kStepper = 2;
    static constexpr size_t  kVerify0 = 3;


    static void  SetFaults (ProgramRig & rig, const DriveFaultModel & faults)
    {
        Disk2Controller  * controller = rig.machine.GetRefs().diskController;



        Assert::IsNotNull (controller, L"the //c's disk controller");
        controller->SetDriveFaults (0, faults);
    }


    static double  GetMinutes (uint64_t cycles)
    {
        return (double) cycles / CassoLinkHost::kCpuCyclesPerMs / kMsPerMinute;
    }


    //  Runs the suite, or the scope's steps of it, on drive 1 of the rig and
    //  logs the //c's time each step took.
    static void  RunSuite (ProgramRig & rig, const SuiteScope & scope, SuiteOutcome & outcome)
    {
        DriveSuiteRun::WorkFn  work;
        uint64_t               start  = rig.stream->GetCycles();
        size_t                 steps  = 0;
        DriveTestPrompt      * prompt = nullptr;

        std::function<void (int)>  report;



        outcome.run.SetDrive (1, ProgramRig::kSlot, DriveController::Iwm);
        outcome.run.SetRange (scope.firstTrack, scope.lastTrack);
        outcome.run.SetKind (scope.kind);
        outcome.run.SetAlignment (scope.hasAlignment);

        if (scope.passIndex >= 0)
        {
            outcome.run.GetOptions().SelectPassIndex (scope.passIndex);
        }

        outcome.run.Start();

        prompt = outcome.run.GetPrompt();

        steps = outcome.run.GetPlan().size();

        outcome.startCycles.assign (steps, 0);
        outcome.endCycles.assign (steps, 0);

        rig.stream->CloseAfter (start + kRunCycles);

        report = [&] (int)
        {
            std::vector<DriveSuiteRun::StepView>  views = outcome.run.GetSteps();
            uint64_t                              now   = rig.stream->GetCycles();
            DriveTestPrompt::Request              request;



            //  Each confirmation request from the disk check is confirmed, as the user would.
            while (prompt->TryTakeRequest (request))
            {
                bool  isSwap  = request.kind == DriveTestPrompt::Kind::Swap;
                bool  hasMore = outcome.swapTexts.size() < scope.swapAnswers.size();

                if (isSwap)
                {
                    prompt->Answer (hasMore && scope.swapAnswers[outcome.swapTexts.size()]);
                    outcome.swapTexts.push_back (request.text);
                }
                else
                {
                    prompt->Answer (true);
                }
            }

            for (size_t index = 0; index < views.size(); index++)
            {
                bool  isStarted = views[index].state != DriveSuiteStepState::Waiting;
                bool  isEnded   = isStarted && views[index].state != DriveSuiteStepState::Running;



                outcome.startCycles[index] = (isStarted && outcome.startCycles[index] == 0) ? now : outcome.startCycles[index];
                outcome.endCycles[index]   = (isEnded   && outcome.endCycles[index]   == 0) ? now : outcome.endCycles[index];
            }
        };

        if (scope.realSteps.empty())
        {
            work       = outcome.run.GetWork();
            outcome.hr = work (*rig.host, report, []() { return false; });
        }
        else
        {
            RunSomeSteps (rig, scope, outcome, report);
        }

        outcome.totalCycles = rig.stream->GetCycles() - start;

        Assert::IsTrue (outcome.run.Refresh(), L"the suite has ended");
        AssertSucceeded (outcome.hr);

        if (scope.realSteps.empty())
        {
            AssertSucceeded (outcome.run.BuildRun ("2026-12-14T10:00:00Z", outcome.saved));
        }

        LogTimes (scope, outcome);
    }


    static void  RunSomeSteps (ProgramRig & rig, const SuiteScope & scope, SuiteOutcome & outcome, const DriveTestRuns::ReportFn & report)
    {
        DriveSuiteSteps::FeedList  feeds;



        for (size_t index = 0; index < outcome.run.GetPlan().size(); index++)
        {
            feeds.emplace_back (outcome.run.GetFeed (index), [] (DriveSpeedFeed *) {});
        }

        DriveSuiteSteps  steps (*rig.host, 1, outcome.run.GetSettings(), *outcome.run.GetPrompt(), feeds, report, []() { return false; }, KnownDisk());
        SomeSteps        some  (steps, scope.realSteps);

        outcome.hr = outcome.run.RunSteps (some, []() { return false; });
        report (0);
    }


    static void  LogTimes (const SuiteScope & scope, const SuiteOutcome & outcome)
    {
        std::vector<DriveSuiteRun::StepView>  views = outcome.run.GetSteps();



        for (size_t index = 0; index < views.size(); index++)
        {
            double  minutes = (outcome.endCycles[index] > outcome.startCycles[index]) ? GetMinutes (outcome.endCycles[index] - outcome.startCycles[index]) : 0.0;



            Logger::WriteMessage (std::format ("step {} ({}): state {}, {:.2f} min of the //c's time, {}\n", index, TextEncoding::WideToUtf8 (views[index].name),
                                               (int) views[index].state, minutes, TextEncoding::WideToUtf8 (views[index].detailText)).c_str());
        }

        Logger::WriteMessage (std::format ("suite: {:.2f} min of the //c's time over tracks {} to {}, end {}\n",
                                           GetMinutes (outcome.totalCycles), scope.firstTrack, scope.lastTrack, (int) outcome.run.GetEnd()).c_str());
    }


    static DriveSuiteStepState  GetState (const SuiteOutcome & outcome, size_t index)
    {
        return outcome.run.GetSteps()[index].state;
    }


    static std::vector<Byte>  GetTestIds (const DiagnosticRun & run)
    {
        std::vector<Byte>  ids;



        for (const DiagnosticReport & report : run.reports)
        {
            ids.push_back (report.testId);
        }

        return ids;
    }
};
