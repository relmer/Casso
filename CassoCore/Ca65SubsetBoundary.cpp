#include "Pch.h"

#include "Ca65SubsetBoundary.h"
#include "SubsetBoundary.h"



static constexpr Ca65BoundaryRow  s_kCa65Boundary[] =
{
    {
        Ca65Construct::ImportedSymbol,
        ".import",
        "a symbol defined in another module",
        "112",
        "Define the symbol in this source, or include the file that defines it.",
    },

    {
        Ca65Construct::LinkerSegment,
        ".segment",
        "a segment other than CODE, RODATA, DATA, BSS, and ZEROPAGE",
        "112",
        "Its address comes from a linker configuration. Use one of those segments instead.",
    },

    {
        Ca65Construct::LinkerTable,
        ".condes",
        "a table of constructors, destructors, or interruptors",
        "112",
        "The linker builds these tables. Write the table in the source instead.",
    },

    {
        Ca65Construct::ForcedImport,
        ".forceimport",
        "a forced import from a library",
        "112",
        "Include the file that defines the symbol instead.",
    },

    {
        Ca65Construct::BankNumber,
        ".bank",
        "a bank number from a linker configuration",
        "112",
        "Define the bank number as a constant instead.",
    },

    {
        Ca65Construct::Processor,
        ".setcpu",
        "a processor other than the 6502, 65SC02, and 65C02",
        nullptr,
        "Casso does not emulate it.",
    },

    {
        Ca65Construct::RegisterWidth,
        ".a16",
        "a 65816 register width",
        nullptr,
        "Casso does not emulate the 65816.",
    },

    {
        Ca65Construct::MacroPackage,
        ".macpack",
        "a macro package other than generic, longbranch, apple2, and cpu",
        nullptr,
        "Include a file that defines the macros instead.",
    },
};





////////////////////////////////////////////////////////////////////////////////
//
//  Ca65SubsetBoundary::GetRows
//
////////////////////////////////////////////////////////////////////////////////

std::span<const Ca65BoundaryRow> Ca65SubsetBoundary::GetRows()
{
    return s_kCa65Boundary;
}





////////////////////////////////////////////////////////////////////////////////
//
//  Ca65SubsetBoundary::GetRow
//
////////////////////////////////////////////////////////////////////////////////

const Ca65BoundaryRow & Ca65SubsetBoundary::GetRow (Ca65Construct construct)
{
    const Ca65BoundaryRow  * found = &s_kCa65Boundary[0];



    for (const Ca65BoundaryRow & row : s_kCa65Boundary)
    {
        if (row.construct == construct)
        {
            found = &row;
            break;
        }
    }

    return *found;
}





////////////////////////////////////////////////////////////////////////////////
//
//  Ca65SubsetBoundary::ComposeRefusal
//
//  The wording is shared with every other dialect.
//
////////////////////////////////////////////////////////////////////////////////

std::string Ca65SubsetBoundary::ComposeRefusal (const Ca65BoundaryRow & row, const std::string & subject)
{
    SubsetBoundaryRow  shared = {};



    shared.token       = Directive::None;
    shared.spelling    = subject.c_str();
    shared.construct   = row.description;
    shared.trigger     = SubsetBoundaryTrigger::EveryOccurrence;
    shared.githubIssue = row.githubIssue;
    shared.workaround  = row.advice;

    return SubsetBoundary::ComposeRefusal (shared, ModuleLinkage::SelfContained);
}
