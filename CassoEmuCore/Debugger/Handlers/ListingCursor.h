#pragma once

class DebugSession;
struct DebugCommand;
struct DisassemblyData;





////////////////////////////////////////////////////////////////////////////////
//
//  ListingCursor
//
//  Where a disassembly command lists from: the address and bank typed, or
//  the end of the last listing when the command has no address. A listing of
//  a bank stops at the end of the bank, and the next one continues in the
//  current view.
//
//  Call Begin, then make the lines, then call End.
//
////////////////////////////////////////////////////////////////////////////////

class ListingCursor
{
public:
    //  Selects the bank for a listing that continues in one, sets the
    //  listing's bank and returns its first address.
    Word  Begin   (DebugSession & session, const DebugCommand & command, DisassemblyData & data);

    //  The last address the listing can have a line at.
    Word  GetLast () const { return m_last; }

    //  Stores the address after the last line and returns the target to the
    //  current view.
    void  End     (DebugSession & session, Word next);

private:
    static constexpr Word  kLastAddress = 0xFFFF;

    std::string  m_space;                      // the bank word, or empty for the current view
    Word         m_address    = 0;
    Word         m_last       = kLastAddress;
    bool         m_isSelected = false;
};
