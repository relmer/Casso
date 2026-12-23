#pragma once

#include "Pch.h"

#include "SavedStateChoice.h"





////////////////////////////////////////////////////////////////////////////////
//
//  AutoStateSave
//
//  What to do with a machine's automatic state at exit or on a switch away
//  from the machine.
//
////////////////////////////////////////////////////////////////////////////////

enum class AutoStateSave
{
    Skip,
    Write,
    PromptFirst,
};





////////////////////////////////////////////////////////////////////////////////
//
//  ResumeCards
//
//  The cards a machine is built with to resume its automatic state: the ones
//  in settings, the ones the state was saved with, or the ones in settings
//  with no resume, when the saved ones can't be built.
//
////////////////////////////////////////////////////////////////////////////////

enum class ResumeCards
{
    Settings,
    Saved,
    Fresh,
};





////////////////////////////////////////////////////////////////////////////////
//
//  AutoStatePolicy
//
//  When a machine's automatic state is resumed, written, or written only
//  after the user chooses Replace in a prompt, its path, and the notice when
//  it does not resume. Pure: the shell supplies the facts and acts on the
//  results.
//
////////////////////////////////////////////////////////////////////////////////

class AutoStatePolicy
{
public:
    static constexpr const wchar_t *  kAutoStateSuffix = L".autosave";

    static bool                   IsEnabled             (bool isSettingOn, bool isTemporary);
    static bool                   ShouldResumeAtStartup (bool isEnabled, bool hasCommandLineMedia, bool hasAutoState);
    static bool                   ShouldResumeOnSwitch  (bool isEnabled, bool isLoadingState, bool hasAutoState);
    static bool                   ShouldOfferBootDisk   (bool hasCommandLineDisk, bool isResumingAutoState);
    static bool                   ShouldDeleteUnresumed (HRESULT resumeResult);
    static bool                   IsRebuild             (const std::wstring & currentMachine, const std::wstring & targetMachine);
    static AutoStateSave          GetSaveAction         (bool isEnabled, bool isCommandLineMediaMachine, bool hasAutoState, SavedStateChoice choice);
    static bool                   ShouldWarnOnSwitch    (bool hasHistory, AutoStateSave action);
    static std::filesystem::path  GetAutoStatePath      (const std::filesystem::path & stateDirectory, const std::wstring & machineName);
    static std::wstring           FormatResumeFailure   (const std::wstring & machineDisplayName, const std::string & errorLabel);
    static ResumeCards            ChooseResumeCards     (const std::string & savedCards, const std::string & settingsCards, bool canBuildSaved);
    static std::wstring           FormatFreshStart      (const std::wstring & machineDisplayName, const std::string & problem);
    static std::wstring           FormatDiskChanged     (const std::wstring & machineDisplayName, const std::wstring & fileName);
};
