#pragma once

#include "Pch.h"

#include "Controllers/InputModeRules.h"
#include "Controllers/ControllerProfileStore.h"
#include "Core/TextEncoding.h"
#include "InputMonoGlyphs.h"
#include "Ui/UiCommandTypes.h"



class IKeyboardLayoutInfo;
enum class Apple2EmulationLanguage;
class PrinterStatusLed;
class ShortcutSet;
class VolumeFlyout;
struct ToolbarRow;





enum class MainMenuId
{
    File    = 0,
    Edit    = 1,
    Machine = 2,
    Disk    = 3,
    View    = 4,
    Debug   = 5,
    Help    = 6,
};


// One row of the menu placement table: which title a command sits under,
// and how it reads there. `commandId == 0` is a separator. A command with
// `isInDriveMenu` is a row of its drive's menu, which is a submenu of the
// Storage menu, rather than a row of the Storage menu itself.
struct EmulatorMenuEntry
{
    WORD            commandId;
    MainMenuId      menu;
    const wchar_t * label;
    bool            checkable     = false;
    bool            isInDriveMenu = false;
};


// One drive's submenu of the Storage menu: the drive's title, and the commands
// for that drive alone.
struct StorageDriveMenu
{
    std::wstring                    title;
    std::vector<DxuiPopupMenuItem>  rows;
};





////////////////////////////////////////////////////////////////////////////////
//
//  EmulatorCommands
//
//  Every emulator action declared once. One DxuiCommand per IDM_* on the menu
//  bar, the toolbar or the status bar, plus the status cells that are
//  not commands of the menu's (the machine, speed, controller, theme,
//  monitor-color and zoom pickers, the volume flyout and the mouse toggle),
//  with dispatch, checked, enabled and label bound to the shell through sinks
//  set at startup. Beside the commands sit three placement tables: menu title
//  to item list, the toolbar's actions, and the status bar's cells.
//
//  A command shown on both surfaces has one declaration: the menu reads its
//  mnemonic label and shortcut, the toolbar its short label, glyph and
//  tip. What changes with state -- the fullscreen verb, the mute verb, the
//  machine a reset acts on, the printer card's presence -- is written onto
//  the command by the setters here, so both surfaces read the same word.
//
////////////////////////////////////////////////////////////////////////////////

class EmulatorCommands
{
public:
    using DispatchFn = std::function<void (WORD commandId)>;
    using CheckFn    = std::function<bool (WORD commandId)>;
    using LabelFn    = std::function<std::wstring (WORD commandId)>;

    // Raised when the user picks an entry in a player's submenu.
    using PlayerPickedFn = std::function<void (size_t player, const PlayerEntry & entry)>;

    // Raised when the user picks a mode in a player's submenu.
    using PlayerModeFn = std::function<void (size_t player, PlayerMode mode)>;

    // Raised when the user picks a profile for one controller. Empty for the
    // mode's built-in profile.
    using ProfilePickedFn = std::function<void (const ControllerUnitKey & unit, const std::string & profileName)>;

    // Raised by New... in a profile section, for the controller the section
    // is under.
    using NewProfileFn = std::function<void (const ControllerUnitKey & unit)>;

    // Ids for the bar entries that are not menu commands. Menu command ids
    // start at 40001, so nothing collides.
    static constexpr int  kIdTheme     = 1;
    static constexpr int  kIdColor     = 2;
    static constexpr int  kIdVolume    = 3;
    static constexpr int  kIdPaddle    = 5;
    static constexpr int  kIdMouse     = 6;
    static constexpr int  kIdMachine   = 7;
    static constexpr int  kIdSpeed     = 8;
    static constexpr int  kIdZoom      = 9;
    static constexpr int  kIdEmulation = 10;

    static constexpr int  kMenuCount = 7;

    // The bars' metrics, in DIPs.
    static constexpr int    kToolbarBandDp      = 32;
    static constexpr int    kTightGroupGapDp    = 8;
    static constexpr int    kStatusBandDp       = kToolbarBandDp;
    static constexpr int    kStatusGroupGapDp   = 4;
    static constexpr int    kStatusBarPadDp     = 4;
    static constexpr int    kDefaultZoomPercent = 100;

    EmulatorCommands ();

    // A multiple of a CPU's clock in whole MHz, as the speed picker and the
    // Machine page show it.
    static std::wstring  FormatMhz (uint32_t clockHz, uint32_t multiple);

