#include "Pch.h"

#include "EmulatorShortcuts.h"

#include "ShortcutSet.h"
#include "Ui/Chrome/EmulatorCommands.h"
#include "resource.h"





//  A command's name is its menu in lower case, a period, and the command in
//  camel case. Names are saved in UserPrefs.json: never change a released one.
struct ShortcutNameRow
{
    WORD          commandId;
    const char  * name;
};


static constexpr ShortcutNameRow  s_kNameRows[] =
{
    { IDM_FILE_SAVE_STATE,           "file.saveState"               },
    { IDM_FILE_LOAD_STATE,           "file.loadState"               },
    { IDM_PRINTER_PREVIEW,           "file.printerPreview"          },
    { IDM_PRINTER_COPY,              "file.copyPrintout"            },
    { IDM_PRINTER_DISCARD,           "file.discardPrintout"         },
    { IDM_FILE_EXIT,                 "file.exit"                    },
    { IDM_EDIT_COPY_TEXT,            "edit.copyScreenText"          },
    { IDM_EDIT_COPY_SCREENSHOT,      "edit.copyScreenshot"          },
    { IDM_EDIT_PASTE,                "edit.paste"                   },
    { IDM_MACHINE_RESET,             "machine.reset"                },
    { IDM_MACHINE_RESET_KEY,         "machine.resetKey"             },
    { IDM_MACHINE_POWERCYCLE,        "machine.powerCycle"           },
    { IDM_MACHINE_REBOOT,            "machine.reboot"               },
    { IDM_MACHINE_PAUSE,             "machine.pause"                },
    { IDM_MACHINE_ARROWS_JOYSTICK,   "machine.arrowsToJoystick"     },
    { IDM_MACHINE_ARROWS_PADDLE,     "machine.mouseToPaddle"        },
    { IDM_MACHINE_CONFIGURATION,     "machine.configuration"        },
    { IDM_VIEW_CONTROLLER_SETTINGS,  "machine.controllerSettings"   },
    { IDM_DISK_INSERT1,              "storage.insert1"              },
    { IDM_DISK_EJECT1,               "storage.eject1"               },
    { IDM_DISK_WP1,                  "storage.writeProtect1"        },
    { IDM_DISK_SALVAGE1,             "storage.salvage1"             },
    { IDM_DISK_INSPECT1,             "storage.inspect1"             },
    { IDM_DISK_THUMBNAIL1,           "storage.saveThumbnail1"       },
    { IDM_STORAGE_ATTACH_APPLE35,    "storage.attach35Drive"        },
    { IDM_STORAGE_ATTACH_FLOPPY,     "storage.attach525Drive"       },
    { IDM_STORAGE_DRIVE2,            "storage.attachDrive2"         },
    { IDM_DISK_INSERT2,              "storage.insert2"              },
    { IDM_DISK_EJECT2,               "storage.eject2"               },
    { IDM_DISK_WP2,                  "storage.writeProtect2"        },
    { IDM_DISK_SALVAGE2,             "storage.salvage2"             },
    { IDM_DISK_INSPECT2,             "storage.inspect2"             },
    { IDM_DISK_THUMBNAIL2,           "storage.saveThumbnail2"       },
    { IDM_DISK_INSERT3,              "storage.insert3"              },
    { IDM_DISK_EJECT3,               "storage.eject3"               },
    { IDM_DISK_WP3,                  "storage.writeProtect3"        },
    { IDM_DISK_SALVAGE3,             "storage.salvage3"             },
    { IDM_DISK_INSPECT3,             "storage.inspect3"             },
    { IDM_DISK_THUMBNAIL3,           "storage.saveThumbnail3"       },
    { IDM_DISK_INSERT4,              "storage.insert4"              },
    { IDM_DISK_EJECT4,               "storage.eject4"               },
    { IDM_DISK_WP4,                  "storage.writeProtect4"        },
    { IDM_DISK_SALVAGE4,             "storage.salvage4"             },
    { IDM_DISK_INSPECT4,             "storage.inspect4"             },
    { IDM_DISK_THUMBNAIL4,           "storage.saveThumbnail4"       },
    { IDM_STORAGE_RECORDER,          "storage.attachRecorder"       },
    { IDM_TAPE_INSERT,               "storage.insertTape"           },
    { IDM_TAPE_PLAY,                 "storage.playTape"             },
    { IDM_TAPE_STOP,                 "storage.stopTape"             },
    { IDM_TAPE_REWIND,               "storage.rewindTape"           },
    { IDM_TAPE_FASTFORWARD,          "storage.fastForwardTape"      },
    { IDM_TAPE_EJECT,                "storage.ejectTape"            },
    { IDM_DISK_OPEN_CASSO_EXPLORER,  "storage.browseDisks"          },
    { IDM_VIEW_FULLSCREEN,           "view.fullScreen"              },
    { IDM_VIEW_AUTOHIDE_DRIVES,      "view.autoHideDrives"          },
    { IDM_VIEW_FLOPPIES_ON_DESK,     "view.floppiesOnDesk"          },
    { IDM_VIEW_HARD_DISKS_ON_DESK,   "view.hardDisksOnDesk"         },
    { IDM_VIEW_RECORDER_ON_DESK,     "view.recorderOnDesk"          },
    { IDM_VIEW_FLOPPY_PAIR_BESIDE,   "view.floppiesBesideMonitor"   },
    { IDM_VIEW_DRIVE_STRIP,          "view.driveStrip"              },
    { IDM_VIEW_STATUS_BAR,           "view.statusBar"               },
    { IDM_VIEW_MONITOR_FRAME,        "view.monitorFrame"            },
    { IDM_VIEW_SWITCH_BAR,           "view.switchBar"               },
    { IDM_VIEW_APPLE3_CASE,          "view.apple3Case"              },
    { IDM_VIEW_ZOOM_IN,              "view.zoomIn"                  },
    { IDM_VIEW_ZOOM_OUT,             "view.zoomOut"                 },
    { IDM_VIEW_RESET_SIZE,           "view.resetView"               },
    { IDM_VIEW_FRAME_RATE,           "view.frameRate"               },
    { IDM_VIEW_SCENE_VIEW,           "view.scenePose"               },
    { IDM_VIEW_SETTINGS,             "view.settings"                },
    { IDM_MACHINE_STEP,              "debug.step"                   },
    { IDM_VIEW_DISK2_LOG,            "debug.diskLog"                },
    { IDM_VIEW_INPUT_LOG,            "debug.inputLog"               },
    { IDM_VIEW_DEBUGGER,             "debug.debugger"               },
    { IDM_DEBUG_RESTART,             "debug.restart"                },
    { IDM_DEBUG_SAVE_TRACE,          "debug.saveTrace"              },
    { IDM_HELP_KEYMAP,               "help.keyboardMap"             },
    { IDM_HELP_CHECK_UPDATES,        "help.checkForUpdates"         },
    { IDM_HELP_ABOUT,                "help.about"                   },
};


