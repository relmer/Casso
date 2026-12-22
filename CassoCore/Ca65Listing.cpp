#include "Pch.h"

#include "Ca65Listing.h"
#include "AssemblerTypes.h"
#include "Ca65Token.h"
#include "Utils.h"





////////////////////////////////////////////////////////////////////////////////
//
//  Ca65Listing::Ca65Listing
//
////////////////////////////////////////////////////////////////////////////////

Ca65Listing::Ca65Listing (const AssemblerOptions & options, const Ca65SourceLines & lines, const Ca65Segments & segments) :
    m_options    (options),
    m_lines      (lines),
    m_segments   (segments),
    m_byteLimit  (options.ca65.listBytes),
    m_pageLength (options.ca65.pageLength)
{
}





////////////////////////////////////////////////////////////////////////////////
//
//  Ca65Listing::AddLine
//
////////////////////////////////////////////////////////////////////////////////

void Ca65Listing::AddLine (int line)
{
    const Ca65SourceLines::Line  & source = m_lines.Get (line);



    AddRow (source.file, source.text, source.depth);
}





////////////////////////////////////////////////////////////////////////////////
//
//  Ca65Listing::AddEndOfFile
//
////////////////////////////////////////////////////////////////////////////////

void Ca65Listing::AddEndOfFile (const std::string & file, int depth)
{
    AddRow (file, {}, depth);
}





////////////////////////////////////////////////////////////////////////////////
//
//  Ca65Listing::AddRow
//
////////////////////////////////////////////////////////////////////////////////

