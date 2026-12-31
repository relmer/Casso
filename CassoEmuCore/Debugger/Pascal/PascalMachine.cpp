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
        case PascalRegister::Ipc:  return (Word) ipc;
        case PascalRegister::Sp:   return sp;
        case PascalRegister::Mp:   return mp;
        case PascalRegister::Base: return base;
        case PascalRegister::Seg:  return (Word) seg;
        case PascalRegister::Jtab: return (Word) jtab;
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

    return m_memory.TryPeekSystem (m_info->fetch, opcode) &&
           m_memory.TryPeekSystem ((Word) (m_info->fetch + 1), ipc) &&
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

    m_memory.SelectInterpreter (m_info.has_value() ? &*m_info : nullptr);

    return m_info.has_value();
}





////////////////////////////////////////////////////////////////////////////////
//
//  PascalMachine::SetInterpreter
//
////////////////////////////////////////////////////////////////////////////////

void PascalMachine::SetInterpreter (const PascalInterpreterInfo & info)
{
    Clear();

    m_info = info;
    m_memory.SelectInterpreter (&*m_info);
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
    m_memory.SelectInterpreter (nullptr);
}





////////////////////////////////////////////////////////////////////////////////
//
//  PascalMachine::IsAtFetch
//
////////////////////////////////////////////////////////////////////////////////

bool PascalMachine::IsAtFetch() const
{
    return IsAtFetch (m_memory.GetPc());
}





////////////////////////////////////////////////////////////////////////////////
//
//  PascalMachine::IsAtFetch
//
//  The code at the address is read too, since the language card's other bank
//  has other code there, as another bank of the Apple /// has.
//
////////////////////////////////////////////////////////////////////////////////

bool PascalMachine::IsAtFetch (Word pc) const
{
    Byte  opcode = 0;
    Byte  ipc    = 0;



    if (!m_info.has_value() || !m_info->IsFetch (pc) || !m_memory.IsSystemMapped (pc))
    {
        return false;
    }

    return m_memory.TryPeekSystem (pc, opcode) && m_memory.TryPeekSystem ((Word) (pc + 1), ipc) && opcode == 0xB1 && ipc == m_info->ipc;
}





////////////////////////////////////////////////////////////////////////////////
//
//  PascalMachine::TryGetRegisters
//
////////////////////////////////////////////////////////////////////////////////

bool PascalMachine::TryGetRegisters (PascalRegisters & outRegisters) const
{
    bool  read = m_info.has_value();
    Word  ipc  = 0;
    Word  seg  = 0;
    Word  jtab = 0;



    if (read)
    {
        read = m_memory.TryPeekSystemWord (m_info->ipc,  ipc)               &&
               m_memory.TryPeekSystemWord (m_info->mp,   outRegisters.mp)   &&
               m_memory.TryPeekSystemWord (m_info->base, outRegisters.base) &&
               m_memory.TryPeekSystemWord (m_info->seg,  seg)               &&
               m_memory.TryPeekSystemWord (m_info->jtab, jtab)              &&
               m_memory.TryPeekSystemWord (m_info->np,   outRegisters.np)   &&
               m_memory.TryPeekSystemWord (m_info->kp,   outRegisters.kp);

        outRegisters.ipc  = PascalAddress::Make (m_memory.GetExtension (m_info->ipc),  ipc);
        outRegisters.seg  = PascalAddress::Make (m_memory.GetExtension (m_info->seg),  seg);
        outRegisters.jtab = PascalAddress::Make (m_memory.GetExtension (m_info->jtab), jtab);
        outRegisters.sp   = (Word) (kStackPage | m_memory.GetStackPointer());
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

    return m_memory.TryPokeSystemWord (GetZeroPage (which), value);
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

bool PascalMachine::TryGetLocation (PCodeAddress seg, PCodeAddress jtab, PCodeAddress ipc, PascalLocation & outLocation) const
{
    Word            last       = 0;
    Word            first      = 0;
    Word            distance   = 0;
    PCodeAddress    pointer    = 0;
    Word            parameters = 0;
    Word            data       = 0;
    PascalLocation  location;



    if (!m_info.has_value() || seg == 0 || jtab < PascalMachine::kFirstWord ||
        !m_memory.TryPeekCodeWord (seg, last) || !m_memory.TryPeekCodeWord (jtab, first) ||
        !m_memory.TryPeekCodeWord (jtab - 2, distance) ||
        !m_memory.TryPeekCodeWord (jtab - 6, parameters) ||
        !m_memory.TryPeekCodeWord (jtab - 8, data))
    {
        return false;
    }

    location.segment    = last & 0xFF;
    location.procedure  = first & 0xFF;
    location.lexLevel   = (int8_t) (first >> 8);
    location.enter      = jtab - 2 - distance;
    location.end        = jtab - 8;
    location.offset     = (int) (ipc - location.enter);
    location.parameters = parameters;
    location.data       = data;

    pointer = seg - (PCodeAddress) location.procedure * 2;

    if (location.procedure == 0 || location.procedure > (last >> 8) || !m_memory.TryPeekCodeWord (pointer, distance) ||
        pointer - distance != jtab || location.offset < 0 || ipc >= location.end)
    {
        return false;
    }

    outLocation = location;

    return true;
}





////////////////////////////////////////////////////////////////////////////////
//
//  PascalMachine::IsLoadingSegment
//
////////////////////////////////////////////////////////////////////////////////

bool PascalMachine::IsLoadingSegment (PCodeAddress ipc) const
{
    Byte  opcode  = 0;
    Byte  operand = 0;
    Word  calls   = 0;



    if (!m_memory.TryPeekCode (ipc, opcode) || (opcode != (Byte) PCodeOp::Cxp && opcode != (Byte) PCodeOp::Csp))
    {
        return false;
    }

    m_memory.TryPeekCode (ipc + 1, operand);

    if (opcode == (Byte) PCodeOp::Csp)
    {
        return operand == (Byte) PCodeStandard::LoadSegment;
    }

    m_memory.TryPeekSystemWord ((Word) (m_info->segmentCounts + operand * 2), calls);
    return calls == 0;
}





////////////////////////////////////////////////////////////////////////////////
//
//  PascalMachine::TryGetCall
//
////////////////////////////////////////////////////////////////////////////////

bool PascalMachine::TryGetCall (PCodeAddress ipc, int segment, PCodeAddress seg, PascalCall & outCall) const
{
    Byte  opcode = 0;
    Byte  first  = 0;
    Byte  second = 0;
    bool  isCall = false;



    m_memory.TryPeekCode (ipc, opcode);

    isCall = opcode == (Byte) PCodeOp::Cxp || opcode == (Byte) PCodeOp::Clp || opcode == (Byte) PCodeOp::Cgp ||
             opcode == (Byte) PCodeOp::Cip || opcode == (Byte) PCodeOp::Cbp;

    if (isCall)
    {
        m_memory.TryPeekCode (ipc + 1, first);
        m_memory.TryPeekCode (ipc + 2, second);

        outCall = (opcode == (Byte) PCodeOp::Cxp) ? PascalCall { first, second, 0 } : PascalCall { segment, first, seg };
    }

    return isCall;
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

        if (m_memory.TryPeekSystemWord (at, word.value))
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

    return index < words.size() && m_memory.TryPokeSystemWord (words[index].address, value);
}
