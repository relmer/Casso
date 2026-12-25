#pragma once

struct CRegister;





////////////////////////////////////////////////////////////////////////////////
//
//  ICLocationContext
//
//  The machine state a location is read from at a stop: registers, memory,
//  and the frame base of the function with the location. Each returns
//  false when the value is not available, such as a caller's register with
//  no history at its call.
//
////////////////////////////////////////////////////////////////////////////////

class ICLocationContext
{
public:
    virtual ~ICLocationContext() = default;

    //  A register's value: one byte for A, X, Y, P, and RC, two for RS, and 0
    //  or 1 for a 1-bit register.
    virtual bool  TryReadRegister  (const CRegister & reg, uint32_t & value) const = 0;
    virtual bool  TryReadMemory    (uint32_t address, Byte & value) const = 0;
    virtual bool  TryGetFrameBase  (uint32_t & value) const = 0;
};
