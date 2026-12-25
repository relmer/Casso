#pragma once





////////////////////////////////////////////////////////////////////////////////
//
//  Ca65Position
//
//  A place in the source: an index into Ca65SourceLines and a column that
//  starts at 1.
//
////////////////////////////////////////////////////////////////////////////////

struct Ca65Position
{
    int  line      = -1;
    int  column    = 0;
    int  lineSet   = -1;    // a set of lines in Ca65LineInfos, where a symbol is defined or used
};





////////////////////////////////////////////////////////////////////////////////
//
//  Ca65SourceLines
//
//  Every line the lexer has read, in reading order. A file that is included
//  twice is here twice, one entry for each reading.
//
////////////////////////////////////////////////////////////////////////////////

class Ca65SourceLines
{
public:
    struct Line
    {
        std::string  file;   // empty for the main source
        int          number    = 0;
        std::string  text;
        bool         isBuiltIn = false;   // from a macro package inside Casso
        int          depth     = 1;       // 1 for the main source, 2 for a file it includes
        int          fileIndex = 0;       // in the object file's list; each reading of a file is separate
    };

    int           Add      (const Line & line);
    const Line  & Get      (int index) const;
    int           GetCount () const { return (int) m_lines.size(); }

    //  A macro package inside Casso has the file name ca65 has for it.
    static std::string  GetFileName (const std::string & file);

    //  What the `file` of a line in a macro package starts with.
    static constexpr std::string_view  kPackagePrefix = ".macpack ";

private:
    std::vector<Line>  m_lines;
};
