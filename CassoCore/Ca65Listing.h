#pragma once

#include "Ca65Segments.h"





struct Ca65Context;





////////////////////////////////////////////////////////////////////////////////
//
//  Ca65Listing
//
//  The listing of an assembly to an object file, in ca65's layout: the program
//  counter, the depth of the file, the bytes, and the source line. A program
//  counter that is an offset in a segment has an "r" after it. A byte the
//  linker sets is "rr", and a reserved byte with no value is "xx".
//
////////////////////////////////////////////////////////////////////////////////

class Ca65Listing
{
public:
    explicit Ca65Listing (const Ca65Context & context);

    //  What a source line assembled to, in the order it was assembled.
    void  AddBytes   (int line, std::span<const Byte> bytes);
    void  AddUnknown (int line, uint32_t count, bool isReserved);

    std::vector<std::string>  Format() const;

private:
    static constexpr size_t    kBytesPerRow = 4;
    static constexpr size_t    kMaxBytes    = 12;       // ca65 lists this many for a line
    static constexpr size_t    kCellSize    = 2;        // characters for a byte

    using LineStart = Ca65Segments::LineStart;

    std::vector<LineStart>  GetStarts () const;
    void                    AddLine   (std::vector<std::string> & rows, int index, const LineStart & start) const;
    void                    AddHeader (std::vector<std::string> & rows) const;

    static std::string  FormatRow (const LineStart & start, uint32_t offset, int depth, std::string_view cells, const std::string & text);

    const Ca65Context           & m_context;
    std::map<int, std::string>    m_cells;      // by line: two characters for each byte
};