    // The menu placement table and its helpers, for the parity test and the
    // generated parity document.
    static std::span<const EmulatorMenuEntry>  GetMenuEntries     ();
    static const wchar_t                    *  GetMenuName        (MainMenuId menu);
    static bool                                IsSeparator        (const EmulatorMenuEntry & entry);
    static std::string                         EmitParityMarkdown ();

    // The Storage menu's second-drive row, which the live label query shows.
    static std::wstring  GetDrive2Label (bool isExternal, bool isAttached);

    // The labels of the View menu's floppy, hard disk and recorder place
    // rows, returned by the live label query.
    static std::wstring  GetDrivePlaceLabel      (bool isHardDisk, bool isOnDesk);
    static std::wstring  GetRecorderPlaceLabel   (bool isOnDesk);
    static std::wstring  GetFloppyPairPlaceLabel (bool isBeside);

    // Shell sinks. Read live by every command's functors, so they can be
    // set or replaced at any time without rebuilding anything.
    void  SetDispatch     (DispatchFn fn)   { m_dispatch   = std::move (fn); }
    void  SetCheckQuery   (CheckFn fn)      { m_isChecked  = std::move (fn); }
    void  SetEnableQuery  (CheckFn fn)      { m_isEnabled  = std::move (fn); }
    void  SetVisibleQuery (CheckFn fn)      { m_isVisible  = std::move (fn); }

    // Dynamic label override. Consulted live at paint / mnemonic time; an
    // empty return falls back to the entry's static label, so a query only
    // has to answer for the commands it customizes.
    void  SetLabelQuery   (LabelFn fn)      { m_labelQuery = std::move (fn); }

    // Receives the hint text when a toolbar button that needs Ctrl is used
    // without it.
    void  SetHintFn       (std::function<void (const std::wstring & text)> fn) { m_onHint = std::move (fn); }

    void  Dispatch        (WORD commandId) const;

    // Sets each command's shortcut text, which the menus and tooltips show.
    void  SetShortcutText (const ShortcutSet & shortcuts, const IKeyboardLayoutInfo & layout);

    // State the toolbar's words follow.
    void  SetMachineDisplayName (const std::wstring & displayName);
    void  SetFullscreen         (bool fullscreen);
    void  SetMuted              (bool muted);
    void  SetPaused             (bool paused);

    // Machine picker: the display names in the host's machine order,
    // the row of the running one, and the sink a pick reports its row to.
    void  SetMachineList        (const std::vector<std::wstring> & displayNames, int activeIndex);
    void  SetMachinePickedFn    (std::function<void (size_t index)> fn) { m_onMachinePicked = std::move (fn); }

    // Zoom picker: the window's zoom in percent, and the sink a preset size
    // reports its percent to.
    void  SetZoomQuery          (std::function<int()> fn)              { m_zoomPercent  = std::move (fn); }
    void  SetZoomPickedFn       (std::function<void (int percent)> fn) { m_onZoomPicked = std::move (fn); }

    // Speed cell: why a load runs at Maximum over the checked speed, if one
    // does. The cell then reads "4 MHz (icon Max)".
    void  SetTurboQuery         (std::function<TurboReason()> fn)      { m_turboReason  = std::move (fn); }

    // The running machine's CPU clock in Hz. The speed picker's rows are
    // multiples of it.
    void  SetCpuClockQuery      (std::function<uint32_t()> fn)         { m_cpuClockHz   = std::move (fn); }

    // Speed cell: why the accelerator is slowed, and the machine's clock it is
    // slowed to. The cell then reads "4 MHz (icon 1 MHz)".
    void  SetSlowdownQuery      (std::function<SlowdownReason()> fn)   { m_slowdownReason = std::move (fn); }
    void  SetMachineClockQuery  (std::function<uint32_t()> fn)         { m_machineClockHz = std::move (fn); }

    // Whether the accelerator is turned off in the machine's settings. The
    // speeds are then the machine clock's, and the cell reads
    // "1 MHz (4 MHz)" while software has the accelerator on.
    void  SetAcceleratorOffQuery (std::function<bool()> fn)            { m_isAcceleratorOff = std::move (fn); }

    // Emulation cell: the Apple II emulation setting the running machine
    // started with, or no value on a machine without the setting, whose
    // status bar has no such cell.
    void  SetApple2EmulationQuery (std::function<std::optional<Apple2EmulationLanguage>()> fn) { m_apple2Emulation = std::move (fn); }

