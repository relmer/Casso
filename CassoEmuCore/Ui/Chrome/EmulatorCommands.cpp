#include "Pch.h"

#include "EmulatorCommands.h"

#include "resource.h"
#include "Core/MachineConfig.h"
#include "Core/UnicodeSymbols.h"
#include "InputGlyphIcons.h"
#include "Machines/Apple3/Apple2EmulationLanguage.h"
#include "Shell/Input/EmulatorShortcuts.h"
#include "Shell/Input/IKeyboardLayoutInfo.h"
#include "Shell/Input/ShortcutSet.h"
#include "Shell/Input/ShortcutText.h"
#include "Ui/AppleKeyText.h"

#include "PrinterStatusLed.h"
#include "VolumeFlyout.h"




// Label syntax: `&X` marks `X` as the menu mnemonic (Win32
// convention). The `&` is stripped before rendering; the marked
// glyph is underlined when mnemonic cues should be shown.
//
// A 30-line table, so it stays a file-scope `static constexpr` under the
// documented 3+ line exception rather than moving onto the class.
static constexpr EmulatorMenuEntry  s_kMenuEntries[] =
{
    { IDM_FILE_SAVE_STATE,              MainMenuId::File,    L"&Save state..."                                                   },
    { IDM_FILE_LOAD_STATE,              MainMenuId::File,    L"&Load state..."                                                   },
    { 0,                                MainMenuId::File,    nullptr                                                             },
    { IDM_PRINTER_PREVIEW,              MainMenuId::File,    L"Show &printer preview"                                            },
    { IDM_PRINTER_COPY,                 MainMenuId::File,    L"&Copy printout to clipboard"                                      },
    { IDM_PRINTER_DISCARD,              MainMenuId::File,    L"&Discard printout (tear off)"                                     },
    { 0,                                MainMenuId::File,    nullptr                                                             },
    { IDM_FILE_EXIT,                    MainMenuId::File,    L"E&xit"                                                            },
    { IDM_EDIT_COPY_TEXT,               MainMenuId::Edit,    L"&Copy text"                                                       },
    { IDM_EDIT_COPY_SCREENSHOT,         MainMenuId::Edit,    L"Copy &screenshot"                                                 },
    { IDM_EDIT_PASTE,                   MainMenuId::Edit,    L"&Paste"                                                           },
    { IDM_MACHINE_RESET,                MainMenuId::Machine, L"&Reset"                                                           },
    { IDM_MACHINE_POWERCYCLE,           MainMenuId::Machine, L"Po&wer cycle"                                                     },
    { IDM_MACHINE_REBOOT,               MainMenuId::Machine, L"Re&boot"                                                          },
    { IDM_MACHINE_PAUSE,                MainMenuId::Machine, L"P&ause"                                                           },
    { IDM_MACHINE_ARROWS_JOYSTICK,      MainMenuId::Machine, L"Map arrows to &joystick",                           true          },
    { IDM_MACHINE_ARROWS_PADDLE,        MainMenuId::Machine, L"Map mouse to &paddle",                              true          },
    { 0,                                MainMenuId::Machine, nullptr                                                             },
    { IDM_MACHINE_CONFIGURATION,        MainMenuId::Machine, L"Co&nfiguration..."                                                },
    { IDM_VIEW_CONTROLLER_SETTINGS,     MainMenuId::Machine, L"&Controller settings..."                                          },
    { IDM_DISK_INSERT1,                 MainMenuId::Disk,    L"&Insert drive 1...",                                false, true   },
    { IDM_DISK_EJECT1,                  MainMenuId::Disk,    L"Eject dri&ve 1",                                    false, true   },
    { IDM_DISK_WP1,                     MainMenuId::Disk,    L"&Write-protect disk 1",                             false, true   },
    { IDM_DISK_SALVAGE1,                MainMenuId::Disk,    L"Sa&lvage readable sectors...",                      false, true   },
    { IDM_DISK_INSPECT1,                MainMenuId::Disk,    L"Inspect &disk 1...",                                false, true   },
    { IDM_DISK_THUMBNAIL1,              MainMenuId::Disk,    L"Save screenshot as disk 1's thu&mbnail",            false, true   },
    { IDM_DISK_INSERT2,                 MainMenuId::Disk,    L"I&nsert drive 2...",                                false, true   },
    { IDM_DISK_EJECT2,                  MainMenuId::Disk,    L"Eje&ct drive 2",                                    false, true   },
    { IDM_DISK_WP2,                     MainMenuId::Disk,    L"Write-&protect disk 2",                             false, true   },
    { IDM_DISK_SALVAGE2,                MainMenuId::Disk,    L"Salvage readable sec&tors...",                      false, true   },
    { IDM_DISK_INSPECT2,                MainMenuId::Disk,    L"Inspect dis&k 2...",                                false, true   },
    { IDM_DISK_THUMBNAIL2,              MainMenuId::Disk,    L"Save screenshot as disk 2's thum&bnail",            false, true   },
    { IDM_DISK_INSERT3,                 MainMenuId::Disk,    L"In&sert drive 3...",                                false, true   },
    { IDM_DISK_EJECT3,                  MainMenuId::Disk,    L"Eject d&rive 3",                                    false, true   },
    { IDM_DISK_WP3,                     MainMenuId::Disk,    L"&Write-protect disk 3",                             false, true   },
    { IDM_DISK_SALVAGE3,                MainMenuId::Disk,    L"Sa&lvage readable sectors...",                      false, true   },
    { IDM_DISK_INSPECT3,                MainMenuId::Disk,    L"Inspect &disk 3...",                                false, true   },
    { IDM_DISK_THUMBNAIL3,              MainMenuId::Disk,    L"Save screenshot as disk 3's thu&mbnail",            false, true   },
    { IDM_DISK_INSERT4,                 MainMenuId::Disk,    L"Insert drive &4...",                                false, true   },
    { IDM_DISK_EJECT4,                  MainMenuId::Disk,    L"E&ject drive 4",                                    false, true   },
    { IDM_DISK_WP4,                     MainMenuId::Disk,    L"Write-pr&otect disk 4",                             false, true   },
    { IDM_DISK_SALVAGE4,                MainMenuId::Disk,    L"Salva&ge readable sectors...",                      false, true   },
    { IDM_DISK_INSPECT4,                MainMenuId::Disk,    L"Inspect disk 4...",                                 false, true   },
    { IDM_DISK_THUMBNAIL4,              MainMenuId::Disk,    L"Save screenshot as disk 4's th&umbnail",            false, true   },
    { IDM_STORAGE_ATTACH_APPLE35,       MainMenuId::Disk,    L"Attac&h a 3.5-inch drive"                                         },
    { IDM_STORAGE_ATTACH_FLOPPY,        MainMenuId::Disk,    L"&Attach a 5.25-inch drive"                                        },
    { IDM_STORAGE_DRIVE2,               MainMenuId::Disk,    L"Attac&h drive 2"                                                  },
    { 0,                                MainMenuId::Disk,    nullptr                                                             },
    { IDM_STORAGE_RECORDER,             MainMenuId::Disk,    L"Attach ca&ssette recorder"                                        },
    { IDM_TAPE_INSERT,                  MainMenuId::Disk,    L"Insert t&ape..."                                                  },
    { IDM_TAPE_PLAY,                    MainMenuId::Disk,    L"Pla&y tape"                                                       },
    { IDM_TAPE_STOP,                    MainMenuId::Disk,    L"St&op tape"                                                       },
    { IDM_TAPE_REWIND,                  MainMenuId::Disk,    L"&Rewind tape"                                                     },
    { IDM_TAPE_FASTFORWARD,             MainMenuId::Disk,    L"&Fast-forward tape"                                               },
    { IDM_TAPE_EJECT,                   MainMenuId::Disk,    L"E&ject tape"                                                      },
    { 0,                                MainMenuId::Disk,    nullptr                                                             },
    { IDM_DISK_OPEN_CASSO_EXPLORER,     MainMenuId::Disk,    L"Browse disks in Casso &Explorer..."                               },
    { IDM_VIEW_FULLSCREEN,              MainMenuId::View,    L"&Full screen"                                                     },
    { IDM_VIEW_ZOOM_IN,                 MainMenuId::View,    L"Zoom &in"                                                         },
    { IDM_VIEW_ZOOM_OUT,                MainMenuId::View,    L"Zoom &out"                                                        },
    { IDM_VIEW_RESET_SIZE,              MainMenuId::View,    L"&Reset view"                                                      },
    { 0,                                MainMenuId::View,    nullptr                                                             },
    { IDM_VIEW_AUTOHIDE_DRIVES,         MainMenuId::View,    L"&Auto-hide drives",                                 true          },
    { IDM_VIEW_DRIVE_STRIP,             MainMenuId::View,    L"Drive &strip"                                                     },
    { IDM_VIEW_FLOPPIES_ON_DESK,        MainMenuId::View,    L"Show f&loppy drives on the desk"                                  },
    { IDM_VIEW_FLOPPY_PAIR_BESIDE,      MainMenuId::View,    L"Show floppy drives beside the &monitor"                           },
    { IDM_VIEW_HARD_DISKS_ON_DESK,      MainMenuId::View,    L"Show &hard disks on the desk"                                     },
    { IDM_VIEW_RECORDER_ON_DESK,        MainMenuId::View,    L"Show the &cassette recorder on the desk"                          },
    { 0,                                MainMenuId::View,    nullptr                                                             },
    { IDM_VIEW_MONITOR_FRAME,           MainMenuId::View,    L"Hide mo&nitor frame"                                              },
    { IDM_VIEW_APPLE3_CASE,             MainMenuId::View,    L"Hide Apple /// &case"                                             },
    { IDM_VIEW_SWITCH_BAR,              MainMenuId::View,    L"Hide //c s&witch bar"                                             },
    { IDM_VIEW_STATUS_BAR,              MainMenuId::View,    L"Status &bar",                                       true          },
    { 0,                                MainMenuId::View,    nullptr                                                             },
    { IDM_VIEW_FRAME_RATE,              MainMenuId::View,    L"Fram&e rate",                                       true          },
    { IDM_VIEW_SCENE_VIEW,              MainMenuId::View,    L"Scene &pose",                                       true          },
    { 0,                                MainMenuId::View,    nullptr                                                             },
    { IDM_VIEW_SETTINGS,                MainMenuId::View,    L"Se&ttings..."                                                     },
    { IDM_HELP_KEYMAP,                  MainMenuId::Help,    L"&Keyboard map"                                                    },
    { IDM_HELP_CHECK_UPDATES,           MainMenuId::Help,    L"&Check for updates..."                                            },
    { IDM_HELP_ABOUT,                   MainMenuId::Help,    L"&About Casso..."                                                  },
    { IDM_MACHINE_STEP,                 MainMenuId::Debug,   L"&Step"                                                            },
    { IDM_VIEW_DISK2_LOG,               MainMenuId::Debug,   L"&Disk log"                                                        },
    { IDM_VIEW_INPUT_LOG,               MainMenuId::Debug,   L"&Input log"                                                       },
    { IDM_VIEW_DEBUGGER,                MainMenuId::Debug,   L"Debugger..."                                                      },
    { IDM_DEBUG_RESTART,                MainMenuId::Debug,   L"&Restart under debugger"                                          },
    { 0,                                MainMenuId::Debug,   nullptr                                                             },
    { IDM_DEBUG_SAVE_TRACE,             MainMenuId::Debug,   L"Save CPU &trace"                                                  },
};

