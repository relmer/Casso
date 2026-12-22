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
    int  statement = -1;    // the line of the statement, set where a symbol is defined or used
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
    };

    int           Add      (const Line & line);
    const Line  & Get      (int index) const;
    int           GetCount () const { return (int) m_lines.size(); }

private:
    std::vector<Line>  m_lines;
};