void Ca65Listing::AddRow (const std::string & file, const std::string & text, int depth)
{
    if (m_options.generateListing)
    {
        m_rows.emplace_back();
        m_rows.back().file  = file;
        m_rows.back().text  = text;
        m_rows.back().depth = depth;
        SetStart (m_rows.back());
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  Ca65Listing::SetStart
//
////////////////////////////////////////////////////////////////////////////////

void Ca65Listing::SetStart (Row & row) const
{
    row.segment    = m_segments.GetActiveIndex();
    row.start      = m_segments.GetLineStart();
    row.visibility = m_enabledCount > 0 ? 1 : 0;
    row.byteLimit  = m_byteLimit;
}





////////////////////////////////////////////////////////////////////////////////
//
//  Ca65Listing::BeginStatement
//
//  Makes the last row the current one. The rows between, such as the lines of
//  a macro definition, have the same program counter.
//
////////////////////////////////////////////////////////////////////////////////

void Ca65Listing::BeginStatement()
{
    int  last = (int) m_rows.size() - 1;
    int  row  = m_current == kNoRow ? last : m_current + 1;



    for (; row < last; row++)
    {
        SetStart (m_rows[(size_t) row]);
    }

    if (last != kNoRow)
    {
        m_current = last;
        SetStart (m_rows[(size_t) last]);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  Ca65Listing::AddExpandedLine
//
//  The short form of the listing has no row for a line without bytes. When the
//  next line starts it is known whether this one has any. The line that uses
//  the macro is always listed, and so is a .segment line.
//
////////////////////////////////////////////////////////////////////////////////

bool Ca65Listing::AddExpandedLine (std::span<const Ca65Token> tokens, int depth, Expansion expansion, bool isFirstLine)
{
    constexpr Byte  kAlwaysVisible = 2;
    bool            isMacro        = expansion == Expansion::Macro;
    bool          & isLineStart    = isMacro ? m_isMacroLineStart : m_isListLineStart;
    bool            isAdded        = m_options.ca65.expandMacros > 0 && !m_rows.empty() && m_current != kNoRow && isLineStart;
    bool            isSegment      = tokens.front().Is (Ca65Keyword::Segment);



    if (isAdded)
    {
        if (!m_rows.back().hasFragments && m_options.ca65.expandMacros == 1 && !(isMacro && isFirstLine))
        {
            m_rows[(size_t) m_current].visibility--;
        }

        if (isSegment && !isMacro)
        {
            m_rows[(size_t) m_current].visibility = kAlwaysVisible;
        }

        AddRow ({}, FormatTokens (tokens, depth), 0);
        BeginStatement();

        if (isSegment && isMacro)
        {
            m_rows[(size_t) m_current].visibility = kAlwaysVisible;
        }

        isLineStart = false;
    }

    if (tokens.front().Is (Ca65TokenKind::EndOfLine))
    {
        isLineStart = true;
    }

    return isAdded;
}





////////////////////////////////////////////////////////////////////////////////
//
//  Ca65Listing::FormatTokens
//
//  One line of an expansion, made from its tokens as ca65 makes it: a number
//  is in decimal, and a string has no quotes. A > is added for each expansion
//  in progress.
//
////////////////////////////////////////////////////////////////////////////////

std::string Ca65Listing::FormatTokens (std::span<const Ca65Token> tokens, int depth)
{
    std::string  text = std::string ((size_t) depth, '>') + " ";



    for (const Ca65Token & token : tokens)
    {
        if (token.hasSpaceBefore)
        {
            text += ' ';
        }

        if (token.Is (Ca65TokenKind::EndOfLine))
        {
            break;
        }

        text += FormatToken (token);
    }

    return text;
}





////////////////////////////////////////////////////////////////////////////////
//
//  Ca65Listing::FormatToken
//
//  ca65 has no text for the operators &&, || and !.
//
////////////////////////////////////////////////////////////////////////////////

std::string Ca65Listing::FormatToken (const Ca65Token & token)
{
    bool         isLiteral = token.Is (Ca65TokenKind::String) || token.Is (Ca65TokenKind::Character) ||
                             token.Is (Ca65TokenKind::Identifier) || token.Is (Ca65TokenKind::MacroParameter);
    bool         isKeyword = !isLiteral && token.text.size() > 1 && token.text[0] == '.';
    std::string  text      = isKeyword ? Utils::ToUpperCase (token.text) : token.text;



    switch (token.kind)
    {
        case Ca65TokenKind::Integer:           text = std::format ("{}", token.value); break;
        case Ca65TokenKind::UnnamedReference:  text = ":++";                           break;
        case Ca65TokenKind::Assign:            text = ":=";                            break;
        case Ca65TokenKind::Scope:             text = "::";                            break;
        case Ca65TokenKind::ProgramCounter:    text = "$";                             break;
        case Ca65TokenKind::NotEqual:          text = "<>";                            break;
        case Ca65TokenKind::LessEqual:         text = "<=";                            break;
        case Ca65TokenKind::GreaterEqual:      text = ">=";                            break;
        case Ca65TokenKind::ShiftLeft:         text = isKeyword ? text : "<<";         break;
        case Ca65TokenKind::ShiftRight:        text = isKeyword ? text : ">>";         break;
        case Ca65TokenKind::BoolAnd:
        case Ca65TokenKind::BoolOr:
        case Ca65TokenKind::BoolNot:           text = isKeyword ? text : "";           break;
        default:                                                                       break;
    }

    return text;
}





////////////////////////////////////////////////////////////////////////////////
//
//  Ca65Listing::AddFragment
//
////////////////////////////////////////////////////////////////////////////////

int Ca65Listing::AddFragment()
{
    if (m_current != kNoRow)
    {
        m_rows[(size_t) m_current].hasFragments = true;
    }

    return m_current;
}





////////////////////////////////////////////////////////////////////////////////
//
//  Ca65Listing::AddCells
//
////////////////////////////////////////////////////////////////////////////////

void Ca65Listing::AddCells (int row, uint32_t order, const std::string & cells)
{
    if (row != kNoRow)
    {
        m_rows[(size_t) row].cells.push_back ({ order, cells });
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  Ca65Listing::Enable
//
//  The line that turns the listing on is listed.
//
////////////////////////////////////////////////////////////////////////////////

void Ca65Listing::Enable()
{
    if (m_enabledCount == 0 && m_current != kNoRow)
    {
        m_rows[(size_t) m_current].visibility = 1;
    }

    m_enabledCount++;
}





////////////////////////////////////////////////////////////////////////////////
//
//  Ca65Listing::TryDisable
//
//  ca65 counts only when it writes a listing.
//
////////////////////////////////////////////////////////////////////////////////

bool Ca65Listing::TryDisable()
{
    bool  isValid = m_enabledCount > 0;



    if (isValid && m_options.generateListing)
    {
        m_enabledCount--;
    }

    return isValid;
}





////////////////////////////////////////////////////////////////////////////////
//
//  Ca65Listing::Format
//
////////////////////////////////////////////////////////////////////////////////

std::vector<std::string> Ca65Listing::Format() const
{
    Output  output;
    size_t  index  = 0;



    AddHeader (output, {});

    for (index = 0; index < m_rows.size(); index++)
    {
        if (m_rows[index].visibility != 0)
        {
            FormatLine (output, m_rows[index], index + 1 == m_rows.size());
        }
    }

    if (m_options.ca65.listsSegments)
    {
        AddSummary (output);
    }

    return output.rows;
}





////////////////////////////////////////////////////////////////////////////////
//
//  Ca65Listing::AddHeader
//
//  A macro package inside Casso has the file name ca65 has for it.
//
////////////////////////////////////////////////////////////////////////////////

void Ca65Listing::AddHeader (Output & output, const std::string & file) const
{
    const std::string  & source  = m_options.ca65.sourceName;
    std::string          current = file.empty() ? source : Ca65SourceLines::GetFileName (file);
    size_t               start   = output.rows.size();



    output.rows.push_back ("CassoCli ca65");
    output.rows.push_back ("Main file   : " + source);
    output.rows.push_back ("Current file: " + current);
    output.rows.push_back ({});

    output.pageRows = output.rows.size() - start;
}





////////////////////////////////////////////////////////////////////////////////
//
//  Ca65Listing::AddSummary
//
//  The number and name of each segment that has bytes.
//
////////////////////////////////////////////////////////////////////////////////

void Ca65Listing::AddSummary (Output & output) const
{
    int  index = 0;



    output.rows.push_back ({});
    output.rows.push_back ("Segment summary");
    output.rows.push_back ({});

    for (index = 0; index < m_segments.GetCount(); index++)
    {
        if (!m_segments.Get (index).fragments.empty())
        {
            output.rows.push_back (std::format ("Segment: {:02X} = {}", Ca65Segments::GetSection (index), m_segments.Get (index).name));
        }
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  Ca65Listing::JoinCells
//
//  The bytes in the order they were assembled. They may be in more than one
//  segment.
//
////////////////////////////////////////////////////////////////////////////////

std::string Ca65Listing::JoinCells (const Row & row)
{
    std::vector<Cells>  sorted = row.cells;
    std::string         joined;



    std::ranges::sort (sorted);

    for (const Cells & cells : sorted)
    {
        joined += cells.second;
    }

    return joined;
}





////////////////////////////////////////////////////////////////////////////////
//
//  Ca65Listing::FormatLine
//
//  The source text is on the first row. The bytes that do not fit there are
//  on the rows after it.
//
////////////////////////////////////////////////////////////////////////////////

void Ca65Listing::FormatLine (Output & output, const Row & row, bool isLast) const
{
    constexpr size_t  kRowSize = kBytesPerRow * kCellSize;
    std::string       cells    = JoinCells (row);
    std::string_view  listed   = cells;
    size_t            at       = 0;



    if (row.byteLimit != 0)
    {
        listed = listed.substr (0, row.byteLimit * kCellSize);
    }

    Print (output, row, FormatPrefix (row, 0, listed.substr (0, kRowSize)) + row.text, isLast);

    for (at = kRowSize; at < listed.size(); at += kRowSize)
    {
        Print (output, row, FormatPrefix (row, (uint32_t) (at / kCellSize), listed.substr (at, kRowSize)), isLast);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  Ca65Listing::Print
//
//  Starts a new page when this one is full and another row follows.
//
////////////////////////////////////////////////////////////////////////////////

void Ca65Listing::Print (Output & output, const Row & row, const std::string & text, bool isLast) const
{
    size_t  header = 0;



    output.rows.push_back (text);
    output.pageRows++;

    if (m_pageLength != 0 && output.pageRows >= m_pageLength && !isLast)
    {
        header = output.rows.size();
        AddHeader (output, row.file);
        output.rows[header].insert (0, 1, '\f');
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  Ca65Listing::FormatPrefix
//
//  With -S, the number of the segment is before the program counter.
//
////////////////////////////////////////////////////////////////////////////////

std::string Ca65Listing::FormatPrefix (const Row & row, uint32_t offset, std::string_view cells) const
{
    constexpr size_t  kBytesWidth   = kBytesPerRow * (kCellSize + 1) + 1;
    constexpr int     kMaxDepth     = 9;
    std::string       segment;
    std::string       bytes;
    std::string       depth         = row.depth <= kMaxDepth ? std::format ("{}", row.depth) : "+";
    size_t            at            = 0;



    if (m_options.ca65.listsSegments)
    {
        segment = row.start.isRelocatable ? std::format ("{:02X}.", Ca65Segments::GetSection (row.segment)) : "   ";
    }

    for (at = 0; at < cells.size(); at += kCellSize)
    {
        bytes += cells.substr (at, kCellSize);
        bytes += ' ';
    }

    bytes.resize (kBytesWidth, ' ');

    return std::format ("{}{:06X}{} {}  {}", segment, row.start.address + offset, row.start.isRelocatable ? 'r' : ' ', depth, bytes);
}