// The entries of the toolbar under the menu and of the status bar along the
// bottom, each in strip order. The toolbar has the actions; the status bar
// has the state, each cell showing a current value and opening the picker
// for it. A row whose id is a menu command's shares that command; the
// others are only on the bars. The short label is what the strip draws.
//
// As a bar narrows, labels are dropped lowest priority first, and a row with
// a negative priority is labeled at every width. The controller cell is one:
// a controller's description cut short no longer identifies the controller.
// While nothing drives the game port, its label goes after the theme's
// instead (GetPickerLabelPriority).
// A status cell's label is its value, so its width changes with the value,
// and the bar is laid out again whenever one does.
struct ToolbarRow
{
    int                id;
    DxuiToolbar::Kind  kind;
    int                group;
    const wchar_t *    glyph;
    const wchar_t *    shortLabel;
    const wchar_t *    label;        // the bar-only entries' full label
    int                priority;
    int                rank;         // the order entries move into See more, lowest first
    bool               trailing;
};

// Segoe MDL2 Assets codepoints.
static constexpr const wchar_t * s_kGlyphSettings   = L"\uE713";   // gear
static constexpr const wchar_t * s_kGlyphConfigure  = L"\uE9E9";   // three sliders
static constexpr const wchar_t * s_kGlyphScreenshot = L"\uE722";   // camera
static constexpr const wchar_t * s_kGlyphReset      = L"\uE72C";   // refresh arrow
static constexpr const wchar_t * s_kGlyphPower      = L"\uE7E8";   // power symbol
static constexpr const wchar_t * s_kGlyphReboot     = L"\uE895";   // two arrows in a loop
static constexpr const wchar_t * s_kGlyphVolume     = L"\uE767";   // speaker
static constexpr const wchar_t * s_kGlyphMuted      = L"\uE74F";   // muted speaker
static constexpr const wchar_t * s_kGlyphPrint      = L"\uE749";   // printer (monoline, matches the set)
static constexpr const wchar_t * s_kGlyphColor      = L"\uE790";   // artist's palette
static constexpr const wchar_t * s_kGlyphFullscreen = L"\uE740";   // diagonal arrows, outward
static constexpr const wchar_t * s_kGlyphRestore    = L"\uE73F";   // diagonal arrows, inward
static constexpr const wchar_t * s_kGlyphMonitor    = L"\uE7F4";   // screen on a stand
static constexpr const wchar_t * s_kGlyphMouse      = L"\uE962";   // mouse: the one input device MDL2 draws better than we can
static constexpr const wchar_t * s_kGlyphPause      = L"\uE769";   // two bars
static constexpr const wchar_t * s_kGlyphResume     = L"\uE768";   // play triangle
static constexpr const wchar_t * s_kGlyphPaste      = L"\uE77F";   // clipboard
static constexpr const wchar_t * s_kGlyphExplorer   = L"\uE8B7";   // folder
static constexpr const wchar_t * s_kGlyphFloppy     = L"\uE74E";   // floppy disk
static constexpr const wchar_t * s_kGlyphTape       = L"\uE8D6";   // music notes, since the font has no cassette
static constexpr const wchar_t * s_kGlyphModem      = L"\uE717";   // telephone, for serial port 2
static constexpr wchar_t         s_kchSlotCard      = L'\uF8F0';    // drawn from s_kSlotCardIcon; no font has a card
static constexpr const wchar_t * s_kGlyphSlotCard   = L"\uF8F0";
static constexpr const wchar_t * s_kGlyphGamepad    = L"\uE7FC";   // game controller

// Casso Explorer's button: its app icon in outline, a folder with the tab at
// its top left and the spine down its left side in the accent.
static constexpr DxuiVectorIconLayer  s_kExplorerIconLayers[] =
{
    { 0x3u, false, 0.0f, 0.0f },
    { 0x4u, true,  0.0f, 0.0f },
};

static constexpr DxuiVectorIcon  s_kExplorerIcon =
{
    L"M2 1.5H7L8.5 3.5H16A2 2 0 0 1 18 5.5V14.5A2 2 0 0 1 16 16.5H2A2 2 0 0 1 0 14.5V3.5A2 2 0 0 1 2 1.5Z"
    L"M2 3A0.5 0.5 0 0 0 1.5 3.5V14.5A0.5 0.5 0 0 0 2 15H16A0.5 0.5 0 0 0 16.5 14.5V5.5A0.5 0.5 0 0 0 16 5H7.75L6.25 3Z"
    L"M3 5H4.5V15H3Z",
    18.0f, s_kExplorerIconLayers, std::size (s_kExplorerIconLayers)
};

// An expansion card: the board, three chips, and the edge connector's fingers
// toward one end.
static constexpr DxuiVectorIconLayer  s_kSlotCardIconLayers[] =
{
    { 0x1FFu, false, 0.0f, 0.0f },
};

static constexpr DxuiVectorIcon  s_kSlotCardIcon =
{
    L"M1 4H19V14H1Z"
    L"M2.25 5.25V12.75H17.75V5.25Z"
    L"M4 7H6.5V11H4Z"
    L"M8.75 7H11.25V11H8.75Z"
    L"M13.5 7H16V11H13.5Z"
    L"M3 14H4.25V16.5H3Z"
    L"M5.25 14H6.5V16.5H5.25Z"
    L"M7.5 14H8.75V16.5H7.5Z"
    L"M9.75 14H11V16.5H9.75Z",
    20.0f, s_kSlotCardIconLayers, std::size (s_kSlotCardIconLayers)
};

static constexpr ToolbarRow  s_kToolbarRows[] =
{
    { IDM_MACHINE_POWERCYCLE,       DxuiToolbar::Kind::Command,  0, s_kGlyphPower,      L"Power",          nullptr,  9,  9, false },
    { IDM_MACHINE_RESET,            DxuiToolbar::Kind::Command,  0, s_kGlyphReset,      L"Reset",          nullptr,  8,  8, false },
    { IDM_MACHINE_REBOOT,           DxuiToolbar::Kind::Command,  0, s_kGlyphReboot,     L"Reboot",         nullptr, 10, 10, false },
    { IDM_MACHINE_PAUSE,            DxuiToolbar::Kind::Command,  0, s_kGlyphPause,      L"Pause",          nullptr,  2,  2, false },
    { IDM_DISK_OPEN_CASSO_EXPLORER, DxuiToolbar::Kind::Command,  1, s_kGlyphExplorer,   L"Casso Explorer", nullptr,  7,  7, false },
    { IDM_EDIT_PASTE,               DxuiToolbar::Kind::Command,  1, s_kGlyphPaste,      L"Paste",          nullptr,  3,  3, false },
    { IDM_EDIT_COPY_SCREENSHOT,     DxuiToolbar::Kind::Command,  1, s_kGlyphScreenshot, L"Screenshot",     nullptr,  4,  4, false },
    { IDM_VIEW_FULLSCREEN,          DxuiToolbar::Kind::Command,  2, s_kGlyphFullscreen, L"Full screen",    nullptr,  6,  6, false },
    { IDM_PRINTER_PREVIEW,          DxuiToolbar::Kind::Command,  2, s_kGlyphPrint,      L"Printer",        nullptr,  5,  5, false },
    { IDM_VIEW_SETTINGS,            DxuiToolbar::Kind::Command,  3, s_kGlyphSettings,   L"Settings",       nullptr,  0,  0, true  },
};

