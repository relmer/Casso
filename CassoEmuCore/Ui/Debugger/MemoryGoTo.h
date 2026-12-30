#pragma once

#include "Debugger/IDebugTarget.h"

class DebugSession;
class IDebugExpressionContext;





////////////////////////////////////////////////////////////////////////////////
//
//  MemoryGoTo
//
//  A memory address, from the memory address box or the console's MD: any
//  expression the console evaluates, alone or inside a 6502 operand form.
//
////////////////////////////////////////////////////////////////////////////////

class MemoryGoTo
{
public:
    //  `peek` reads the pointer of an indirect form; empty for I/O.
    using GoToPeek = std::function<std::optional<Byte> (Word address)>;

    static bool  TryResolveGoTo          (const std::string & text, const IDebugExpressionContext & context, const GoToPeek & peek, Word & address, std::string & error);
    static bool  TryResolveMemoryAddress (DebugSession & session, const std::string & text, Word & address, std::string & error);

    //  The same after an optional memory space, such as BANK2:3000; the space
    //  is empty for the current view.
    static bool  TryResolveSpaceAddress  (DebugSession & session, const std::string & text, std::string & space, Word & address, std::string & error);

    //  An optional space word and its separator taken off the front of the
    //  text; false for a space not in the list.
    static bool  TryTakeSpace (const std::vector<DebugMemorySpace> & spaces, char separator, std::string & text, std::string & space, std::string & error);
    static bool  IsInSpace    (const std::vector<DebugMemorySpace> & spaces, const std::string & space, Word address, std::string & error);

private:
    struct GoToOperand
    {
        std::string  core;
        char         index         = 0;
        bool         isIndirect    = false;
        bool         isIndexInside = false;
    };

    static GoToOperand  SplitGoToOperand   (const std::string & text);
    static size_t       FindClosingParen   (const std::string & text);
    static bool         IsWrittenAbsolute  (const std::string & core, const IDebugExpressionContext & context);
    static bool         TryReadGoToPointer (const GoToOperand & operand, Word value, Word index, bool isZeroPage, const GoToPeek & peek, Word & address, std::string & error);
};