//  The default shortcuts: the key, then Ctrl, Alt, and Shift. A command's
//  first row is the one its menu row shows.
struct ShortcutDefaultRow
{
    WORD           commandId;
    DxuiKeyStroke  stroke;
};


static constexpr ShortcutDefaultRow  s_kDefaultRows[] =
{
    { IDM_EDIT_COPY_TEXT,            { 'C',           true,  false, true  } },
    { IDM_EDIT_COPY_SCREENSHOT,      { 'C',           true,  true,  false } },
    { IDM_EDIT_PASTE,                { 'V',           true,  false, false } },
    { IDM_MACHINE_RESET,             { VK_F12,        true,  false, false } },
    { IDM_MACHINE_RESET_KEY,         { VK_F12,        false, false, false } },
    { IDM_MACHINE_POWERCYCLE,        { 'P',           true,  true,  false } },
    { IDM_MACHINE_REBOOT,            { 'R',           true,  true,  false } },
    { IDM_MACHINE_REBOOT,            { VK_CANCEL,     true,  true,  false } },
    { IDM_MACHINE_PAUSE,             { VK_PAUSE,      false, false, false } },
    { IDM_MACHINE_ARROWS_JOYSTICK,   { 'J',           true,  false, true  } },
    { IDM_MACHINE_CONFIGURATION,     { VK_OEM_COMMA,  true,  false, true  } },
    { IDM_DISK_INSERT1,              { '1',           true,  false, false } },
    { IDM_DISK_EJECT1,               { '1',           true,  false, true  } },
    { IDM_DISK_INSERT2,              { '2',           true,  false, false } },
    { IDM_DISK_EJECT2,               { '2',           true,  false, true  } },
    { IDM_DISK_INSERT3,              { '3',           true,  false, false } },
    { IDM_DISK_EJECT3,               { '3',           true,  false, true  } },
    { IDM_DISK_INSERT4,              { '4',           true,  false, false } },
    { IDM_DISK_EJECT4,               { '4',           true,  false, true  } },
    { IDM_VIEW_FULLSCREEN,           { VK_RETURN,     false, true,  false } },
    { IDM_VIEW_DRIVE_STRIP,          { VK_F8,         false, false, false } },
    { IDM_VIEW_ZOOM_IN,              { VK_OEM_PLUS,   true,  false, false } },
    { IDM_VIEW_ZOOM_IN,              { VK_OEM_PLUS,   true,  false, true  } },
    { IDM_VIEW_ZOOM_IN,              { VK_ADD,        true,  false, false } },
    { IDM_VIEW_ZOOM_OUT,             { VK_OEM_MINUS,  true,  false, false } },
    { IDM_VIEW_ZOOM_OUT,             { VK_SUBTRACT,   true,  false, false } },
    { IDM_VIEW_RESET_SIZE,           { '0',           true,  false, false } },
    { IDM_VIEW_SETTINGS,             { VK_OEM_COMMA,  true,  false, false } },
    { IDM_MACHINE_STEP,              { VK_F11,        false, false, false } },
    { IDM_VIEW_DISK2_LOG,            { 'D',           true,  false, true  } },
    { IDM_VIEW_INPUT_LOG,            { 'I',           true,  false, true  } },
    { IDM_VIEW_DEBUGGER,             { VK_F7,         false, false, false } },
    { IDM_HELP_KEYMAP,               { VK_F1,         false, false, false } },
};





