#pragma once

#include "Pch.h"

#include "Debugger/AppleWinArguments.h"
#include "Debugger/DebugCommand.h"





////////////////////////////////////////////////////////////////////////////////
//
//  AppleWinRunParser
//
//  The arguments of the commands that run and change the CPU: go, trace
//  and step, registers, flags, the engine commands, the step filter, the
//  call stack and the history.
//
////////////////////////////////////////////////////////////////////////////////

class AppleWinRunParser
{
public:
    using Tokens = AppleWinArguments::Tokens;

    static bool  TryParseRunArguments      (const AppleWinArguments & args, DebugCommand & command, std::string & error);
    static bool  TryParseFlagArguments     (const AppleWinArguments & args, DebugCommand & command, std::string & error);
    static bool  TryParseEngineArguments   (const AppleWinArguments & args, DebugCommand & command, std::string & error);

private:
    static bool  TryParseRegisterArguments (const AppleWinArguments & args, DebugCommand & command, std::string & error);
    static bool  TryParseSkipArguments     (const AppleWinArguments & args, DebugCommand & command, std::string & error);
    static bool  TryParseSkipRange         (const std::string & text, const IDebugExpressionContext & context, DebugCommand & command, std::string & error);
    static bool  TryParseCallsArguments    (const AppleWinArguments & args, DebugCommand & command, std::string & error);
    static bool  TryParseHistoryArguments  (const AppleWinArguments & args, DebugCommand & command, std::string & error);
    static bool  TryParseWindowArguments   (const AppleWinArguments & args, DebugCommand & command, NumberSyntax syntax, std::string & error);
    static bool  TryParseSaveFilter        (DebugCommand & command, NumberSyntax syntax, std::string & error);
    static bool  TryParseSaveSpan          (DebugCommand & command, const IDebugExpressionContext & context, std::string & error);
    static bool  TryParseSaveOptions       (DebugCommand & command, const IDebugExpressionContext & context, bool & outIsRange, std::string & error);
    static bool  TryParseSaveSkip          (const std::string & list, const IDebugExpressionContext & context, TraceSkip & skip, bool & outIsFileName, std::string & error);
    static bool  TryParseMarkArguments     (const AppleWinArguments & args, DebugCommand & command, NumberSyntax syntax, std::string & error);
    static bool  TryParseFindOptions       (DebugCommand & command, const IDebugExpressionContext & context, std::string & error);

    static std::string  TakeWord     (std::string & text);
    static std::string  GetLastWord  (const std::string & text, std::string & outBefore);
};
