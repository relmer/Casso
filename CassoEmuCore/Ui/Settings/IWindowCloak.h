#pragma once

#include "Pch.h"





////////////////////////////////////////////////////////////////////////////////
//
//  IWindowCloak
//
//  A window the system can stop drawing without hiding it. A cloaked window
//  is in the same place in the Z order and on the taskbar.
//
////////////////////////////////////////////////////////////////////////////////

class IWindowCloak
{
public:
    virtual ~IWindowCloak() = default;

    virtual bool  IsCloaked  () const         = 0;
    virtual void  SetCloaked (bool isCloaked) = 0;
};
