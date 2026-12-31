#pragma once

#include "Ui/Debugger/DebuggerViewSnapshot.h"
#include "Ui/Debugger/Z80InstructionTouches.h"

class DebugSession;





////////////////////////////////////////////////////////////////////////////////
//
//  Z80CodeAnnotations
//
//  The words beside a line of Z80 code, as CodeAnnotations has for the 6502: the
//  registers and flags its instruction reads, the address it accesses and the byte
//  or word there, and what running it changes.
//
////////////////////////////////////////////////////////////////////////////////

class Z80CodeAnnotations
{
public:
    static DebuggerViewSnapshot::AnnotationParts  GetAnnotationParts (DebugSession & session, const DisassemblyLine & line,
                                                                      const Z80Registers & registers, const Z80InstructionTouches::Result & touches);

    //  What the PC's instruction changes, and its T-states. `next` is the
    //  address after it.
    static std::string                            GetEffect          (DebugSession & session, const Z80Registers & registers,
                                                                      const Z80InstructionTouches::Result & touches, Word next);

    //  A register by its name in Z80RegisterNames, as "1234" or "56".
    static std::string                            FormatRegister     (const Z80Registers & registers, const std::string & name);

    //  The flags by their letters, in the order of the Flags pane.
    static constexpr std::pair<const char *, Byte>  kFlags[] =
    {
        { "S",   Z80InstructionSemantics::kSign   }, { "Z", Z80InstructionSemantics::kZero     }, { "H", Z80InstructionSemantics::kHalfCarry },
        { "P/V", Z80InstructionSemantics::kParity }, { "N", Z80InstructionSemantics::kSubtract }, { "C", Z80InstructionSemantics::kCarry     },
    };

private:
    static bool         IsIo            (DebugSession & session, Word address, Word & apple);
    static std::string  GetIoAction     (DebugSession & session, Word address, bool isWrite);
    static bool         IsWord          (const Z80InstructionTouches::Result & touches, size_t index);
    static std::string  FormatAddress   (DebugSession & session, const Z80InstructionTouches::Address & touched, bool isWord);
    static std::string  FormatRegisters (const Z80Registers & before, const Z80InstructionTouches::Result & touches);
    static std::string  FormatWrites    (DebugSession & session, const Z80InstructionTouches::Result & touches);
    static std::string  FormatFlags     (Byte before, const Z80InstructionTouches::Result & touches);
    static std::string  FormatModes     (const Z80Registers & before, const Z80Registers & after);
};
