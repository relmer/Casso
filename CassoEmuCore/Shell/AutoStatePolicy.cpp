#include "Pch.h"

#include "Shell/AutoStatePolicy.h"
#include "Shell/MachineStateFile.h"
#include "Core/TextEncoding.h"





////////////////////////////////////////////////////////////////////////////////
//
//  AutoStatePolicy::IsEnabled
//
//  A temporary machine has no automatic state: the one at its path is the saved
//  machine's, so it isn't resumed, replaced or deleted.
//
////////////////////////////////////////////////////////////////////////////////

bool AutoStatePolicy::IsEnabled (
    bool  isSettingOn,
    bool  isTemporary)
{
    return isSettingOn && !isTemporary;
}





////////////////////////////////////////////////////////////////////////////////
//
//  AutoStatePolicy::ShouldResumeAtStartup
//
//  With the setting on, the machine starts from its automatic state when it
//  has one, except in a launch whose command line mounts a disk or a tape:
//  that launch starts cold with the media on its command line.
//
////////////////////////////////////////////////////////////////////////////////

bool AutoStatePolicy::ShouldResumeAtStartup (
    bool  isEnabled,
    bool  hasCommandLineMedia,
    bool  hasAutoState)
{
    return isEnabled && !hasCommandLineMedia && hasAutoState;
}





////////////////////////////////////////////////////////////////////////////////
//
//  AutoStatePolicy::ShouldOfferBootDisk
//
//  The boot-disk picker appears only for a cold start with no disk on the
//  command line. A resumed machine starts with the disks in its state.
//
////////////////////////////////////////////////////////////////////////////////

bool AutoStatePolicy::ShouldOfferBootDisk (
    bool  hasCommandLineDisk,
    bool  isResumingAutoState)
{
    return !hasCommandLineDisk && !isResumingAutoState;
}





////////////////////////////////////////////////////////////////////////////////
//
//  AutoStatePolicy::ShouldResumeOnSwitch
//
//  A switch to a machine resumes its automatic state, except a switch made
//  to load a state file, whose state replaces the machine's anyway.
//
////////////////////////////////////////////////////////////////////////////////

bool AutoStatePolicy::ShouldResumeOnSwitch (
    bool  isEnabled,
    bool  isLoadingState,
    bool  hasAutoState)
{
    return isEnabled && !isLoadingState && hasAutoState;
}





////////////////////////////////////////////////////////////////////////////////
//
//  AutoStatePolicy::ShouldDeleteUnresumed
//
//  An automatic state in a format older than the oldest that loads is deleted,
//  and the machine starts cold. After any other failure the file stays.
//
////////////////////////////////////////////////////////////////////////////////

bool AutoStatePolicy::ShouldDeleteUnresumed (HRESULT resumeResult)
{
    return resumeResult == MachineStateFile::kOldFormat;
}





////////////////////////////////////////////////////////////////////////////////
//
//  AutoStatePolicy::IsRebuild
//
//  A switch to the machine already running, in any case, rebuilds it, as a
//  settings change that requires a reboot does. Its automatic state is neither
//  written nor resumed, since the state is the old hardware's and the
//  rebuild is a cold boot.
//
////////////////////////////////////////////////////////////////////////////////

bool AutoStatePolicy::IsRebuild (
    const std::wstring  & currentMachine,
    const std::wstring  & targetMachine)
{
    return !currentMachine.empty() && _wcsicmp (currentMachine.c_str(), targetMachine.c_str()) == 0;
}





////////////////////////////////////////////////////////////////////////////////
//
//  AutoStatePolicy::GetSaveAction
//
//  With the setting on, the machine's state is written at exit and on a
//  switch away from it. The machine a command-line launch started with its
//  own media replaces an existing automatic state only after a prompt,
//  since that state is the user's earlier session; with none there, it is
//  written with no prompt. With --saved-state keep the earlier state isn't
//  replaced, and with --saved-state replace it is, with no prompt.
//
////////////////////////////////////////////////////////////////////////////////

AutoStateSave AutoStatePolicy::GetSaveAction (
    bool              isEnabled,
    bool              isCommandLineMediaMachine,
    bool              hasAutoState,
    SavedStateChoice  choice)
{
    AutoStateSave  action = AutoStateSave::Write;



    if (!isEnabled)
    {
        action = AutoStateSave::Skip;
    }
    else if (isCommandLineMediaMachine && hasAutoState && choice == SavedStateChoice::Keep)
    {
        action = AutoStateSave::Skip;
    }
    else if (isCommandLineMediaMachine && hasAutoState && choice == SavedStateChoice::Ask)
    {
        action = AutoStateSave::PromptFirst;
    }

    return action;
}





////////////////////////////////////////////////////////////////////////////////
//
//  AutoStatePolicy::GetAutoStatePath
//
//  <stateDirectory>\<machineName>.autosave.cassostate, with any character
//  Windows does not allow in a file name replaced by an underscore.
//
////////////////////////////////////////////////////////////////////////////////

std::filesystem::path AutoStatePolicy::GetAutoStatePath (
    const std::filesystem::path  & stateDirectory,
    const std::wstring           & machineName)
{
    std::wstring  fileName = MakeFileNameSafe (machineName);



    fileName += kAutoStateSuffix;
    fileName += L'.';
    fileName += MachineStateFile::kExtension;

    return stateDirectory / fileName;
}





