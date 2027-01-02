#pragma once





////////////////////////////////////////////////////////////////////////////////
//
//  Cc65Notice
//
//  The notice text for a cc65 debug file that has C symbols. It is the last
//  line of the console and MCP replies to a load, and the text of the debugger
//  window's infobar.
//
////////////////////////////////////////////////////////////////////////////////

class Cc65Notice
{
public:
    static std::string  GetText (std::string_view fileName);
};
