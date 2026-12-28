#pragma once

#include "Pch.h"



class IKeyboardLayoutInfo;





////////////////////////////////////////////////////////////////////////////////
//
//  ShortcutVerdict
//
//  Whether keys can be a shortcut. The Warn verdicts can be assigned after the
//  user confirms.
//
////////////////////////////////////////////////////////////////////////////////

enum class ShortcutVerdict
{
    Allowed,
    WarnMachineKey,         // the emulated machine receives these keys today
    WarnAppleKey,           // Alt is also an Apple key
    WarnJoystickButton,
    RejectTypingKey,
    RejectReserved,         // Windows, a menu, or the Settings window uses them
    NotAShortcut,           // a modifier alone
};





////////////////////////////////////////////////////////////////////////////////
//
//  ShortcutContext
//
//  What a verdict depends on besides the keys.
//
////////////////////////////////////////////////////////////////////////////////

struct ShortcutContext
{
    static constexpr size_t  kButtonCount = 2;

    bool                              isAltAnAppleKey  = true;
    bool                              isWindowsKeyDown = false;
    std::array<WPARAM, kButtonCount>  joystickButtons  = { 'X', 'Z' };
};





////////////////////////////////////////////////////////////////////////////////
//
//  ShortcutRules
//
////////////////////////////////////////////////////////////////////////////////

class ShortcutRules
{
public:
    static ShortcutVerdict  Classify     (const DxuiKeyStroke & stroke, const ShortcutContext & context);

    static bool             IsRejected   (ShortcutVerdict verdict);

    //  AltGr arrives as Ctrl with Right Alt. Whether a key pressed with it types
    //  a character, so that it is not a shortcut with Ctrl+Alt.
    static bool             IsAltGrTyping (WPARAM vk, bool isCtrlDown, bool isRightAltDown, const IKeyboardLayoutInfo & layout);

    //  Whether the Apple keyboard has the key, so the emulated machine
    //  receives it.
    static bool             IsMachineKey (WPARAM vk);

    //  The joystick button that a key is, or none.
    static std::optional<size_t>  FindJoystickButton (WPARAM vk, const ShortcutContext & context);

private:
    static bool  IsReserved   (const DxuiKeyStroke & stroke);
    static bool  IsMenuLetter (WPARAM vk);
};
