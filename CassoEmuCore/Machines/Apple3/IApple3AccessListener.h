#pragma once

#include "Pch.h"





////////////////////////////////////////////////////////////////////////////////
//
//  IApple3AccessListener
//
//  The memory map calls it before each access to the I/O space or the VIAs,
//  so the devices can be brought to the current time first.
//
////////////////////////////////////////////////////////////////////////////////

class IApple3AccessListener
{
public:
    virtual ~IApple3AccessListener() = default;

    virtual void  OnDeviceAccess() = 0;
};
