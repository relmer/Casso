#include "Pch.h"

#include "Debugger/Handlers/ListingCursor.h"

#include "Debugger/DebugSession.h"
#include "Debugger/IDebugTarget.h"
#include "Debugger/Reply.h"





////////////////////////////////////////////////////////////////////////////////
//
//  ListingCursor::Begin
//
//  The session selects the bank of an address typed, so only a listing that
//  continues in a bank selects it here. A bank the machine no longer has is
//  dropped, and the listing continues in the current view.
//
////////////////////////////////////////////////////////////////////////////////

Word ListingCursor::Begin (DebugSession & session, const DebugCommand & command, DisassemblyData & data)
{
    IDebugTarget                   & target = session.GetTarget();
    std::vector<DebugMemorySpace>    spaces;



    m_last       = kLastAddress;
    m_isSelected = false;

    if (command.hasA1)
    {
        m_address = command.a1;
        m_space   = session.GetMemorySpace();

        //  M6502 is the current view on a machine with a Z80, not a bank.
        m_space = (m_space == DebugMemorySpace::kpszM6502) ? std::string() : m_space;
    }
    else if (!m_space.empty())
    {
        m_isSelected = target.TrySelectMemorySpace (m_space);
        m_space      = m_isSelected ? m_space : std::string();
    }

    if (!m_space.empty())
    {
        target.GetMemorySpaces (spaces);
    }

    for (const DebugMemorySpace & space : spaces)
    {
        if (space.word == m_space && m_address >= space.first && m_address <= space.last)
        {
            m_last = space.last;
        }
    }

    data.space = m_space;
    return m_address;
}





////////////////////////////////////////////////////////////////////////////////
//
//  ListingCursor::End
//
//  An address before the first line is one past $FFFF.
//
////////////////////////////////////////////////////////////////////////////////

void ListingCursor::End (DebugSession & session, Word next)
{
    bool  isPastEnd = next > m_last || next < m_address;



    if (m_isSelected)
    {
        (void) session.GetTarget().TrySelectMemorySpace (std::string());
    }

    m_isSelected = false;
    m_address    = next;
    m_space      = isPastEnd ? std::string() : m_space;
}