////////////////////////////////////////////////////////////////////////////////
//
//  GetCommands
//
////////////////////////////////////////////////////////////////////////////////

const std::vector<ShortcutCommand> & EmulatorShortcuts::GetCommands()
{
    static const std::vector<ShortcutCommand>  s_commands = BuildCommands();



    return s_commands;
}





////////////////////////////////////////////////////////////////////////////////
//
//  BuildCommands
//
//  The menu and the label are the menu table's, so a row added there with no
//  name here has an empty name, which a unit test reports. Paste is Ctrl+V in
//  every Windows program, so it is fixed.
//
////////////////////////////////////////////////////////////////////////////////

std::vector<ShortcutCommand> EmulatorShortcuts::BuildCommands()
{
    std::vector<ShortcutCommand>  commands;
    ShortcutCommand               resetKey;



    for (const EmulatorMenuEntry & entry : EmulatorCommands::GetMenuEntries())
    {
        ShortcutCommand  command;
        int              mnemonicIndex = -1;
        wchar_t          mnemonic      = 0;

        if (EmulatorCommands::IsSeparator (entry))
        {
            continue;
        }

        command.commandId = entry.commandId;
        command.menu      = entry.menu;
        command.isFixed   = entry.commandId == IDM_EDIT_PASTE;

        DxuiMenuBar::ParseMnemonic (entry.label, command.label, mnemonicIndex, mnemonic);

        if (command.label.ends_with (L"..."))
        {
            command.label.resize (command.label.size() - 3);
        }

        commands.push_back (std::move (command));
    }

    std::ranges::stable_sort (commands, {}, [] (const ShortcutCommand & command) { return *command.menu; });

    resetKey.commandId = IDM_MACHINE_RESET_KEY;
    resetKey.label     = L"Reset key";
    commands.push_back (std::move (resetKey));

    for (ShortcutCommand & command : commands)
    {
        for (const ShortcutNameRow & row : s_kNameRows)
        {
            if (row.commandId == command.commandId)
            {
                command.name = row.name;
            }
        }

        for (const ShortcutDefaultRow & row : s_kDefaultRows)
        {
            if (row.commandId == command.commandId)
            {
                command.defaults.push_back (row.stroke);
            }
        }
    }

    return commands;
}





