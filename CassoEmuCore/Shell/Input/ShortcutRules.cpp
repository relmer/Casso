#include "Pch.h"

#include "ShortcutRules.h"

#include "AppleKeyMapping.h"
#include "EmulatorShortcuts.h"
#include "IKeyboardLayoutInfo.h"
#include "ShortcutText.h"
#include "Ui/Chrome/EmulatorCommands.h"





//  Keys that Windows, the main window's menus, or the Settings window's tabs
//  use, so a shortcut on them would not run or would replace them.
static constexpr DxuiKeyStroke  s_kReserved[] =
{
    //  key          Ctrl   Alt    Shift
    { VK_F4,       false, true,  false },
    { VK_TAB,      false, true,  false },
    { VK_TAB,      false, true,  true  },
    { VK_ESCAPE,   false, true,  false },
    { VK_SPACE,    false, true,  false },
    { VK_ESCAPE,   true,  false, false },
    { VK_ESCAPE,   true,  false, true  },
    { VK_DELETE,   true,  true,  false },
    { VK_TAB,      true,  false, false },
    { VK_TAB,      true,  false, true  },
    { VK_F10,      false, false, false },
    { VK_F10,      false, false, true  },
};





////////////////////////////////////////////////////////////////////////////////
//
//  Classify
//
////////////////////////////////////////////////////////////////////////////////

ShortcutVerdict ShortcutRules::Classify (const DxuiKeyStroke & stroke, const ShortcutContext & context)
{
    bool             hasCtrlOrAlt = stroke.ctrl || stroke.alt;
    ShortcutVerdict  verdict      = ShortcutVerdict::Allowed;



    if (stroke.vk == 0 || ShortcutText::IsModifierKey (stroke.vk))
    {
        verdict = ShortcutVerdict::NotAShortcut;
    }
    else if (context.isWindowsKeyDown || IsReserved (stroke))
    {
        verdict = ShortcutVerdict::RejectReserved;
    }
    else if (!hasCtrlOrAlt && IsMachineKey (stroke.vk))
    {
        verdict = ShortcutVerdict::RejectTypingKey;
    }
    else if (!hasCtrlOrAlt && FindJoystickButton (stroke.vk, context).has_value())
    {
        verdict = ShortcutVerdict::WarnJoystickButton;
    }
    else if (stroke.alt && context.isAltAnAppleKey)
    {
        verdict = ShortcutVerdict::WarnAppleKey;
    }
    else if (hasCtrlOrAlt && IsMachineKey (stroke.vk))
    {
        verdict = ShortcutVerdict::WarnMachineKey;
    }

    return verdict;
}





////////////////////////////////////////////////////////////////////////////////
//
//  IsRejected
//
////////////////////////////////////////////////////////////////////////////////

bool ShortcutRules::IsRejected (ShortcutVerdict verdict)
{
    return verdict == ShortcutVerdict::RejectTypingKey || verdict == ShortcutVerdict::RejectReserved || verdict == ShortcutVerdict::NotAShortcut;
}





////////////////////////////////////////////////////////////////////////////////
//
//  IsAltGrTyping
//
////////////////////////////////////////////////////////////////////////////////

bool ShortcutRules::IsAltGrTyping (WPARAM vk, bool isCtrlDown, bool isRightAltDown, const IKeyboardLayoutInfo & layout)
{
    return isCtrlDown && isRightAltDown && layout.HasAltGrCharacter (vk);
}





////////////////////////////////////////////////////////////////////////////////
//
//  IsMachineKey
//
//  The keys the machine identifies by the key, and the ones that type a
//  character: Space, letters, digits, punctuation, and the numeric keypad.
//
////////////////////////////////////////////////////////////////////////////////

bool ShortcutRules::IsMachineKey (WPARAM vk)
{
    AppleSpecialKey  special   = AppleSpecialKey::Left;
    bool             isLetter  = vk >= 'A'         && vk <= 'Z';
    bool             isDigit   = vk >= '0'         && vk <= '9';
    bool             isKeypad  = vk >= VK_NUMPAD0  && vk <= VK_DIVIDE;
    bool             isOem     = (vk >= VK_OEM_1   && vk <= VK_OEM_3) || (vk >= VK_OEM_4 && vk <= VK_OEM_8) || vk == VK_OEM_102;
    bool             isControl = vk == VK_SPACE || vk == VK_RETURN || vk == VK_BACK;



    return isLetter || isDigit || isKeypad || isOem || isControl || AppleKeyMapping::TryMapVkToSpecialKey (vk, special);
}





////////////////////////////////////////////////////////////////////////////////
//
//  FindJoystickButton
//
////////////////////////////////////////////////////////////////////////////////

std::optional<size_t> ShortcutRules::FindJoystickButton (WPARAM vk, const ShortcutContext & context)
{
    for (size_t i = 0; i < context.joystickButtons.size(); i++)
    {
        if (context.joystickButtons[i] == vk)
        {
            return i;
        }
    }

    return std::nullopt;
}





////////////////////////////////////////////////////////////////////////////////
//
//  IsReserved
//
//  The Menu key can be an Apple key, and opens a context menu when it is not.
//
////////////////////////////////////////////////////////////////////////////////

bool ShortcutRules::IsReserved (const DxuiKeyStroke & stroke)
{
    bool  isLockOrMenu = stroke.vk == VK_CAPITAL || stroke.vk == VK_NUMLOCK || stroke.vk == VK_APPS;
    bool  opensMenu    = stroke.alt && !stroke.ctrl && IsMenuLetter (stroke.vk);



    return isLockOrMenu || opensMenu || EmulatorShortcuts::IsFixedStroke (stroke) || std::ranges::find (s_kReserved, stroke) != std::ranges::end (s_kReserved);
}





////////////////////////////////////////////////////////////////////////////////
//
//  IsMenuLetter
//
//  Whether Alt with the key opens one of the main window's menus.
//
////////////////////////////////////////////////////////////////////////////////

bool ShortcutRules::IsMenuLetter (WPARAM vk)
{
    for (int menu = (int) MainMenuId::File; menu <= (int) MainMenuId::Help; menu++)
    {
        std::wstring  text;
        int           index  = -1;
        wchar_t       letter = 0;

        DxuiMenuBar::ParseMnemonic (EmulatorCommands::GetMenuName ((MainMenuId) menu), text, index, letter);

        if (letter != 0 && towupper (letter) == vk)
        {
            return true;
        }
    }

    return false;
}