// The machine, speed, emulation, and zoom cells have no glyph, so they are
// labeled at every width. The monitor color cell has one, and with its priority
// of -1 the color's label is always beside it.
static constexpr ToolbarRow  s_kStatusRows[] =
{
    { EmulatorCommands::kIdMachine,   DxuiToolbar::Kind::DropDown, 0, nullptr,           nullptr,       L"Machine",                    -1, 5, false },
    { IDM_MACHINE_CONFIGURATION,      DxuiToolbar::Kind::Command,  0, s_kGlyphConfigure, nullptr,       nullptr,                        0, 0, false },
    { EmulatorCommands::kIdSpeed,     DxuiToolbar::Kind::DropDown, 1, nullptr,           nullptr,       L"Speed",                      -1, 6, false },
    { EmulatorCommands::kIdEmulation, DxuiToolbar::Kind::DropDown, 2, nullptr,           nullptr,       L"Apple II emulation",         -1, 2, false },
    { EmulatorCommands::kIdPaddle,    DxuiToolbar::Kind::DropDown, 3, nullptr,           L"Controller", L"Joystick and paddle source", -1, 7, false },
    { EmulatorCommands::kIdMouse,     DxuiToolbar::Kind::Toggle,   4, s_kGlyphMouse,     L"Mouse",      L"Mouse",                       1, 1, false },
    { EmulatorCommands::kIdColor,     DxuiToolbar::Kind::DropDown, 5, s_kGlyphMonitor,   nullptr,       L"Monitor color",              -1, 4, false },
    { EmulatorCommands::kIdTheme,     DxuiToolbar::Kind::DropDown, 6, s_kGlyphColor,     nullptr,       L"Theme",                       3, 3, false },
    { EmulatorCommands::kIdVolume,    DxuiToolbar::Kind::Flyout,   7, s_kGlyphVolume,    L"Volume",     L"Mute",                        0, 9, true  },
    { EmulatorCommands::kIdZoom,      DxuiToolbar::Kind::DropDown, 8, nullptr,           nullptr,       L"Zoom",                       -1, 8, true  },
};

// The speed picker's rows: the command each dispatches and its multiple of the
// machine's CPU clock, or 0 for the maximum. The label is also the speed cell's
// face while it is the checked row.
struct SpeedRow
{
    WORD      commandId;
    uint32_t  multiple;
};

static constexpr SpeedRow  s_kSpeedRows[] =
{
    { IDM_MACHINE_SPEED_1X,  1 },
    { IDM_MACHINE_SPEED_2X,  2 },
    { IDM_MACHINE_SPEED_MAX, 0 },
};





////////////////////////////////////////////////////////////////////////////////
//
//  GetSpeedRowLabel
//
////////////////////////////////////////////////////////////////////////////////

static std::wstring GetSpeedRowLabel (const SpeedRow & speed, uint32_t cpuClockHz)
{
    return (speed.multiple > 0) ? EmulatorCommands::FormatMhz (cpuClockHz, speed.multiple) : std::wstring (L"Max");
}

// The zoom picker's preset sizes, in percent of the default window.
static constexpr int  s_kZoomPresets[] = { 50, 100, 150, 200 };

// The monitor-color rows. Settings spells the monochrome ones out in full;
// on a strip this narrow the phosphor name alone carries it.
static constexpr const wchar_t * s_kMonitorColorRows[] =
{
    L"Color",
    L"Green",
    L"Amber",
    L"White",
};





////////////////////////////////////////////////////////////////////////////////
//
//  EmulatorCommands::EmulatorCommands
//
//  Materializes the menu table into one DxuiCommand per entry, then gives
//  every toolbar row its glyph and short label, creating the four commands
//  the menu does not have. Each command's functors read the sinks live, so
//  a sink set later is honored without rebuilding.
//
//  A checkable entry is the ONLY kind that gets an `isChecked` functor. The
//  menu reserves its check gutter for a list with any checkable row, so
//  giving every command one would push every menu's labels right.
//
////////////////////////////////////////////////////////////////////////////////

EmulatorCommands::EmulatorCommands()
{
    for (const EmulatorMenuEntry & e : s_kMenuEntries)
    {
        std::shared_ptr<DxuiCommand>  cmd;
        WORD                          commandId   = e.commandId;
        std::wstring                  staticLabel;

        if (IsSeparator (e))
        {
            continue;
        }

        cmd         = std::make_shared<DxuiCommand>();
        cmd->id     = commandId;
        cmd->label  = e.label;
        staticLabel = cmd->label;

        cmd->dispatch = [this, commandId] ()
        {
            Dispatch (commandId);
        };

        if (e.checkable)
        {
            cmd->isChecked = [this, commandId] () -> bool
            {
                return m_isChecked ? m_isChecked (commandId) : false;
            };
        }

        cmd->isEnabled = [this, commandId] () -> bool
        {
            return m_isEnabled ? m_isEnabled (commandId) : true;
        };

        cmd->isVisible = [this, commandId] () -> bool
        {
            return m_isVisible ? m_isVisible (commandId) : true;
        };

        cmd->labelText = [this, commandId, staticLabel] () -> std::wstring
        {
            std::wstring  dynamic = m_labelQuery ? m_labelQuery (commandId)
                                                 : std::wstring();

            return dynamic.empty() ? staticLabel : dynamic;
        };

        m_commands.push_back (std::move (cmd));
    }

    for (std::span<const ToolbarRow> rows : { std::span<const ToolbarRow> (s_kToolbarRows), std::span<const ToolbarRow> (s_kStatusRows) })
    {
        for (const ToolbarRow & row : rows)
        {
            std::shared_ptr<DxuiCommand>  cmd = FindMutable (row.id);

            if (cmd == nullptr)
            {
                std::shared_ptr<DxuiCommand>  created = std::make_shared<DxuiCommand>();

                created->id    = row.id;
                created->label = row.label;
                cmd            = created;
                m_commands.push_back (std::move (created));
            }

            cmd->glyph      = row.glyph;
            cmd->shortLabel = (row.shortLabel != nullptr) ? row.shortLabel : L"";
        }
    }

    BindStatusFaces();

    // The paddle picker wears the source that is driving, not the word for
    // what it is for. With the answer on its face there is nothing left for a
    // separate indicator to say. It keeps its static label as the fallback
    // for when nothing is driving the axes at all.
    {
        std::shared_ptr<DxuiCommand>  paddle = FindMutable (kIdPaddle);

        if (paddle != nullptr)
        {
            paddle->shortLabel.clear();
            paddle->labelText = [this] () { return GetPickerLabel(); };

            // A labeled slot shows only an explicit tip, so the word for what
            // the picker is for moves there once the face wears the answer.
            paddle->tip = paddle->label;
        }
    }

    for (size_t i = 0; i < std::size (s_kMonitorColorRows); i++)
    {
        std::shared_ptr<DxuiCommand>  cmd = std::make_shared<DxuiCommand>();

        cmd->id        = (int) i;
        cmd->label     = s_kMonitorColorRows[i];
        cmd->isChecked = [this, i] () { return (int) i == m_colorIndex; };

        m_colorRows.push_back (std::move (cmd));
    }

    m_crtSettings           = std::make_shared<DxuiCommand>();
    m_crtSettings->id       = IDM_VIEW_CRT_SETTINGS;
    m_crtSettings->label    = L"CRT effects...";
    m_crtSettings->dispatch = [this] () { Dispatch (IDM_VIEW_CRT_SETTINGS); };

    for (const SpeedRow & speed : s_kSpeedRows)
    {
        std::shared_ptr<DxuiCommand>  cmd       = std::make_shared<DxuiCommand>();
        WORD                          commandId = speed.commandId;

        cmd->id        = commandId;
        cmd->labelText = [this, speed] () { return GetSpeedRowLabel (speed, GetSettingClockHz()); };
        cmd->isChecked = [this, commandId] () { return m_isChecked ? m_isChecked (commandId) : false; };
        cmd->dispatch  = [this, commandId] () { Dispatch (commandId); };

        m_speedRows.push_back (std::move (cmd));
    }

    for (Apple2EmulationLanguage language : Apple2EmulationLanguages::kChoices)
    {
        std::shared_ptr<DxuiCommand>  cmd = std::make_shared<DxuiCommand>();

        cmd->id        = (int) language;
        cmd->label     = Apple2EmulationLanguages::GetLabel (language);
        cmd->isChecked = [this, language] () { return IsEmulationActive (language); };
        cmd->dispatch  = [this, language] ()
        {
            if (m_onApple2EmulationPicked && !IsEmulationActive (language))
            {
                m_onApple2EmulationPicked (language);
            }
        };

        m_emulationRows.push_back (std::move (cmd));
    }

    RebuildActionTips();
}





////////////////////////////////////////////////////////////////////////////////
//
//  EmulatorCommands::BindStatusFaces
//
//  A status cell's label is its current value. The tip is the word for what the cell is for. A
//  labeled slot has only an explicit tip, which is why the tip is set from the
//  label here.
//
////////////////////////////////////////////////////////////////////////////////

