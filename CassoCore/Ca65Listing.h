#pragma once

#include "Ca65Segments.h"





struct AssemblerOptions;
struct Ca65Token;
class  Ca65LineInfos;





////////////////////////////////////////////////////////////////////////////////
//
//  Ca65Listing
//
//  The listing of an assembly to an object file, in ca65's layout: the program
//  counter, the depth of the file, the bytes, and the source line. A program
//  counter that is an offset in a segment has an "r" after it. A byte the
//  linker sets is "rr", and a reserved byte with no value is "xx".
//
//  A row is added when a line is read. Its program counter is set when the
//  statement on it starts, and that row is then the current one, which the
//  bytes are listed on.
//
////////////////////////////////////////////////////////////////////////////////

class Ca65Listing
{
public:
    //  Where the tokens of an expanded line come from: a macro, or a list of
    //  tokens such as a .repeat block.
    enum class Expansion
    {
        Macro,
        TokenList,
    };

    static constexpr int32_t  kMinBytes      = 4;       // for .listbytes and --list-bytes
    static constexpr int32_t  kMaxBytes      = 255;
    static constexpr int32_t  kMinPageLength = 32;
    static constexpr int32_t  kMaxPageLength = 127;

    Ca65Listing (const AssemblerOptions & options, const Ca65SourceLines & lines, const Ca65Segments & segments);

    //  A line that was read, and the row ca65 has at the end of each file.
    void  AddLine         (int line);
    void  AddEndOfFile    (const std::string & file, int depth);

    //  Called for each token of an expansion. With -x, adds a row at the first
    //  token of a line. `tokens` are from that token to the end of the
    //  expansion. Returns true when the token starts a line.
    bool  AddExpandedLine (std::span<const Ca65Token> tokens, int depth, Expansion expansion, bool isFirstLine);
    void  EndMacro        () { m_isMacroLineStart = true; }

    void  BeginStatement  ();

    //  Called for each fragment. Returns the row it is on, or -1.
    int   AddFragment     ();
    void  AddCells        (int row, uint32_t order, const std::string & cells);

    //  .list on and .list off nest. False for an off that has no on.
    void  Enable          ();
    bool  TryDisable      ();
    void  SetByteLimit    (uint32_t limit)  { m_byteLimit = limit; }        // zero for no limit
    void  SetPageLength   (uint32_t length) { m_pageLength = length; }      // zero for one page

    std::vector<std::string>  Format() const;

private:
    static constexpr int     kNoRow       = -1;
    static constexpr size_t  kBytesPerRow = 4;
    static constexpr size_t  kCellSize    = 2;      // characters for a byte

    using LineStart = Ca65Segments::LineStart;
    using Cells     = std::pair<uint32_t, std::string>;

    struct Row
    {
        std::string         file;                   // empty for the main source
        std::string         text;
        int                 depth        = 0;
        Byte                visibility   = 1;       // the row is not printed when this is zero
        uint32_t            byteLimit    = 0;
        int                 segment      = 0;
        LineStart           start;
        bool                hasFragments = false;
        std::vector<Cells>  cells;                  // two characters for each byte, with the order of the fragment
    };

    //  The rows of the output, and how many are on the current page.
    struct Output
    {
        std::vector<std::string>  rows;
        size_t                    pageRows = 0;
    };

    void         AddRow       (const std::string & file, const std::string & text, int depth);
    void         SetStart     (Row & row) const;
    void         FormatLine   (Output & output, const Row & row, bool isLast) const;
    void         AddHeader    (Output & output, const std::string & file) const;
    void         AddSummary   (Output & output) const;
    void         Print        (Output & output, const Row & row, const std::string & text, bool isLast) const;
    std::string  FormatPrefix (const Row & row, uint32_t offset, std::string_view cells) const;

    static std::string  FormatTokens (std::span<const Ca65Token> tokens, int depth);
    static std::string  FormatToken  (const Ca65Token & token);
    static std::string  JoinCells    (const Row & row);

    const AssemblerOptions  & m_options;
    const Ca65SourceLines   & m_lines;
    const Ca65Segments      & m_segments;

    std::vector<Row>          m_rows;
    int                       m_current          = kNoRow;
    int                       m_enabledCount     = 1;
    uint32_t                  m_byteLimit        = 0;
    uint32_t                  m_pageLength       = 0;
    bool                      m_isMacroLineStart = true;
    bool                      m_isListLineStart  = true;
};
