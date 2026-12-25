#pragma once

#include "Debugger/CDebug/CRegisterMap.h"

class IDebugTarget;





////////////////////////////////////////////////////////////////////////////////
//
//  CSoftRegisters
//
//  llvm-mos's imaginary registers as the zero page has them: RC0-RC31 as
//  bytes from the address of `__rc0`, and RS0-RS15 as the little-endian words
//  over them, RSn being RC2n and RC2n+1. Reads never disturb the machine.
//
////////////////////////////////////////////////////////////////////////////////

class CSoftRegisters
{
public:
    static constexpr size_t  kRcCount = CRegisterMap::kNamedRcCount;
    static constexpr size_t  kRsCount = CRegisterMap::kNamedRsCount;

    using Bytes = std::array<Byte, kRcCount>;

    //  All RC bytes. Returns false when one can't be read.
    static bool  TryRead (const IDebugTarget & target, const CRegisterMap & map, Bytes & out);

    //  One register: an RC byte, or an RS word. Returns false for any other
    //  register, or when a byte can't be read.
    static bool  TryReadRegister (const IDebugTarget & target, const CRegisterMap & map, const CRegister & reg, Word & value);

    //  The register an upper-case name specifies, as TryReadRegister reads it.
    static bool  TryReadNamed (const IDebugTarget & target, const CRegisterMap & map, std::string_view name, Word & value);

    //  One register's bytes written to the zero page. Returns false for any
    //  other register, or when a byte can't be written.
    static bool  TryWriteRegister (IDebugTarget & target, const CRegisterMap & map, const CRegister & reg, Word value);

    //  RSn from the bytes.
    static Word  GetPair (const Bytes & bytes, size_t index);

    //  Whether the name is one of an RS register, a word.
    static bool  IsWordName (std::string_view name);

private:
    static constexpr int   kBitsPerByte = 8;
    static constexpr Word  kByteMask    = 0xFF;
};
