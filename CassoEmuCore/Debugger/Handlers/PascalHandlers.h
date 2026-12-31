#pragma once

#include "Pch.h"

#include "Debugger/IDebugCommandHandler.h"

struct Breakpoint;
struct PascalBreakSpec;
struct PascalCodeSegment;
struct PascalData;





////////////////////////////////////////////////////////////////////////////////
//
//  PascalHandlers
//
//  Apple Pascal: PASCAL lists where the program is, its segments, p-code and the
//  Pascal made from it, variables, registers and evaluation stack, changes a variable, a register or
//  a stack word, sets what a step goes by and what the Profiler's routines are, and loads a compiler's listing. BP PASCAL sets the Pascal
//  breakpoints, which the breakpoint commands then manage as any other.
//
////////////////////////////////////////////////////////////////////////////////

class PascalHandlers : public IDebugCommandHandler
{
public:
    bool  TryExecute (DebugSession & session, const DebugCommand & command, Reply & reply) override;

    //  The parsed definition as an entry, with a segment's name and code
    //  looked up. False with outError for a place that no code has.
    static bool  TryMakeBreakpoint (DebugSession & session, const DebugCommand & definition, Breakpoint & outEntry, std::string & outError);

    static bool  TryValidateCondition (DebugSession & session, const Expression & condition, Reply & reply);

    static void  SetBreakpoint     (DebugSession & session, const DebugCommand & command, Reply & reply);

    //  Makes a source line breakpoint a Pascal one when its file is a Pascal
    //  listing and not in the debug file.
    static void  TakeSourceLine    (DebugSession & session, DebugCommand & ioCommand);

    //  Loads the text of a compiler's listing, for PASCAL LISTING and SYM LOAD.
    static void  LoadListing       (DebugSession & session, const std::string & path, const std::string & text, Reply & reply);

private:
    using Tokens = std::vector<std::string>;

    static void                           Query            (DebugSession & session, const DebugCommand & command, Reply & reply);
    static void                           Write            (DebugSession & session, const DebugCommand & command, Reply & reply);
    static void                           SetStepUnit      (DebugSession & session, const Tokens & tokens, Reply & reply);
    static void                           SetProfile       (DebugSession & session, const Tokens & tokens, Reply & reply);
    static void                           LoadListing      (DebugSession & session, const std::string & arguments, Reply & reply);
    static std::string                    GetPath          (const std::string & arguments);
    static void                           ListListings     (DebugSession & session, Reply & reply);
    static void                           SetRegister      (DebugSession & session, const Tokens & tokens, Reply & reply);
    static void                           SetStackWord     (DebugSession & session, const Tokens & tokens, Reply & reply);
    static void                           SetVariable      (DebugSession & session, const std::string & arguments, Reply & reply);
    static void                           ListVariables    (DebugSession & session, const Tokens & tokens, Reply & reply);
    static std::optional<PascalRegister>  FindRegister     (const std::string & name);
    static bool                           TryFindProcedure (DebugSession & session, const Tokens & tokens, PascalData & ioData, std::shared_ptr<const PascalCodeSegment> & outCode, std::string & outError);
    static bool                           TryDecompile     (DebugSession & session, const Tokens & tokens, PascalData & ioData, std::string & outError);
    static bool                           TryListPCode     (DebugSession & session, const Tokens & tokens, PascalData & ioData, std::string & outError);
    static bool                           TryResolve       (DebugSession & session, PascalBreakSpec & ioSpec, std::string & outError);
    static bool                           TryParseNumber   (const std::string & text, int & outValue);
};
