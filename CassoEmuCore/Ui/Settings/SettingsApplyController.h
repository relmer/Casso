#pragma once

#include "Pch.h"

#include "Config/GlobalUserPrefs.h"
#include "PendingPrefsEdits.h"
#include "Shell/Input/MachineKeys.h"
#include "Shell/Input/ShortcutSet.h"



class UserConfigStore;
class IFileSystem;
class ISettingsApplyHost;





////////////////////////////////////////////////////////////////////////////////
//
//  SettingsApplyController
//
//  OK and Cancel for the Settings window: the staged theme, "Apply now", the
//  Theme page's check boxes, and the Screenshots edits, which take effect
//  ahead of OK. Nothing here can reset, power cycle, or switch the machine;
//  ISettingsApplyHost has no call for it.
//
//  Construct empty, then Bind once the window's dependencies exist. The
//  window stages the user's picks with the Stage functions.
//
////////////////////////////////////////////////////////////////////////////////

class SettingsApplyController
{
public:
    void  Bind (UserConfigStore    * ucs,
                GlobalUserPrefs    * prefs,
                IFileSystem        * fs,
                ISettingsApplyHost * host);

    void  SnapshotBaselines   ();
    void  StagePendingTheme   (const std::string & name);
    void  StageCrtMonitor     (bool enabled) { m_pendingCrtMonitor     = enabled; }
    void  StageAutoHideDrives (bool enabled) { m_pendingAutoHideDrives = enabled; }
    void  StageSwitchBar      (bool shown)   { m_pendingSwitchBar      = shown; }
    void  StageShortcuts      (const ShortcutSet & shortcuts) { m_pendingShortcuts = shortcuts; }
    void  StageMachineKeys    (const MachineKeys & keys) { m_pendingMachineKeys = keys; }

    // FR-132: apply the given theme LIVE to the real chrome now, without
    // closing the panel and without persisting. Keeps the pick staged so
    // OK still persists it; a follow-up Cancel re-activates the baseline
    // theme captured at panel open.
    void  ApplyThemeLive      (const std::string & name);

    // Applies and saves the staged theme, check boxes, shortcuts, and machine
    // keys, and saves the Screenshots edits. After a failed save, the
    // "Settings not saved" notification is posted and the shortcuts and
    // machine keys are not applied.
    void  CommitApply         ();
    void  Cancel              ();

    // For a window that closes after CommitApply: the preferences stay as
    // they are, and later saves write them.
    void  EndUnsavedEdits     ();

    // For a window destroyed without OK or Cancel: its unsaved preference
    // edits are undone, as Cancel undoes them.
    void  DiscardUnsavedEdits ();


private:
    bool     HasStagedPicks   () const;
    void     ClearStagedPicks ();
    HRESULT  SavePrefs        () const;

    UserConfigStore        * m_ucs   = nullptr;
    GlobalUserPrefs        * m_prefs = nullptr;
    IFileSystem            * m_fs    = nullptr;
    ISettingsApplyHost     * m_host  = nullptr;

    // Staged user picks. Live writes occur on commit; cancel just
    // clears these without touching the running theme.
    std::string                 m_pendingTheme;
    std::optional<bool>         m_pendingCrtMonitor;
    std::optional<bool>         m_pendingAutoHideDrives;
    std::optional<bool>         m_pendingSwitchBar;
    std::optional<ShortcutSet>  m_pendingShortcuts;
    std::optional<MachineKeys>  m_pendingMachineKeys;

    // FR-132: theme baseline captured at Show (the persisted active
    // theme id) plus a flag tracking whether "Apply now" live-applied a
    // theme, so Cancel knows to re-activate the baseline.
    std::string  m_baselineTheme;
    bool         m_themeAppliedLive = false;

    // The preference edits that take effect ahead of OK: the screenshot
    // fields. Cancel reverts them, and CommitApply saves them.
    PendingPrefsEdits  m_edits;
};
