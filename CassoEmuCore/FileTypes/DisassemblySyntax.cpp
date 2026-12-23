#include "Pch.h"

#include "FileTypes/DisassemblySyntax.h"





//  On the 65C02 as65 replaces a JMP with the shorter BRA when the destination
//  is close enough, so .noopt turns that off. Merlin selects the 65C02 with XC.
static constexpr DisassemblySyntax  s_kSyntaxes[] =
{
    {
        .dialect               = DialectId::As65,
        .assembleCommand       = "as65 <source>",
        .assembleCommandCmos   = "as65 <source> -x",
        .commentLine           = ";",
        .originDirective       = ".org",
        .byteDirective         = ".byte",
        .wordDirective         = ".word",
        .equateOperator        = "equ",
        .cmosDirective         = ".noopt",
        .labelSuffix           = ":",
        .isLabelOnOwnLine      = true,
        .hasAccumulatorOperand = true,
        .textColumn            = 8,
    },

    {
        .dialect               = DialectId::Merlin,
        .assembleCommand       = "merlin <source>",
        .assembleCommandCmos   = "merlin <source>",
        .commentLine           = "*",
        .originDirective       = "ORG",
        .byteDirective         = "DFB",
        .wordDirective         = "DA",
        .equateOperator        = "=",
        .cmosDirective         = "XC",
        .labelSuffix           = "",
        .isLabelOnOwnLine      = false,
        .hasAccumulatorOperand = false,
        .textColumn            = 9,
    },

    {
        .dialect               = DialectId::Ca65,
        .assembleCommand       = "cl65 <source>",
        .assembleCommandCmos   = "cl65 <source>",
        .commentLine           = ";",
        .originDirective       = ".org",
        .byteDirective         = ".byte",
        .wordDirective         = ".word",
        .equateOperator        = "=",
        .cmosDirective         = ".setcpu \"65C02\"",
        .labelSuffix           = ":",
        .isLabelOnOwnLine      = true,
        .hasAccumulatorOperand = true,
        .textColumn            = 8,
    },
};

static_assert (std::size (s_kSyntaxes) == (size_t) DialectId::Count, "s_kSyntaxes must have one row per DialectId");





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
