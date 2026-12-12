#pragma once

struct CWatchRow;





////////////////////////////////////////////////////////////////////////////////
//
//  CWatchTipText
//
//  The tip over a C variable in the source view: its type, name, and value,
//  then a line for each member, element, or pointer target one level under
//  it.
//
////////////////////////////////////////////////////////////////////////////////

class CWatchTipText
{
public:
    static std::string  Build (const std::vector<CWatchRow> & rows);

private:
    static constexpr const char  * kpszIndent = "    ";
};