////////////////////////////////////////////////////////////////////////////////
//
//  Find / FindByName
//
////////////////////////////////////////////////////////////////////////////////

const ShortcutCommand * EmulatorShortcuts::Find (WORD commandId)
{
    auto  it = std::ranges::find (GetCommands(), commandId, &ShortcutCommand::commandId);



    return (it != GetCommands().end()) ? &*it : nullptr;
}


const ShortcutCommand * EmulatorShortcuts::FindByName (std::string_view name)
{
    auto  it = std::ranges::find (GetCommands(), name, &ShortcutCommand::name);



    return (it != GetCommands().end()) ? &*it : nullptr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  IsFixedStroke
//
////////////////////////////////////////////////////////////////////////////////

bool EmulatorShortcuts::IsFixedStroke (const DxuiKeyStroke & stroke)
{
    return std::ranges::any_of (GetCommands(), [&stroke] (const ShortcutCommand & command)
    {
        return command.isFixed && std::ranges::find (command.defaults, stroke) != command.defaults.end();
    });
}





////////////////////////////////////////////////////////////////////////////////
//
//  MakeAccelerators
//
//  TranslateAccelerator matches the modifiers exactly, so a reset with an
//  Apple key down does not match when that key is Alt. While Alt is an Apple
//  key, each reset stroke without Alt also has a row with it, unless another
//  command has that stroke. A reset shortcut the user changed gets the same
//  row. These rows are only in the accelerator table, so the menus and the
//  Keyboard page list each shortcut once.
//
////////////////////////////////////////////////////////////////////////////////

std::vector<ACCEL> EmulatorShortcuts::MakeAccelerators (const ShortcutSet & shortcuts, bool isAltAnAppleKey)
{
    std::vector<ACCEL>          rows;
    std::vector<DxuiKeyStroke>  added;



    for (const ShortcutCommand & command : GetCommands())
    {
        for (const DxuiKeyStroke & stroke : shortcuts.GetStrokes (command.commandId))
        {
            DxuiKeyStroke  withAlt = stroke;

            withAlt.alt = true;
            rows.push_back (MakeAccelerator (stroke, command.commandId));

            if (!isAltAnAppleKey || stroke.alt || !IsReset (command.commandId))
            {
                continue;
            }

            if (!shortcuts.FindCommand (withAlt).has_value() && std::ranges::find (added, withAlt) == added.end())
            {
                added.push_back (withAlt);
                rows.push_back (MakeAccelerator (withAlt, command.commandId));
            }
        }
    }

    return rows;
}





////////////////////////////////////////////////////////////////////////////////
//
//  MakeAccelerator
//
////////////////////////////////////////////////////////////////////////////////

ACCEL EmulatorShortcuts::MakeAccelerator (const DxuiKeyStroke & stroke, WORD commandId)
{
    ACCEL  row   = {};
    int    flags = FVIRTKEY;



    flags |= stroke.ctrl  ? FCONTROL : 0;
    flags |= stroke.alt   ? FALT     : 0;
    flags |= stroke.shift ? FSHIFT   : 0;

    row.fVirt = (BYTE) flags;
    row.key   = (WORD) stroke.vk;
    row.cmd   = commandId;

    return row;
}





////////////////////////////////////////////////////////////////////////////////
//
//  IsReset
//
////////////////////////////////////////////////////////////////////////////////

bool EmulatorShortcuts::IsReset (WORD commandId)
{
    return commandId == IDM_MACHINE_RESET || commandId == IDM_MACHINE_RESET_KEY || commandId == IDM_MACHINE_REBOOT;
}





