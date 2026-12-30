#pragma once

#include "Pch.h"

#include "Debugger/Pascal/IPascalMemory.h"

class IDebugTarget;





////////////////////////////////////////////////////////////////////////////////
//
//  PascalTargetMemory
//
//  The p-machine's memory in a debug target. The debugger moves the target
//  through history, so a read at a past point needs nothing more.
//
////////////////////////////////////////////////////////////////////////////////

class PascalTargetMemory : public IPascalMemory
{
public:
    explicit PascalTargetMemory (IDebugTarget & target) : m_target (target) {}

    void  SelectBanks     (const char * dataSpace, const char * codeSpace) override;
    bool  TryPeekData     (Word address, Byte & outValue) const            override;
    bool  TryPeekCode     (Word address, Byte & outValue) const            override;
    bool  TryPeekDataSpan (Word first, std::span<Byte> out) const          override;
    bool  TryPeekCodeSpan (Word first, std::span<Byte> out) const          override;
    bool  TryPokeData     (Word address, Byte value)                       override;
    bool  IsRom           (Word address) const                             override;
    Word  GetPc           () const                                         override;
    Byte  GetStackPointer () const                                         override;
    void  SetStackPointer (Byte value)                                     override;
    Byte  GetAccumulator  () const                                         override;

private:
    //  Above it is the language card, which no space covers.
    static constexpr Word  kSpaceEnd = 0xC000;

    bool  TryPeekIn     (const std::string & space, Word address, Byte & outValue) const;
    bool  TryPeekSpanIn (const std::string & space, Word first, std::span<Byte> out) const;

    IDebugTarget  & m_target;
    std::string     m_dataSpace;
    std::string     m_codeSpace;
};
