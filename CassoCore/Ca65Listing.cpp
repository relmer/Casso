#include "Pch.h"

#include "Ca65Context.h"
#include "Ca65Listing.h"





////////////////////////////////////////////////////////////////////////////////
//
//  Ca65Listing::Ca65Listing
//
////////////////////////////////////////////////////////////////////////////////

Ca65Listing::Ca65Listing (const Ca65Context & context) :
    m_context (context)
{
}





////////////////////////////////////////////////////////////////////////////////
//
//  Ca65Listing::AddBytes
//
////////////////////////////////////////////////////////////////////////////////

void Ca65Listing::AddBytes (int line, std::span<const Byte> bytes)
{
    std::string  & cells = m_cells[line];



    for (Byte value : bytes)
    {
        cells += std::format ("{:02X}", value);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  Ca65Listing::AddUnknown
//
////////////////////////////////////////////////////////////////////////////////

void Ca65Listing::AddUnknown (int line, uint32_t count, bool isReserved)
{
    std::string  & cells = m_cells[line];
    uint32_t       i     = 0;



    for (i = 0; i < count; i++)
    {
        cells += isReserved ? "xx" : "rr";
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  Ca65Listing::Format
//
//  ca65 ends each file with one more row, which has no text. Here it has the
//  program counter of the row before it. A macro package is listed as the
//  file it is in ca65.
//
////////////////////////////////////////////////////////////////////////////////

std::vector<std::string> Ca65Listing::Format() const
{
    std::vector<LineStart>     starts = GetStarts();
    std::vector<std::string>   rows;
    LineStart                  last;
    int                        count  = m_context.lines.GetCount();
    int                        depth  = 0;
    int                        index  = 0;



    AddHeader (rows);

    for (index = 0; index < count; index++)
    {
        const Ca65SourceLines::Line  & line = m_context.lines.Get (index);

        for (; depth > line.depth; depth--)
        {
            rows.push_back (FormatRow (last, 0, depth, {}, {}));
        }

        depth = line.depth;
        last  = starts[(size_t) index];

        AddLine (rows, index, last);
    }

    for (; depth > 0; depth--)
    {
        rows.push_back (FormatRow (last, 0, depth, {}, {}));
    }

    return rows;
}





////////////////////////////////////////////////////////////////////////////////
//
//  Ca65Listing::AddHeader
//
////////////////////////////////////////////////////////////////////////////////

void Ca65Listing::AddHeader (std::vector<std::string> & rows) const
{
    const std::string  & source = m_context.options.ca65.sourceName;



    rows.push_back ("CassoCli ca65");
    rows.push_back ("Main file   : " + source);
    rows.push_back ("Current file: " + source);
    rows.push_back ({});
}





////////////////////////////////////////////////////////////////////////////////
//
//  Ca65Listing::GetStarts
//
//  The program counter of each line. A line that is not a statement, such as
//  one inside a macro definition or a skipped .if block, has the program
//  counter of the next statement.
//
////////////////////////////////////////////////////////////////////////////////

std::vector<Ca65Listing::LineStart> Ca65Listing::GetStarts() const
{
    const std::map<int, LineStart>            & known  = m_context.segments.GetLineStarts();
    std::map<int, LineStart>::const_iterator    found  = known.end();
    std::vector<LineStart>                      starts ((size_t) m_context.lines.GetCount());
    LineStart                                   next   = m_context.segments.GetLineStart();
    int                                         index  = 0;



    for (index = (int) starts.size() - 1; index >= 0; index--)
    {
        found = known.find (index);

        if (found != known.end())
        {
            next = found->second;
        }

        starts[(size_t) index] = next;
    }

    return starts;
}





////////////////////////////////////////////////////////////////////////////////
//
//  Ca65Listing::AddLine
//
//  The source text is on the first row. The bytes that do not fit there are
//  on the rows after it.
//
////////////////////////////////////////////////////////////////////////////////

void Ca65Listing::AddLine (std::vector<std::string> & rows, int index, const LineStart & start) const
{
    const Ca65SourceLines::Line                 & line    = m_context.lines.Get (index);
    std::map<int, std::string>::const_iterator    found   = m_cells.find (index);
    std::string_view                              cells;
    size_t                                        rowSize = kBytesPerRow * kCellSize;
    size_t                                        at      = 0;



    if (found != m_cells.end())
    {
        cells = std::string_view (found->second).substr (0, kMaxBytes * kCellSize);
    }

    rows.push_back (FormatRow (start, 0, line.depth, cells.substr (0, rowSize), line.text));

    for (at = rowSize; at < cells.size(); at += rowSize)
    {
        rows.push_back (FormatRow (start, (uint32_t) (at / kCellSize), line.depth, cells.substr (at, rowSize), {}));
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  Ca65Listing::FormatRow
//
////////////////////////////////////////////////////////////////////////////////

std::string Ca65Listing::FormatRow (
    const LineStart   & start,
    uint32_t            offset,
    int                 depth,
    std::string_view    cells,
    const std::string & text)
{
    static constexpr size_t  kBytesWidth = kBytesPerRow * (kCellSize + 1) + 1;
    std::string              bytes;
    size_t                   at          = 0;



    for (at = 0; at < cells.size(); at += kCellSize)
    {
        bytes += cells.substr (at, kCellSize);
        bytes += ' ';
    }

    bytes.resize (kBytesWidth, ' ');

    return std::format ("{:06X}{} {}  {}{}", start.address + offset, start.isRelocatable ? 'r' : ' ', depth, bytes, text);
}
