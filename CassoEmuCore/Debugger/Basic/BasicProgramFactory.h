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
    static std::unique_ptr<IBasicProgram>  Create (const IDebugExpressionContext & context, std::string & reason);
};
