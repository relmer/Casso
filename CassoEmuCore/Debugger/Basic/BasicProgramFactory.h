#pragma once

#include "Pch.h"

#include "Debugger/Basic/IBasicProgram.h"

class IDebugExpressionContext;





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

    //  True on a machine with banks beyond its 64K view while Applesoft
    //  BASIC is out of view: an Apple /// outside Apple II emulation, where
    //  an Applesoft program's pointers are other software's memory.
    static bool  IsBankedWithoutApplesoft (const IDebugExpressionContext & context);

    //  A command's short error for a reason from Create.
    static const char *  GetMissingLabel (const std::string & reason);

    //  A variable or array element as either dialect writes it, for a name
    //  given before the interpreter is known.
    static bool  TryParseReference (const std::string & text, BasicReference & reference);
};
