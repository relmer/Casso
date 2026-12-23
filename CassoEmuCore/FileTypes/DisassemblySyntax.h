#pragma once

#include "Pch.h"

#include "Dialect.h"





////////////////////////////////////////////////////////////////////////////////
//
//  DisassemblySyntax
//
//  How SourceDisassembler writes a line for one assembler. A new assembler is
//  a new row in DisassemblySyntax.cpp.
//
////////////////////////////////////////////////////////////////////////////////

struct DisassemblySyntax
{
    DialectId     dialect;
    const char  * assembleCommand;             // the `CassoCli` command and options that assemble a 6502 program
    const char  * assembleCommandCmos;         // and a 65C02 program
    const char  * assembleCommandLarge;        // and a program of more than `maxCommandBytes`
    size_t        maxCommandBytes;
    const char  * commentLine;                 // starts a line that is only a comment
    const char  * originDirective;
    const char  * byteDirective;
    const char  * wordDirective;
    const char  * equateOperator;
    const char  * nmosDirective;               // the first line of a 6502 program, or empty
    const char  * undocumentedDirective;       // and of one with undocumented instructions
    const char  * cmosDirective;               // and of a 65C02 program
    const char  * absolutePrefix;              // before an absolute operand in zero page, or empty
    const char  * labelSuffix;
    bool          isLabelOnOwnLine;            // otherwise it starts the line of what is at its address
    bool          hasAccumulatorOperand;       // `ASL A`, otherwise `ASL`
    size_t        textColumn;                  // where the instruction starts

    //  The command for a program of this many bytes.
    const char *                      GetAssembleCommand (size_t programBytes, bool isCmos) const;

    static const DisassemblySyntax &  Get                (DialectId dialect);
};
