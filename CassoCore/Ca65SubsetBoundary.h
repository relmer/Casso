#pragma once





////////////////////////////////////////////////////////////////////////////////
//
//  Ca65Construct
//
//  The ca65 constructs Casso recognizes and does not support.
//
////////////////////////////////////////////////////////////////////////////////

enum class Ca65Construct
{
    ImportedSymbol,
    LinkerSegment,
    LinkerTable,
    ForcedImport,
    BankNumber,
    Processor,
    RegisterWidth,
    MacroPackage,
};





////////////////////////////////////////////////////////////////////////////////
//
//  Ca65BoundaryRow
//
////////////////////////////////////////////////////////////////////////////////

struct Ca65BoundaryRow
{
    Ca65Construct    construct;
    const char     * spelling;      // what the source writes, for the documentation
    const char     * description;
    const char     * githubIssue;   // null where no issue tracks the gap
    const char     * advice;
};





////////////////////////////////////////////////////////////////////////////////
//
//  Ca65SubsetBoundary
//
//  Where ca65 support ends. Every refusal is composed from these rows, and a
//  test compares docs/Assembler.md with them.
//
////////////////////////////////////////////////////////////////////////////////

class Ca65SubsetBoundary
{
public:
    static std::span<const Ca65BoundaryRow>    GetRows        ();
    static const Ca65BoundaryRow             & GetRow         (Ca65Construct construct);
    static std::string                         ComposeRefusal (const Ca65BoundaryRow & row, const std::string & subject);
};
