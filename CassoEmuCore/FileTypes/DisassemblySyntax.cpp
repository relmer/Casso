#include "Pch.h"

#include "FileTypes/DisassemblySyntax.h"





static constexpr size_t  s_kMemoryBytes  = 0x10000;

//  cl65 links with apple2-asm.cfg, whose program area is $0803 to $BFFF.
static constexpr size_t  s_kCl65MaxBytes = 0xC000 - 0x0803;



//  On the 65C02 as65 replaces a JMP with the shorter BRA when the destination
//  is close enough, so .noopt turns that off. Merlin selects the 65C02 with XC.
//  In ca65 the a: prefix selects the absolute form.
static constexpr DisassemblySyntax  s_kSyntaxes[] =
{
    {
        .dialect               = DialectId::As65,
        .assembleCommand       = "as65 <source>",
        .assembleCommandCmos   = "as65 <source> -x",
        .assembleCommandLarge  = "as65 <source>",
        .maxCommandBytes       = s_kMemoryBytes,
        .commentLine           = ";",
        .originDirective       = ".org",
        .byteDirective         = ".byte",
        .wordDirective         = ".word",
        .equateOperator        = "equ",
        .nmosDirective         = "",
        .undocumentedDirective = "",
        .cmosDirective         = ".noopt",
        .absolutePrefix        = "",
        .labelSuffix           = ":",
        .isLabelOnOwnLine      = true,
        .hasAccumulatorOperand = true,
        .textColumn            = 8,
    },

    {
        .dialect               = DialectId::Merlin,
        .assembleCommand       = "merlin <source>",
        .assembleCommandCmos   = "merlin <source>",
        .assembleCommandLarge  = "merlin <source>",
        .maxCommandBytes       = s_kMemoryBytes,
        .commentLine           = "*",
        .originDirective       = "ORG",
        .byteDirective         = "DFB",
        .wordDirective         = "DA",
        .equateOperator        = "=",
        .nmosDirective         = "",
        .undocumentedDirective = "",
        .cmosDirective         = "XC",
        .absolutePrefix        = "",
        .labelSuffix           = "",
        .isLabelOnOwnLine      = false,
        .hasAccumulatorOperand = false,
        .textColumn            = 9,
    },

    {
        .dialect               = DialectId::Ca65,
        .assembleCommand       = "cl65 <source>",
        .assembleCommandCmos   = "cl65 <source>",
        .assembleCommandLarge  = "cl65 <source> -t none --start-addr 0 -Wl \"-D,__STACKSTART__=0x10800\"",
        .maxCommandBytes       = s_kCl65MaxBytes,
        .commentLine           = ";",
        .originDirective       = ".org",
        .byteDirective         = ".byte",
        .wordDirective         = ".word",
        .equateOperator        = "=",
        .nmosDirective         = ".setcpu \"6502\"",
        .undocumentedDirective = ".setcpu \"6502X\"",
        .cmosDirective         = ".setcpu \"65C02\"",
        .absolutePrefix        = "a:",
        .labelSuffix           = ":",
        .isLabelOnOwnLine      = true,
        .hasAccumulatorOperand = true,
        .textColumn            = 8,
    },
};

static_assert (std::size (s_kSyntaxes) == (size_t) DialectId::Count, "s_kSyntaxes must have one row per DialectId");





////////////////////////////////////////////////////////////////////////////////
//
//  DisassemblySyntax::GetAssembleCommand
//
////////////////////////////////////////////////////////////////////////////////

const char * DisassemblySyntax::GetAssembleCommand (size_t programBytes, bool isCmos) const
{
    const char  * command = isCmos ? assembleCommandCmos : assembleCommand;



    return programBytes > maxCommandBytes ? assembleCommandLarge : command;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DisassemblySyntax::Get
//
////////////////////////////////////////////////////////////////////////////////

const DisassemblySyntax & DisassemblySyntax::Get (DialectId dialect)
{
    const DisassemblySyntax  * found = &s_kSyntaxes[0];



    for (const DisassemblySyntax & syntax : s_kSyntaxes)
    {
        if (syntax.dialect == dialect)
        {
            found = &syntax;
        }
    }

    return *found;
}
