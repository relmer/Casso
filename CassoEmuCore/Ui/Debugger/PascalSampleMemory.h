#pragma once

#include "Pch.h"

#include "Debugger/Pascal/IPascalMemory.h"





////////////////////////////////////////////////////////////////////////////////
//
//  PascalSampleMemory
//
//  The memory of the Pascal walkthrough's sample, which no machine has. It has a
//  program's segment and frames, and no interpreter.
//
////////////////////////////////////////////////////////////////////////////////

class PascalSampleMemory : public IPascalMemory
{
public:
    PascalSampleMemory() : m_bytes (kBytes, 0) {}

    void      SelectInterpreter (const PascalInterpreterInfo *)                override { }
    bool      TryPeekSystem     (Word address, Byte & outValue)          const override { return TryPeekSpan (address, std::span (&outValue, 1)); }
    bool      TryPeekData       (Word address, Byte & outValue)          const override { return TryPeekSpan (address, std::span (&outValue, 1)); }
    bool      TryPeekCode       (PCodeAddress address, Byte & outValue)  const override { return TryPeekSpan (address, std::span (&outValue, 1)); }
    bool      TryPeekDataSpan   (Word first, std::span<Byte> out)        const override { return TryPeekSpan (first, out); }
    bool      TryPeekCodeSpan   (PCodeAddress first, std::span<Byte> out) const override { return TryPeekSpan (first, out); }
    bool      TryPokeSystem     (Word address, Byte value)                     override { m_bytes[address] = value; return true; }
    bool      TryPeekApple3     (Word, Byte &)                           const override { return false; }
    bool      TryPeekMapped     (Word address, Byte & outValue)          const override { return TryPeekSpan (address, std::span (&outValue, 1)); }
    Byte      GetExtension      (Byte)                                   const override { return 0; }
    bool      IsSystemMapped    (Word)                                   const override { return true; }
    uint32_t  GetMappedPlace    (Word address)                           const override { return address; }
    bool      IsRom             (Word)                                   const override { return false; }
    Word      GetPc             ()                                       const override { return m_pc; }
    Byte      GetStackPointer   ()                                       const override { return m_sp; }
    void      SetStackPointer   (Byte value)                                   override { m_sp = value; }
    Byte      GetAccumulator    ()                                       const override { return 0; }

    void      SetPc             (Word pc)                                              { m_pc = pc; }

private:
    static constexpr size_t  kBytes = 0x10000;

    bool  TryPeekSpan (size_t first, std::span<Byte> out) const;

    std::vector<Byte>  m_bytes;
    Word               m_pc = 0;
    Byte               m_sp = 0;
};
