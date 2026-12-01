#pragma once

#include "Pch.h"

#include "Ui/Settings/ControllersPage.h"
#include "Ui/Settings/ControllersPageState.h"

#include "SettingsPanelState.h"
#include "SettingsMachineCatalog.h"
#include "SettingsDisplayCrtBridge.h"
#include "SettingsApplyController.h"
#include "SettingsPreviewController.h"
#include "SettingsCompositor.h"
#include "Ui/Scene/DeskScene.h"
#include "ColorPickerOverlay.h"
#include "GeneralPage.h"
#include "HardwarePage.h"
#include "SlotsPage.h"
#include "DiskPortPage.h"
#include "DiskPage.h"
#include "ThemePage.h"
#include "DisplayPage.h"
#include "NetworkPage.h"
#include "PrintingPage.h"
#include "ScreenshotsPage.h"


class UserConfigStore;
struct GlobalUserPrefs;
class ThemeManager;
class EmulatorShell;
class IFileSystem;
class DxuiLabel;
class SerialCardPage;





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
//  SettingsApplyController, whose ordering is load-bearing).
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

    //  Commit / revert hooks. OnOk runs the apply controller's full commit
    //  pipeline (save deltas, persist CRT, activate staged theme, machine
    //  switch) and closes; OnCancel rolls back live-preview edits + an
    //  "Apply now" theme. Ordering is load-bearing -- see SettingsApplyController.
    HRESULT  OnOk     () override;
    void     OnCancel () override;

    //  Re-evaluate the "OK" / "OK (reboot)" label each dialog tick so it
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
    //  Set OK to "OK (reboot)" when committing would power-cycle the machine
    //  (staged machine change or a reset-requiring hardware edit), else "OK".
    void  RefreshOkLabel ();

    //  Show/hide + fill the amber restart-notice caption (list #3 / FR-131).
    void  UpdateRestartNotice ();

    //  The prompt over the sheet while the Controllers page waits for a
    //  control to be pressed.
    void  PaintCapturePrompt  (IDxuiTextRenderer & text, const IDxuiTheme & theme);

    //  A profile dialog from the Controllers page is open over the sheet.
    bool  IsProfileDialogOpen () const;

    //  The players as they stand now on the Controllers page, and the page
    //  brought to the front.
    bool  TrySyncControllersPlayers ();
    void  ActivateControllersPage   ();

    // Drive-sound audition for the Machine page's play (>) buttons. Ported
    // verbatim from SettingsPanel: push the current volumes / pan / mechanism
    // to the engine and post the one-shot test command. Self-contained (needs
    // only the emulator shell + staged prefs); the cancel-revert bookkeeping
    // lands with the commit controller in a later slice.
    void  AuditionDriveSound    (int drive, int kind, bool centered);
    void  PushDriveAudioToEngine (float motor, float head, float door,
                                  float pan0, float pan1,
                                  const std::string & mechanism);

    // Snapshot the as-opened drive-audio values (call at Show) and, on Cancel,
    // undo a play-button audition that pushed dialed values live to the engine.
    // A play (>) audition pushes staged volumes / pan / mechanism straight to
    // the engine mixer for preview; without this the mixer would keep those
    // auditioned values after Cancel even though nothing was persisted.
    void  SnapshotDriveAudioBaseline ();
    void  RevertDriveAuditionIfDirty ();

    UserConfigStore * m_ucs      = nullptr;
    GlobalUserPrefs * m_prefs    = nullptr;
    ThemeManager    * m_themes   = nullptr;
    EmulatorShell   * m_emuShell = nullptr;
    IFileSystem     * m_fs       = nullptr;

    SettingsPanelState        m_state;
    SettingsMachineCatalog    m_catalog;
    SettingsDisplayCrtBridge  m_crt;
    SettingsApplyController   m_apply;
    SettingsPreviewController m_preview;
    ColorPickerOverlay        m_colorPicker;

    // Live-preview post-process (#8): installed as the window's compose hook.
    // The window is composited (per-pixel alpha) so the inactive path draws
    // the panel sharp + opaque, and an active Display drag blurs + dims the
    // panel and reveals the emulator through the overlap region. Declared
    // before the DxuiWindow base's swap chain via member order is irrelevant
    // (base tears down last); its D3D resources are released in its dtor while
    // the borrowed device is still alive.
    SettingsCompositor        m_compositor;

    // The theme preview's own desk scene. It cannot borrow the shell's: that
    // one lives on the EMULATOR window's device, and this sheet is a separate
    // window with a device of its own. So the models load a second time here,
    // which is cheap (a few thousand triangles) next to showing the user a
    // presentation the app no longer uses.
    //
    // Drawn from inside the compose hook rather than an after-paint hook,
    // because a window that composes never runs the after-paint hook at all
    // -- the compose hook owns the back buffer. Right after Compose is
    // exactly where the finished 2D frame is sitting on it.
    DeskScene                 m_previewScene;
    bool                      m_previewSceneReady   = false;
    bool                      m_previewSceneTried   = false;
    bool                      m_previewSceneIsC     = false;

    void     RenderThemePreviewScene (ID3D11RenderTargetView * rtv, int widthPx, int heightPx);
    HRESULT  LoadPreviewSceneModels  ();

    // Drive the compositor's per-frame transparency state (active flag +
    // emulator-overlap rect + focused-control rect) and invalidate while a
    // Display preview is live so each drag frame recomposes.
    void  UpdatePreviewCompose ();

    // Pin the owner (the emulator main window) directly below this sheet in
    // the z-order when a live preview begins, so the see-through reveal shows
    // the emulator rather than whatever unrelated window the user activated
    // between edits.
    void  RaiseOwnerBehindSheet ();

    // Last mechanism pushed to the engine, so PushDriveAudioToEngine skips a
    // redundant WAV reload when it hasn't changed.
    std::string               m_lastAuditionMechanism;

    // Drive-audio engine state as the dialog opened + whether a play-button
    // audition has since pushed dialed values live, so OnCancel can restore the
    // mixer to the baseline (SnapshotDriveAudioBaseline / RevertDriveAuditionIfDirty).
    bool                      m_driveAuditionDirty    = false;
    float                     m_baselineDriveMotorVol = 0.0f;
    float                     m_baselineDriveHeadVol  = 0.0f;
    float                     m_baselineDriveDoorVol  = 0.0f;
    float                     m_baselineDriveOnePan   = 0.0f;
    float                     m_baselineDriveTwoPan   = 0.0f;
    std::string               m_baselineMechanism;

    // True while a Display control is driving the live-preview blur/reveal, so
    // OnDialogTick keeps recomposing (and stops once a keyboard preview idles
    // out). m_previewFocusId is the kControl* id of the control being edited,
    // so UpdatePreviewCompose can keep it sharp (feathered) over the blur.
    bool                      m_previewActive  = false;
    int                       m_previewFocusId = -1;

    // Amber "press OK to reboot" caption in the bottom bar; owned by the child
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
    DiskPortPage     * m_diskPortPage    = nullptr;
    DiskPage         * m_diskPage        = nullptr;
    ThemePage        * m_themePage       = nullptr;
    DisplayPage      * m_displayPage     = nullptr;
    PrintingPage     * m_printingPage    = nullptr;
    SerialCardPage   * m_serialPage      = nullptr;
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

    // The same pair for the Disk port tab, which only a //c or //c Plus has.
    int            m_diskPortPageIndex  = -1;
    bool           m_diskPortTabVisible = true;

    // Refresh the Disk and Network tabs' presence from the staged hardware
    // config.
    void  UpdateDiskTabVisibility    ();
    void  UpdateSlotsTabVisibility   ();

    // Whether the staged hardware had the Super Serial Card turned on at the
    // last tick, so turning it on offers its firmware download.
    bool           m_serialCardOn     = true;

    // A cross-tab change's notice, for a message box on the next tick.
    std::wstring   m_pendingNotice;

    // A card just put in a slot, whose firmware download is offered on the
    // next tick when the firmware is missing.
    std::string    m_pendingCardDevice;

    void           OfferCardFirmware ();

    void           UpdateSerialTabVisibility ();
    bool           IsSerialFirmwareMissing   () const;
    std::wstring   GetSerialFirmwareStatus   () const;

    // The card is turned on only with Apple's firmware installed. Turning it
    // on without the firmware turns it off again and opens the download
    // dialog; the card is turned on when the download succeeds.
    // DownloadSerialFirmware returns true when the firmware was written.
    bool           DownloadSerialFirmware (const std::wstring & intro);

    // Displays `notice`, a change one tab made to another's settings, on the
    // next tick, and syncs the connector tabs to it.
    void           ReportCrossTabChange   (const std::wstring & notice);
    void           ShowPendingNotice      ();
    void           SetSerialCardEnabled   (bool enabled);

    // A tab appearing among the others is easy to miss, so when turning a
    // card on adds its tab, StartTabSparkle makes the tab's label shimmer as
    // the update indicator's text does, one sweep every kSparklePeriodMs,
    // until the tab is opened or hidden again. Not with animations turned
    // off. Keyed by page index; any number of tabs can sparkle at once.
    static constexpr UINT     kSparkleTickMs   = 16;
    static constexpr int64_t  kSparklePeriodMs = 5000;

    static_assert (DxuiShimmer::kSweepMs < kSparklePeriodMs, "a sweep ends before the next starts");

    std::map<int, int64_t>  m_tabSparkleStartMs;
    DxuiSweepGlints         m_tabSparkleGlints = DxuiShimmer::MakeEvenSweepGlints();

    void                  StartTabSparkle       (int pageIndex);
    std::optional<float>  GetTabSparkleProgress (int pageIndex) const;
    bool                  IsAnyTabSweeping      () const;
    void                  UpdateTabSparkles     ();
    void                  PaintTabSparkle       (IDxuiTextRenderer & text, int pageIndex, float progress);

    // The dialog tick last asked for: the Controllers page's live rate while
    // it is shown, the default otherwise.
    UINT           m_tickMs = kDefaultDialogTickMs;

    void  UpdateTickInterval ();
};