////////////////////////////////////////////////////////////////////////////////
//
//  AutoStatePolicy::GetKeptStatePath
//
//  The file an automatic state that didn't load is moved to, which the next
//  exit doesn't replace: the name Save state offers, with the time the state
//  was saved, and a number when that file exists.
//
////////////////////////////////////////////////////////////////////////////////

std::filesystem::path AutoStatePolicy::GetKeptStatePath (
    const std::filesystem::path                                      & stateDirectory,
    const std::wstring                                               & machineName,
    const SYSTEMTIME                                                 & savedAt,
    const std::function<bool (const std::filesystem::path & path)>   & exists)
{
    const std::filesystem::path  name = MachineStateFile::MakeDefaultFileName (MakeFileNameSafe (machineName), savedAt);
    std::filesystem::path        path = stateDirectory / name;



    for (int copy = 2; exists (path); copy++)
    {
        path = stateDirectory / std::format (L"{} ({}){}", name.stem().wstring(), copy, name.extension().wstring());
    }

    return path;
}





////////////////////////////////////////////////////////////////////////////////
//
//  AutoStatePolicy::MakeFileNameSafe
//
////////////////////////////////////////////////////////////////////////////////

std::wstring AutoStatePolicy::MakeFileNameSafe (std::wstring machineName)
{
    constexpr const wchar_t *  kNotInFileNames = L"\\/:*?\"<>|";



    for (wchar_t & ch : machineName)
    {
        if (ch < L' ' || wcschr (kNotInFileNames, ch) != nullptr)
        {
            ch = L'_';
        }
    }

    return machineName;
}





////////////////////////////////////////////////////////////////////////////////
//
//  AutoStatePolicy::IsDamaged
//
//  Whether a state failed to load because of its file's contents, such as a
//  hash that doesn't match, so no version of Casso can load it.
//
////////////////////////////////////////////////////////////////////////////////

bool AutoStatePolicy::IsDamaged (const std::string & errorLabel)
{
    return errorLabel == "damaged state file" || errorLabel == "not a machine state" || errorLabel == "damaged disk in state";
}





////////////////////////////////////////////////////////////////////////////////
//
//  AutoStatePolicy::FormatResumeFailure
//
//  The notice for an automatic state that did not resume, from the machine's
//  display name, the MachineStateError label, and the file the state was moved
//  to, empty when it wasn't.
//
////////////////////////////////////////////////////////////////////////////////

std::wstring AutoStatePolicy::FormatResumeFailure (
    const std::wstring  & machineDisplayName,
    const std::string   & errorLabel,
    const std::wstring  & keptName)
{
    const wchar_t  * reason = nullptr;



    if (IsDamaged (errorLabel))
    {
        reason = L"damaged";
    }
    else if (errorLabel == "newer state format")
    {
        reason = L"from a newer version of Casso";
    }
    else if (errorLabel == "different ROM images")
    {
        reason = L"from a machine with different ROM images";
    }
    else if (errorLabel == "different machine")
    {
        reason = L"from a different kind of machine";
    }
    else if (errorLabel == "file not read")
    {
        reason = L"unreadable";
    }

    if (reason == nullptr)
    {
        return std::format (L"Could not resume the {} from its saved state.{}", machineDisplayName, FormatKept (keptName));
    }

    return std::format (L"Could not resume the {} because its saved state is {}.{}", machineDisplayName, reason, FormatKept (keptName));
}





////////////////////////////////////////////////////////////////////////////////
//
//  AutoStatePolicy::FormatKept
//
////////////////////////////////////////////////////////////////////////////////

std::wstring AutoStatePolicy::FormatKept (const std::wstring & keptName)
{
    return keptName.empty() ? std::wstring() : std::format (L" The state was kept as \"{}\".", keptName);
}





////////////////////////////////////////////////////////////////////////////////
//
//  AutoStatePolicy::FormatDamagedQuestion
//
////////////////////////////////////////////////////////////////////////////////

std::wstring AutoStatePolicy::FormatDamagedQuestion (
    const std::wstring  & machineDisplayName,
    const std::wstring  & keptName)
{
    return std::format (L"The saved state for the {} is damaged and can't be loaded. Do you want to delete it? If you keep it, its file is \"{}\".", machineDisplayName, keptName);
}





////////////////////////////////////////////////////////////////////////////////
//
//  AutoStatePolicy::ChooseResumeCards
//
//  A state saved with other cards resumes on the cards it was saved with, and
//  settings don't change. Empty saved cards are a state that couldn't be
//  read, which then fails to resume as any other would.
//
////////////////////////////////////////////////////////////////////////////////

ResumeCards AutoStatePolicy::ChooseResumeCards (
    const std::string  & savedCards,
    const std::string  & settingsCards,
    bool                 canBuildSaved)
{
    ResumeCards  choice = ResumeCards::Settings;



    if (!savedCards.empty() && savedCards != settingsCards)
    {
        choice = canBuildSaved ? ResumeCards::Saved : ResumeCards::Fresh;
    }

    return choice;
}





////////////////////////////////////////////////////////////////////////////////
//
//  AutoStatePolicy::FormatFreshStart
//
//  The notice for a machine that started fresh because its automatic state's
//  cards can't be built, with the reason from the config loader.
//
////////////////////////////////////////////////////////////////////////////////

std::wstring AutoStatePolicy::FormatFreshStart (
    const std::wstring  & machineDisplayName,
    const std::string   & problem,
    const std::wstring  & keptName)
{
    return std::format (L"The history for the {} couldn't be loaded because the cards it was saved with can't be built. {}{}",
                        machineDisplayName,
                        TextEncoding::NarrowToWide (problem),
                        FormatKept (keptName));
}





