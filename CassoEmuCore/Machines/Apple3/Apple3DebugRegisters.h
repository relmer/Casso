#pragma once

class Apple3System;
struct DebugMachineRegister;





////////////////////////////////////////////////////////////////////////////////
//
//  Apple3DebugRegisters
//
//  The environment register E, the bank register B and the zero page
//  register Z as the debugger lists and sets them, with a description of
//  each one's bits.
//
////////////////////////////////////////////////////////////////////////////////

class Apple3DebugRegisters
{
public:
    static void         GetRegisters        (Apple3System & system, std::vector<DebugMachineRegister> & registers);
    static bool         TrySetRegister      (Apple3System & system, const std::string & name, Byte value);

    static std::string  DescribeEnvironment (Byte value);
    static std::string  DescribeBank        (Byte value, size_t bankCount);
    static std::string  DescribeZeroPage    (Byte value);
};
