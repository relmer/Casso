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

    void      SelectInterpreter (const PascalInterpreterInfo * info) override;

    bool      TryPeekSystem     (Word address, Byte & outValue) const         override;
    bool      TryPeekData       (Word address, Byte & outValue) const         override;
    bool      TryPeekCode       (PCodeAddress address, Byte & outValue) const override;
    bool      TryPeekDataSpan   (Word first, std::span<Byte> out) const       override;
    bool      TryPeekCodeSpan   (PCodeAddress first, std::span<Byte> out) const override;
    bool      TryPokeSystem     (Word address, Byte value)                    override;
    bool      TryPeekApple3     (Word address, Byte & outValue) const         override;
    bool      TryPeekMapped     (Word address, Byte & outValue) const         override;
    Byte      GetExtension      (Byte pointer) const                          override;
    bool      IsSystemMapped    (Word address) const                          override;
    uint32_t  GetMappedPlace    (Word address) const                          override;
    bool      IsRom             (Word address) const                            override;
    Word      GetPc             () const                                        override;
    Byte      GetStackPointer   () const                                        override;
    void      SetStackPointer   (Byte value)                                    override;
    Byte      GetAccumulator    () const                                        override;

private:
    //  Above it is the language card, which no space covers.
    static constexpr Word  kSpaceEnd = 0xC000;

    static constexpr size_t  kAddressCount = 0x10000;

    //  The pages of the Apple ///'s system bank that the interpreter has as its
    //  zero page and stack, and the one with the extension bytes.
    static constexpr Word  kZeroPage      = 0x1A00;
    static constexpr Word  kStackPage     = 0x1B00;
    static constexpr Word  kExtensionPage = 0x1600;

    bool  TryPeekIn     (const std::string & space, Word address, Byte & outValue) const;
    bool  TryPeekSpanIn (const std::string & space, Word first, std::span<Byte> out) const;

    bool          TryPeekExtended     (PCodeAddress first, std::span<Byte> out) const;
    DebugAddress  GetApple3Address    (Word address) const;
    Byte          FindInterpreterBank () const;

    IDebugTarget  & m_target;
    std::string     m_dataSpace;
    std::string     m_codeSpace;
    bool            m_isApple3    = false;
    Byte            m_dataPointer = 0;     // the zero-page pointer whose extension byte is that of the frames and the heap

    //  The highest switched bank, which SOS loads the interpreter into.
    mutable std::optional<Byte>  m_interpreterBank;
};
