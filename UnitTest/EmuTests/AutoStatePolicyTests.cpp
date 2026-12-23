#include "Pch.h"

#include "Shell/AutoStatePolicy.h"
#include "Shell/MachineStateFile.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





////////////////////////////////////////////////////////////////////////////////
//
//  AutoStatePolicyTests
//
//  When a machine's automatic state is resumed and written: with the setting
//  on, at startup and on a switch to the machine, and at exit and on a switch
//  away; never with the setting off; a launch with command-line media starts
//  cold and replaces an earlier automatic state only after a prompt.
//
////////////////////////////////////////////////////////////////////////////////

TEST_CLASS (AutoStatePolicyTests)
{
public:

    TEST_METHOD (StartupResumesTheAutomaticStateWhenTheSettingIsOn)
    {
        Assert::IsTrue  (AutoStatePolicy::ShouldResumeAtStartup (true,  false, true),  L"setting on, a state, no command-line media");
        Assert::IsFalse (AutoStatePolicy::ShouldResumeAtStartup (true,  false, false), L"no state to resume");
        Assert::IsFalse (AutoStatePolicy::ShouldResumeAtStartup (false, false, true),  L"setting off");
    }


    TEST_METHOD (ALaunchWithCommandLineMediaStartsCold)
    {
        Assert::IsFalse (AutoStatePolicy::ShouldResumeAtStartup (true, true, true), L"command-line media start cold");
    }

    //  The state at a temporary machine's path is the saved machine's. It isn't
    //  resumed, written or prompted for, whatever the saved state choice.
    TEST_METHOD (ATemporaryMachineLeavesTheAutomaticStateAlone)
    {
        bool  isEnabled = AutoStatePolicy::IsEnabled (true, true);

        Assert::IsTrue  (AutoStatePolicy::IsEnabled (true,  false));
        Assert::IsFalse (AutoStatePolicy::IsEnabled (false, false));
        Assert::IsFalse (isEnabled);

        Assert::IsFalse (AutoStatePolicy::ShouldResumeAtStartup (isEnabled, false, true));

        for (SavedStateChoice choice : { SavedStateChoice::Ask, SavedStateChoice::Keep, SavedStateChoice::Replace })
        {
            Assert::IsTrue (AutoStatePolicy::GetSaveAction (isEnabled, true, true,  choice) == AutoStateSave::Skip);
            Assert::IsTrue (AutoStatePolicy::GetSaveAction (isEnabled, true, false, choice) == AutoStateSave::Skip);
        }
    }


    TEST_METHOD (AResumedStartupSkipsTheBootDiskPicker)
    {
        Assert::IsTrue  (AutoStatePolicy::ShouldOfferBootDisk (false, false), L"cold start, no disk on the command line");
        Assert::IsFalse (AutoStatePolicy::ShouldOfferBootDisk (false, true),  L"the automatic state resumes");
        Assert::IsFalse (AutoStatePolicy::ShouldOfferBootDisk (true,  false), L"a disk on the command line");
    }


    TEST_METHOD (AStateWithoutItsCardsIsDeletedInsteadOfResumed)
    {
        Assert::IsTrue  (AutoStatePolicy::ShouldDeleteUnresumed (MachineStateFile::kOldFormat),   L"saved before the cards were stored");
        Assert::IsFalse (AutoStatePolicy::ShouldDeleteUnresumed (E_FAIL),                       L"a damaged state stays");
        Assert::IsFalse (AutoStatePolicy::ShouldDeleteUnresumed (S_OK),                         L"a resumed state stays");
    }


    TEST_METHOD (ASwitchResumesTheIncomingMachineUnlessAStateIsLoading)
    {
        Assert::IsTrue  (AutoStatePolicy::ShouldResumeOnSwitch (true,  false, true),  L"a switch resumes the machine's state");
        Assert::IsFalse (AutoStatePolicy::ShouldResumeOnSwitch (true,  true,  true),  L"a switch to load a state file does not");
        Assert::IsFalse (AutoStatePolicy::ShouldResumeOnSwitch (true,  false, false), L"no state to resume");
        Assert::IsFalse (AutoStatePolicy::ShouldResumeOnSwitch (false, false, true),  L"setting off");
    }


    //  A switch to the machine already running rebuilds it, as a settings
    //  change that requires a reboot does: the old hardware's state is neither
    //  written nor resumed onto the new.
    TEST_METHOD (ASwitchToTheRunningMachineIsARebuild)
    {
        Assert::IsTrue  (AutoStatePolicy::IsRebuild (L"Apple2e", L"Apple2e"), L"the same machine");
        Assert::IsTrue  (AutoStatePolicy::IsRebuild (L"Apple2e", L"apple2e"), L"in any case");
        Assert::IsFalse (AutoStatePolicy::IsRebuild (L"Apple2e", L"Apple2c"), L"another machine");
        Assert::IsFalse (AutoStatePolicy::IsRebuild (L"",        L"Apple2c"), L"no machine yet");
    }


    TEST_METHOD (TheStateIsWrittenAtExitWhenTheSettingIsOn)
    {
        Assert::IsTrue (AutoStatePolicy::GetSaveAction (true, false, true,  SavedStateChoice::Ask) == AutoStateSave::Write, L"replacing an earlier state");
        Assert::IsTrue (AutoStatePolicy::GetSaveAction (true, false, false, SavedStateChoice::Ask) == AutoStateSave::Write, L"the first state");
    }


    TEST_METHOD (NothingIsWrittenWhenTheSettingIsOff)
    {
        Assert::IsTrue (AutoStatePolicy::GetSaveAction (false, false, true, SavedStateChoice::Ask) == AutoStateSave::Skip, L"an ordinary session");
        Assert::IsTrue (AutoStatePolicy::GetSaveAction (false, true,  true, SavedStateChoice::Ask) == AutoStateSave::Skip, L"a command-line session");
    }


    TEST_METHOD (ACommandLineSessionPromptsBeforeReplacingAnEarlierState)
    {
        Assert::IsTrue (AutoStatePolicy::GetSaveAction (true, true, true,  SavedStateChoice::Ask) == AutoStateSave::PromptFirst, L"an earlier state exists");
        Assert::IsTrue (AutoStatePolicy::GetSaveAction (true, true, false, SavedStateChoice::Ask) == AutoStateSave::Write,       L"no earlier state to protect");
    }


    TEST_METHOD (KeepAndReplaceSkipThePrompt)
    {
        Assert::IsTrue (AutoStatePolicy::GetSaveAction (true,  true,  true,  SavedStateChoice::Keep)    == AutoStateSave::Skip,  L"keep the earlier state");
        Assert::IsTrue (AutoStatePolicy::GetSaveAction (true,  true,  true,  SavedStateChoice::Replace) == AutoStateSave::Write, L"replace the earlier state");
        Assert::IsTrue (AutoStatePolicy::GetSaveAction (true,  true,  false, SavedStateChoice::Keep)    == AutoStateSave::Write, L"no earlier state to keep");
        Assert::IsTrue (AutoStatePolicy::GetSaveAction (true,  false, true,  SavedStateChoice::Keep)    == AutoStateSave::Write, L"a session without command-line media");
        Assert::IsTrue (AutoStatePolicy::GetSaveAction (false, true,  true,  SavedStateChoice::Replace) == AutoStateSave::Skip,  L"the setting is off");
    }


    TEST_METHOD (ASwitchWarnsOnlyWhenHistoryIsNotSaved)
    {
        Assert::IsTrue  (AutoStatePolicy::ShouldWarnOnSwitch (true,  AutoStateSave::Skip),        L"the state isn't saved, so history is lost");
        Assert::IsFalse (AutoStatePolicy::ShouldWarnOnSwitch (true,  AutoStateSave::Write),       L"history is saved with the state");
        Assert::IsFalse (AutoStatePolicy::ShouldWarnOnSwitch (true,  AutoStateSave::PromptFirst), L"the prompt to replace the earlier state follows");
        Assert::IsFalse (AutoStatePolicy::ShouldWarnOnSwitch (false, AutoStateSave::Skip),        L"no history to lose");
    }


    TEST_METHOD (TheAutomaticStateFileUsesTheMachinesName)
    {
        std::filesystem::path  path = AutoStatePolicy::GetAutoStatePath (L"C:\\States", L"Apple2e");



        Assert::AreEqual (std::wstring (L"C:\\States\\Apple2e.autosave.cassostate"), path.wstring());
    }


    TEST_METHOD (ACharacterNotAllowedInAFileNameIsReplaced)
    {
        std::filesystem::path  path = AutoStatePolicy::GetAutoStatePath (L"C:\\States", L"Apple //e: \"test\"");



        Assert::AreEqual (std::wstring (L"C:\\States\\Apple __e_ _test_.autosave.cassostate"), path.wstring());
    }


    TEST_METHOD (AStateThatDoesNotResumeIsDescribedByWhyItFailed)
    {
        Assert::AreEqual (std::wstring (L"Could not resume the Apple //e because its saved state is damaged."),
                          AutoStatePolicy::FormatResumeFailure (L"Apple //e", "damaged state file"));
        Assert::AreEqual (std::wstring (L"Could not resume the Apple //e because its saved state is damaged."),
                          AutoStatePolicy::FormatResumeFailure (L"Apple //e", "not a machine state"));
        Assert::AreEqual (std::wstring (L"Could not resume the Apple //e because its saved state is from a newer version of Casso."),
                          AutoStatePolicy::FormatResumeFailure (L"Apple //e", "newer state format"));
        Assert::AreEqual (std::wstring (L"Could not resume the Apple //c because its saved state is from a machine with different ROM images."),
                          AutoStatePolicy::FormatResumeFailure (L"Apple //c", "different ROM images"));
        Assert::AreEqual (std::wstring (L"Could not resume the Apple //c because its saved state is unreadable."),
                          AutoStatePolicy::FormatResumeFailure (L"Apple //c", "file not read"));
    }


    TEST_METHOD (AStateWithOtherCardsResumesWithTheCardsItWasSavedWith)
    {
        Assert::IsTrue (AutoStatePolicy::ChooseResumeCards ("saved", "settings", true) == ResumeCards::Saved, L"the saved cards");
    }


    TEST_METHOD (AStateWithTheCardsInSettingsResumesWithThem)
    {
        Assert::IsTrue (AutoStatePolicy::ChooseResumeCards ("same", "same", true)  == ResumeCards::Settings, L"the same cards");
        Assert::IsTrue (AutoStatePolicy::ChooseResumeCards ("same", "same", false) == ResumeCards::Settings, L"without building them");
        Assert::IsTrue (AutoStatePolicy::ChooseResumeCards ("",     "settings", true) == ResumeCards::Settings, L"a state whose cards weren't read");
    }


    TEST_METHOD (SavedCardsThatCantBeBuiltStartTheMachineFresh)
    {
        Assert::IsTrue (AutoStatePolicy::ChooseResumeCards ("saved", "settings", false) == ResumeCards::Fresh);
    }


    TEST_METHOD (AFreshStartGivesTheReason)
    {
        Assert::AreEqual (std::wstring (L"The history for the Apple //e couldn't be loaded because the cards it was saved with can't be built. "
                                        L"ROM file not found: Mockingboard.rom"),
                          AutoStatePolicy::FormatFreshStart (L"Apple //e", "ROM file not found: Mockingboard.rom"));
    }


    TEST_METHOD (AChangedHardDiskNoticeHasTheMachineAndTheFile)
    {
        Assert::AreEqual (std::wstring (L"The Apple //e started fresh because \"Work.hdv\" changed after the machine's state was saved."),
                          AutoStatePolicy::FormatDiskChanged (L"Apple //e", L"Work.hdv"));
    }
};





