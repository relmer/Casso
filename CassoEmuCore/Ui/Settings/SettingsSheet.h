#pragma once

#include "Pch.h"

#include "Ui/Settings/ControllersPageState.h"

#include "SettingsPanelState.h"
#include "SettingsMachineCatalog.h"
#include "SettingsMachineStages.h"
#include "SettingsDisplayCrtBridge.h"
#include "MachineConfigApplyController.h"
#include "SettingsApplyController.h"
#include "SettingsApplyHost.h"
#include "SettingsPreviewController.h"
#include "SettingsCompositor.h"
#include "SettingsDriveAudition.h"
#include "SettingsPreviewScene.h"
#include "SettingsTabSparkle.h"
#include "SettingsThemeCatalog.h"
#include "Ui/Scene/DeskScene.h"
#include "ColorPickerOverlay.h"
#include "GeneralPage.h"
#include "HardwarePage.h"
#include "SlotsPage.h"
#include "DiskPage.h"
#include "ThemePage.h"
#include "DisplayPage.h"
#include "NetworkPage.h"


class UserConfigStore;
struct GlobalUserPrefs;
class ThemeManager;
class EmulatorShell;
class IFileSystem;
class DxuiLabel;
class ControllersPage;
class PrintingPage;
class DiskPage;
class ScreenshotsPage;
class SerialCardPage;
class PortsPage;





////////////////////////////////////////////////////////////////////////////////
//
//  SettingsSheet
//
//  T162: the DxuiPropertySheet-based Settings dialog that replaced the retired
//  bespoke SettingsPanel + SettingsWindow pair. Hosts the four DxuiPropertyPage
//  setting pages (Machine / Disk / Theme / Display) behind the framework's tab
//  strip + (Apply-hidden) OK / Cancel row, shown modeless from IDM_VIEW_SETTINGS
//  (Ctrl+,) so the emulator keeps running and interactive behind it.
//
//  The window is composited: SettingsCompositor is installed as its compose
//  hook (SetComposeHook) to blur + dim the panel and reveal the running
//  emulator through a see-through region while a Display control is being
//  adjusted (#8); when idle the same hook draws the panel sharp + opaque.
//  The cross-cutting commit / revert lives in OnOk / OnCancel (delegating to
//  SettingsApplyController and MachineConfigApplyController, whose ordering
//  is load-bearing).
//
////////////////////////////////////////////////////////////////////////////////

class SettingsSheet : public DxuiPropertySheet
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
    //
    HRESULT OpenModeless (HINSTANCE         hInstance,
                          HWND              ownerHwnd,
                          UserConfigStore & ucs,
                          GlobalUserPrefs & prefs,
                          ThemeManager    & themes,
                          EmulatorShell   & emuShell,
                          IFileSystem     & fs);

    //
    //  Brings the Controllers tab to the front, for Controller settings...
    //  on the menu and the paddle picker.
    //
    void    ShowControllersPage ();
    void    ShowDisplayPage     ();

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
    //  The Controllers page on one controller with the New Profile dialog up,
    //  for New... in a player's profile section.
    //
    void    StartNewControllerProfile (const ControllerUnitKey & unit);

    //
    //  Records the sheet's size in the prefs when the user has resized it
    //  since it opened; false when there was nothing new to record.
    //
    bool    TryStoreResizedSize ();

protected:
    void     OnBuildPages () override;

    //  Commit / revert hooks. OnOk runs the Settings commit (activate the
    //  staged theme, save the Screenshots edits) and then the machine commit
    //  (save deltas, persist CRT, machine switch) and closes; OnCancel rolls
    //  back live-preview edits + an "Apply now" theme. Ordering is
    //  load-bearing -- see OnOk and OnCancel.
    HRESULT  OnOk     () override;
    void     OnCancel () override;

    //  Re-evaluate the "OK", "OK (power cycle)" or "OK (switch machine)" label each dialog tick so it
    //  tracks machine-dropdown + hardware edits (FR-131).
    void     OnDialogTick () override;

    //  Custom text-color picker (list #8). Hosted as the framework's modal
    //  in-content overlay so it floats above the page and grabs all input while
    //  open, preserving the bespoke look (no separate popup HWND). Layout keeps
    //  it centered in the current sheet bounds.
    void     Layout            (const RECT & boundsPx, const DxuiDpiScaler & scaler) override;
    void     Paint             (IDxuiPainter & painter, IDxuiTextRenderer & text, const IDxuiTheme & theme) override;
    bool     HasModalOverlay   () const override;
    void     PaintModalOverlay (IDxuiPainter & painter, IDxuiTextRenderer & text, const IDxuiTheme & theme) override;
    bool     OnOverlayMouse    (const DxuiMouseEvent & ev) override;
    bool     OnOverlayChar     (wchar_t ch) override;
    bool     OnOverlayKey      (WPARAM vk) override;

    //  While an overlay is up the cursor comes from it, not from the page
    //  beneath, so the text fields in the dialogs show the I-beam.
    LPCWSTR  GetCursorForPoint (POINT clientPx) const override;

