#pragma once

#include "Pch.h"



class ShortcutSet;
enum class MainMenuId;





////////////////////////////////////////////////////////////////////////////////
//
//  ShortcutCommand
//
//  A command that can have a shortcut. `name` is in UserPrefs.json, so it is
//  never changed once released. A command on no menu has no `menu`. A fixed
//  command always has its defaults, and is not on the Keyboard page.
//
////////////////////////////////////////////////////////////////////////////////

struct ShortcutCommand
{
    WORD                        commandId = 0;
    std::string                 name;
    std::optional<MainMenuId>   menu;
    std::wstring                label;
    std::vector<DxuiKeyStroke>  defaults;
    bool                        isFixed   = false;
};





////////////////////////////////////////////////////////////////////////////////
//
//  EmulatorShortcuts
//
//  The main window's commands, their names, and their default shortcuts, and
//  the accelerator table built from the shortcuts in effect.
//
////////////////////////////////////////////////////////////////////////////////

class EmulatorShortcuts
{
public:
    //  In menu order, then the commands on no menu.
    static const std::vector<ShortcutCommand>  & GetCommands ();

    //  Null when no command has the id or name.
    static const ShortcutCommand  * Find       (WORD commandId);
    static const ShortcutCommand  * FindByName (std::string_view name);

    //  Whether the keys are a fixed command's.
    static bool  IsFixedStroke (const DxuiKeyStroke & stroke);

    static std::vector<ACCEL>  MakeAccelerators (const ShortcutSet & shortcuts, bool isAltAnAppleKey);

private:
    static std::vector<ShortcutCommand>  BuildCommands   ();
    static ACCEL                         MakeAccelerator (const DxuiKeyStroke & stroke, WORD commandId);
    static bool                          IsReset         (WORD commandId);
};
