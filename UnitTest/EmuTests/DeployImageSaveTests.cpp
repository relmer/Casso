#include "Pch.h"

#include "Core/TextEncoding.h"
#include "Debugger/Reverse/IReverseStopTest.h"
#include "EmuTests/RewoundShellRig.h"
#include "Shell/Components/EmulatorUpdaterHost.h"
#include "Shell/Components/ShellUpdater.h"
#include "Shell/CpuManager.h"
#include "Update/UpdateFailure.h"
#include "Update/UpdateResult.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;
using namespace RewoundShellRig;





////////////////////////////////////////////////////////////////////////////////
//
//  DeployImageSaveTests
//
//  An update that is ready to install, over a hard disk or a 3.5-inch disk
//  with a write that isn't in its file. The update goes ahead only when the
//  write gets to a file. The shell has no window, so the updater has no
//  service, and no install starts.
//
////////////////////////////////////////////////////////////////////////////////

TEST_CLASS (DeployImageSaveTests)
{
public:

    TEST_METHOD_CLEANUP (ClearNotifyFunction)
    {
        SetNotifyFunction (nullptr);
    }


    TEST_METHOD (AnUpdateWhoseHardDiskIsNotSavedIsDeclined)          { CheckDeclined (Drive::HardDisk, 0); }
    TEST_METHOD (AnUpdateWhose35InchDiskIsNotSavedIsDeclined)        { CheckDeclined (Drive::Floppy35, 0); }
    TEST_METHOD (AnUpdateWhoseHardDisksPickedFileFailsIsDeclined)    { CheckDeclined (Drive::HardDisk, 1); }
    TEST_METHOD (AnUpdateWhose35InchDisksPickedFileFailsIsDeclined)  { CheckDeclined (Drive::Floppy35, 1); }

    TEST_METHOD (AnUpdateWhoseHardDiskIsSavedToAPickedFileGoesAhead)   { CheckPickedFile (Drive::HardDisk); }
    TEST_METHOD (AnUpdateWhose35InchDiskIsSavedToAPickedFileGoesAhead) { CheckPickedFile (Drive::Floppy35); }

    TEST_METHOD (AnUpdateWhoseHardDiskIsSavedGoesAhead)              { CheckSaved (Drive::HardDisk); }
    TEST_METHOD (AnUpdateWhose35InchDiskIsSavedGoesAhead)            { CheckSaved (Drive::Floppy35); }


    //  The window is closed while the file dialog is open, and a file is picked
    //  after that. The CPU thread is no longer stopped for the install.
    TEST_METHOD (AWindowClosedInTheHardDisksFileDialogDeclinesTheUpdate)     { CheckClosedInDialog (Drive::HardDisk); }
    TEST_METHOD (AWindowClosedInThe35InchDisksFileDialogDeclinesTheUpdate)   { CheckClosedInDialog (Drive::Floppy35); }


    //  A search through history is running when the install starts, and another
    //  one is queued behind it. Neither runs to its end.
    TEST_METHOD (AnUpdateStopsTheSearchesThroughHistory)
    {
        SlowSearch      search;
        DeployRig       deploy    (Drive::HardDisk);
        ShellHistory  & history   = deploy.rig.GetHistory();
        bool            isRunning = false;



        search.history = &history;
        history.SetStopTest (&search);

        //  A keyframe between the two runs, for each search to have a part of
        //  the history to replay.
        deploy.rig.Run (kSearchFrames);
        deploy.rig.Write (kWrittenMark, false);
        deploy.rig.Run (kSearchFrames);

        deploy.onStarted = [&]
        {
            auto  deadline = std::chrono::steady_clock::now() + kDeadline;



            history.PostCommand (ReverseCommand::ReverseContinue);
            history.PostCommand (ReverseCommand::ReverseContinue);

            while (!search.isSearching && std::chrono::steady_clock::now() < deadline)
            {
                std::this_thread::sleep_for (SlowSearch::kPoll);
            }
        };

        isRunning = deploy.RunUpdate();
        history.SetStopTest (nullptr);

        Assert::IsTrue   (search.isSearching,                       L"a search was running");
        Assert::IsFalse  (search.isTimedOut,                        L"and each search was stopped");
        AssertSucceeded  (deploy.host.hrPrepare,                    L"PrepareForDeploy");
        Assert::AreEqual (kWrittenMark, deploy.rig.ReadFile (deploy.rig.GetPath (0)), L"the file has the write");
        Assert::IsTrue   (isRunning,                                L"an install that doesn't start runs the machine again");
        Assert::IsFalse  (deploy.isStopRequested,                   L"and a later search isn't stopped");
    }


    //  A disk inspector window has edits that aren't saved when the install
    //  starts, and the window is closed next. The Save answer posts a command
    //  to the CPU thread, which doesn't run one during an install.
    TEST_METHOD (AnUpdateWithUnsavedInspectorEditsIsDeclined)
    {
        DeployRig  deploy    (Drive::HardDisk);
        bool       isRunning = false;



        deploy.rig.shell->m_inspectorEditsFn = [] { return true; };
        deploy.host.onPrepared               = [&deploy]
        {
            auto  deadline = std::chrono::steady_clock::now() + kServiceLimit;



            deploy.rig.shell->GetCpuManager().PostCommand (IDM_DISK_INSPECTOR_SERVICE);

            while (!deploy.isInspectorServed && std::chrono::steady_clock::now() < deadline)
            {
                std::this_thread::sleep_for (SlowSearch::kPoll);
            }

            deploy.wasServedInTime = deploy.isInspectorServed;
        };

        isRunning = deploy.RunUpdate();

        Assert::IsTrue   (deploy.wasServedInTime,                   L"the save of the edits runs");
        AssertFailed     (deploy.host.hrPrepare,                    L"PrepareForDeploy");
        Assert::IsTrue   (deploy.host.failure == UpdateFailure::InspectorEdits, L"for the edits");
        Assert::IsFalse  (deploy.host.isStopped,                    L"the CPU thread wasn't stopped");
        Assert::AreEqual (1, deploy.host.notifications,             L"one failure on screen");
        Assert::IsTrue   (isRunning,                                L"the machine runs, with the token on the CPU thread");
    }


    //  No edit can be made while the CPU thread is stopped, since it couldn't be
    //  saved.
    TEST_METHOD (AnUpdateDisablesTheInspectorsUntilItEnds)
    {
        DeployRig  deploy     (Drive::HardDisk);
        bool       isEnabled  = true;
        bool       wasEnabled = true;



        deploy.rig.shell->m_inspectorEnableFn = [&isEnabled] (bool isOn) { isEnabled = isOn; };
        deploy.host.onPrepared                = [&]              { wasEnabled = isEnabled; };

        (void) deploy.RunUpdate();

        AssertSucceeded (deploy.host.hrPrepare, L"PrepareForDeploy");
        Assert::IsFalse (wasEnabled,            L"disabled during the install");
        Assert::IsTrue  (isEnabled,             L"and enabled when it doesn't start");
    }


private:

    static constexpr std::chrono::seconds       kDeadline     { 60 };
    static constexpr std::chrono::seconds       kServiceLimit { 60 };
    static constexpr const char               * kPickedPath   = "C:\\Picked\\Picked.img";
    static constexpr int                        kSearchFrames = 2;


    //  A search that waits at an instruction until a stop is requested, for up
    //  to kLimit in all.
    struct SlowSearch : public IReverseStopTest
    {
        static constexpr std::chrono::seconds       kLimit { 60 };
        static constexpr std::chrono::milliseconds  kPoll  { 1 };

        const ShellHistory  * history     = nullptr;
        std::atomic<bool>     isSearching = false;
        std::atomic<bool>     isTimedOut  = false;



        bool ShouldStopBefore (MachineHost &, Word) override
        {
            auto  deadline = std::chrono::steady_clock::now() + kLimit;



            isSearching = true;

            while (!isTimedOut && !history->IsStopRequested())
            {
                std::this_thread::sleep_for (kPoll);
                isTimedOut = std::chrono::steady_clock::now() >= deadline;
            }

            return false;
        }


        bool TakePendingStop() override { return false; }
    };


    //  The shell's host, with a record of the calls about the install.
    struct RecordingHost : public EmulatorUpdaterHost
    {
        EmulatorShell          & shell;
        HRESULT                  hrPrepare     = E_PENDING;
        UpdateFailure            failure       = UpdateFailure::None;
        int                      resumes       = 0;
        int                      notifications = 0;
        bool                     isStopped     = false;
        std::function<void()>    onPrepared;
        std::function<void()>    onResume;



        explicit RecordingHost (EmulatorShell & theShell) : EmulatorUpdaterHost (theShell), shell (theShell) {}


        HRESULT PrepareForDeploy (UpdateFailure & outFailure) override
        {
            hrPrepare = EmulatorUpdaterHost::PrepareForDeploy (outFailure);
            failure   = outFailure;
            isStopped = shell.GetCpuManager().IsHeldForDeploy();

            if (onPrepared)
            {
                onPrepared();
            }

            return hrPrepare;
        }


        void ResumeAfterDeploy() override
        {
            resumes++;
            onResume();
            EmulatorUpdaterHost::ResumeAfterDeploy();
        }


        void ShowNotification (const std::wstring &) override { notifications++; }
    };


    //  A rig whose disk has a write that isn't in its file. The file dialog
    //  returns kPickedPath `picks` times, and is canceled after that.
    struct DeployRig
    {
        //  Ahead of the shell, whose destructor saves the disks too.
        int                        picks             = 0;
        bool                       isRoomAtPick      = false;
        bool                       isClosedAtPick    = false;     // the CPU thread is stopped while the file dialog is open
        bool                       hasTokenAtEnd     = false;     // the window thread has the store's token after the update
        int                        dialogs           = 0;
        bool                       isStopRequested   = false;     // of the history, after the update ends
        std::atomic<bool>          isInspectorServed = false;   // the CPU thread ran the inspector's command
        bool                       wasServedInTime   = false;
        std::vector<std::wstring>  reports;
        Rig                        rig;
        RecordingHost              host              { *rig.shell };
        std::function<void()>      onStarted;       // called with the CPU thread running, ahead of the update



        explicit DeployRig (Drive kind) : rig (kind)
        {
            SetNotifyFunction ([] (const wchar_t *) {});

            rig.shell->SetExitReport ([this] (const std::wstring & text) { reports.push_back (text); });
            rig.shell->SetExitPicker ([this] (const std::string &, std::wstring & outPath)
            {
                bool  isPicked = dialogs < picks;



                dialogs++;

                //  As EmulatorShell::StopCpuThreadAndSaveState.
                if (isClosedAtPick)
                {
                    rig.shell->GetCpuManager().Stop();
                    rig.shell->GetMachine().ClaimDiskOwnership();
                }

                outPath       = isPicked ? TextEncoding::Utf8ToWide (kPickedPath) : std::wstring();
                rig.io.isFull = rig.io.isFull && !(isPicked && isRoomAtPick);
                return isPicked;
            });

            rig.Write (kWrittenMark, false);
        }


        //  The updater's result for a bundle that is ready, while the CPU thread
        //  runs. Nothing moves the machine, so the disk is the same throughout.
        //  True when the CPU thread runs a frame after the update ends, with the
        //  disk store's token on it.
        bool RunUpdate()
        {
            MachineHost         & machine   = rig.shell->GetMachine();
            CpuManager          & cpu       = rig.shell->GetCpuManager();
            std::atomic<bool>     isResumed = false;
            std::promise<bool>    ranAgain;
            std::future<bool>     hasToken  = ranAgain.get_future();
            ShellUpdater          updater   (host);
            UpdateResult          result;
            bool                  isRunning = false;
            HRESULT               hr        = S_OK;



            result.kind        = UpdateResultKind::ReadyToDeploy;
            result.installType = InstallType::Msix;
            host.onResume      = [&isResumed] { isResumed = true; };

            cpu.SetDeployHoldHooks ([&machine] { (void) machine.FinishDiskWrites(); machine.ReleaseDiskOwnership(); },
                                    [&machine] { machine.ClaimDiskOwnership(); });

            machine.ReleaseDiskOwnership();

            hr = cpu.Start ([&machine] { machine.ClaimDiskOwnership(); },
                            [this] (const EmulatorCommand & command)
                            {
                                rig.shell->DispatchCpuCommand (command);
                                isInspectorServed = isInspectorServed || command.id == IDM_DISK_INSPECTOR_SERVICE;
                            },
                            [&]
                            {
                                if (isResumed.exchange (false))
                                {
                                    ranAgain.set_value (machine.GetDiskStore().GetThreadOwnership().IsHeldByCurrentThread());
                                }
                            },
                            [&machine] { machine.ReleaseDiskOwnership(); });
            AssertSucceeded (hr, L"Start");

            if (onStarted)
            {
                onStarted();
            }

            updater.HandleUpdateResult (result);

            hasTokenAtEnd = machine.GetDiskStore().GetThreadOwnership().IsHeldByCurrentThread();

            //  After a close, no CPU thread is left to run a frame.
            isRunning = !isClosedAtPick && hasToken.wait_for (kDeadline) == std::future_status::ready && hasToken.get();

            //  Ahead of Stop, which requests a stop too.
            isStopRequested = rig.GetHistory().IsStopRequested();

            cpu.Stop();
            machine.ClaimDiskOwnership();
            cpu.SetDeployHoldHooks (nullptr, nullptr);

            return isRunning;
        }
    };


    //  No file has room for the disk, and the file dialog is canceled in the end.
    static void CheckDeclined (Drive kind, int picks)
    {
        DeployRig  deploy    (kind);
        bool       isRunning = false;



        deploy.picks         = picks;
        deploy.rig.io.isFull = true;

        isRunning = deploy.RunUpdate();

        Assert::AreEqual (picks + 1, deploy.dialogs,                L"the last file dialog was canceled");
        Assert::IsTrue   (deploy.host.isStopped,                    L"with the CPU thread stopped");
        AssertFailed     (deploy.host.hrPrepare,                    L"PrepareForDeploy");
        Assert::IsTrue   (deploy.host.failure == UpdateFailure::DiskNotSaved, L"for the disk");
        Assert::AreEqual (1, deploy.host.resumes,                   L"one resume");
        Assert::AreEqual (1, deploy.host.notifications,             L"and one failure on screen");
        Assert::IsTrue   (isRunning,                                L"the machine runs again, with the token on the CPU thread");
        Assert::AreEqual ((size_t) (picks + 1), deploy.reports.size());
        Assert::AreEqual (kWrittenMark, deploy.rig.ReadDisk(),      L"the write is in memory");
        Assert::AreEqual (kFirstMark, deploy.rig.ReadFile (deploy.rig.GetPath (0)), L"and in no file");
    }


    static void CheckPickedFile (Drive kind)
    {
        DeployRig  deploy    (kind);
        bool       isRunning = false;



        deploy.picks         = 1;
        deploy.isRoomAtPick  = true;
        deploy.rig.io.isFull = true;

        isRunning = deploy.RunUpdate();

        AssertSucceeded  (deploy.host.hrPrepare,                    L"PrepareForDeploy");
        Assert::AreEqual (1, deploy.dialogs);
        Assert::IsTrue   (deploy.host.isStopped,                    L"the CPU thread is stopped for the install");
        Assert::IsTrue   (deploy.reports.empty());
        Assert::AreEqual (kWrittenMark, deploy.rig.ReadFile (kPickedPath), L"the picked file has the write");
        Assert::AreEqual (kind == Drive::HardDisk ? 1 : 0, deploy.rig.shell->settingsSaves, L"a hard disk's new file is in the machine's settings");
        Assert::IsTrue   (isRunning,                                L"an install that doesn't start runs the machine again");
    }


    //  Stop moves the token off the window thread, ClaimDiskOwnership moves it
    //  back, and Resume releases it after the declined update.
    static void CheckClosedInDialog (Drive kind)
    {
        DeployRig  deploy (kind);



        deploy.picks          = 1;
        deploy.isRoomAtPick   = true;
        deploy.isClosedAtPick = true;
        deploy.rig.io.isFull  = true;

        (void) deploy.RunUpdate();

        Assert::AreEqual (1, deploy.dialogs);
        Assert::AreEqual (kWrittenMark, deploy.rig.ReadFile (kPickedPath), L"the picked file has the write");
        Assert::IsFalse  (deploy.host.isStopped,                    L"no CPU thread is stopped for an install");
        AssertFailed     (deploy.host.hrPrepare,                    L"PrepareForDeploy");
        Assert::IsTrue   (deploy.host.failure == UpdateFailure::MachineNotStopped, L"for the CPU thread");
        Assert::AreEqual (1, deploy.host.resumes,                   L"one resume");
        Assert::IsFalse  (deploy.hasTokenAtEnd,                     L"which released the token");
    }


    static void CheckSaved (Drive kind)
    {
        DeployRig  deploy    (kind);
        bool       isRunning = deploy.RunUpdate();



        AssertSucceeded  (deploy.host.hrPrepare,                    L"PrepareForDeploy");
        Assert::AreEqual (0, deploy.dialogs);
        Assert::IsTrue   (deploy.host.isStopped,                    L"the CPU thread is stopped for the install");
        Assert::IsTrue   (deploy.reports.empty());
        Assert::AreEqual (kWrittenMark, deploy.rig.ReadFile (deploy.rig.GetPath (0)), L"the file has the write");
        Assert::IsTrue   (isRunning,                                L"an install that doesn't start runs the machine again");
    }
};
