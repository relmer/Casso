#include "Pch.h"

#include "Ca65Dialect.h"
#include "As65Dialect.h"
#include "Ca65Layout.h"
#include "Ca65Session.h"





////////////////////////////////////////////////////////////////////////////////
//
//  Ca65Dialect::GetDefaultOrigin
//
////////////////////////////////////////////////////////////////////////////////

Word Ca65Dialect::GetDefaultOrigin() const
{
    return (Word) Ca65Layout::kDefaultStart;
}





////////////////////////////////////////////////////////////////////////////////
//
//  Ca65Dialect::ParseLine
//
//  AS65 writes labels, comments, and dotted directives the same way.
//
////////////////////////////////////////////////////////////////////////////////

ParsedLine Ca65Dialect::ParseLine (const std::string & line, int lineNumber) const
{
    return As65Dialect().ParseLine (line, lineNumber);
}





////////////////////////////////////////////////////////////////////////////////
//
//  Ca65Dialect::TryAssemble
//
////////////////////////////////////////////////////////////////////////////////

std::optional<AssemblyResult> Ca65Dialect::TryAssemble (
    const std::string            & source,
    const InstructionSetProvider & instructionSets,
    const AssemblerOptions       & options) const
{
    Ca65Session  session (instructionSets, options);



    return session.Run (source);
}
