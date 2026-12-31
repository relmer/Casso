#pragma once

#include "Pch.h"



class IKeyboardLayoutInfo;





////////////////////////////////////////////////////////////////////////////////
//
//  ShortcutText
//
//  A keystroke as text: for menus and the Keyboard page, in the characters of
//  the current keyboard layout, and for UserPrefs.json, in fixed tokens that
//  are the same on every layout.
//
////////////////////////////////////////////////////////////////////////////////

class ShortcutText
{
public:
    static std::wstring  Format          (const DxuiKeyStroke & stroke, const IKeyboardLayoutInfo & layout);
    static std::wstring  FormatModifiers (const DxuiKeyStroke & stroke);
    static std::wstring  FormatKey       (WPARAM vk, const IKeyboardLayoutInfo & layout);

    //  Every stroke in a list, separated by commas.
    static std::wstring  FormatList      (std::span<const DxuiKeyStroke> strokes, const IKeyboardLayoutInfo & layout);

    static std::string   ToSaved         (const DxuiKeyStroke & stroke);
    static std::string   KeyToSaved      (WPARAM vk);
    static bool          TryParseSaved   (std::string_view text, DxuiKeyStroke & outStroke);
    static bool          TryParseKey     (std::string_view text, WPARAM & outVk);

    static bool          IsModifierKey   (WPARAM vk);
};