void EmulatorCommands::BindStatusFaces()
{
    std::shared_ptr<DxuiCommand>  machine   = FindMutable (kIdMachine);
    std::shared_ptr<DxuiCommand>  configure = FindMutable (IDM_MACHINE_CONFIGURATION);
    std::shared_ptr<DxuiCommand>  speed     = FindMutable (kIdSpeed);
    std::shared_ptr<DxuiCommand>  emulation = FindMutable (kIdEmulation);
    std::shared_ptr<DxuiCommand>  color     = FindMutable (kIdColor);
    std::shared_ptr<DxuiCommand>  theme     = FindMutable (kIdTheme);
    std::shared_ptr<DxuiCommand>  zoom      = FindMutable (kIdZoom);



    if (machine != nullptr)
    {
        machine->tip       = machine->label;
        machine->labelText = [this] () { return m_machineName.empty() ? std::wstring (L"Machine") : m_machineName; };
    }

    // The menu row's label is "Configuration...", under the Machine menu, so
    // the button's tip has the window's full title.
    if (configure != nullptr)
    {
        configure->tipText = [cell = configure.get()] () { return cell->accelerator.empty() ? std::wstring (L"Machine configuration")
                                                                                            : L"Machine configuration (" + cell->accelerator + L")"; };
    }

    if (speed != nullptr)
    {
        speed->tip              = speed->label;
        speed->labelText        = [this, cell = speed.get()] () { cell->tip = GetSpeedTip(); return GetSpeedLabel (false); };
        speed->compactLabelText = [this] () { return GetSpeedLabel (true); };
    }

    if (emulation != nullptr)
    {
        emulation->tip       = L"Apple II emulation (a change restarts the machine)";
        emulation->labelText = [this] () { return GetEmulationLabel(); };
    }

    if (color != nullptr)
    {
        color->tip       = color->label;
        color->labelText = [this] () { return GetMonitorColorLabel(); };
    }

    if (theme != nullptr)
    {
        theme->tip       = theme->label;
        theme->labelText = [this] () { return GetThemeLabel(); };
    }

    if (zoom != nullptr)
    {
        zoom->tip       = zoom->label;
        zoom->labelText = [this] () { return std::format (L"{}%", m_zoomPercent ? m_zoomPercent() : kDefaultZoomPercent); };
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  EmulatorCommands::GetSpeedLabel
//
//  The speed cell's face: the checked speed row's label. While the CPU runs at
//  another speed, the label is followed by that speed, with an icon for the
//  reason: "4 MHz (disk 1 MHz)" when the accelerator is slowed, and
//  "1 MHz (disk Max)" during a fast load. The Apple ///'s 1 MHz mode is
//  "2 MHz (1 MHz software requested)", half the machine's clock, or
//  "2 MHz (1 MHz SW REQ)" when compact. A checked Max is the whole label.
//
////////////////////////////////////////////////////////////////////////////////

std::wstring EmulatorCommands::GetSpeedLabel (bool isCompact) const
{
    constexpr uint32_t  kSlowClockDivisor = 2;
    TurboReason         turbo             = m_turboReason ? m_turboReason() : TurboReason::None;
    SlowdownReason      slowdown          = m_slowdownReason ? m_slowdownReason() : SlowdownReason::None;
    uint32_t            clockHz           = m_machineClockHz ? m_machineClockHz() : kAppleCpuClock;
    const SpeedRow    * selected          = &s_kSpeedRows[0];
    const wchar_t     * icon              = nullptr;
    std::wstring        label;
    std::wstring        actual;



    for (const SpeedRow & speed : s_kSpeedRows)
    {
        if (m_isChecked && m_isChecked (speed.commandId))
        {
            selected = &speed;
        }
    }

    label = GetSpeedRowLabel (*selected, GetSettingClockHz());

    if (selected->multiple == 0)
    {
        return label;
    }

    if (turbo != TurboReason::None)
    {
        actual = L"Max";
        icon   = (turbo == TurboReason::Floppy) ? s_kGlyphFloppy : (turbo == TurboReason::Tape) ? s_kGlyphTape : nullptr;
    }
    else if (IsAcceleratorOff())
    {
        //  Any slowdown leaves the CPU at the selected speed. With none,
        //  software has turned the accelerator on.
        if (slowdown != SlowdownReason::None)
        {
            return label;
        }

        actual = FormatMhz (GetCpuClockHz(), selected->multiple);
    }
    else if (slowdown != SlowdownReason::None)
    {
        actual = FormatMhz ((slowdown == SlowdownReason::SlowClock) ? clockHz / kSlowClockDivisor : clockHz, selected->multiple);

        if (slowdown == SlowdownReason::SlowClock)
        {
            return std::format (L"{} ({} {})", label, actual, isCompact ? L"SW REQ" : L"software requested");
        }

        switch (slowdown)
        {
            case SlowdownReason::Disk:         icon = s_kGlyphFloppy;    break;
            case SlowdownReason::SerialPort1:  icon = s_kGlyphPrint;     break;
            case SlowdownReason::SerialPort2:  icon = s_kGlyphModem;     break;
            case SlowdownReason::Speaker:      icon = s_kGlyphVolume;    break;
            case SlowdownReason::Paddle:       icon = s_kGlyphGamepad;   break;
            case SlowdownReason::Slot:         icon = s_kGlyphSlotCard;  break;
            default:                                                     break;
        }
    }
    else
    {
        return label;
    }

    return (icon != nullptr) ? std::format (L"{} ({} {})", label, icon, actual)
                             : std::format (L"{} ({})",    label, actual);
}





////////////////////////////////////////////////////////////////////////////////
//
//  EmulatorCommands::GetSpeedTip
//
////////////////////////////////////////////////////////////////////////////////

std::wstring EmulatorCommands::GetSpeedTip() const
{
    SlowdownReason  slowdown = m_slowdownReason ? m_slowdownReason() : SlowdownReason::None;



    if (IsAcceleratorOff())
    {
        return (slowdown == SlowdownReason::None) ? L"Accelerator turned on by software" : L"Speed";
    }

    switch (slowdown)
    {
        case SlowdownReason::Disk:         return L"Slowed for disk access";
        case SlowdownReason::SerialPort1:  return L"Slowed for serial port 1 access";
        case SlowdownReason::SerialPort2:  return L"Slowed for serial port 2 access";
        case SlowdownReason::Speaker:      return L"Slowed for speaker sound";
        case SlowdownReason::Paddle:       return L"Slowed for paddle or joystick reads";
        case SlowdownReason::Slot:         return L"Slowed for slot access";
        case SlowdownReason::Off:          return L"Accelerator off";
        default:                           return L"Speed";
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  EmulatorCommands::GetSettingClockHz
//
//  The clock the speed choices are multiples of.
//
////////////////////////////////////////////////////////////////////////////////

uint32_t EmulatorCommands::GetSettingClockHz() const
{
    if (IsAcceleratorOff() && m_machineClockHz)
    {
        return m_machineClockHz();
    }

    return GetCpuClockHz();
}





////////////////////////////////////////////////////////////////////////////////
//
//  EmulatorCommands::GetCpuClockHz
//
////////////////////////////////////////////////////////////////////////////////

uint32_t EmulatorCommands::GetCpuClockHz() const
{
    return m_cpuClockHz ? m_cpuClockHz() : kAppleCpuClock;
}





////////////////////////////////////////////////////////////////////////////////
//
//  EmulatorCommands::FormatMhz
//
//  A multiple of a CPU's clock in whole MHz, as the speed picker and the
//  Machine page show it. The clock is rounded before it is multiplied, so twice
//  a 1.0205 MHz clock is 2 MHz.
//
////////////////////////////////////////////////////////////////////////////////

std::wstring EmulatorCommands::FormatMhz (uint32_t clockHz, uint32_t multiple)
{
    constexpr uint32_t  kHzPerMhz = 1'000'000;
    uint32_t            mhz       = (clockHz + kHzPerMhz / 2) / kHzPerMhz;



    return std::format (L"{} MHz", mhz * multiple);
}





////////////////////////////////////////////////////////////////////////////////
//
//  EmulatorCommands::GetThemeLabel
//
////////////////////////////////////////////////////////////////////////////////

std::wstring EmulatorCommands::GetThemeLabel() const
{
    bool  inRange = m_themeIndex >= 0 && m_themeIndex < (int) m_themeRows.size();



    return inRange ? m_themeRows[(size_t) m_themeIndex]->label : std::wstring (L"Theme");
}





////////////////////////////////////////////////////////////////////////////////
//
//  EmulatorCommands::GetMonitorColorLabel
//
////////////////////////////////////////////////////////////////////////////////

std::wstring EmulatorCommands::GetMonitorColorLabel() const
{
    bool  inRange = m_colorIndex >= 0 && (size_t) m_colorIndex < std::size (s_kMonitorColorRows);



    return inRange ? std::wstring (s_kMonitorColorRows[m_colorIndex]) : std::wstring (L"Color");
}





////////////////////////////////////////////////////////////////////////////////
//
//  EmulatorCommands::IsEmulationActive
//
//  Whether the machine is running as `language` starts it. A machine whose
//  mode differs from its setting has no active language, so any pick
//  restarts it: one that booted the emulation disk with the setting off, or
//  one whose emulation disk was missing when it started.
//
////////////////////////////////////////////////////////////////////////////////

bool EmulatorCommands::IsEmulationActive (Apple2EmulationLanguage language) const
{
    bool  isPicked = m_apple2Emulation && m_apple2Emulation() == language;



    return isPicked && IsApple2Mode() == (language != Apple2EmulationLanguage::None);
}





////////////////////////////////////////////////////////////////////////////////
//
//  EmulatorCommands::GetEmulationLabel
//
//  The mode the machine is in now. It is "Apple II" for emulation that a boot
//  of the emulation disk started, since the setting has no language then.
//
////////////////////////////////////////////////////////////////////////////////

std::wstring EmulatorCommands::GetEmulationLabel() const
{
    Apple2EmulationLanguage  language = m_apple2Emulation ? m_apple2Emulation().value_or (Apple2EmulationLanguage::None) : Apple2EmulationLanguage::None;
    const wchar_t          * state    = Apple2EmulationLanguages::GetLabel (language);



    if (!IsApple2Mode())
    {
        state = Apple2EmulationLanguages::GetLabel (Apple2EmulationLanguage::None);
    }
    else if (language == Apple2EmulationLanguage::None)
    {
        state = L"Apple II";
    }

    return std::format (L"Emulation: {}", state);
}





////////////////////////////////////////////////////////////////////////////////
//
//  EmulatorCommands::GetStatusFaceKey
//
//  Every status cell's label in one string, so the host can lay the bar out
//  again only when a value, and so a width, changed.
//
////////////////////////////////////////////////////////////////////////////////

std::wstring EmulatorCommands::GetStatusFaceKey() const
{
    std::wstring  key;



    for (const ToolbarRow & row : s_kStatusRows)
    {
        std::shared_ptr<const DxuiCommand>  cmd       = Find (row.id);
        bool                                isPresent = row.id != kIdEmulation || HasApple2Emulation();

        if (cmd != nullptr && isPresent)
        {
            key += cmd->GetShortText();
            key += L'\n';
        }
    }

    return key;
}





////////////////////////////////////////////////////////////////////////////////
//
//  EmulatorCommands::GetMenuEntries / GetMenuName / IsSeparator
//
////////////////////////////////////////////////////////////////////////////////

std::span<const EmulatorMenuEntry> EmulatorCommands::GetMenuEntries()
{
    return std::span<const EmulatorMenuEntry> (s_kMenuEntries, std::size (s_kMenuEntries));
}


const wchar_t * EmulatorCommands::GetMenuName (MainMenuId menu)
{
    // The & marks the Alt accelerator; "?" is a visible placeholder for a
    // menu id this function has not been taught about.
    const wchar_t *  name = L"?";



    switch (menu)
    {
    case MainMenuId::File:    name = L"&File";    break;
    case MainMenuId::Edit:    name = L"&Edit";    break;
    case MainMenuId::Machine: name = L"&Machine"; break;
    case MainMenuId::Disk:    name = L"&Storage"; break;
    case MainMenuId::View:    name = L"&View";    break;
    case MainMenuId::Help:    name = L"&Help";    break;
    case MainMenuId::Debug:   name = L"&Debug";   break;
    }

    return name;
}





////////////////////////////////////////////////////////////////////////////////
//
//  EmulatorCommands::IsSeparator
//
////////////////////////////////////////////////////////////////////////////////

bool EmulatorCommands::IsSeparator (const EmulatorMenuEntry & entry)
{
    return entry.commandId == 0;
}





////////////////////////////////////////////////////////////////////////////////
//
//  EmulatorCommands::GetDrive2Label
//
//  The second-drive row gives the action a click takes: attach the drive
//  when it is detached, detach it when it is attached. On the //c
//  (`isExternal`) the second drive is an external unit on the disk port, and
//  the row shows that, with X as its access key, since E is Casso Explorer's.
//
////////////////////////////////////////////////////////////////////////////////

std::wstring EmulatorCommands::GetDrive2Label (bool isExternal, bool isAttached)
{
    const wchar_t *  label = nullptr;



    if (isExternal)
    {
        label = isAttached ? L"Detach e&xternal drive" : L"Attach e&xternal drive";
    }
    else
    {
        label = isAttached ? L"Detac&h drive 2" : L"Attac&h drive 2";
    }

    return label;
}





////////////////////////////////////////////////////////////////////////////////
//
//  EmulatorCommands::GetRecorderPlaceLabel
//
//  Where a click on the recorder's place row moves it: into the drive dock
//  when it is on the desk, onto the desk when it is docked.
//
////////////////////////////////////////////////////////////////////////////////

std::wstring EmulatorCommands::GetRecorderPlaceLabel (bool isOnDesk)
{
    return isOnDesk ? L"Show the &cassette recorder in the drive dock" : L"Show the &cassette recorder on the desk";
}





////////////////////////////////////////////////////////////////////////////////
//
//  EmulatorCommands::GetFloppyPairPlaceLabel
//
//  Where a click on the floppy pair's row moves the two drives on the desk:
//  under the monitor when they are beside it, beside it when they are under.
//
////////////////////////////////////////////////////////////////////////////////

std::wstring EmulatorCommands::GetFloppyPairPlaceLabel (bool isBeside)
{
    return isBeside ? L"Show floppy drives below the &monitor" : L"Show floppy drives beside the &monitor";
}





////////////////////////////////////////////////////////////////////////////////
//
//  EmulatorCommands::GetDrivePlaceLabel
//
//  The label of the floppy or hard disk place row is where a click moves the
//  class's drives: into the drive dock when they are on the desk, onto the
//  desk when they are docked.
//
////////////////////////////////////////////////////////////////////////////////

std::wstring EmulatorCommands::GetDrivePlaceLabel (bool isHardDisk, bool isOnDesk)
{
    const wchar_t *  label = nullptr;



    if (isHardDisk)
    {
        label = isOnDesk ? L"Show &hard disks in the drive dock" : L"Show &hard disks on the desk";
    }
    else
    {
        label = isOnDesk ? L"Show f&loppy drives in the drive dock" : L"Show f&loppy drives on the desk";
    }

    return label;
}





////////////////////////////////////////////////////////////////////////////////
//
//  EmulatorCommands::EmitParityMarkdown
//
//  Emits the menu-command parity table as Markdown, generated from the same
//  entry table the menu itself is built from.
//
//  Generated rather than hand-written precisely because a hand-maintained
//  table of commands drifts the moment anyone adds a menu item. Reading the
//  live table means the document cannot disagree with the product -- and the
//  header says so, so nobody edits the output.
//
//  Mnemonic ampersands are STRIPPED from both the menu and the label, since
//  they are display markup for the menu bar and would read as literal
//  ampersands in Markdown.
//
//  Separators are skipped: they are layout, not commands, and have no id,
//  label, or accelerator to report.
//
//  Text is converted to UTF-8 because the output is a Markdown file; the menu
//  itself is wide throughout.
//
////////////////////////////////////////////////////////////////////////////////

std::string EmulatorCommands::EmitParityMarkdown()
{
    std::ostringstream  os;



    os << "# Menu Command Parity\n\n";
    os << "Auto-generated by `EmulatorCommands::EmitParityMarkdown` from the menu entry table. Do not edit by hand.\n\n";
    os << "| ID | Menu | Label | Accelerator |\n";
    os << "|----|------|-------|-------------|\n";

    for (const EmulatorMenuEntry & e : s_kMenuEntries)
    {
        const ShortcutCommand  * command       = EmulatorShortcuts::Find (e.commandId);
        char                     buf[256]      = {};
        const wchar_t          * menuName      = GetMenuName (e.menu);
        std::wstring             menuStripped;
        std::wstring             labelStripped;
        int                      mnIdx         = -1;
        wchar_t                  mnCh          = 0;
        char                     menuBuf[32]   = {};
        char                     labelBuf[128] = {};
        char                     accelBuf[64]  = {};

        if (IsSeparator (e))
        {
            continue;
        }

        DxuiMenuBar::ParseMnemonic (menuName,  menuStripped,  mnIdx, mnCh);
        DxuiMenuBar::ParseMnemonic (e.label,   labelStripped, mnIdx, mnCh);

        WideCharToMultiByte (CP_UTF8, 0, menuStripped.c_str(),  -1, menuBuf,  sizeof (menuBuf),  nullptr, nullptr);
        WideCharToMultiByte (CP_UTF8, 0, labelStripped.c_str(), -1, labelBuf, sizeof (labelBuf), nullptr, nullptr);

        if (command != nullptr && !command->defaults.empty())
        {
            std::wstring  text = ShortcutText::Format (command->defaults.front(), NullKeyboardLayoutInfo());

            WideCharToMultiByte (CP_UTF8, 0, text.c_str(), -1, accelBuf, sizeof (accelBuf), nullptr, nullptr);
        }

        snprintf (buf, sizeof (buf), "| %u | %s | %s | %s |\n", (unsigned) e.commandId, menuBuf, labelBuf, accelBuf);
        os << buf;
    }

    return os.str();
}





////////////////////////////////////////////////////////////////////////////////
//
//  EmulatorCommands::SetShortcutText
//
//  A menu row shows one shortcut, so a command with several shows its first.
//
////////////////////////////////////////////////////////////////////////////////

void EmulatorCommands::SetShortcutText (const ShortcutSet & shortcuts, const IKeyboardLayoutInfo & layout)
{
    for (const ShortcutCommand & shortcut : EmulatorShortcuts::GetCommands())
    {
        const std::vector<DxuiKeyStroke>  & strokes = shortcuts.GetStrokes (shortcut.commandId);
        std::shared_ptr<DxuiCommand>        command = FindMutable (shortcut.commandId);

        if (command != nullptr)
        {
            command->accelerator = strokes.empty() ? std::wstring() : ShortcutText::Format (strokes.front(), layout);
        }
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  EmulatorCommands::Dispatch
//
////////////////////////////////////////////////////////////////////////////////

void EmulatorCommands::Dispatch (WORD commandId) const
{
    if (m_dispatch)
    {
        m_dispatch (commandId);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  EmulatorCommands::Find / FindMutable
//
////////////////////////////////////////////////////////////////////////////////

std::shared_ptr<const DxuiCommand> EmulatorCommands::Find (int commandId) const
{
    for (const std::shared_ptr<DxuiCommand> & cmd : m_commands)
    {
        if (cmd->id == commandId)
        {
            return cmd;
        }
    }

    return nullptr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  EmulatorCommands::FindMutable
//
////////////////////////////////////////////////////////////////////////////////

std::shared_ptr<DxuiCommand> EmulatorCommands::FindMutable (int commandId)
{
    for (const std::shared_ptr<DxuiCommand> & cmd : m_commands)
    {
        if (cmd->id == commandId)
        {
            return cmd;
        }
    }

    return nullptr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  EmulatorCommands::RebuildActionTips
//
//  Reset and Power say which machine they act on, so the tips are composed
//  rather than fixed. Reset's also carries the reboot chord on a line of its
//  own, written as the two keycaps and nothing else: a chord is a picture of
//  which keys to press. The PC key used for the Apple key is on the Keyboard tab
//  in Settings, and repeating it in every tip with that key made each one wrap.
//
////////////////////////////////////////////////////////////////////////////////

void EmulatorCommands::RebuildActionTips()
{
    std::wstring                  machine = m_machineName.empty() ? std::wstring (L"machine") : m_machineName;
    std::wstring                  apple   = AppleKeyText::GetOpen();
    std::shared_ptr<DxuiCommand>  reset   = FindMutable (IDM_MACHINE_RESET);
    std::shared_ptr<DxuiCommand>  power   = FindMutable (IDM_MACHINE_POWERCYCLE);
    std::shared_ptr<DxuiCommand>  reboot  = FindMutable (IDM_MACHINE_REBOOT);



    if (reboot != nullptr)
    {
        reboot->tip = L"Reboot the " + machine;
    }

    if (reset != nullptr)
    {
        reset->tip = L"Reset the " + machine + L".\n" + apple + L" + Reset to reboot.";
    }

    if (power != nullptr)
    {
        power->tip = L"Power-cycle the " + machine + L" (Ctrl+click)";
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  EmulatorCommands::SetMachineDisplayName / SetFullscreen / SetMuted
//
//  One fullscreen button covers both directions, so its glyph and short
//  label follow the presentation the click would LEAVE, not the one it is
//  in. The volume entry's full label is the ACTION its click takes, which is
//  what its collapsed form shows as a tip.
//
////////////////////////////////////////////////////////////////////////////////

void EmulatorCommands::SetMachineDisplayName (const std::wstring & displayName)
{
    if (displayName != m_machineName)
    {
        m_machineName = displayName;
        RebuildActionTips();
    }
}


void EmulatorCommands::SetFullscreen (bool fullscreen)
{
    std::shared_ptr<DxuiCommand>  cmd = FindMutable (IDM_VIEW_FULLSCREEN);



    if (cmd != nullptr)
    {
        cmd->glyph      = fullscreen ? s_kGlyphRestore    : s_kGlyphFullscreen;
        cmd->shortLabel = fullscreen ? L"Exit full screen" : L"Full screen";
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  EmulatorCommands::SetPaused
//
//  Like full screen, one button covers both directions, so its label is what a
//  click does: Pause while running, Resume while paused.
//
////////////////////////////////////////////////////////////////////////////////

void EmulatorCommands::SetPaused (bool paused)
{
    std::shared_ptr<DxuiCommand>  cmd = FindMutable (IDM_MACHINE_PAUSE);



    if (cmd != nullptr)
    {
        cmd->glyph      = paused ? s_kGlyphResume : s_kGlyphPause;
        cmd->shortLabel = paused ? L"Resume"      : L"Pause";
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  EmulatorCommands::SetMachineList
//
//  One row per machine, checked while it is the running one. A pick reports
//  the row's index; the host turns it back into a machine and switches.
//
////////////////////////////////////////////////////////////////////////////////

void EmulatorCommands::SetMachineList (const std::vector<std::wstring> & displayNames, int activeIndex)
{
    m_machineRows.clear();

    for (size_t i = 0; i < displayNames.size(); i++)
    {
        std::shared_ptr<DxuiCommand>  cmd      = std::make_shared<DxuiCommand>();
        bool                          isActive = (int) i == activeIndex;

        cmd->id        = (int) i;
        cmd->label     = displayNames[i];
        cmd->isChecked = [isActive] () { return isActive; };
        cmd->dispatch  = [this, i] ()
        {
            if (m_onMachinePicked)
            {
                m_onMachinePicked (i);
            }
        };

        m_machineRows.push_back (std::move (cmd));
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  EmulatorCommands::GetMachineItems / GetSpeedItems / GetZoomItems
//
//  The zoom list is the preset sizes, then Reset view below a separator.
//
////////////////////////////////////////////////////////////////////////////////

std::vector<DxuiPopupMenuItem> EmulatorCommands::GetMachineItems() const
{
    std::vector<DxuiPopupMenuItem>  items;



    for (const std::shared_ptr<DxuiCommand> & cmd : m_machineRows)
    {
        items.push_back (DxuiPopupMenuItem::ForCommand (cmd));
    }

    return items;
}





////////////////////////////////////////////////////////////////////////////////
//
//  EmulatorCommands::GetSpeedItems
//
////////////////////////////////////////////////////////////////////////////////

std::vector<DxuiPopupMenuItem> EmulatorCommands::GetSpeedItems() const
{
    std::vector<DxuiPopupMenuItem>  items;



    for (const std::shared_ptr<DxuiCommand> & cmd : m_speedRows)
    {
        items.push_back (DxuiPopupMenuItem::ForCommand (cmd));
    }

    return items;
}





////////////////////////////////////////////////////////////////////////////////
//
//  EmulatorCommands::GetEmulationItems
//
////////////////////////////////////////////////////////////////////////////////

std::vector<DxuiPopupMenuItem> EmulatorCommands::GetEmulationItems() const
{
    std::vector<DxuiPopupMenuItem>  items;



    for (const std::shared_ptr<DxuiCommand> & cmd : m_emulationRows)
    {
        items.push_back (DxuiPopupMenuItem::ForCommand (cmd));
    }

    return items;
}





////////////////////////////////////////////////////////////////////////////////
//
//  EmulatorCommands::GetZoomItems
//
////////////////////////////////////////////////////////////////////////////////

std::vector<DxuiPopupMenuItem> EmulatorCommands::GetZoomItems()
{
    std::vector<DxuiPopupMenuItem>      items;
    std::shared_ptr<const DxuiCommand>  reset = Find (IDM_VIEW_RESET_SIZE);



    m_zoomRows.clear();

    for (int percent : s_kZoomPresets)
    {
        std::shared_ptr<DxuiCommand>  cmd = std::make_shared<DxuiCommand>();

        cmd->id        = percent;
        cmd->label     = std::format (L"{}%", percent);
        cmd->isChecked = [this, percent] () { return m_zoomPercent && m_zoomPercent() == percent; };
        cmd->dispatch  = [this, percent] ()
        {
            if (m_onZoomPicked)
            {
                m_onZoomPicked (percent);
            }
        };

        m_zoomRows.push_back (cmd);
        items.push_back (DxuiPopupMenuItem::ForCommand (cmd));
    }

    if (reset != nullptr)
    {
        items.push_back (DxuiPopupMenuItem::ForSeparator());
        items.push_back (DxuiPopupMenuItem::ForCommand (reset));
    }

    return items;
}





////////////////////////////////////////////////////////////////////////////////
//
//  EmulatorCommands::SetMuted
//
////////////////////////////////////////////////////////////////////////////////

void EmulatorCommands::SetMuted (bool muted)
{
    std::shared_ptr<DxuiCommand>  cmd = FindMutable (kIdVolume);



    if (cmd != nullptr)
    {
        cmd->glyph = muted ? s_kGlyphMuted : s_kGlyphVolume;
        cmd->label = muted ? L"Unmute"     : L"Mute";
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  EmulatorCommands::SetThemeNames
//
//  One row per theme, checked while it is the active one. The rows are
//  rebuilt only here, so a toolbar holding the previous list must be handed
//  GetThemeItems() again by the caller.
//
////////////////////////////////////////////////////////////////////////////////

void EmulatorCommands::SetThemeNames (const std::vector<std::wstring> & displayNames)
{
    m_themeRows.clear();

    for (size_t i = 0; i < displayNames.size(); i++)
    {
        std::shared_ptr<DxuiCommand>  cmd = std::make_shared<DxuiCommand>();

        cmd->id        = (int) i;
        cmd->label     = displayNames[i];
        cmd->isChecked = [this, i] () { return (int) i == m_themeIndex; };

        m_themeRows.push_back (std::move (cmd));
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  EmulatorCommands::BuildMenuItems
//
//  One item list per title, in the table's order under each.
//
////////////////////////////////////////////////////////////////////////////////

std::vector<DxuiMenuBarItem> EmulatorCommands::BuildMenuItems() const
{
    std::vector<DxuiMenuBarItem>  items;



    items.reserve (kMenuCount);

    for (int m = 0; m < kMenuCount; m++)
    {
        DxuiMenuBarItem  topItem;

        topItem.label = GetMenuName ((MainMenuId) m);

        if ((MainMenuId) m == MainMenuId::Disk)
        {
            topItem.submenu = BuildStorageItems ({}, false);
            items.push_back (std::move (topItem));
            continue;
        }

        for (const EmulatorMenuEntry & e : s_kMenuEntries)
        {
            if (e.menu != (MainMenuId) m)
            {
                continue;
            }

            if (IsSeparator (e))
            {
                topItem.submenu.push_back (DxuiPopupMenuItem::ForSeparator());
            }
            else
            {
                topItem.submenu.push_back (DxuiPopupMenuItem::ForCommand (Find (e.commandId)));
            }
        }

        items.push_back (std::move (topItem));
    }

    return items;
}





////////////////////////////////////////////////////////////////////////////////
//
//  EmulatorCommands::BuildStorageItems
//
//  A drive's access key is the digit its title ends with, the drive number or
//  SCSI ID, when no earlier drive has it.
//
////////////////////////////////////////////////////////////////////////////////

std::vector<DxuiPopupMenuItem> EmulatorCommands::BuildStorageItems (std::vector<StorageDriveMenu> drives, bool isDrive2Attached) const
{
    std::vector<DxuiPopupMenuItem>  items;



    for (StorageDriveMenu & drive : drives)
    {
        std::shared_ptr<DxuiCommand>  parent = std::make_shared<DxuiCommand>();

        parent->label = drive.title;

        if (!drive.title.empty() && iswdigit (drive.title.back()))
        {
            parent->label.insert (drive.title.size() - 1, 1, L'&');
        }

        items.push_back (DxuiPopupMenuItem::ForSubmenu (parent, std::move (drive.rows)));
    }

    items.push_back (DxuiPopupMenuItem::ForSeparator());

    for (const EmulatorMenuEntry & e : s_kMenuEntries)
    {
        if (e.menu != MainMenuId::Disk || e.isInDriveMenu || (e.commandId == IDM_STORAGE_DRIVE2 && isDrive2Attached))
        {
            continue;
        }

        items.push_back (IsSeparator (e) ? DxuiPopupMenuItem::ForSeparator() : DxuiPopupMenuItem::ForCommand (Find (e.commandId)));
    }

    DxuiAccessKeys::MakeUnique (items);

    return items;
}





////////////////////////////////////////////////////////////////////////////////
//
//  EmulatorCommands::GetThemeItems / GetMonitorItems
//
////////////////////////////////////////////////////////////////////////////////

std::vector<DxuiPopupMenuItem> EmulatorCommands::GetThemeItems() const
{
    std::vector<DxuiPopupMenuItem>  items;



    for (const std::shared_ptr<DxuiCommand> & cmd : m_themeRows)
    {
        items.push_back (DxuiPopupMenuItem::ForCommand (cmd));
    }

    return items;
}





////////////////////////////////////////////////////////////////////////////////
//
//  EmulatorCommands::GetMonitorItems
//
////////////////////////////////////////////////////////////////////////////////

std::vector<DxuiPopupMenuItem> EmulatorCommands::GetMonitorItems() const
{
    std::vector<DxuiPopupMenuItem>  items;



    for (const std::shared_ptr<DxuiCommand> & cmd : m_colorRows)
    {
        items.push_back (DxuiPopupMenuItem::ForCommand (cmd));
    }

    items.push_back (DxuiPopupMenuItem::ForSeparator());
    items.push_back (DxuiPopupMenuItem::ForCommand (m_crtSettings));

    return items;
}





////////////////////////////////////////////////////////////////////////////////
//
//  EmulatorCommands::SetPicker
//
//  A submenu row for each player, labeled with what is playing for that
//  player. The rows carry no ids of their own: controllers come and go, so
//  each entry is identified by what it was built from, which its dispatch
//  captures.
//
////////////////////////////////////////////////////////////////////////////////

void EmulatorCommands::SetPicker (const InputModeRules::Picker & picker)
{
    size_t  player = 0;



    m_picker = picker;

    //  Dropping the previous rows frees only those nothing else holds. A menu
    //  on screen shares ownership of its rows, and a dispatching surface holds
    //  the row it is dispatching, so a rebuild during either leaves them alive.
    m_playerItems.clear();

    for (player = 0; player < m_picker.rows.size(); player++)
    {
        std::shared_ptr<DxuiCommand>  row = std::make_shared<DxuiCommand>();

        row->id    = (int) player;
        row->label = m_picker.rows[player].label;

        m_playerItems.push_back (DxuiPopupMenuItem::ForSubmenu (row, BuildPlayerSubmenu (player, m_picker.rows[player])));
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  EmulatorCommands::BuildPlayerSubmenu
//
//  Under a "Controller" heading, the player's entries, exactly one checked;
//  below a separator and a "Mode" heading, the player's modes, one checked;
//  then the "Profile" section below another separator while a controller
//  plays there.
//
//  EACH ENTRY CARRIES WHAT IT PICKS BY VALUE, rather than an index to look up
//  when it is clicked. The list is rebuilt whenever a controller comes or
//  goes, and that changes its LENGTH, so an index captured when the row was
//  built picks a DIFFERENT entry afterwards: a user picking the keys off a
//  list built a moment earlier landed on the mouse, which takes the pointer.
//
////////////////////////////////////////////////////////////////////////////////

std::vector<DxuiPopupMenuItem> EmulatorCommands::BuildPlayerSubmenu (
    size_t                             player,
    const InputModeRules::PlayerRow  & row)
{
    std::vector<DxuiPopupMenuItem>  items;
    size_t                          i     = 0;



    items.push_back (DxuiPopupMenuItem::ForHeader (L"Controller"));

    for (i = 0; i < row.choices.size(); i++)
    {
        std::shared_ptr<DxuiCommand>  cmd       = std::make_shared<DxuiCommand>();
        PlayerEntry                   entry     = row.choices[i].entry;
        bool                          isChecked = row.choices[i].isChecked;

        cmd->id        = (int) i;
        cmd->label     = row.choices[i].label;
        cmd->isChecked = [isChecked] () { return isChecked; };

        cmd->dispatch  = [this, player, entry] ()
        {
            if (m_onPlayerPicked)
            {
                m_onPlayerPicked (player, entry);
            }
        };

        items.push_back (DxuiPopupMenuItem::ForCommand (cmd));
    }

    if (!row.modes.empty())
    {
        items.push_back (DxuiPopupMenuItem::ForSeparator());
        items.push_back (DxuiPopupMenuItem::ForHeader (L"Mode"));
        AddModeChoices (player, row.modes, items);
    }

    if (row.profiles.has_value())
    {
        items.push_back (DxuiPopupMenuItem::ForSeparator());
        AddProfileSection (row.profiles.value(), items);
    }

    return items;
}





////////////////////////////////////////////////////////////////////////////////
//
//  EmulatorCommands::AddModeChoices
//
//  Each mode carries its player and mode by value, as the entries do, so a
//  row from a list rebuilt since still sets what it shows.
//
////////////////////////////////////////////////////////////////////////////////

void EmulatorCommands::AddModeChoices (
    size_t                                                 player,
    const std::vector<InputModeRules::PlayerModeChoice>  & modes,
    std::vector<DxuiPopupMenuItem>                       & items)
{
    size_t  i = 0;



    for (i = 0; i < modes.size(); i++)
    {
        std::shared_ptr<DxuiCommand>  cmd       = std::make_shared<DxuiCommand>();
        PlayerMode                    mode      = modes[i].mode;
        bool                          isChecked = modes[i].isChecked;
        bool                          isEnabled = modes[i].isEnabled;

        cmd->id        = (int) i;
        cmd->label     = modes[i].label;
        cmd->isChecked = [isChecked] () { return isChecked; };
        cmd->isEnabled = [isEnabled] () { return isEnabled; };

        cmd->dispatch  = [this, player, mode] ()
        {
            if (m_onPlayerMode)
            {
                m_onPlayerMode (player, mode);
            }
        };

        items.push_back (DxuiPopupMenuItem::ForCommand (cmd));
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  EmulatorCommands::AddProfileSection
//
//  The controller's description as a header, its profiles of the mode in
//  effect with the active one checked, and New... last. The mode's built-in
//  profile leads the list, and picking it records no choice, so the
//  controller plays it until another is picked.
//
//  Each section has its own New..., which carries the section's controller:
//  a new profile belongs to that controller's model, not to whichever
//  controller Settings would otherwise open on.
//
////////////////////////////////////////////////////////////////////////////////

void EmulatorCommands::AddProfileSection (
    const InputModeRules::PlayerProfileSection  & section,
    std::vector<DxuiPopupMenuItem>              & items)
{
    std::shared_ptr<DxuiCommand>  newProfile  = std::make_shared<DxuiCommand>();
    ControllerUnitKey             sectionUnit = section.unit;
    size_t                        i           = 0;



    items.push_back (DxuiPopupMenuItem::ForHeader (section.header));

    for (i = 0; i < section.names.size(); i++)
    {
        std::shared_ptr<DxuiCommand>  cmd       = std::make_shared<DxuiCommand>();
        ControllerUnitKey             unit      = section.unit;
        std::string                   name      = (i == 0) ? std::string() : section.names[i];
        bool                          isChecked = i == section.checked;

        cmd->id        = (int) i;
        cmd->label     = TextEncoding::NarrowToWide (section.names[i]);
        cmd->isChecked = [isChecked] () { return isChecked; };

        // The row carries its controller and name by value, so a row from a
        // list rebuilt since still picks the profile it shows, for the
        // controller it was shown for.
        cmd->dispatch  = [this, unit, name] ()
        {
            if (m_onProfilePicked)
            {
                m_onProfilePicked (unit, name);
            }
        };

        items.push_back (DxuiPopupMenuItem::ForCommand (cmd));
    }

    newProfile->label    = L"New...";
    newProfile->dispatch = [this, sectionUnit] ()
    {
        if (m_onNewProfile)
        {
            m_onNewProfile (sectionUnit);
        }
    };

    items.push_back (DxuiPopupMenuItem::ForCommand (newProfile));
}





////////////////////////////////////////////////////////////////////////////////
//
//  EmulatorCommands::SetMouseModeFns
//
////////////////////////////////////////////////////////////////////////////////

void EmulatorCommands::SetMouseModeFns (std::function<bool()> isOn,
                                        std::function<bool()> isOffered,
                                        std::function<void()> toggle)
{
    std::shared_ptr<DxuiCommand>  mouse = FindMutable (kIdMouse);



    if (mouse == nullptr)
    {
        return;
    }

    mouse->isChecked = std::move (isOn);
    mouse->isEnabled = std::move (isOffered);
    mouse->dispatch  = std::move (toggle);
}





////////////////////////////////////////////////////////////////////////////////
//
//  EmulatorCommands::GetPickerLabel
//
////////////////////////////////////////////////////////////////////////////////

std::wstring EmulatorCommands::GetPickerLabel() const
{
    return m_picker.label;
}





////////////////////////////////////////////////////////////////////////////////
//
//  EmulatorCommands::GetPickerLabelPriority
//
//  The controller cell's label priority: labeled at every width while a
//  controller, the arrow keys or the mouse paddle drives the game port, and
//  dropped after the theme's while nothing does.
//
////////////////////////////////////////////////////////////////////////////////

int EmulatorCommands::GetPickerLabelPriority() const
{
    return (m_picker.driver == InputModeRules::PickerDriver::None) ? 2 : -1;
}





////////////////////////////////////////////////////////////////////////////////
//
//  EmulatorCommands::GetPickerOverflowPriority
//
//  The controller cell's See more priority: after only the volume while a
//  controller, the arrow keys or the mouse paddle drives the game port, and
//  after the theme while nothing does.
//
////////////////////////////////////////////////////////////////////////////////

int EmulatorCommands::GetPickerOverflowPriority() const
{
    return (m_picker.driver == InputModeRules::PickerDriver::None) ? 2 : 10;
}





////////////////////////////////////////////////////////////////////////////////
//
//  EmulatorCommands::GetPickerGlyph
//
////////////////////////////////////////////////////////////////////////////////

InputMonoGlyphKind EmulatorCommands::GetPickerGlyph() const
{
    InputMonoGlyphKind  glyph = InputMonoGlyphKind::Gamepad;



    switch (m_picker.driver)
    {
        case InputModeRules::PickerDriver::ArrowKeys:   glyph = InputMonoGlyphKind::Keys;   break;
        case InputModeRules::PickerDriver::MousePaddle: glyph = InputMonoGlyphKind::Paddle; break;

        // A wheel draws as a joystick: an icon for a device almost nobody
        // will plug into an Apple II is not worth a drawing of its own.
        case InputModeRules::PickerDriver::Controller:
            glyph = (m_picker.formFactor == ControllerFormFactor::Gamepad) ? InputMonoGlyphKind::Gamepad
                                                                           : InputMonoGlyphKind::Joystick;
            break;

        case InputModeRules::PickerDriver::None:
        default:
            break;
    }

    return glyph;
}





////////////////////////////////////////////////////////////////////////////////
//
//  EmulatorCommands::GetPlayerItems
//
////////////////////////////////////////////////////////////////////////////////

std::vector<DxuiPopupMenuItem> EmulatorCommands::GetPlayerItems() const
{
    return m_playerItems;
}





////////////////////////////////////////////////////////////////////////////////
//
//  EmulatorCommands::GetPaddlePickerItems
//
//  What the paddle picker lists: the player rows, then Controller settings...
//  below a separator, so the settings for the controllers in play are one
//  click from where they were chosen. The Joyport has no row of its own: it
//  is on while a player's mode, in that player's submenu, puts the player in
//  one of its jacks.
//
////////////////////////////////////////////////////////////////////////////////

std::vector<DxuiPopupMenuItem> EmulatorCommands::GetPaddlePickerItems() const
{
    std::vector<DxuiPopupMenuItem>      items    = GetPlayerItems();
    std::shared_ptr<const DxuiCommand>  settings = Find (IDM_VIEW_CONTROLLER_SETTINGS);



    if (settings != nullptr)
    {
        items.push_back (DxuiPopupMenuItem::ForSeparator());
        items.push_back (DxuiPopupMenuItem::ForCommand (settings));
    }

    return items;
}





////////////////////////////////////////////////////////////////////////////////
//
//  EmulatorCommands::MakeEntries
//
//  One strip entry per row. The settings gear is pinned at the right edge.
//  It and the Machine configuration button are never labeled.
//
////////////////////////////////////////////////////////////////////////////////

std::vector<DxuiToolbar::Entry> EmulatorCommands::MakeEntries (std::span<const ToolbarRow> rows) const
{
    std::vector<DxuiToolbar::Entry>  entries;



    for (const ToolbarRow & row : rows)
    {
        DxuiToolbar::Entry  e;

        e.command       = Find (row.id);
        e.kind          = row.kind;
        e.group         = row.group;
        e.labelPriority    = row.priority;
        e.overflowPriority = row.rank;
        e.vectorIcon       = (row.id == IDM_DISK_OPEN_CASSO_EXPLORER) ? &s_kExplorerIcon : nullptr;
        e.trailing      = row.trailing;
        e.iconOnly      = row.id == IDM_VIEW_SETTINGS || row.id == IDM_MACHINE_CONFIGURATION;
        e.pinned        = row.trailing;

        entries.push_back (std::move (e));
    }

    return entries;
}





////////////////////////////////////////////////////////////////////////////////
//
//  EmulatorCommands::BuildToolbar
//
//  The actions. The printer entry follows card presence: no card, no
//  printer button. The power button needs Ctrl, since one click would discard
//  the machine's memory and history, and its tip is the hint without Ctrl.
//
////////////////////////////////////////////////////////////////////////////////

void EmulatorCommands::BuildToolbar (DxuiToolbar & toolbar, PrinterStatusLed & led)
{
    std::vector<DxuiToolbar::Entry>  entries = MakeEntries (s_kToolbarRows);
    std::shared_ptr<DxuiCommand>     printer = FindMutable (IDM_PRINTER_PREVIEW);



    if (printer != nullptr)
    {
        printer->isEnabled = [&led] () { return led.IsPresent(); };
    }

    for (DxuiToolbar::Entry & e : entries)
    {
        if (e.command != nullptr && e.command->id == IDM_PRINTER_PREVIEW)
        {
            e.decoration = led.MakeDecoration();
        }
        else if (e.command != nullptr && e.command->id == IDM_MACHINE_POWERCYCLE)
        {
            e.needsCtrl     = true;
            e.onWithoutCtrl = [this, command = e.command] () { if (m_onHint) { m_onHint (command->tip); } };
        }
    }

    toolbar.SetLabelCollapse   (true);
    toolbar.SetTightGroupGapDp (kTightGroupGapDp);
    toolbar.SetBandDp          (kToolbarBandDp);
    toolbar.SetEntries         (std::move (entries));
}





////////////////////////////////////////////////////////////////////////////////
//
//  EmulatorCommands::BuildStatusBar
//
//  The state cells. The volume cell's click toggles mute on the flyout,
//  handled there rather than dispatched, because the flyout owns state the
//  slider reads back and a round trip through the command path would put it
//  behind the slider. The input rows dispatch directly, so that
//  picker doesn't take a sink.
//
////////////////////////////////////////////////////////////////////////////////

void EmulatorCommands::BuildStatusBar (DxuiToolbar & bar, VolumeFlyout & volume)
{
    std::vector<DxuiToolbar::Entry>  entries = MakeEntries (s_kStatusRows);
    std::shared_ptr<DxuiCommand>     mute    = FindMutable (kIdVolume);



    if (mute != nullptr)
    {
        mute->dispatch = [&volume] () { volume.ToggleMute(); };
    }

    for (DxuiToolbar::Entry & e : entries)
    {
        int  id = (e.command != nullptr) ? e.command->id : 0;

        e.centered = (id == kIdPaddle);
        e.trailing = e.trailing || id == kIdMouse || id == kIdColor || id == kIdTheme;

        if (id == kIdPaddle)
        {
            e.decoration = MakePickerDecoration();
        }
        else if (id == kIdVolume)
        {
            e.iconOnly = true;
        }
        else if (id == kIdEmulation)
        {
            e.isPresent = [this] () { return HasApple2Emulation(); };
        }
    }

    bar.SetLabelCollapse   (true);
    bar.SetTightGroupGapDp (kStatusGroupGapDp);
    bar.SetGroupGapDp      (kStatusGroupGapDp);
    bar.SetGroupSeparators (true);
    bar.SetBarPadDp        (kStatusBarPadDp);
    bar.SetChevrons        (false);
    bar.SetBandDp          (kStatusBandDp);
    bar.SetOpensAbove      (true);
    bar.SetEntries         (std::move (entries));
    bar.SetFlyoutControl   (kIdVolume, &volume, VolumeFlyout::kPanelDp);
    bar.SetInlineIcon      (s_kchSlotCard, &s_kSlotCardIcon);
    bar.SetDropDownItems   (kIdMachine,   GetMachineItems());
    bar.SetDropDownItems   (kIdSpeed,     GetSpeedItems());
    bar.SetDropDownItems   (kIdEmulation, GetEmulationItems());
    bar.SetDropDownItems   (kIdTheme,     GetThemeItems());
    bar.SetDropDownItems   (kIdColor,     GetMonitorItems());
    bar.SetDropDownItems   (kIdPaddle,    GetPaddlePickerItems());
    bar.SetDropDownItems   (kIdZoom,      GetZoomItems());
}





////////////////////////////////////////////////////////////////////////////////
//
//  EmulatorCommands::MakePickerDecoration
//
//  The controller cell draws its icon itself, because the icon tracks the
//  DEVICE: a gamepad, a stick, the paddle or the arrow keys. A font glyph
//  cannot follow that, and MDL2 has no Apple paddle anyway.
//
////////////////////////////////////////////////////////////////////////////////

DxuiToolbar::DecorationFn EmulatorCommands::MakePickerDecoration()
{
    return [this] (IDxuiPainter             & painter,
                   const IDxuiTheme         & theme,
                   const DxuiToolbarIconBox & icon,
                   bool                       collapsed)
    {
        RECT  box = { (LONG) icon.x,
                      (LONG) (icon.top + (icon.rowH - icon.size) * 0.5f),
                      (LONG) (icon.x + icon.size),
                      (LONG) (icon.top + (icon.rowH + icon.size) * 0.5f) };



        UNREFERENCED_PARAMETER (collapsed);

        InputMonoGlyphs::Paint (painter, GetPickerGlyph(), box, theme.ButtonText());
    };
}





