#include "Pch.h"

#include "Shell/DiskMenuRule.h"
#include "Shell/EmulatorShell.h"
#include "Shell/Input/IKeyboardLayoutInfo.h"
#include "Shell/Input/ShortcutSet.h"
#include "Shell/WindowCommandManager.h"
#include "Ui/Chrome/MainMenu.h"
#include "resource.h"


using namespace Microsoft::VisualStudio::CppUnitTestFramework;





////////////////////////////////////////////////////////////////////////////////
//
//  ChromeCommandRoutingTests
//
//  Enforces the FR-026 / SC-006 menu-command parity guarantee: every
//  IDM_* command exposed in Casso/resource.h must have a corresponding
//  entry in EmulatorCommands::GetMenuEntries(). The test iterates the
//  published id set so a future PR that adds a new menu item without
//  registering it in the command table fails CI loudly.
//
//  See specs/007-ui-overhaul/menu-command-parity.md for the rendered
//  table (generated from `EmulatorCommands::EmitParityMarkdown`).
//
////////////////////////////////////////////////////////////////////////////////






TEST_CLASS (ChromeCommandRoutingTests)
{
public:

    // The authoritative menu-command id set. Mirrors the IDM_*
    // identifiers in Casso/resource.h that the nav layer wires up.
    // When you add a new menu item, add it here AND to the
    // EmulatorCommands menu table — this test will fail until both are
    // in sync, which is exactly the point.
    static constexpr WORD kKnownMenuCommandIds[] =
    {
        IDM_FILE_SAVE_STATE,
        IDM_FILE_LOAD_STATE,
        IDM_FILE_EXIT,

        IDM_EDIT_COPY_TEXT,
        IDM_EDIT_COPY_SCREENSHOT,
        IDM_EDIT_PASTE,

        IDM_MACHINE_RESET,
        IDM_MACHINE_POWERCYCLE,
        IDM_MACHINE_REBOOT,


        IDM_MACHINE_PAUSE,
        IDM_MACHINE_STEP,
        IDM_VIEW_DISK2_LOG,
        IDM_VIEW_INPUT_LOG,

        IDM_DISK_INSERT1,
        IDM_DISK_EJECT1,
        IDM_DISK_INSERT2,
        IDM_DISK_EJECT2,

        IDM_VIEW_FULLSCREEN,
        IDM_VIEW_RESET_SIZE,
        IDM_VIEW_DEBUGGER,
        IDM_DEBUG_RESTART,

        IDM_HELP_KEYMAP,
        IDM_HELP_CHECK_UPDATES,
        IDM_HELP_ABOUT,
    };

    // Every IDM_* in resource.h, however it is dispatched: WM_COMMAND to
    // WindowCommandManager::OnCommand, the CPU thread's command queue, or a
    // notification posted back to the UI thread. The two dispatchers switch on
    // the same integer separately, so a duplicate value compiles cleanly and
    // misroutes later. Add a new id here when you add it to the header.
    struct IdmRow
    {
        const wchar_t *  name;
        WORD             id;
    };

    static constexpr IdmRow  kAllIdmIds[] =
    {
        { L"IDM_FILE_OPEN",                 IDM_FILE_OPEN                 },
        { L"IDM_FILE_RECENT",               IDM_FILE_RECENT               },
        { L"IDM_FILE_EXIT",                 IDM_FILE_EXIT                 },
        { L"IDM_FILE_SAVE_STATE",           IDM_FILE_SAVE_STATE           },
        { L"IDM_FILE_LOAD_STATE",           IDM_FILE_LOAD_STATE           },
        { L"IDM_EDIT_COPY_TEXT",            IDM_EDIT_COPY_TEXT            },
        { L"IDM_EDIT_COPY_SCREENSHOT",      IDM_EDIT_COPY_SCREENSHOT      },
        { L"IDM_EDIT_PASTE",                IDM_EDIT_PASTE                },
        { L"IDM_MACHINE_RESET_KEY",         IDM_MACHINE_RESET_KEY         },
        { L"IDM_MACHINE_RESET",             IDM_MACHINE_RESET             },
        { L"IDM_MACHINE_POWERCYCLE",        IDM_MACHINE_POWERCYCLE        },
        { L"IDM_MACHINE_REBOOT",            IDM_MACHINE_REBOOT            },
        { L"IDM_MACHINE_PAUSE",             IDM_MACHINE_PAUSE             },
        { L"IDM_MACHINE_STEP",              IDM_MACHINE_STEP              },
        { L"IDM_MACHINE_SPEED_1X",          IDM_MACHINE_SPEED_1X          },
        { L"IDM_MACHINE_SPEED_2X",          IDM_MACHINE_SPEED_2X          },
        { L"IDM_MACHINE_SPEED_MAX",         IDM_MACHINE_SPEED_MAX         },
        { L"IDM_MACHINE_INFO",              IDM_MACHINE_INFO              },
        { L"IDM_MACHINE_ARROWS_JOYSTICK",   IDM_MACHINE_ARROWS_JOYSTICK   },
        { L"IDM_MACHINE_ARROWS_PADDLE",     IDM_MACHINE_ARROWS_PADDLE     },
        { L"IDM_DISK_INSERT1",              IDM_DISK_INSERT1              },
        { L"IDM_DISK_INSERT2",              IDM_DISK_INSERT2              },
        { L"IDM_DISK_EJECT1",               IDM_DISK_EJECT1               },
        { L"IDM_DISK_EJECT2",               IDM_DISK_EJECT2               },
        { L"IDM_DISK_WRITEMODE_BUFFER",     IDM_DISK_WRITEMODE_BUFFER     },
        { L"IDM_DISK_WRITEMODE_COW",        IDM_DISK_WRITEMODE_COW        },
        { L"IDM_DISK_WRITEPROTECT1",        IDM_DISK_WRITEPROTECT1        },
        { L"IDM_DISK_WRITEPROTECT2",        IDM_DISK_WRITEPROTECT2        },
        { L"IDM_DISK_WP1",                  IDM_DISK_WP1                  },
        { L"IDM_DISK_WP2",                  IDM_DISK_WP2                  },
        { L"IDM_DISK_SALVAGE1",             IDM_DISK_SALVAGE1             },
        { L"IDM_DISK_SALVAGE2",             IDM_DISK_SALVAGE2             },
        { L"IDM_DISK_INSPECT1",             IDM_DISK_INSPECT1             },
        { L"IDM_DISK_INSPECT2",             IDM_DISK_INSPECT2             },
        { L"IDM_DISK_THUMBNAIL1",           IDM_DISK_THUMBNAIL1           },
        { L"IDM_DISK_THUMBNAIL2",           IDM_DISK_THUMBNAIL2           },
        { L"IDM_DISK_INSPECTOR_SERVICE",    IDM_DISK_INSPECTOR_SERVICE    },
        { L"IDM_DISK_RESOLVE_CHANGE",       IDM_DISK_RESOLVE_CHANGE       },
        { L"IDM_DISK_RESOLVE_SAVED",        IDM_DISK_RESOLVE_SAVED        },
        { L"IDM_DISK_OPEN_CASSO_EXPLORER",  IDM_DISK_OPEN_CASSO_EXPLORER  },
        { L"IDM_TAPE_INSERT",               IDM_TAPE_INSERT               },
        { L"IDM_TAPE_NEW",                  IDM_TAPE_NEW                  },
        { L"IDM_TAPE_EJECT",                IDM_TAPE_EJECT                },
        { L"IDM_TAPE_PLAY",                 IDM_TAPE_PLAY                 },
        { L"IDM_TAPE_STOP",                 IDM_TAPE_STOP                 },
        { L"IDM_TAPE_REWIND",               IDM_TAPE_REWIND               },
        { L"IDM_TAPE_FASTFORWARD",          IDM_TAPE_FASTFORWARD          },
        { L"IDM_TAPE_RECORD",               IDM_TAPE_RECORD               },
        { L"IDM_VIEW_COLOR",                IDM_VIEW_COLOR                },
        { L"IDM_VIEW_GREEN",                IDM_VIEW_GREEN                },
        { L"IDM_VIEW_AMBER",                IDM_VIEW_AMBER                },
        { L"IDM_VIEW_WHITE",                IDM_VIEW_WHITE                },
        { L"IDM_VIEW_FULLSCREEN",           IDM_VIEW_FULLSCREEN           },
        { L"IDM_VIEW_CRT_SHADER",           IDM_VIEW_CRT_SHADER           },
        { L"IDM_VIEW_RESET_SIZE",           IDM_VIEW_RESET_SIZE           },
        { L"IDM_VIEW_INPUT_LOG",            IDM_VIEW_INPUT_LOG            },
        { L"IDM_VIEW_DISK2_LOG",            IDM_VIEW_DISK2_LOG            },
        { L"IDM_VIEW_DEBUGGER",             IDM_VIEW_DEBUGGER             },
        { L"IDM_DEBUG_RESTART",             IDM_DEBUG_RESTART             },
        { L"IDM_DEBUG_COMMAND",             IDM_DEBUG_COMMAND             },
        { L"IDM_DEBUG_PAUSE_CHANGED",       IDM_DEBUG_PAUSE_CHANGED       },
        { L"IDM_DEBUG_OPEN",                IDM_DEBUG_OPEN                },
        { L"IDM_DEBUG_CLOSE",               IDM_DEBUG_CLOSE               },
        { L"IDM_DEBUG_PAUSE",               IDM_DEBUG_PAUSE               },
        { L"IDM_DEBUG_VIEW",                IDM_DEBUG_VIEW                },
        { L"IDM_DEBUG_ACTION",              IDM_DEBUG_ACTION              },
        { L"IDM_VIEW_SETTINGS",             IDM_VIEW_SETTINGS             },
        { L"IDM_AUDIO_DRIVE_ENABLE",        IDM_AUDIO_DRIVE_ENABLE        },
        { L"IDM_AUDIO_DRIVE_DISABLE",       IDM_AUDIO_DRIVE_DISABLE       },
        { L"IDM_AUDIO_DRIVE_MECHANISM",     IDM_AUDIO_DRIVE_MECHANISM     },
        { L"IDM_AUDIO_DRIVE_VOLUMES",       IDM_AUDIO_DRIVE_VOLUMES       },
        { L"IDM_AUDIO_DRIVE_PAN",           IDM_AUDIO_DRIVE_PAN           },
        { L"IDM_AUDIO_DRIVE_TEST",          IDM_AUDIO_DRIVE_TEST          },
        { L"IDM_DRIVE_EXTERNAL_CONNECT",    IDM_DRIVE_EXTERNAL_CONNECT    },
        { L"IDM_DRIVE_EXTERNAL_DISCONNECT", IDM_DRIVE_EXTERNAL_DISCONNECT },
        { L"IDM_MOUSE_CONNECT",             IDM_MOUSE_CONNECT             },
        { L"IDM_MOUSE_DISCONNECT",          IDM_MOUSE_DISCONNECT          },
        { L"IDM_STORAGE_DRIVE2",            IDM_STORAGE_DRIVE2            },
        { L"IDM_STORAGE_RECORDER",          IDM_STORAGE_RECORDER          },
        { L"IDM_STORAGE_ATTACH_APPLE35",    IDM_STORAGE_ATTACH_APPLE35    },
        { L"IDM_STORAGE_ATTACH_FLOPPY",     IDM_STORAGE_ATTACH_FLOPPY     },
        { L"IDM_DISK_INSERT3",              IDM_DISK_INSERT3              },
        { L"IDM_DISK_EJECT3",               IDM_DISK_EJECT3               },
        { L"IDM_DISK_WP3",                  IDM_DISK_WP3                  },
        { L"IDM_DISK_SALVAGE3",             IDM_DISK_SALVAGE3             },
        { L"IDM_DISK_INSPECT3",             IDM_DISK_INSPECT3             },
        { L"IDM_DISK_THUMBNAIL3",           IDM_DISK_THUMBNAIL3           },
        { L"IDM_DISK_INSERT4",              IDM_DISK_INSERT4              },
        { L"IDM_DISK_EJECT4",               IDM_DISK_EJECT4               },
        { L"IDM_DISK_WP4",                  IDM_DISK_WP4                  },
        { L"IDM_DISK_SALVAGE4",             IDM_DISK_SALVAGE4             },
        { L"IDM_DISK_INSPECT4",             IDM_DISK_INSPECT4             },
        { L"IDM_DISK_THUMBNAIL4",           IDM_DISK_THUMBNAIL4           },
        { L"IDM_DISK_WRITEPROTECT3",        IDM_DISK_WRITEPROTECT3        },
        { L"IDM_DISK_WRITEPROTECT4",        IDM_DISK_WRITEPROTECT4        },

        { L"IDM_PRINTER_DISCARD",           IDM_PRINTER_DISCARD           },
        { L"IDM_PRINTER_COPY",              IDM_PRINTER_COPY              },
        { L"IDM_PRINTER_PREVIEW",           IDM_PRINTER_PREVIEW           },
        { L"IDM_PRINTER_PRINT",             IDM_PRINTER_PRINT             },
        { L"IDM_PRINTER_SAVEAS",            IDM_PRINTER_SAVEAS            },
        { L"IDM_PRINTER_MODERN_SENT",       IDM_PRINTER_MODERN_SENT       },
        { L"IDM_PRINTER_MODERN_FAILED",     IDM_PRINTER_MODERN_FAILED     },
        { L"IDM_VIEW_DRIVE_STRIP",          IDM_VIEW_DRIVE_STRIP          },
        { L"IDM_VIEW_FRAME_RATE",           IDM_VIEW_FRAME_RATE           },
        { L"IDM_VIEW_SCENE_VIEW",           IDM_VIEW_SCENE_VIEW           },
        { L"IDM_VIEW_AUTOHIDE_DRIVES",      IDM_VIEW_AUTOHIDE_DRIVES      },
        { L"IDM_VIEW_FLOPPIES_ON_DESK",     IDM_VIEW_FLOPPIES_ON_DESK     },
        { L"IDM_VIEW_HARD_DISKS_ON_DESK",   IDM_VIEW_HARD_DISKS_ON_DESK   },
        { L"IDM_VIEW_RECORDER_ON_DESK",     IDM_VIEW_RECORDER_ON_DESK     },
        { L"IDM_VIEW_ZOOM_IN",              IDM_VIEW_ZOOM_IN              },
        { L"IDM_VIEW_ZOOM_OUT",             IDM_VIEW_ZOOM_OUT             },
        { L"IDM_VIEW_STATUS_BAR",           IDM_VIEW_STATUS_BAR           },
        { L"IDM_VIEW_MONITOR_FRAME",        IDM_VIEW_MONITOR_FRAME        },
        { L"IDM_VIEW_APPLE3_CASE",          IDM_VIEW_APPLE3_CASE          },
        { L"IDM_VIEW_SWITCH_BAR",           IDM_VIEW_SWITCH_BAR           },
        { L"IDM_VIEW_FLOPPY_PAIR_BESIDE",   IDM_VIEW_FLOPPY_PAIR_BESIDE   },
        { L"IDM_VIEW_CONTROLLER_SETTINGS",  IDM_VIEW_CONTROLLER_SETTINGS  },
        { L"IDM_VIEW_CRT_SETTINGS",         IDM_VIEW_CRT_SETTINGS         },
        { L"IDM_MACHINE_CONFIGURATION",     IDM_MACHINE_CONFIGURATION     },
        { L"IDM_DEBUG_SAVE_TRACE",          IDM_DEBUG_SAVE_TRACE          },
        { L"IDM_HELP_KEYMAP",              IDM_HELP_KEYMAP               },
        { L"IDM_HELP_CHECK_UPDATES",       IDM_HELP_CHECK_UPDATES        },
        { L"IDM_HELP_ABOUT",                IDM_HELP_ABOUT                },
    };

    TEST_METHOD (Every_IDM_Value_Is_Unique)
    {
        std::unordered_map<WORD, const wchar_t *>  seen;



        for (const IdmRow & row : kAllIdmIds)
        {
            wchar_t  msg[160]    = {};
            auto     [it, isNew] = seen.emplace (row.id, row.name);

            swprintf_s (msg, L"%s and %s share the value %u", it->second, row.name, (unsigned) row.id);
            Assert::IsTrue (isNew, msg);
        }
    }


    TEST_METHOD (Every_Command_Table_Id_Is_In_The_IDM_List)
    {
        // Fails when a menu row's id is missing from kAllIdmIds, so the
        // uniqueness check covers every id in the command table.
        std::unordered_set<WORD>  listed;
        size_t                    checked = 0;



        for (const IdmRow & row : kAllIdmIds)
        {
            listed.insert (row.id);
        }

        for (const EmulatorMenuEntry & e : EmulatorCommands::GetMenuEntries())
        {
            wchar_t  msg[128] = {};

            if (EmulatorCommands::IsSeparator (e))
            {
                continue;
            }

            swprintf_s (msg, L"Command table id %u is missing from kAllIdmIds", (unsigned) e.commandId);
            Assert::IsTrue (listed.count (e.commandId) == 1, msg);
            checked++;
        }

        Assert::IsTrue (checked > 0, L"The command table has no entries to check");
    }


    TEST_METHOD (Every_Command_Table_Id_Routes_To_A_Handler)
    {
        // Menu and toolbar picks go through WindowCommandManager::OnCommand,
        // which drops an id that falls outside every range it checks.
        size_t  checked = 0;



        for (const EmulatorMenuEntry & e : EmulatorCommands::GetMenuEntries())
        {
            wchar_t             msg[128] = {};
            WindowCommandRoute  route    = WindowCommandRoute::None;

            if (EmulatorCommands::IsSeparator (e))
            {
                continue;
            }

            route = WindowCommandManager::GetCommandRoute (e.commandId);

            swprintf_s (msg, L"Command table id %u reaches no OnCommand handler", (unsigned) e.commandId);
            Assert::IsTrue (route != WindowCommandRoute::None, msg);
            checked++;
        }

        Assert::IsTrue (checked > 0, L"The command table has no entries to check");
    }


    TEST_METHOD (Salvage_Menu_Picks_Route_To_The_Disk_Handler)
    {
        Assert::IsTrue (WindowCommandManager::GetCommandRoute (IDM_DISK_SALVAGE1) == WindowCommandRoute::Disk);
        Assert::IsTrue (WindowCommandManager::GetCommandRoute (IDM_DISK_SALVAGE2) == WindowCommandRoute::Disk);
        Assert::IsTrue (WindowCommandManager::GetCommandRoute (IDM_DISK_INSPECT1) == WindowCommandRoute::Disk);
        Assert::IsTrue (WindowCommandManager::GetCommandRoute (IDM_DISK_INSPECT2) == WindowCommandRoute::Disk);
        Assert::IsTrue (WindowCommandManager::GetCommandRoute (IDM_DISK_THUMBNAIL1) == WindowCommandRoute::Disk);
        Assert::IsTrue (WindowCommandManager::GetCommandRoute (IDM_DISK_THUMBNAIL2) == WindowCommandRoute::Disk);
    }


    //  A shortcut can be assigned to a drive the machine doesn't have.
    TEST_METHOD (A_Command_For_A_Missing_Drive_Is_Routed_And_Has_No_Drive)
    {
        Assert::IsTrue  (WindowCommandManager::GetCommandRoute (IDM_DISK_INSERT3) == WindowCommandRoute::Disk);
        Assert::IsTrue  (WindowCommandManager::GetCommandRoute (IDM_DISK_EJECT3)  == WindowCommandRoute::Disk);
        Assert::IsFalse (DiskMenuRule::Resolve (2, false, 2).IsDiskIi());
        Assert::IsFalse (DiskMenuRule::Resolve (2, false, 2).isBuiltIn35);
    }


    TEST_METHOD (Reboot_Routes_To_The_Machine_Handler)
    {
        std::unique_ptr<EmulatorShell>  shell    = std::make_unique<EmulatorShell>();
        WindowCommandManager            commands (*shell);



        Assert::IsTrue (WindowCommandManager::GetCommandRoute (IDM_MACHINE_REBOOT) == WindowCommandRoute::Machine);
        Assert::IsTrue (commands.IsHandled (IDM_MACHINE_REBOOT));
    }


    //  The toolbar button, Ctrl+Alt+R and the debugger's Reboot all send
    //  IDM_MACHINE_REBOOT. Memory, cards and disks survive a reboot, so it is
    //  posted as it is, with no warning; only a power cycle warns.
    TEST_METHOD (Reboot_Is_Posted_Without_The_Power_Cycle_Warning)
    {
        Assert::IsTrue (WindowCommandManager::GetMachineRestart (IDM_MACHINE_REBOOT)     == MachineRestart::Reboot);
        Assert::IsTrue (WindowCommandManager::GetMachineRestart (IDM_MACHINE_RESET)      == MachineRestart::Reset);
        Assert::IsTrue (WindowCommandManager::GetMachineRestart (IDM_MACHINE_POWERCYCLE) == MachineRestart::PowerCycle);
    }


    TEST_METHOD (Settings_Windows_Route_To_The_View_Handler)
    {
        std::unique_ptr<EmulatorShell>  shell    = std::make_unique<EmulatorShell>();
        WindowCommandManager            commands (*shell);



        for (WORD id : { IDM_VIEW_SETTINGS, IDM_MACHINE_CONFIGURATION, IDM_VIEW_CONTROLLER_SETTINGS, IDM_VIEW_CRT_SETTINGS })
        {
            Assert::IsTrue (WindowCommandManager::GetCommandRoute (id) == WindowCommandRoute::View);
            Assert::IsTrue (commands.IsHandled (id));
        }
    }


    TEST_METHOD (Check_For_Updates_Routes_To_The_Help_Handler)
    {
        Assert::IsTrue (WindowCommandManager::GetCommandRoute (IDM_HELP_CHECK_UPDATES) == WindowCommandRoute::Help);
    }


    TEST_METHOD (Reset_Key_Routes_To_The_Machine_Handler)
    {
        Assert::IsTrue (WindowCommandManager::GetCommandRoute (IDM_MACHINE_RESET_KEY) == WindowCommandRoute::Machine);
    }


    TEST_METHOD (Menu_Rows_Have_The_First_Shortcut)
    {
        EmulatorCommands  commands;
        ShortcutSet       shortcuts;



        commands.SetShortcutText (shortcuts, NullKeyboardLayoutInfo());

        Assert::AreEqual (std::wstring (L"Ctrl+F12"),     commands.Find (IDM_MACHINE_RESET)->accelerator);
        Assert::AreEqual (std::wstring (L"Ctrl+Alt+P"),   commands.Find (IDM_MACHINE_POWERCYCLE)->accelerator);
        Assert::AreEqual (std::wstring (L"Ctrl+Alt+R"),   commands.Find (IDM_MACHINE_REBOOT)->accelerator);
        Assert::AreEqual (std::wstring (L"Ctrl++"),       commands.Find (IDM_VIEW_ZOOM_IN)->accelerator);
        Assert::AreEqual (std::wstring (L"Ctrl+Shift+C"), commands.Find (IDM_EDIT_COPY_TEXT)->accelerator);
        Assert::AreEqual (std::wstring(),                 commands.Find (IDM_FILE_EXIT)->accelerator);
    }


    TEST_METHOD (Menu_Rows_Follow_A_Changed_Shortcut)
    {
        EmulatorCommands  commands;
        ShortcutSet       shortcuts;



        shortcuts.Remove (IDM_MACHINE_RESET, { VK_F12, true });
        shortcuts.Assign (IDM_MACHINE_CONFIGURATION, { VK_F9, true });
        shortcuts.Remove (IDM_MACHINE_CONFIGURATION, { VK_OEM_COMMA, true, false, true });
        commands.SetShortcutText (shortcuts, NullKeyboardLayoutInfo());

        Assert::AreEqual (std::wstring(),                                 commands.Find (IDM_MACHINE_RESET)->accelerator);
        Assert::AreEqual (std::wstring (L"Machine configuration (Ctrl+F9)"), commands.Find (IDM_MACHINE_CONFIGURATION)->GetTipText());

        shortcuts.Remove (IDM_MACHINE_CONFIGURATION, { VK_F9, true });
        commands.SetShortcutText (shortcuts, NullKeyboardLayoutInfo());

        Assert::AreEqual (std::wstring (L"Machine configuration"), commands.Find (IDM_MACHINE_CONFIGURATION)->GetTipText());
    }


    TEST_METHOD (Every_Known_IDM_Has_MainMenu_Entry)
    {
        std::unordered_set<WORD>  registered;

        for (const EmulatorMenuEntry & e : EmulatorCommands::GetMenuEntries())
        {
            registered.insert (e.commandId);
        }

        for (WORD id : kKnownMenuCommandIds)
        {
            wchar_t  msg[128] = {};
            swprintf_s (msg, L"IDM_ command 0x%04X missing from the command parity table", id);
            Assert::IsTrue (registered.count (id) == 1, msg);
        }
    }


    TEST_METHOD (MainMenu_Entries_Have_Unique_Command_Ids)
    {
        std::unordered_set<WORD>  seen;

        for (const EmulatorMenuEntry & e : EmulatorCommands::GetMenuEntries())
        {
            wchar_t  msg[128] = {};

            if (EmulatorCommands::IsSeparator (e))
            {
                continue;
            }

            swprintf_s (msg, L"Duplicate command id 0x%04X in the command table", e.commandId);
            Assert::IsTrue (seen.insert (e.commandId).second, msg);
        }
    }


    TEST_METHOD (MainMenu_Entries_Have_NonEmpty_Labels_And_Known_Menu)
    {
        for (const EmulatorMenuEntry & e : EmulatorCommands::GetMenuEntries())
        {
            const wchar_t * name = nullptr;

            if (EmulatorCommands::IsSeparator (e))
            {
                continue;
            }

            Assert::IsNotNull (e.label,
                               L"Menu entry must have a non-null label");
            Assert::IsTrue   (e.label[0] != L'\0',
                               L"Menu entry label must be non-empty");

            // GetMenuName returns "?" for unknown enumerators — bare
            // pointer compare against the known menus is enough.
            name = EmulatorCommands::GetMenuName (e.menu);
            Assert::IsTrue (name[0] != L'?',
                            L"Menu entry uses an unknown MainMenuId enumerator");
        }
    }


    TEST_METHOD (Dispatch_Is_NoOp_When_No_Callback_Installed)
    {
        // Default-constructed MainMenu has no dispatch — calling
        // Dispatch must not crash.
        MainMenu  nl;
        nl.Dispatch (IDM_FILE_EXIT);
    }


    TEST_METHOD (EmitParityMarkdown_Includes_Every_Command)
    {
        std::string  md = EmulatorCommands::EmitParityMarkdown();

        for (const EmulatorMenuEntry & e : EmulatorCommands::GetMenuEntries())
        {
            char     needle[32] = {};
            wchar_t  msg[160]   = {};

            if (EmulatorCommands::IsSeparator (e))
            {
                continue;
            }

            snprintf (needle, sizeof (needle), "| %u |", (unsigned) e.commandId);

            swprintf_s (msg, L"Markdown missing decimal command id for 0x%04X", e.commandId);
            Assert::IsTrue (md.find (needle) != std::string::npos, msg);
        }
    }


    TEST_METHOD (Toolbar_Entries_Share_The_Menu_Commands)
    {
        // A command on both surfaces is one declaration: the toolbar's
        // Settings entry is the menu's Settings row, with the short label
        // the strip draws and the mnemonic label the menu draws.
        EmulatorCommands                    cmds;
        std::shared_ptr<const DxuiCommand>  settings = cmds.Find (IDM_VIEW_SETTINGS);

        Assert::IsNotNull (settings.get());
        Assert::AreEqual  (L"Settings",       settings->GetShortText().c_str());
        Assert::AreEqual  (L"Se&ttings...",   settings->GetLabelText().c_str());
        Assert::IsNotNull (settings->glyph);
        Assert::IsNotNull (cmds.Find (EmulatorCommands::kIdTheme).get());

        // The input cluster's custom entry is gone: what drives the paddle
        // axes is the picker, and mouse mode is a toggle beside it.
        Assert::IsNotNull (cmds.Find (EmulatorCommands::kIdPaddle).get());
        Assert::IsNotNull (cmds.Find (EmulatorCommands::kIdMouse).get());
    }


    // The rows EmulatorWindow's visible query hides on a machine with slot 6
    // drives and a cassette port, and on the //c Plus, which has no cassette
    // port. A row hidden in one of them may share a letter with a row visible
    // only there.
    static constexpr WORD  kHiddenOnSlot6[]    = { IDM_STORAGE_ATTACH_APPLE35, IDM_STORAGE_ATTACH_FLOPPY };
    static constexpr WORD  kHiddenOnTheCPlus[] = { IDM_STORAGE_DRIVE2, IDM_STORAGE_RECORDER, IDM_TAPE_INSERT,
                                                   IDM_TAPE_PLAY, IDM_TAPE_STOP, IDM_TAPE_REWIND,
                                                   IDM_TAPE_FASTFORWARD, IDM_TAPE_EJECT };


    // The labels of the Storage menu's visible rows, less the rows in
    // `hidden`, with a submenu for each of `titles` and the second-drive row
    // labeled `drive2Label` when one is given, as the live label query
    // labels it.
    static std::vector<std::wstring> GetStorageLabels (const std::wstring & drive2Label, std::span<const WORD> hidden = kHiddenOnSlot6,
                                                       const std::vector<std::wstring> & titles = {}, bool isDrive2Attached = false)
    {
        EmulatorCommands               commands;
        std::vector<StorageDriveMenu>  drives;
        std::vector<std::wstring>      labels;



        commands.SetVisibleQuery ([hidden] (WORD id) { return std::ranges::find (hidden, id) == hidden.end(); });
        commands.SetLabelQuery   ([drive2Label] (WORD id) { return (id == IDM_STORAGE_DRIVE2) ? drive2Label : std::wstring(); });

        for (const std::wstring & title : titles)
        {
            drives.push_back ({ title, {} });
        }

        for (const DxuiPopupMenuItem & row : commands.BuildStorageItems (std::move (drives), isDrive2Attached))
        {
            if (row.command != nullptr && (!row.command->isVisible || row.command->isVisible()))
            {
                labels.push_back (row.command->GetLabelText());
            }
        }

        return labels;
    }


    TEST_METHOD (Storage_Menu_Gives_E_To_Casso_Explorer)
    {
        std::vector<std::wstring>  labels = GetStorageLabels (L"");



        Assert::AreEqual (std::wstring (L"Browse disks in Casso &Explorer..."), labels.back());
    }


    TEST_METHOD (Storage_Menu_Lists_The_Drives_First)
    {
        std::vector<std::wstring>  labels = GetStorageLabels (L"", kHiddenOnSlot6, { L"Disk ][, drive 1", L"Disk ][, drive 2", L"UniDisk 3.5, slot 5 drive 1", L"UniDisk 3.5, slot 5 drive 2", L"Hard Disk 20SC, SCSI ID 0" });



        Assert::AreEqual (std::wstring (L"Disk ][, drive &1"),            labels[0]);
        Assert::AreEqual (std::wstring (L"Disk ][, drive &2"),            labels[1]);
        Assert::AreEqual (std::wstring (L"&UniDisk 3.5, slot 5 drive 1"), labels[2], L"drive 1's digit is taken");
        Assert::AreEqual (std::wstring (L"UniDisk 3.5, slot 5 &drive 2"), labels[3], L"a letter is picked before a digit");
        Assert::AreEqual (std::wstring (L"Hard Disk 20SC, SCSI ID &0"),   labels[4]);

        AssertEveryRowHasADifferentKey (labels);
    }


    TEST_METHOD (Storage_Menu_Has_No_Disk_Commands)
    {
        EmulatorCommands  commands;



        for (const DxuiPopupMenuItem & row : commands.BuildStorageItems ({}, false))
        {
            int  id = (row.command != nullptr) ? row.command->id : 0;

            Assert::IsFalse (id == IDM_DISK_INSERT1 || id == IDM_DISK_EJECT2 || id == IDM_DISK_INSPECT3, L"a drive's command is in its submenu");
        }
    }


    TEST_METHOD (Second_Drive_Row_Is_Only_For_A_Detached_Drive)
    {
        std::wstring               label    = L"Attac&h drive 2";
        std::vector<std::wstring>  detached = GetStorageLabels (label);
        std::vector<std::wstring>  attached = GetStorageLabels (label, kHiddenOnSlot6, {}, true);



        Assert::IsTrue  (std::ranges::find (detached, label) != detached.end());
        Assert::IsFalse (std::ranges::find (attached, label) != attached.end());
    }


    // Fails unless every row of one open menu can be picked by its access
    // key. DxuiMenuBar::HandleKey passes only A-Z and 0-9 on to the rows, so
    // a row with another key or none is unreachable from the keyboard. It
    // acts on the first row whose key matches, so the later row of a repeated
    // key is unreachable.
    static void AssertEveryRowHasADifferentKey (const std::vector<std::wstring> & labels)
    {
        std::unordered_map<wchar_t, std::wstring>  seen;



        Assert::IsFalse (labels.empty(), L"The menu has no rows to check");

        for (const std::wstring & label : labels)
        {
            std::wstring  stripped;
            int           index    = -1;
            wchar_t       key      = 0;
            wchar_t       msg[160] = {};
            bool          isKey    = false;
            bool          isNew    = false;

            DxuiMenuBar::ParseMnemonic (label, stripped, index, key);

            isKey = (key >= L'a' && key <= L'z') || (key >= L'0' && key <= L'9');
            swprintf_s (msg, L"\"%s\" has no letter or digit access key", label.c_str());
            Assert::IsTrue (isKey, msg);

            isNew = seen.emplace (key, label).second;
            swprintf_s (msg, L"\"%s\" and \"%s\" share the access key %c", seen[key].c_str(), label.c_str(), key);
            Assert::IsTrue (isNew, msg);
        }
    }


    TEST_METHOD (Storage_Menu_Rows_Have_Different_Keys)
    {
        AssertEveryRowHasADifferentKey (GetStorageLabels (L""));
        AssertEveryRowHasADifferentKey (GetStorageLabels (L"", kHiddenOnTheCPlus));
    }


    TEST_METHOD (Second_Drive_Rows_Leave_E_To_Casso_Explorer)
    {
        // The label query replaces the table's second-drive label, with the
        // //c's external drive or drive 2, attached or not.
        static constexpr bool  kFlags[] = { false, true };
        int                    checked  = 0;



        for (bool isExternal : kFlags)
        {
            for (bool isAttached : kFlags)
            {
                std::wstring  label    = EmulatorCommands::GetDrive2Label (isExternal, isAttached);
                std::wstring  stripped;
                int           index    = -1;
                wchar_t       key      = 0;
                wchar_t       msg[160] = {};

                DxuiMenuBar::ParseMnemonic (label, stripped, index, key);

                swprintf_s (msg, L"\"%s\" takes Casso Explorer's E", label.c_str());
                Assert::IsTrue (key != L'e', msg);

                AssertEveryRowHasADifferentKey (GetStorageLabels (label));
                checked++;
            }
        }

        Assert::AreEqual (4, checked, L"Every second-drive label was checked");
    }


    TEST_METHOD (Drive_Place_Rows_Give_Where_The_Drives_Go)
    {
        Assert::AreEqual (std::wstring (L"Show f&loppy drives in the drive dock"), EmulatorCommands::GetDrivePlaceLabel (false, true));
        Assert::AreEqual (std::wstring (L"Show f&loppy drives on the desk"),       EmulatorCommands::GetDrivePlaceLabel (false, false));
        Assert::AreEqual (std::wstring (L"Show &hard disks in the drive dock"),    EmulatorCommands::GetDrivePlaceLabel (true,  true));
        Assert::AreEqual (std::wstring (L"Show &hard disks on the desk"),          EmulatorCommands::GetDrivePlaceLabel (true,  false));
    }


    TEST_METHOD (Floppy_Pair_Row_Gives_Where_The_Pair_Goes)
    {
        Assert::AreEqual (std::wstring (L"Show floppy drives below the &monitor"),  EmulatorCommands::GetFloppyPairPlaceLabel (true));
        Assert::AreEqual (std::wstring (L"Show floppy drives beside the &monitor"), EmulatorCommands::GetFloppyPairPlaceLabel (false));
    }


    //  Every menu command routed to the window's handlers has a case there.
    //  A merge once dropped the Debugger command's case; the menu item and
    //  its route compiled and did nothing.
    TEST_METHOD (Every_Routed_Menu_Command_Has_A_Handler)
    {
        std::unique_ptr<EmulatorShell>  shell    = std::make_unique<EmulatorShell>();
        WindowCommandManager            commands (*shell);



        for (const EmulatorMenuEntry & entry : EmulatorCommands::GetMenuEntries())
        {
            if (EmulatorCommands::IsSeparator (entry) || WindowCommandManager::GetCommandRoute (entry.commandId) == WindowCommandRoute::None)
            {
                continue;
            }

            Assert::IsTrue (commands.IsHandled (entry.commandId), entry.label);
        }

        Assert::IsTrue  (commands.IsHandled (IDM_VIEW_DEBUGGER), L"the Debugger command");
        Assert::IsFalse (commands.IsHandled (0xFFFF),            L"an id no handler has");
    }
};
