#pragma once

#include "Pch.h"

#include "Shell/Input/MachineKeys.h"





////////////////////////////////////////////////////////////////////////////////
//
//  Apple3KeyFilter
//
//  Which key events of the whole keyboard are for the emulated machine, among
//  those Windows acts on before any window has them. A Windows key opens Start,
//  so it is taken on any machine whose Apple key it is. Alt+Escape switches
//  windows, so it is taken on an Apple /// when the Alt key that is down is an
//  Apple key. Ctrl+Alt+Escape and Escape alone go to Windows as usual.
//
////////////////////////////////////////////////////////////////////////////////

class Apple3KeyFilter
{
public:
    enum class Action
    {
        Pass,      // not a key for the machine
        Press,     // Escape went down with Alt down, or a Windows key did
        Repeat,    // it is down and the keyboard repeats it
        Release,   // the key of a Press went up, with or without Alt
    };

    // The keys that go to the machine in place of Windows.
    struct TakenKeys
    {
        bool  hasLeftAltEscape  = false;
        bool  hasRightAltEscape = false;
        bool  hasLeftWindows    = false;
        bool  hasRightWindows   = false;

        bool  IsEmpty () const { return *this == TakenKeys(); }

        bool  operator== (const TakenKeys &) const = default;
    };

    // The Alt keys that are down.
    struct AltKeys
    {
        bool  isLeftDown  = false;
        bool  isRightDown = false;
    };

    Apple3KeyFilter () = default;
    explicit Apple3KeyFilter (const TakenKeys & taken) : m_taken (taken) {}

    // The keys to take for a machine with Apple keys.
    static TakenKeys  GetTakenKeys (const AppleKeyPair & appleKeys, AppleKeyFamily family);

    // `isFront` is whether the window for the keys is in front. A press with
    // another in front goes to Windows.
    Action  OnKey (WPARAM vk, bool isDown, const AltKeys & alts, bool isCtrlDown, bool isFront = true);

private:
    static Action  Track (bool isDown, bool canStart, bool & isTracked);

    TakenKeys  m_taken;
    bool       m_isEscapeDown       = false;
    bool       m_isLeftWindowsDown  = false;
    bool       m_isRightWindowsDown = false;
};
