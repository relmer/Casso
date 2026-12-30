#pragma once

#include "Pch.h"

#include "Debugger/Basic/BusinessBasicProgram.h"
#include "Debugger/Basic/IBasicProgram.h"

class DebugMemoryView;

class IDebugExpressionContext;
class IDebugTarget;





////////////////////////////////////////////////////////////////////////////////
//
//  BasicProgramFactory
//
//  The program of the BASIC interpreter in memory, read through the
//  context's peeks, or none with the reason: no interpreter, or a release
//  the debugger does not recognize.
//
////////////////////////////////////////////////////////////////////////////////

class BasicProgramFactory
{
public:
    static constexpr const char * kUnsupportedRelease = "No Business BASIC release the debugger supports is in memory.";

    static std::unique_ptr<IBasicProgram>  Create (const IDebugExpressionContext & context, std::string & reason);

    //  The Business BASIC program of a machine IsBusinessBasicMachine is
    //  true for; null when no release the debugger supports is in memory.
    static std::unique_ptr<BusinessBasicProgram>  CreateBusinessBasic (const IDebugExpressionContext & context);

    //  The same over a machine's memory, for the emulator window, which has
    //  no debug session. The program has a reference to the view.
    static std::unique_ptr<BusinessBasicProgram>  CreateBusinessBasic (const DebugMemoryView & view);

    //  True on a machine with banks beyond its 64K view that is not in
    //  Apple II emulation: an Apple /// as an Apple ///, whose BASIC is
    //  Business BASIC and where an Applesoft program's pointers are other
    //  software's memory. In Apple II emulation the machine's BASIC is the
    //  Apple II's.
    static bool  IsBusinessBasicMachine (const IDebugExpressionContext & context);

    static constexpr const char * kNoApplesoft = "Applesoft BASIC is not in memory: the $D000 bank has other code.";

    //  True when Applesoft BASIC is in view at $D000 or in the machine's
    //  ROM. False on a machine whose BASIC is Integer BASIC.
    static bool  HasApplesoft (const IDebugExpressionContext & context, const IDebugTarget & target);

    //  A command's short error for a reason from Create.
    static const char *  GetMissingLabel (const std::string & reason);

    //  A variable or array element as either dialect writes it, for a name
    //  given before the interpreter is known.
    static bool  TryParseReference (const std::string & text, BasicReference & reference);

private:
    static std::function<Byte (Word)>  MakePeek (const IDebugExpressionContext & context);

    static std::unique_ptr<BusinessBasicProgram>  CreateIfPresent (BusinessBasicProgram::PeekView view, BusinessBasicProgram::PeekBank bank);
};