private:
    friend class SettingsDriveAudition;
    friend class SettingsPreviewScene;
    friend class SettingsTabSparkle;

    //  Set OK to "OK (switch machine)" for a staged machine change, "OK (power
    //  cycle)" for a reset-requiring hardware edit, else "OK".
    void  RefreshOkLabel ();

    //  Set the window title to the picked machine and whether it is running.
    void  RefreshTitle   ();

    //  Show/hide + fill the amber restart-notice caption (list #3 / FR-131).
    void  UpdateRestartNotice ();

    //  Rebuild every page with the picked machine's settings.
    void  RebuildMachinePages ();

    //  Put the machine picked in the Machine tab's dropdown on every tab, or
    //  report that it can't be loaded and select the machine picked before.
    void  OnMachinePicked     (const std::string & machineId);

    //  Follow a switch of the running machine made while the sheet is open,
    //  such as loading a state saved on another machine.
    void  SyncRunningMachine  ();

    //  With an error in a serial connector's options, open its page, move the
    //  focus to the control to correct, and return true.
    bool  TryFocusSerialError ();

    //  Update the tab strip, every machine page, the OK button, and the title
    //  for the picked machine, in one paint.
    void  ShowPickedMachine   ();

    //  The prompt over the sheet while the Controllers page waits for a
    //  control to be pressed.
    void  PaintCapturePrompt  (IDxuiTextRenderer & text, const IDxuiTheme & theme);

    //  A profile dialog from the Controllers page is open over the sheet.
    bool  IsProfileDialogOpen () const;

    //  The players as they stand now on the Controllers page, and the page
    //  brought to the front.
    bool  TrySyncControllersPlayers ();
    void  ActivateControllersPage   ();


    UserConfigStore * m_ucs      = nullptr;
    GlobalUserPrefs * m_prefs    = nullptr;
    ThemeManager    * m_themes   = nullptr;
    EmulatorShell   * m_emuShell = nullptr;
    IFileSystem     * m_fs       = nullptr;

    SettingsPanelState            m_state;
    SettingsMachineCatalog        m_catalog;
    SettingsThemeCatalog          m_themeCatalog;
    SettingsMachineStages         m_stages;
    std::wstring                  m_title;
    SettingsDisplayCrtBridge      m_crt;
    MachineConfigApplyController  m_machineApply;
    SettingsApplyController       m_settingsApply;
    SettingsPreviewController     m_preview;
    ColorPickerOverlay            m_colorPicker;

    // What m_machineApply and m_settingsApply call on the running emulator.
    std::unique_ptr<SettingsApplyHost>  m_applyHost;

    // Live-preview post-process (#8): installed as the window's compose hook.
    // The window is composited (per-pixel alpha) so the inactive path draws
    // the panel sharp + opaque, and an active Display drag blurs + dims the
    // panel and reveals the emulator through the overlap region. Declared
    // before the DxuiWindow base's swap chain via member order is irrelevant
    // (base tears down last); its D3D resources are released in its dtor while
    // the borrowed device is still alive.
    SettingsCompositor        m_compositor;

    // The theme preview's desk scene, drawn from the compose hook.
    SettingsPreviewScene      m_themeScene { *this };

    // Drive the compositor's per-frame transparency state (active flag +
    // emulator-overlap rect + focused-control rect) and invalidate while a
    // Display preview is live so each drag frame recomposes.
    void  UpdatePreviewCompose ();

    // Pin the owner (the emulator main window) directly below this sheet in
    // the z-order when a live preview begins, so the see-through reveal shows
    // the emulator rather than whatever unrelated window the user activated
    // between edits.
    void  RaiseOwnerBehindSheet ();

    // The drive-sound audition behind the (>) buttons.
    SettingsDriveAudition     m_audition { *this };

    // True while a Display control is driving the live-preview blur/reveal, so
    // OnDialogTick keeps recomposing (and stops once a keyboard preview idles
    // out). m_previewFocusId is the kControl* id of the control being edited,
    // so UpdatePreviewCompose can keep it sharp (feathered) over the blur.
    bool                      m_previewActive  = false;
    int                       m_previewFocusId = -1;

    // Amber "Press OK to power cycle" caption in the bottom bar; owned by the child
    // list (CreateChild), raw pointer for layout / text updates. Null pre-Create.
    DxuiLabel               * m_restartNotice = nullptr;

    // The window's size in DIPs, and what it was when the sheet opened or
    // last grew to fit its content. Any other size is one the user chose.
    SIZE  GetSizeDip     () const;
    bool  IsUserResized  () const;
    void  GrowToContent  ();

    SIZE                      m_openedSizeDip = {};

    // Owned by the DxuiPropertySheet child list (CreatePage); raw pointers
    // for wiring only. m_hardwarePage hosts the merged "Machine" tab (machine
    // selector + CPU speed + hardware spec + device tree, GH #84).
    GeneralPage      * m_generalPage     = nullptr;
    HardwarePage     * m_hardwarePage    = nullptr;
    SlotsPage        * m_slotsPage       = nullptr;
    DiskPage         * m_diskPage        = nullptr;
    ThemePage        * m_themePage       = nullptr;
    DisplayPage      * m_displayPage     = nullptr;
    PrintingPage     * m_printingPage    = nullptr;
    SerialCardPage   * m_serialPage      = nullptr;
    PortsPage        * m_portsPage       = nullptr;
    NetworkPage      * m_networkPage     = nullptr;
    ScreenshotsPage  * m_shotsPage       = nullptr;
    ControllersPage  * m_controllersPage = nullptr;

    // What the Controllers page edits. Held by the sheet, beside the other
    // page state, so the apply controller can commit or revert it.
    ControllersPageState      m_controllersState;

    // Registration index of the Disk page, so OnDialogTick can show / hide its
    // tab as the staged Disk ][ controller is toggled (#84 Phase B). -1 until
    // the pages are built.
    int            m_diskPageIndex = -1;

    // Whether the Disk tab last relayouted as visible, so we only recompute the
    // dynamic tab when the controller-present state actually flips.
    bool           m_diskTabVisible = true;

    // The same pair for the Network tab, which follows the Uthernet II.

    // The same pair for the Slots tab, which a machine without slots lacks.
    int            m_slotsPageIndex    = -1;
    bool           m_slotsTabVisible   = true;

    // Refresh the Disk and Slots tabs' presence from the staged hardware
    // config. After a pick of another machine, a tab that appears doesn't
    // sparkle.
    void  UpdateDiskTabVisibility    (bool isPick = false);
    void  UpdateSlotsTabVisibility   (bool isPick = false);

    // Whether the staged hardware had the Super Serial Card turned on at the
    // last tick, so turning it on offers its firmware download.
    bool           m_serialCardOn     = true;

    // A card just put in a slot, whose firmware download is offered on the
    // next tick when the firmware is missing.
    std::string    m_pendingCardDevice;

    void           OfferCardFirmware ();

    void           UpdateSerialTabVisibility (bool isPick = false);

    // The Ports tab, present while the staged machine has built-in
    // serial ports, as the //c does; and the file picker both serial pages
    // use.
    int            m_portsPageIndex  = -1;
    bool           m_portsTabVisible = true;

    void          UpdatePortsTabVisibility (bool isPick = false);
    void          OpenPrinterConnector     (const PrinterConnection & connection);
    bool          BrowseSerialFile         (bool forOutput, std::string & inOutPath);
    bool          IsSerialFirmwareMissing  () const;
    std::wstring  GetSerialFirmwareStatus  () const;

    // The card is turned on only with Apple's firmware installed. Turning it
    // on without the firmware turns it off again and opens the download
    // dialog; the card is turned on when the download succeeds.
    // DownloadSerialFirmware returns true when the firmware was written.
    bool           DownloadSerialFirmware (const std::wstring & intro);

    void           SetSerialCardEnabled   (bool enabled);

    // The shimmer over a tab that turning a card on adds.
    SettingsTabSparkle      m_sparkle { *this };

    // The dialog tick last asked for: the Controllers page's live rate while
    // it is shown, the default otherwise.
    UINT           m_tickMs = kDefaultDialogTickMs;

    void  UpdateTickInterval ();
};