    // Whether an Apple /// is in its Apple II emulation mode, which the
    // emulation disk can also start with the setting off.
    void  SetApple2ModeQuery    (std::function<bool()> fn)             { m_isApple2Mode = std::move (fn); }

    // The sink a pick in the emulation cell's menu reports its language to.
    // It isn't called for the checked row.
    void  SetApple2EmulationPickedFn (std::function<void (Apple2EmulationLanguage language)> fn) { m_onApple2EmulationPicked = std::move (fn); }

    // Every status cell's label in one string; it changes when a cell's
    // width can have changed.
    std::wstring  GetStatusFaceKey() const;

    // Theme picker: display names in the order the shell holds their ids,
    // and the row the active theme sits on. Monitor color is the fixed
    // Color / Green / Amber / White set the Settings picture list carries.
    void  SetThemeNames         (const std::vector<std::wstring> & displayNames);
    void  SetThemeIndex         (int index)   { m_themeIndex = index; }
    int   GetThemeIndex         () const      { return m_themeIndex; }
    void  SetMonitorColorIndex  (int index)   { m_colorIndex = index; }
    int   GetMonitorColorIndex  () const      { return m_colorIndex; }

    std::shared_ptr<const DxuiCommand>  Find (int commandId) const;

    // The placements. Item lists share ownership of the commands, but the
    // commands' functors call back into this object, so it must still
    // outlive the surfaces it fills.
    std::vector<DxuiMenuBarItem>    BuildMenuItems    () const;

    // The Storage menu's rows: a submenu for each drive, then the rows that
    // attach a drive, the recorder's and Casso Explorer's. A second drive
    // that is attached is detached from its submenu, so it has no row here.
    std::vector<DxuiPopupMenuItem>  BuildStorageItems (std::vector<StorageDriveMenu> drives, bool isDrive2Attached) const;

    std::vector<DxuiPopupMenuItem>  GetThemeItems     () const;
    std::vector<DxuiPopupMenuItem>  GetMonitorItems   () const;
    std::vector<DxuiPopupMenuItem>  GetMachineItems   () const;
    std::vector<DxuiPopupMenuItem>  GetSpeedItems     () const;
    std::vector<DxuiPopupMenuItem>  GetEmulationItems () const;
    std::vector<DxuiPopupMenuItem>  GetZoomItems      ();

    // What drives the paddle axes: a row for each player, each opening a
    // submenu of that player's entries with a profile section at its foot
    // (FR-008, FR-028). The rows are rebuilt only by the setter, so a surface
    // holding the previous list must be handed GetPaddlePickerItems() again.
    // A menu still on screen with the previous list keeps those rows alive
    // through its items.
    void  SetPicker          (const InputModeRules::Picker & picker);
    void  SetPlayerPickedFn  (PlayerPickedFn fn)            { m_onPlayerPicked  = std::move (fn); }
    void  SetPlayerModeFn    (PlayerModeFn fn)              { m_onPlayerMode    = std::move (fn); }
    void  SetProfilePickedFn (ProfilePickedFn fn)           { m_onProfilePicked = std::move (fn); }
    void  SetNewProfileFn    (NewProfileFn fn)              { m_onNewProfile    = std::move (fn); }

    // Mouse mode: a plain toggle on the strip, because it toggles one thing.
    // It is NOT in the paddle-source picker: it drives the //c's IOU mouse,
    // not the game port, so it is not an answer to that question (FR-008).
    // Machines without a mouse leave it disabled rather than absent, so the
    // strip does not reflow on a machine switch.
    void  SetMouseModeFns (std::function<bool()> isOn,
                           std::function<bool()> isOffered,
                           std::function<void()> toggle);


    std::vector<DxuiPopupMenuItem>  GetPlayerItems            () const;
    std::vector<DxuiPopupMenuItem>  GetPaddlePickerItems      () const;
    std::wstring                    GetPickerLabel            () const;
    int                             GetPickerLabelPriority    () const;
    int                             GetPickerOverflowPriority () const;

    // Which drawing the picker wears: the driving source's own, and a gamepad
    // while nothing is driving -- what COULD go there is the useful answer,
    // and the disabled ink already says it is not there (FR-008b).
    InputMonoGlyphKind              GetPickerGlyph       () const;

