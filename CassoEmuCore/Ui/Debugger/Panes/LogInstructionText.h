#pragma once

#include "Pch.h"





////////////////////////////////////////////////////////////////////////////////
//
//  LogInstructionText
//
//  A log's Instruction column: the address, the symbol at or before it, and the
//  instruction, "$0803 DRAW+3: STA $C057". The instruction is from its bytes in
//  the entry, since the program can have changed that memory since then.
//
////////////////////////////////////////////////////////////////////////////////

class LogInstructionText
{
public:
    using Code     = std::array<Byte, 3>;
    using SymbolFn = std::function<std::wstring (Word address)>;

    //  "$0803 DRAW+3", with no symbol function as the address.
    static std::wstring  FormatAddress (Word address, const SymbolFn & symbol);

    //  FormatAddress's text for an entry with no bytes, which are all 0.
    static std::wstring  Format        (Word address, const Code & code, const SymbolFn & symbol);

    static std::wstring  FormatCode    (Word address, const Code & code);
};
