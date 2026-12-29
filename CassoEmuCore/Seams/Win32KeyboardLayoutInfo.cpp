#include "Pch.h"

#include "Seams/Win32KeyboardLayoutInfo.h"





////////////////////////////////////////////////////////////////////////////////
//
//  GetKeyText
//
//  A dead key's result has the high bit set.
//
////////////////////////////////////////////////////////////////////////////////

std::wstring Win32KeyboardLayoutInfo::GetKeyText (WPARAM vk) const
{
    static constexpr UINT  kCharMask = 0x7FFF;
    UINT                   ch        = MapVirtualKeyW ((UINT) vk, MAPVK_VK_TO_CHAR) & kCharMask;



    if (ch <= L' ')
    {
        return {};
    }

    return std::wstring (1, (wchar_t) towupper ((wint_t) ch));
}





////////////////////////////////////////////////////////////////////////////////
//
//  HasAltGr
//
//  A layout has AltGr when it types some character with Ctrl and Alt down.
//
////////////////////////////////////////////////////////////////////////////////

bool Win32KeyboardLayoutInfo::HasAltGr() const
{
    static constexpr wchar_t  kFirstChar = L'!';
    static constexpr wchar_t  kLastChar  = 0x024F;
    static constexpr wchar_t  kEuro      = 0x20AC;
    static constexpr int      kCtrlAlt   = 6;
    static constexpr int      kNoKey     = -1;
    HKL                       layout     = GetKeyboardLayout (0);
    auto                      needsAltGr = [layout] (wchar_t ch)
    {
        SHORT  scan = VkKeyScanExW (ch, layout);

        return scan != kNoKey && (HIBYTE (scan) & kCtrlAlt) == kCtrlAlt;
    };



    for (wchar_t ch = kFirstChar; ch <= kLastChar; ch++)
    {
        if (needsAltGr (ch))
        {
            return true;
        }
    }

    return needsAltGr (kEuro);
}





////////////////////////////////////////////////////////////////////////////////
//
//  HasAltGrCharacter
//
//  An Apple II's characters are ASCII. A character that a key also types
//  without AltGr is reported by Windows as that key without it.
//
////////////////////////////////////////////////////////////////////////////////

bool Win32KeyboardLayoutInfo::HasAltGrCharacter (WPARAM vk) const
{
    static constexpr wchar_t  kFirstChar = L'!';
    static constexpr wchar_t  kLastChar  = L'~';
    static constexpr int      kCtrlAlt   = 6;
    static constexpr int      kNoKey     = -1;
    HKL                       layout     = GetKeyboardLayout (0);



    for (wchar_t ch = kFirstChar; ch <= kLastChar; ch++)
    {
        SHORT  scan = VkKeyScanExW (ch, layout);

        if (scan != kNoKey && LOBYTE (scan) == vk && (HIBYTE (scan) & kCtrlAlt) == kCtrlAlt)
        {
            return true;
        }
    }

    return false;
}
