#include "Pch.h"

#include "ShortcutText.h"

#include "Core/TextEncoding.h"
#include "IKeyboardLayoutInfo.h"





//  A key with a fixed token. A null label is a key whose character depends on
//  the keyboard layout. Windows defines the plus, minus, comma, and period keys
//  as those characters on every layout.
struct ShortcutKeyRow
{
    WPARAM           vk;
    const char     * token;
    const wchar_t  * label;
};


static constexpr ShortcutKeyRow  s_kKeyRows[] =
{
    { VK_SPACE,      "Space",       L"Space"       },
    { VK_RETURN,     "Enter",       L"Enter"       },
    { VK_ESCAPE,     "Esc",         L"Esc"         },
    { VK_TAB,        "Tab",         L"Tab"         },
    { VK_BACK,       "Backspace",   L"Backspace"   },
    { VK_DELETE,     "Delete",      L"Del"         },
    { VK_INSERT,     "Insert",      L"Ins"         },
    { VK_HOME,       "Home",        L"Home"        },
    { VK_END,        "End",         L"End"         },
    { VK_PRIOR,      "PageUp",      L"PgUp"        },
    { VK_NEXT,       "PageDown",    L"PgDn"        },
    { VK_UP,         "Up",          L"Up"          },
    { VK_DOWN,       "Down",        L"Down"        },
    { VK_LEFT,       "Left",        L"Left"        },
    { VK_RIGHT,      "Right",       L"Right"       },
    { VK_PAUSE,      "Pause",       L"Pause"       },
    { VK_CANCEL,     "Break",       L"Break"       },
    { VK_SNAPSHOT,   "PrintScreen", L"PrtScn"      },
    { VK_SCROLL,     "ScrollLock",  L"Scroll Lock" },
    { VK_CAPITAL,    "CapsLock",    L"Caps Lock"   },
    { VK_NUMLOCK,    "NumLock",     L"Num Lock"    },
    { VK_CLEAR,      "Clear",       L"Clear"       },
    { VK_APPS,       "Menu",        L"Menu"        },
    { VK_ADD,        "NumAdd",      L"Num +"       },
    { VK_SUBTRACT,   "NumSubtract", L"Num -"       },
    { VK_MULTIPLY,   "NumMultiply", L"Num *"       },
    { VK_DIVIDE,     "NumDivide",   L"Num /"       },
    { VK_DECIMAL,    "NumDecimal",  L"Num ."       },
    { VK_OEM_PLUS,   "OemPlus",     L"+"           },
    { VK_OEM_MINUS,  "OemMinus",    L"-"           },
    { VK_OEM_COMMA,  "OemComma",    L","           },
    { VK_OEM_PERIOD, "OemPeriod",   L"."           },
    { VK_OEM_1,      "Oem1",        nullptr        },
    { VK_OEM_2,      "Oem2",        nullptr        },
    { VK_OEM_3,      "Oem3",        nullptr        },
    { VK_OEM_4,      "Oem4",        nullptr        },
    { VK_OEM_5,      "Oem5",        nullptr        },
    { VK_OEM_6,      "Oem6",        nullptr        },
    { VK_OEM_7,      "Oem7",        nullptr        },
    { VK_OEM_8,      "Oem8",        nullptr        },
    { VK_OEM_102,    "Oem102",      nullptr        },
};





////////////////////////////////////////////////////////////////////////////////
//
//  Format
//
////////////////////////////////////////////////////////////////////////////////

std::wstring ShortcutText::Format (const DxuiKeyStroke & stroke, const IKeyboardLayoutInfo & layout)
{
    return FormatModifiers (stroke) + FormatKey (stroke.vk, layout);
}





////////////////////////////////////////////////////////////////////////////////
//
//  FormatModifiers
//
//  In the order Windows writes them: Ctrl, Alt, Shift.
//
////////////////////////////////////////////////////////////////////////////////

std::wstring ShortcutText::FormatModifiers (const DxuiKeyStroke & stroke)
{
    std::wstring  text;



    text += stroke.ctrl  ? L"Ctrl+"  : L"";
    text += stroke.alt   ? L"Alt+"   : L"";
    text += stroke.shift ? L"Shift+" : L"";

    return text;
}





////////////////////////////////////////////////////////////////////////////////
//
//  FormatKey
//
////////////////////////////////////////////////////////////////////////////////

std::wstring ShortcutText::FormatKey (WPARAM vk, const IKeyboardLayoutInfo & layout)
{
    std::string   token = KeyToSaved (vk);
    std::wstring  text;



    for (const ShortcutKeyRow & row : s_kKeyRows)
    {
        if (row.vk == vk)
        {
            text = (row.label != nullptr) ? std::wstring (row.label) : layout.GetKeyText (vk);
        }
    }

    if (vk >= VK_NUMPAD0 && vk <= VK_NUMPAD9)
    {
        text = L"Num " + std::to_wstring (vk - VK_NUMPAD0);
    }

    if (text.empty())
    {
        text = TextEncoding::NarrowToWide (token);
    }

    return text;
}





