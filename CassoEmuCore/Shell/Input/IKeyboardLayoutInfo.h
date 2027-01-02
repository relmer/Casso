#pragma once

#include "Pch.h"





////////////////////////////////////////////////////////////////////////////////
//
//  IKeyboardLayoutInfo
//
//  The current Windows keyboard layout: the text printed on a key, and whether
//  Right Alt is AltGr.
//
////////////////////////////////////////////////////////////////////////////////

class IKeyboardLayoutInfo
{
public:
    virtual ~IKeyboardLayoutInfo() = default;

    //  The character the key types with no modifiers, in upper case, or empty
    //  for a key with no character.
    virtual std::wstring  GetKeyText (WPARAM vk) const = 0;
    virtual bool          HasAltGr   ()          const = 0;

    //  Whether the key with AltGr types a character that an Apple II has.
    virtual bool          HasAltGrCharacter (WPARAM vk) const = 0;
};





////////////////////////////////////////////////////////////////////////////////
//
//  NullKeyboardLayoutInfo
//
//  No layout, for text that is the same on every computer.
//
////////////////////////////////////////////////////////////////////////////////

class NullKeyboardLayoutInfo : public IKeyboardLayoutInfo
{
public:
    std::wstring  GetKeyText        (WPARAM) const override { return {}; }
    bool          HasAltGr          ()       const override { return false; }
    bool          HasAltGrCharacter (WPARAM) const override { return false; }
};
