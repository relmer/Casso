#pragma once

#include "Pch.h"





////////////////////////////////////////////////////////////////////////////////
//
//  Apple3KeyFilter
//
//  Which key events of the whole keyboard are for an Apple ///, among those
//  Windows acts on before any window has them. Alt+Escape, an Apple key and
//  Escape, switches windows, and the Windows key opens Start. The left Windows
//  key is an Apple key only when the user turns that on. Ctrl+Alt+Escape and
//  Escape alone go to Windows as usual.
//
////////////////////////////////////////////////////////////////////////////////

class Apple3KeyFilter
{
public:
    enum class Action
    {
        Pass,      // not a key for the Apple ///
        Press,     // Escape went down with Alt down, or the left Windows key did
        Repeat,    // it is down and the keyboard repeats it
        Release,   // the key of a Press went up, with or without Alt
    };

    explicit Apple3KeyFilter (bool isLeftWindowsTaken = false) : m_isLeftWindowsTaken (isLeftWindowsTaken) {}

    // `isFront` is whether the window for the keys is in front. A press with
    // another in front goes to Windows.
    Action  OnKey (WPARAM vk, bool isDown, bool isAltDown, bool isCtrlDown, bool isFront = true);

private:
    static Action  Track (bool isDown, bool canStart, bool & isTracked);

    bool  m_isLeftWindowsTaken = false;
    bool  m_isEscapeDown       = false;
    bool  m_isLeftWindowsDown  = false;
};
