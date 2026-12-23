#include "Pch.h"

#include "Ca65Context.h"
#include "AssemblerTypes.h"





////////////////////////////////////////////////////////////////////////////////
//
//  Ca65Context::Ca65Context
//
////////////////////////////////////////////////////////////////////////////////

Ca65Context::Ca65Context (const InstructionSetProvider & instructionSets, const AssemblerOptions & assemblerOptions) :
    options      (assemblerOptions),
    diagnostics  (lines, lineInfos, assemblerOptions.warningMode, assemblerOptions.ca65.warningLevel),
    processor    (instructionSets),
    lineInfos    (segments),
    listing      (assemblerOptions, lines, segments),
    symbols      (diagnostics, segments, lineInfos),
    analyzer     (segments, symbols, labels),
    hasDebugInfo (assemblerOptions.debugInfo),
    tokens       (diagnostics, lineInfos, assemblerOptions.ca65.maxExpandedTokens, assemblerOptions.ca65.maxExpansionSize)
{
    segments.SetRecorders (&lineInfos, &listing);

    for (size_t i = 0; i < characters.size(); i++)
    {
        characters[i] = (Byte) i;
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  Ca65Context::Define
//
////////////////////////////////////////////////////////////////////////////////

void Ca65Context::Define (
    Ca65Symbol            & symbol,
    const Ca65Expr::Ptr   & value,
    Ca65AddressSize         size,
    bool                    isLabel,
    bool                    isVariable,
    const Ca65Position    & position)
{
    Ca65SymbolTable::Definition  definition;



    definition.value       = value;
    definition.addressSize = size != Ca65AddressSize::Unknown ? size : analyzer.Analyze (*value).addressSize;
    definition.isLabel     = isLabel;
    definition.isVariable  = isVariable;
    definition.position    = position;

    symbols.TryDefine (symbol, definition);
}





////////////////////////////////////////////////////////////////////////////////
//
//  Ca65Context::Refuse
//
////////////////////////////////////////////////////////////////////////////////

void Ca65Context::Refuse (Ca65Construct construct, const std::string & subject)
{
    diagnostics.AddRefusal (tokens.Current().position, Ca65SubsetBoundary::GetRow (construct), subject);
}





////////////////////////////////////////////////////////////////////////////////
//
//  Ca65Context::AddAssertion
//
////////////////////////////////////////////////////////////////////////////////

void Ca65Context::AddAssertion (Assertion assertion)
{
    assertion.position.lineSet = lineInfos.GetActiveSet();

    assertions.push_back (std::move (assertion));
}
