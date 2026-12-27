#pragma once

#include "Pch.h"





////////////////////////////////////////////////////////////////////////////////
//
//  AltEscapeFilter
//
//  Which key events of the whole keyboard are Alt+Escape, the Apple ///'s
//  Open Apple+Escape. Windows switches windows for Alt+Escape before any
//  window has the key, so the keys are read ahead of Windows. Ctrl+Alt+Escape
//  and Escape alone are Windows' as usual.
//
////////////////////////////////////////////////////////////////////////////////

class AltEscapeFilter
{
public:
    enum class Action
    {
        Pass,      // not Alt+Escape
        Press,     // Escape went down with Alt down
        Repeat,    // it is down and the keyboard repeats it
        Release,   // the Escape of a Press went up, with or without Alt
    };

    Action  OnKey (WPARAM vk, bool isDown, bool isAltDown, bool isCtrlDown);

private:
    bool  m_isDown = false;
};
