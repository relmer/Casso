#pragma once

#include "Pch.h"





////////////////////////////////////////////////////////////////////////////////
//
//  IDisassemblyMachine
//
//  The machine's part of a disassembly of live memory, beyond the bytes.
//
//  The resolved access is the text of the address the data access of the
//  instruction at an address goes to, as BANK3:4A10, where the machine reports
//  it: the Apple ///'s extended indirect access, for the instruction the
//  machine is stopped at. It is absent in a static listing.
//
//  An inline call is an opcode followed by a call number and the two-byte
//  address of a parameter list, all of which the call returns past: the Apple
//  ///'s SOS call, a BRK. The machine returns the mnemonic the call is listed
//  under and the name of the call number, empty for a number with no name.
//
////////////////////////////////////////////////////////////////////////////////

class IDisassemblyMachine
{
public:
    virtual ~IDisassemblyMachine() = default;

    virtual bool  TryGetResolvedAccess (Word address, std::string & outText) const = 0;
    virtual bool  TryGetInlineCall     (Byte opcode, Byte callNumber, std::string & outMnemonic, std::string & outName) const = 0;
};
