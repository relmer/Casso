#include "Pch.h"

#include "SettingsApplyController.h"

#include "ISettingsApplyHost.h"
#include "SettingsSaveNotice.h"

#include "Config/UserConfigStore.h"





////////////////////////////////////////////////////////////////////////////////
//
//  Bind
//
////////////////////////////////////////////////////////////////////////////////

void SettingsApplyController::Bind (
    UserConfigStore    * ucs,
    GlobalUserPrefs    * prefs,
    IFileSystem        * fs,
    ISettingsApplyHost * host)
{
    m_ucs   = ucs;
    m_prefs = prefs;
    m_fs    = fs;
    m_host  = host;

    m_edits.Bind (PrefsWindow::Settings, prefs, ucs);
}





////////////////////////////////////////////////////////////////////////////////
//
//  SavePrefs
//
////////////////////////////////////////////////////////////////////////////////

HRESULT SettingsApplyController::SavePrefs() const
{
    HRESULT  hr = S_OK;



    CBRA (m_fs != nullptr);
    CBRA (m_host != nullptr);

    hr = m_edits.SavePrefs (*m_fs, m_host->GetAssetBaseDir());
    CHR (hr);

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  SnapshotBaselines
//
//  Copies the preferences as they are when the window opens, so Cancel can
//  revert the Screenshots edits. From here until OK, no save writes those
//  edits.
//
////////////////////////////////////////////////////////////////////////////////

void SettingsApplyController::SnapshotBaselines()
{
    m_edits.Begin();

    // FR-132: remember the persisted active theme so a Cancel after an
    // "Apply now" live-apply can restore it. No theme has been live-
    // applied yet at Show time.
    m_baselineTheme    = (m_prefs != nullptr) ? m_prefs->activeTheme : std::string();
    m_themeAppliedLive = false;
}





////////////////////////////////////////////////////////////////////////////////
//
//  HasStagedPicks
//
////////////////////////////////////////////////////////////////////////////////

bool SettingsApplyController::HasStagedPicks() const
{
    return !m_pendingTheme.empty()             ||
           m_pendingCrtMonitor.has_value()     ||
           m_pendingAutoHideDrives.has_value() ||
           m_pendingSwitchBar.has_value()      ||
           m_pendingShortcuts.has_value()      ||
           m_pendingMachineKeys.has_value();
}





////////////////////////////////////////////////////////////////////////////////
//
//  ClearStagedPicks
//
////////////////////////////////////////////////////////////////////////////////

void SettingsApplyController::ClearStagedPicks()
{
    m_pendingTheme.clear();
    m_pendingCrtMonitor.reset();
    m_pendingAutoHideDrives.reset();
    m_pendingSwitchBar.reset();
    m_pendingShortcuts.reset();
    m_pendingMachineKeys.reset();
}





////////////////////////////////////////////////////////////////////////////////
//
//  StagePendingTheme
//
////////////////////////////////////////////////////////////////////////////////

void SettingsApplyController::StagePendingTheme (const std::string & name)
{
    m_pendingTheme = name;
}





////////////////////////////////////////////////////////////////////////////////
//
//  ApplyThemeLive  (FR-132 -- "Apply now")
//
//  Reskins the real chrome to the given theme immediately without
//  persisting, and keeps the pick staged so a subsequent OK persists it.
//  Records that a live apply happened so Cancel restores the baseline
//  theme captured at Show.
//
////////////////////////////////////////////////////////////////////////////////

void SettingsApplyController::ApplyThemeLive (const std::string & name)
{
    HRESULT  hr = S_OK;



    if (m_host == nullptr || name.empty())
    {
        return;
    }

    hr = m_host->ApplyThemeLive (name);

    IGNORE_RETURN_VALUE (hr, S_OK);

    m_pendingTheme     = name;   // OK still persists the chosen theme
    m_themeAppliedLive = true;
}





////////////////////////////////////////////////////////////////////////////////
//
//  CommitApply
//
//  Applies the staged theme and the Theme page's check boxes, then saves
//  them with the Screenshots edits, the shortcuts, and the machine keys. The
//  shortcuts and machine keys take effect only once they are saved.
//
//  A window with unsaved edits to the other preferences has its baseline
//  registered with the store, so the saves here write that window's
//  preferences as they were when it opened.
//
////////////////////////////////////////////////////////////////////////////////

void SettingsApplyController::CommitApply()
{
    HRESULT                                          hrSave         = S_OK;
    HRESULT                                          hrTheme        = S_OK;
    bool                                             hasEdits       = m_edits.HasEdits();
    bool                                             hasStaged      = HasStagedPicks();
    std::map<std::string, std::vector<std::string>>  savedShortcuts;
    MachineKeys                                      savedMachineKeys;



    if (m_host == nullptr || m_prefs == nullptr || m_fs == nullptr)
    {
        return;
    }

    // The Screenshots page was already changing the live prefs, and the
    // store was writing their baseline in every save. From StartSave the
    // saves write the edits, the host's saves below included.
    m_edits.StartSave();

    // Theme apply is idempotent when the staged value matches the active
    // theme, so the typical no-change path costs nothing.
    if (!m_pendingTheme.empty())
    {
        hrTheme = m_host->ApplyAndPersistTheme (m_pendingTheme);
        IGNORE_RETURN_VALUE (hrTheme, S_OK);
    }

    // The theme page's checkboxes are staged like the theme pick. Each setter
    // persists the pref and relays out only when the value differs.
    if (m_pendingCrtMonitor.has_value())
    {
        m_host->SetCrtMonitorEnabled (*m_pendingCrtMonitor);
    }

    if (m_pendingAutoHideDrives.has_value())
    {
        m_host->SetAutoHideDrives (*m_pendingAutoHideDrives);
    }

    if (m_pendingSwitchBar.has_value())
    {
        m_host->SetSwitchBarShown (*m_pendingSwitchBar);
    }

    if (m_pendingShortcuts.has_value())
    {
        savedShortcuts     = m_prefs->shortcuts;
        m_prefs->shortcuts = m_pendingShortcuts->GetOverrides();
    }

    if (m_pendingMachineKeys.has_value())
    {
        savedMachineKeys     = m_prefs->machineKeys;
        m_prefs->machineKeys = *m_pendingMachineKeys;
    }

    // The host saves the theme and each check box with no result for a
    // failed save. This save writes the Screenshots edits, and its result
    // is the one for all of them, since each save writes the whole file.
    if (hasEdits || hasStaged)
    {
        hrSave = SavePrefs();
    }

    // After a save that worked, a Cancel that follows another round of
    // edits reverts to this committed state. After one that failed, the old
    // baseline is what Cancel reverts to.
    m_edits.FinishSave (hrSave);

    // Ahead of the shortcuts, whose accelerators depend on the Apple keys.
    if (m_pendingMachineKeys.has_value() && SUCCEEDED (hrSave))
    {
        m_host->SetMachineKeys (*m_pendingMachineKeys);
    }
    else if (m_pendingMachineKeys.has_value())
    {
        m_prefs->machineKeys = savedMachineKeys;
    }

    if (m_pendingShortcuts.has_value() && SUCCEEDED (hrSave))
    {
        m_host->SetShortcuts (*m_pendingShortcuts);
    }
    else if (m_pendingShortcuts.has_value())
    {
        m_prefs->shortcuts = std::move (savedShortcuts);
    }

    // Posted, because this runs inside the window's OnOk: a modal opened
    // here would run a nested message loop before the window closes.
    if (FAILED (hrSave))
    {
        m_host->PostNotification (SettingsSaveNotice::kpszNotSaved);
    }

    ClearStagedPicks();

    // FR-132: the committed theme becomes the new baseline so a later
    // Cancel (after another "Apply now") reverts to THIS state, and the
    // live-apply flag is cleared now that the pick is persisted.
    m_baselineTheme    = m_prefs->activeTheme;
    m_themeAppliedLive = false;

    IGNORE_RETURN_VALUE (hrSave, S_OK);
}





////////////////////////////////////////////////////////////////////////////////
//
//  Cancel
//
//  Drops the staged picks, rolls back the Screenshots edits, and undoes an
//  "Apply now".
//
////////////////////////////////////////////////////////////////////////////////

void SettingsApplyController::Cancel()
{
    HRESULT  hrTheme = S_OK;



    ClearStagedPicks();
    DiscardUnsavedEdits();

    // FR-132: undo an "Apply now" live theme apply by re-activating the
    // theme that was active at panel open. No persist happened, so this
    // just reskins the chrome back.
    if (m_themeAppliedLive && m_host != nullptr)
    {
        hrTheme = m_host->ApplyThemeLive (m_baselineTheme);
        IGNORE_RETURN_VALUE (hrTheme, S_OK);
    }

    m_themeAppliedLive = false;
}





////////////////////////////////////////////////////////////////////////////////
//
//  EndUnsavedEdits
//
////////////////////////////////////////////////////////////////////////////////

void SettingsApplyController::EndUnsavedEdits()
{
    m_edits.End();
}





////////////////////////////////////////////////////////////////////////////////
//
//  DiscardUnsavedEdits
//
////////////////////////////////////////////////////////////////////////////////

void SettingsApplyController::DiscardUnsavedEdits()
{
    m_edits.Discard();
}
