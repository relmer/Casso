#pragma once

#include "Pch.h"

#include "IPreviewSceneHost.h"
#include "KeyboardPageState.h"
#include "SettingsApplyController.h"
#include "SettingsApplyHost.h"
#include "SettingsCompositor.h"
#include "SettingsPreviewScene.h"
#include "SettingsSheetFit.h"
#include "SettingsTab.h"
#include "SettingsThemeCatalog.h"
#include "Seams/Win32KeyboardLayoutInfo.h"


class EmulatorShell;
class GeneralPage;
class IFileSystem;
class KeyboardPage;
class ScreenshotsPage;
class ThemeManager;
class ThemePage;
class UserConfigStore;
struct GlobalUserPrefs;





////////////////////////////////////////////////////////////////////////////////
//
//  SettingsSheet
//
//  The Settings window: the settings that don't depend on the machine, on the
//  General, Theme, Screenshots, and Keyboard tabs. The machine's are in
//  MachineConfigSheet. IDM_VIEW_SETTINGS (Ctrl+,) opens it modeless, so
//  the emulator runs and is interactive behind it.
//
//  The window is composited, because the theme preview's desk scene is drawn
//  from its compose hook, after the pages. OnOk and OnCancel delegate to
//  SettingsApplyController.
//
////////////////////////////////////////////////////////////////////////////////

class SettingsSheet : public DxuiPropertySheet,
                      private IPreviewSceneHost
{
public:
    SettingsSheet  () = default;
    ~SettingsSheet () override;   // detaches the compose hook before teardown

    //
    //  Wire dependencies, create the window (which builds + populates the
    //  pages), and show it MODELESS (FR-041): the emulator keeps running and
    //  interactive behind the sheet. Returns as soon as the window is shown,
    //  NOT when it closes -- the caller owns the SettingsSheet (heap) and
    //  destroys it from the close callback (SetOnDialogEnd). The host message
    //  loop must call ProcessDialogMessage each iteration to drive it.
    //  besideHwnd is the Machine configuration window when it is open, which
    //  this window opens beside.
    //
    HRESULT OpenModeless (HINSTANCE         hInstance,
                          HWND              ownerHwnd,
                          HWND              besideHwnd,
                          UserConfigStore & ucs,
                          GlobalUserPrefs & prefs,
                          ThemeManager    & themes,
                          EmulatorShell   & emuShell,
                          IFileSystem     & fs);

    //
    //  Brings a tab to the front for a command that is for that tab.
    //
    void    SelectTab (SettingsTab tab);

    //
    //  Re-reads the update check time and the skipped release into the
    //  General page, after a check finishes or the skip changes.
    //
    void    RefreshUpdateStatus ();

    //
    //  Re-reads the download offers into the General page's checkboxes.
    //
    void    RefreshDownloadOffers ();

    //
    //  Records the sheet's size in the prefs when the user has resized it
    //  since it opened; false when there was nothing new to record.
    //
    bool    TryStoreResizedSize ();

protected:
    void     OnBuildPages () override;

    //  OnOk activates the staged theme and shortcuts and saves the Screenshots
    //  edits, then the sheet closes. OnCancel undoes them, with an "Apply now" theme.
    HRESULT  OnOk         () override;
    void     OnCancel     () override;

    void     OnDialogTick () override;

    //  The Keyboard page's shortcuts are in the characters of the new layout.
    DxuiMessageResult  OnInputLanguageChange () override;

    //  The Theme page fits any room, so it doesn't have a content height. The
    //  largest height is at least the design height. Otherwise the other
    //  pages' content would limit the theme preview's size.
    bool     TryGetMaxClientSizePx (SIZE & outSizePx) const override;

private:
    //  IPreviewSceneHost
    ThemePage      *  GetPreviewPage       () const override { return m_themePage; }
    EmulatorShell  *  GetPreviewShell      () const override { return m_emuShell; }
    DxuiHwndSource *  GetPreviewSource     () const override { return GetPopupHost(); }

    std::optional<RECT>  GetPreviewViewportPx () const override;

    //  Fill each page from the prefs and connect its controls.
    void     WireGeneralPage     (GlobalUserPrefs & prefs);
    void     WireThemePage       (GlobalUserPrefs & prefs);
    void     WireThemePreview    ();
    void     WireScreenshotsPage (GlobalUserPrefs & prefs);
    void     WireKeyboardPage    ();

    //  The Keyboard page's machine keys and the Theme preview, for the machine
    //  running now. Called again after a switch while the window is open.
    void     SyncRunningMachine  ();

    GlobalUserPrefs  * m_prefs    = nullptr;
    EmulatorShell    * m_emuShell = nullptr;

    SettingsThemeCatalog                m_themeCatalog;
    SettingsApplyController             m_settingsApply;

    // What m_settingsApply calls on the running emulator.
    std::unique_ptr<SettingsApplyHost>  m_applyHost;

    // Copies the painted pages to the back buffer, ahead of the theme
    // preview's desk scene. It never blurs or reveals here.
    SettingsCompositor                  m_compositor;
    SettingsPreviewScene                m_themeScene { *this };

    // The window's size: fitted to the pages, grown with them, and stored
    // when the user has resized it.
    SettingsSheetFit                    m_fit { *this, PrefsWindow::Settings };

    // The Keyboard page's staged shortcuts and machine keys.
    Win32KeyboardLayoutInfo             m_keyboardLayout;
    KeyboardPageState                   m_keyboardState { m_keyboardLayout };

    // Owned by the DxuiPropertySheet child list (CreatePage); raw pointers
    // for wiring only.
    // The machine the Theme preview was last painted for.
    std::wstring       m_runningMachine;

    GeneralPage      * m_generalPage  = nullptr;
    ThemePage        * m_themePage    = nullptr;
    ScreenshotsPage  * m_shotsPage    = nullptr;
    KeyboardPage     * m_keyboardPage = nullptr;
};