////////////////////////////////////////////////////////////////////////////////
//
//  FormatList
//
////////////////////////////////////////////////////////////////////////////////

std::wstring ShortcutText::FormatList (std::span<const DxuiKeyStroke> strokes, const IKeyboardLayoutInfo & layout)
{
    std::wstring  text;



    for (const DxuiKeyStroke & stroke : strokes)
    {
        text += (text.empty() ? L"" : L", ") + Format (stroke, layout);
    }

    return text;
}





////////////////////////////////////////////////////////////////////////////////
//
//  ToSaved
//
////////////////////////////////////////////////////////////////////////////////

std::string ShortcutText::ToSaved (const DxuiKeyStroke & stroke)
{
    std::string  text;



    text += stroke.ctrl  ? "Ctrl+"  : "";
    text += stroke.alt   ? "Alt+"   : "";
    text += stroke.shift ? "Shift+" : "";

    return text + KeyToSaved (stroke.vk);
}





////////////////////////////////////////////////////////////////////////////////
//
//  KeyToSaved
//
//  A key in no table row, such as a browser key, is its code in hexadecimal.
//
////////////////////////////////////////////////////////////////////////////////

std::string ShortcutText::KeyToSaved (WPARAM vk)
{
    if ((vk >= 'A' && vk <= 'Z') || (vk >= '0' && vk <= '9'))
    {
        return std::string (1, (char) vk);
    }

    if (vk >= VK_F1 && vk <= VK_F24)
    {
        return std::format ("F{}", vk - VK_F1 + 1);
    }

    if (vk >= VK_NUMPAD0 && vk <= VK_NUMPAD9)
    {
        return std::format ("Num{}", vk - VK_NUMPAD0);
    }

    for (const ShortcutKeyRow & row : s_kKeyRows)
    {
        if (row.vk == vk)
        {
            return row.token;
        }
    }

    return std::format ("Key{:02X}", vk);
}





////////////////////////////////////////////////////////////////////////////////
//
//  TryParseSaved
//
//  The modifiers can be in any order. The text is not valid with a modifier
//  twice, or with no key after the modifiers.
//
////////////////////////////////////////////////////////////////////////////////

bool ShortcutText::TryParseSaved (std::string_view text, DxuiKeyStroke & outStroke)
{
    DxuiKeyStroke  stroke;
    size_t         plus    = text.find ('+');
    bool           isValid = true;



    while (isValid && plus != std::string_view::npos)
    {
        std::string    modifier (text.substr (0, plus));
        bool         * flag     = nullptr;

        if      (_stricmp (modifier.c_str(), "Ctrl")  == 0) { flag = &stroke.ctrl;  }
        else if (_stricmp (modifier.c_str(), "Alt")   == 0) { flag = &stroke.alt;   }
        else if (_stricmp (modifier.c_str(), "Shift") == 0) { flag = &stroke.shift; }

        isValid = flag != nullptr && !*flag;

        if (isValid)
        {
            *flag = true;
            text.remove_prefix (plus + 1);
            plus  = text.find ('+');
        }
    }

    isValid = isValid && TryParseKey (text, stroke.vk);

    if (isValid)
    {
        outStroke = stroke;
    }

    return isValid;
}





////////////////////////////////////////////////////////////////////////////////
//
//  TryParseKey
//
//  Compares the text to KeyToSaved's result for each key code, so the tokens
//  are in one place.
//
////////////////////////////////////////////////////////////////////////////////

bool ShortcutText::TryParseKey (std::string_view text, WPARAM & outVk)
{
    static constexpr WPARAM  kFirstVk = VK_CANCEL;
    static constexpr WPARAM  kLastVk  = 0xFE;
    std::string              wanted (text);



    for (WPARAM vk = kFirstVk; vk <= kLastVk; vk++)
    {
        if (!IsModifierKey (vk) && _stricmp (KeyToSaved (vk).c_str(), wanted.c_str()) == 0)
        {
            outVk = vk;
            return true;
        }
    }

    return false;
}





////////////////////////////////////////////////////////////////////////////////
//
//  IsModifierKey
//
////////////////////////////////////////////////////////////////////////////////

bool ShortcutText::IsModifierKey (WPARAM vk)
{
    switch (vk)
    {
    case VK_SHIFT:
    case VK_CONTROL:
    case VK_MENU:
    case VK_LSHIFT:
    case VK_RSHIFT:
    case VK_LCONTROL:
    case VK_RCONTROL:
    case VK_LMENU:
    case VK_RMENU:
    case VK_LWIN:
    case VK_RWIN:
        return true;

    default:
        return false;
    }
}





