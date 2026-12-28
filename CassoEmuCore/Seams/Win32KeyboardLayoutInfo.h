#pragma once

#include "Pch.h"

#include "Shell/Input/IKeyboardLayoutInfo.h"





////////////////////////////////////////////////////////////////////////////////
//
//  Win32KeyboardLayoutInfo
//
//  The calling thread's keyboard layout, read at each call, since the user can
//  switch layouts while Casso runs.
//
////////////////////////////////////////////////////////////////////////////////

class Win32KeyboardLayoutInfo : public IKeyboardLayoutInfo
{
public:
    std::wstring  GetKeyText        (WPARAM vk) const override;
    bool          HasAltGr          ()          const override;
    bool          HasAltGrCharacter (WPARAM vk) const override;
};
