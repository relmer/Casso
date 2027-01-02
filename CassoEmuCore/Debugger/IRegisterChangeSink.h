#pragma once

#include "Pch.h"

#include "Debugger/RegisterChangeSpec.h"





////////////////////////////////////////////////////////////////////////////////
//
//  IRegisterChangeSink
//
//  Called by the Apple ///'s memory map when its environment, bank or zero
//  page register changes, during the instruction that wrote it.
//  A write of the value the register has already is not a change.
//
////////////////////////////////////////////////////////////////////////////////

class IRegisterChangeSink
{
public:
    virtual ~IRegisterChangeSink() = default;

    virtual void  OnRegisterChange (ChangedRegister reg, Byte previous, Byte value) = 0;
};
