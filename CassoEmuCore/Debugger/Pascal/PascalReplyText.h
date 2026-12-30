#pragma once

#include "Pch.h"

#include "Debugger/StepUnit.h"
#include "PCodeDisassembler.h"

struct BreakpointInfo;
struct PascalData;
struct PascalView;
struct PascalStopReport;
struct StopEvent;





////////////////////////////////////////////////////////////////////////////////
//
//  PascalReplyText
//
//  The console's text for the Pascal commands and stops, the same in every
//  output format.
//
////////////////////////////////////////////////////////////////////////////////

class PascalReplyText
{
public:
    using Lines = std::vector<std::string>;

    //  `DEMO.TEXT line 12, COUNT`, or `segment DEMO, procedure 3, offset 14`.
    static std::string   GetPlace         (const PascalStopReport & report);

    //  A stop that Pascal made: `Stopped at ...`, `Breakpoint #2: stopped at ...`.
    static std::string   DescribeStop     (const StopEvent & stop);

    //  What follows a stop's breakpoint or address.
    static std::string   DescribeResult   (const PascalStopReport & report);

    //  Apple's message for an execution error.
    static std::string   GetErrorText     (int number);

    static std::string   DescribeTarget   (const BreakpointInfo & breakpoint);
    static void          Format           (const PascalData & data, Lines & outLines);
    static void          FormatFrames     (const PascalView * view, Lines & outLines);
    static const char  * GetStepUnitText  (StepUnit unit);

    //  An instruction's bytes, and its operand with a jump's target as an
    //  offset in the procedure.
    static std::string   GetBytes         (const PCodeLine & line);
    static std::string   GetOperand       (const PCodeLine & line);

private:
    static void  FormatSummary    (const PascalData & data, Lines & outLines);
    static void  FormatSegments   (const PascalData & data, Lines & outLines);
    static void  FormatRegisters  (const PascalData & data, Lines & outLines);
    static void  FormatStack      (const PascalData & data, Lines & outLines);
    static void  FormatDecompiled (const PascalData & data, Lines & outLines);
    static void  FormatPCode      (const PascalData & data, Lines & outLines);
    static void  FormatVariables  (const PascalData & data, Lines & outLines);
};
