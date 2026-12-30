#include "Pch.h"

#include "Debugger/Pascal/PascalMachine.h"
#include "Debugger/Pascal/IPascalMemory.h"
#include "Debugger/Pascal/PascalInterpreterSearch.h"





////////////////////////////////////////////////////////////////////////////////
//
//  PascalRegisters::Get
//
////////////////////////////////////////////////////////////////////////////////

Word PascalRegisters::Get (PascalRegister which) const
{
    switch (which)
    {
        case PascalRegister::Ipc:  return ipc;
        case PascalRegister::Sp:   return sp;
        case PascalRegister::Mp:   return mp;
        case PascalRegister::Base: return base;
        case PascalRegister::Seg:  return seg;
        case PascalRegister::Jtab: return jtab;
        case PascalRegister::Np:   return np;
        case PascalRegister::Kp:   return kp;
        default:                   return 0;
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  PascalMachine::GetName
//
////////////////////////////////////////////////////////////////////////////////

const char * PascalMachine::GetName (PascalRegister which)
{
    switch (which)
    {
        case PascalRegister::Ipc:  return "IPC";
        case PascalRegister::Sp:   return "SP";
        case PascalRegister::Mp:   return "MP";
        case PascalRegister::Base: return "BASE";
        case PascalRegister::Seg:  return "SEG";
        case PascalRegister::Jtab: return "JTAB";
        case PascalRegister::Np:   return "NP";
        case PascalRegister::Kp:   return "KP";
        default:                   return "";
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  PascalMachine::GetZeroPage
//
////////////////////////////////////////////////////////////////////////////////

Byte PascalMachine::GetZeroPage (PascalRegister which) const
{
    switch (which)
    {
        case PascalRegister::Ipc:  return m_info->ipc;
        case PascalRegister::Mp:   return m_info->mp;
        case PascalRegister::Base: return m_info->base;
        case PascalRegister::Seg:  return m_info->seg;
        case PascalRegister::Jtab: return m_info->jtab;
        case PascalRegister::Np:   return m_info->np;
        case PascalRegister::Kp:   return m_info->kp;
        default:                   return 0;
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  PascalMachine::IsInterpreterThere
//
//  Whether the interpreter found before is the one in memory. With ROM over
//  its loader that can't be read, and the answer is yes.
//
////////////////////////////////////////////////////////////////////////////////

bool PascalMachine::IsInterpreterThere() const
{
    Byte  opcode = 0;
    Byte  ipc    = 0;



    if (m_memory.IsRom (m_info->loader))
    {
        return true;
    }

    if (m_row != nullptr)
    {
        return PascalInterpreterTable::Matches (*m_row, m_memory);
    }

    return m_memory.TryPeekData (m_info->fetch, opcode) &&
           m_memory.TryPeekData ((Word) (m_info->fetch + 1), ipc) &&
           opcode == 0xB1 && ipc == m_info->ipc;
}





////////////////////////////////////////////////////////////////////////////////
//
//  PascalMachine::Update
//
////////////////////////////////////////////////////////////////////////////////

bool PascalMachine::Update (bool isSearching)
{
    PascalInterpreterInfo  found;



    if (m_info.has_value() && IsInterpreterThere())
    {
        return true;
    }

    Clear();

    for (const PascalInterpreterTable::Row & row : PascalInterpreterTable::GetRows())
    {
        if (PascalInterpreterTable::Matches (row, m_memory))
        {
            m_row  = &row;
            m_info = row.info;
            break;
        }
    }

    if (!m_info.has_value() && isSearching && PascalInterpreterSearch::HasTable (m_memory))
    {
        m_isUnrecognized = !PascalInterpreterSearch::TryFind (m_memory, found);
        m_info           = m_isUnrecognized ? std::nullopt : std::optional<PascalInterpreterInfo> (found);
    }

    if (m_info.has_value() && m_info->is128K)
    {
        m_memory.SelectBanks ("MAIN", "AUX");
    }

    return m_info.has_value();
}





////////////////////////////////////////////////////////////////////////////////
//
//  PascalMachine::Clear
//
////////////////////////////////////////////////////////////////////////////////

void PascalMachine::Clear()
{
    m_info.reset();
    m_row            = nullptr;
    m_isUnrecognized = false;
    m_memory.SelectBanks ("", "");
}





////////////////////////////////////////////////////////////////////////////////
//
//  PascalMachine::IsAtFetch
//
//  The code at the address is read too, since the language card's other bank
//  has other code there.
//
////////////////////////////////////////////////////////////////////////////////

bool PascalMachine::IsAtFetch() const
{
    Word  pc     = m_memory.GetPc();
    Byte  opcode = 0;
    Byte  ipc    = 0;



    if (!m_info.has_value() || pc == 0 || (pc != m_info->fetch && pc != m_info->secondFetch))
    {
        return false;
    }

    return m_memory.TryPeekData (pc, opcode) && m_memory.TryPeekData ((Word) (pc + 1), ipc) && opcode == 0xB1 && ipc == m_info->ipc;
}





////////////////////////////////////////////////////////////////////////////////
//
//  PascalMachine::TryGetRegisters
//
////////////////////////////////////////////////////////////////////////////////

bool PascalMachine::TryGetRegisters (PascalRegisters & outRegisters) const
{
    bool  read = m_info.has_value();



    if (read)
    {
        read = m_memory.TryPeekDataWord (m_info->ipc,  outRegisters.ipc)  &&
               m_memory.TryPeekDataWord (m_info->mp,   outRegisters.mp)   &&
               m_memory.TryPeekDataWord (m_info->base, outRegisters.base) &&
               m_memory.TryPeekDataWord (m_info->seg,  outRegisters.seg)  &&
               m_memory.TryPeekDataWord (m_info->jtab, outRegisters.jtab) &&
               m_memory.TryPeekDataWord (m_info->np,   outRegisters.np)   &&
               m_memory.TryPeekDataWord (m_info->kp,   outRegisters.kp);

        outRegisters.sp = (Word) (kStackPage | m_memory.GetStackPointer());
    }

    return read;
}





////////////////////////////////////////////////////////////////////////////////
//
//  PascalMachine::TrySetRegister
//
////////////////////////////////////////////////////////////////////////////////

bool PascalMachine::TrySetRegister (PascalRegister which, Word value)
{
    bool  isStackPage = (value & 0xFF00) == kStackPage || value < kStackPage;



    if (!m_info.has_value())
    {
        return false;
    }

    if (which == PascalRegister::Sp)
    {
        if (isStackPage)
        {
            m_memory.SetStackPointer ((Byte) value);
        }

        return isStackPage;
    }

    return m_memory.TryPokeDataWord (GetZeroPage (which), value);
}





////////////////////////////////////////////////////////////////////////////////
//
//  PascalMachine::TryGetLocation
//
////////////////////////////////////////////////////////////////////////////////

bool PascalMachine::TryGetLocation (PascalLocation & outLocation) const
{
    PascalRegisters  registers;



    return TryGetRegisters (registers) && TryGetLocation (registers.seg, registers.jtab, registers.ipc, outLocation);
}





////////////////////////////////////////////////////////////////////////////////
//
//  PascalMachine::TryGetLocation
//
//  SEG is the address of the segment's last word, with the segment's number
//  and its procedure count, and JTAB is the address of the attribute table's
//  word with the procedure's number. The place of that procedure in the
//  dictionary has to lead to JTAB, or SEG and JTAB aren't a running
//  procedure's.
//
////////////////////////////////////////////////////////////////////////////////

bool PascalMachine::TryGetLocation (Word seg, Word jtab, Word ipc, PascalLocation & outLocation) const
{
    Word            last       = 0;
    Word            first      = 0;
    Word            distance   = 0;
    Word            pointer    = 0;
    Word            parameters = 0;
    Word            data       = 0;
    PascalLocation  location;



    if (!m_info.has_value() || seg == 0 || jtab < PascalMachine::kFirstWord ||
        !m_memory.TryPeekCodeWord (seg, last) || !m_memory.TryPeekCodeWord (jtab, first) ||
        !m_memory.TryPeekCodeWord ((Word) (jtab - 2), distance) ||
        !m_memory.TryPeekCodeWord ((Word) (jtab - 6), parameters) ||
        !m_memory.TryPeekCodeWord ((Word) (jtab - 8), data))
    {
        return false;
    }

    location.segment    = last & 0xFF;
    location.procedure  = first & 0xFF;
    location.lexLevel   = (int8_t) (first >> 8);
    location.enter      = (Word) (jtab - 2 - distance);
    location.end        = (Word) (jtab - 8);
    location.offset     = ipc - location.enter;
    location.parameters = parameters;
    location.data       = data;

    pointer = (Word) (seg - location.procedure * 2);

    if (location.procedure == 0 || location.procedure > (last >> 8) || !m_memory.TryPeekCodeWord (pointer, distance) ||
        (Word) (pointer - distance) != jtab || location.offset < 0 || ipc >= location.end)
    {
        return false;
    }

    outLocation = location;

    return true;
}





////////////////////////////////////////////////////////////////////////////////
//
//  PascalMachine::GetStack
//
//  A call saves the stack pointer in the new frame, so what is below that is
//  what the procedure has pushed.
//
////////////////////////////////////////////////////////////////////////////////

void PascalMachine::GetStack (std::vector<PascalStackWord> & outWords) const
{
    PascalRegisters  registers;
    Word             saved = 0;



    outWords.clear();

    if (!TryGetRegisters (registers) || !m_memory.TryPeekDataWord ((Word) (registers.mp + kSavedSp), saved))
    {
        return;
    }

    for (Word at = (Word) (registers.sp + 1); at < (Word) (kStackPage | (saved & 0xFF)); at += 2)
    {
        PascalStackWord  word;

        word.address = at;

        if (m_memory.TryPeekDataWord (at, word.value))
        {
            outWords.push_back (word);
        }
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  PascalMachine::TrySetStackWord
//
////////////////////////////////////////////////////////////////////////////////

bool PascalMachine::TrySetStackWord (size_t index, Word value)
{
    std::vector<PascalStackWord>  words;



    GetStack (words);

    return index < words.size() && m_memory.TryPokeDataWord (words[index].address, value);
}
