#pragma once

#include "Pch.h"

#include "Debugger/IDebugCommandHandler.h"

struct Breakpoint;
struct PascalBreakSpec;
struct PascalData;





////////////////////////////////////////////////////////////////////////////////
//
//  PascalHandlers
//
//  Apple Pascal: PASCAL lists where the program is, its segments, p-code,
//  registers and evaluation stack, changes a register or a stack word, and
//  sets what a step goes by. BP PASCAL sets the Pascal breakpoints, which the
//  breakpoint commands then manage as any other.
//
////////////////////////////////////////////////////////////////////////////////

class PascalHandlers : public IDebugCommandHandler
{
public:
    bool  TryExecute (DebugSession & session, const DebugCommand & command, Reply & reply) override;

    //  The parsed definition as an entry, with a segment's name and code
    //  looked up. False with outError for a place that no code has.
    static bool  TryMakeBreakpoint (DebugSession & session, const DebugCommand & definition, Breakpoint & outEntry, std::string & outError);

private:
    using Tokens = std::vector<std::string>;

    static void  Query         (DebugSession & session, const DebugCommand & command, Reply & reply);
    static void  Write         (DebugSession & session, const DebugCommand & command, Reply & reply);
    static void  SetBreakpoint (DebugSession & session, const DebugCommand & command, Reply & reply);
    static void  SetStepUnit   (DebugSession & session, const Tokens & tokens, Reply & reply);
    static void  SetRegister   (DebugSession & session, const Tokens & tokens, Reply & reply);
    static void  SetStackWord  (DebugSession & session, const Tokens & tokens, Reply & reply);
    static bool  TryListPCode  (DebugSession & session, const Tokens & tokens, PascalData & ioData, std::string & outError);
    static bool  TryResolve    (DebugSession & session, PascalBreakSpec & ioSpec, std::string & outError);
    static bool  TryParseNumber (const std::string & text, int & outValue);
};
