#pragma once

#include "Pch.h"





////////////////////////////////////////////////////////////////////////////////
//
//  Register change breakpoint types
//
//  What BPREG was given, parsed in CassoCore so every mode's parser builds
//  the same value. The registers are the Apple ///'s environment, bank and
//  zero page registers.
//
////////////////////////////////////////////////////////////////////////////////

enum class ChangedRegister
{
    Environment,
    Bank,
    ZeroPage,
};





////////////////////////////////////////////////////////////////////////////////
//
//  RegisterChangeSpec
//
//  With neither value nor bit, any change stops. With a value alone, a
//  change to that value stops. With a bit, a change of that bit stops, and
//  with a value as well, only a change of the bit to that level (0 or 1).
//
////////////////////////////////////////////////////////////////////////////////

struct RegisterChangeSpec
{
    static constexpr int  kMaxBit = 7;

    ChangedRegister      reg = ChangedRegister::Bank;
    std::optional<Byte>  value;
    std::optional<int>   bit;

    bool  operator== (const RegisterChangeSpec & other) const = default;
};