    // Fills the toolbar with the actions in strip order, the LED as the
    // printer entry's decoration.
    void  BuildToolbar   (DxuiToolbar & toolbar, PrinterStatusLed & led);

    // Fills the status bar with the state cells, the flyout as the volume
    // cell's panel, with the pickers' rows installed as drop-down lists.
    void  BuildStatusBar (DxuiToolbar & bar, VolumeFlyout & volume);

private:
    std::shared_ptr<DxuiCommand>  FindMutable          (int commandId);
    void                          RebuildActionTips    ();
    void                          BindStatusFaces      ();
    std::wstring                  GetSpeedLabel        (bool isCompact) const;
    std::wstring                  GetSpeedTip          () const;
    uint32_t                      GetCpuClockHz        () const;
    uint32_t                      GetSettingClockHz    () const;
    bool                          HasApple2Emulation   () const { return m_apple2Emulation && m_apple2Emulation().has_value(); }
    bool                          IsApple2Mode         () const { return m_isApple2Mode && m_isApple2Mode(); }
    bool                          IsEmulationActive    (Apple2EmulationLanguage language) const;
    std::wstring                  GetEmulationLabel    () const;
    bool                          IsAcceleratorOff     () const { return m_isAcceleratorOff && m_isAcceleratorOff(); }
    std::wstring                  GetThemeLabel        () const;
    std::wstring                  GetMonitorColorLabel () const;

    std::vector<DxuiToolbar::Entry>  MakeEntries          (std::span<const ToolbarRow> rows) const;
    DxuiToolbar::DecorationFn        MakePickerDecoration ();

    std::vector<DxuiPopupMenuItem>  BuildPlayerSubmenu (size_t player, const InputModeRules::PlayerRow & row);
    void                            AddModeChoices     (size_t                                                 player,
                                                        const std::vector<InputModeRules::PlayerModeChoice>  & modes,
                                                        std::vector<DxuiPopupMenuItem>                       & items);
    void                            AddProfileSection  (const InputModeRules::PlayerProfileSection & section,
                                                        std::vector<DxuiPopupMenuItem>             & items);


    DispatchFn  m_dispatch;
    CheckFn     m_isChecked;
    CheckFn     m_isEnabled;
    CheckFn     m_isVisible;
    LabelFn     m_labelQuery;

    std::function<void (const std::wstring & text)>  m_onHint;

    // Shared with every surface's item list, so a rebuilt list's previous
    // rows live on for as long as a menu on screen still holds them.
    std::vector<std::shared_ptr<DxuiCommand>>  m_commands;
    std::vector<std::shared_ptr<DxuiCommand>>  m_themeRows;
    std::vector<std::shared_ptr<DxuiCommand>>  m_colorRows;
    std::vector<std::shared_ptr<DxuiCommand>>  m_machineRows;
    std::vector<std::shared_ptr<DxuiCommand>>  m_speedRows;
    std::vector<std::shared_ptr<DxuiCommand>>  m_emulationRows;
    std::vector<std::shared_ptr<DxuiCommand>>  m_zoomRows;
    std::shared_ptr<DxuiCommand>               m_crtSettings;

    std::function<void (size_t index)>         m_onMachinePicked;
    std::function<int()>                       m_zoomPercent;
    std::function<void (int percent)>          m_onZoomPicked;
    std::function<TurboReason()>               m_turboReason;
    std::function<uint32_t()>                  m_cpuClockHz;
    std::function<uint32_t()>                  m_machineClockHz;
    std::function<SlowdownReason()>            m_slowdownReason;
    std::function<bool()>                      m_isAcceleratorOff;
    std::function<bool()>                      m_isApple2Mode;

    std::function<std::optional<Apple2EmulationLanguage>()>  m_apple2Emulation;
    std::function<void (Apple2EmulationLanguage language)>   m_onApple2EmulationPicked;

    // The picker as last set, and the player rows built from it, each a
    // submenu of its player's entries and profiles.
    InputModeRules::Picker                     m_picker;
    std::vector<DxuiPopupMenuItem>             m_playerItems;
    PlayerPickedFn                             m_onPlayerPicked;
    PlayerModeFn                               m_onPlayerMode;


    ProfilePickedFn                            m_onProfilePicked;
    NewProfileFn                               m_onNewProfile;

    std::wstring  m_machineName;
    int           m_themeIndex = -1;
    int           m_colorIndex = 0;};
