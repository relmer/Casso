#include "Pch.h"

#include "Debugger/Pascal/PascalWatchContext.h"

#include "Debugger/Pascal/IPascalMemory.h"
#include "Debugger/Pascal/PascalFrameWalker.h"
#include "Debugger/Pascal/PascalView.h"
#include "Debugger/IDebugTarget.h"





////////////////////////////////////////////////////////////////////////////////
//
//  PascalWatchContext::GetWords
//
////////////////////////////////////////////////////////////////////////////////

void PascalWatchContext::GetWords (const PascalMachine & machine, const PascalFrame & frame, std::vector<PascalFrameWord> & outWords)
{
    constexpr int  kWordBytes = 2;
    int            parameters = frame.location.parameters / kWordBytes;
    int            total      = parameters + frame.location.data / kWordBytes;



    outWords.clear();

    for (int number = 1; number <= total; number++)
    {
        PascalFrameWord  word;



        word.number      = number;
        word.isParameter = number <= parameters;
        word.address     = (Word) (frame.mp + PascalMachine::kFirstWord + number * kWordBytes);

        if (!machine.GetMemory().TryPeekDataWord (word.address, word.value))
        {
            return;
        }

        outWords.push_back (word);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  PascalWatchContext::PascalWatchContext
//
////////////////////////////////////////////////////////////////////////////////

PascalWatchContext::PascalWatchContext (const PascalView & view, size_t frame, const PascalSourceList & sources, const IDebugTarget & target) :
    PascalWatchContext (view, frame, sources, [&target] (Word address, Byte & outValue) { return target.TryPeek (address, outValue); })
{
}





////////////////////////////////////////////////////////////////////////////////
//
//  PascalWatchContext::PascalWatchContext
//
////////////////////////////////////////////////////////////////////////////////

PascalWatchContext::PascalWatchContext (const PascalView & view, size_t frame, const PascalSourceList & sources, Peek peek) :
    m_view  (view),
    m_frame ((frame < view.frames.size()) ? &view.frames[frame] : nullptr),
    m_peek  (std::move (peek))
{
    for (const std::shared_ptr<const PascalSource> & source : sources)
    {
        int  scope = (m_frame != nullptr) ? source->FindScope (m_frame->position) : -1;



        if (m_scope < 0 && scope >= 0)
        {
            m_source       = source.get();
            m_declarations = source->GetDeclarations (m_frame->position.segmentHash);
            m_scope        = scope;
        }
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  PascalWatchContext::GetTarget
//
////////////////////////////////////////////////////////////////////////////////

CByteTarget PascalWatchContext::GetTarget (Word address) const
{
    DebugAddress  at     = PascalAddress::GetDebugAddress (PascalAddress::Make (m_view.extension, address));
    CByteTarget   target = { .address = at.GetAddress(), .space = at.GetWord() };



    if (m_view.interpreter.is128K)
    {
        target.space = "MAIN";
    }

    return target;
}





////////////////////////////////////////////////////////////////////////////////
//
//  PascalWatchContext::TryPeek
//
////////////////////////////////////////////////////////////////////////////////

bool PascalWatchContext::TryPeek (Word address, Byte & outValue) const
{
    if (m_view.data != nullptr && address < m_view.data->size())
    {
        outValue = (*m_view.data)[address];
        return true;
    }

    return m_peek (address, outValue);
}





////////////////////////////////////////////////////////////////////////////////
//
//  PascalWatchContext::TryReadWord
//
////////////////////////////////////////////////////////////////////////////////

bool PascalWatchContext::TryReadWord (Word address, Word & outValue) const
{
    Byte  low  = 0;
    Byte  high = 0;
    bool  read = TryPeek (address, low) && TryPeek ((Word) (address + 1), high);



    outValue = (Word) (low | (high << 8));
    return read;
}





////////////////////////////////////////////////////////////////////////////////
//
//  PascalWatchContext::TryRead
//
////////////////////////////////////////////////////////////////////////////////

bool PascalWatchContext::TryRead (const PascalPlace & place, std::vector<Word> & outWords) const
{
    int   size = (place.bitWidth > 0) ? 1 : m_declarations->types.Get (place.type).size;
    bool  read = place.address + size * kWordBytes <= 0x10000;



    outWords.assign ((size_t) size, 0);

    for (int i = 0; i < size && read; i++)
    {
        read = TryReadWord ((Word) (place.address + i * kWordBytes), outWords[(size_t) i]);
    }

    return read;
}





////////////////////////////////////////////////////////////////////////////////
//
//  PascalWatchContext::TryFindVariable
//
////////////////////////////////////////////////////////////////////////////////

bool PascalWatchContext::TryFindVariable (const std::string & identifier, PascalPlace & outPlace, std::string & outError) const
{
    std::optional<PascalDeclarations::Found>  found;



    if (m_scope < 0)
    {
        outError = "No listing has the variables of this procedure.";
        return false;
    }

    found = m_declarations->FindVariable (m_scope, identifier);

    if (!found.has_value())
    {
        outError = std::format ("{} has no variable {} in scope.", m_declarations->scopes[(size_t) m_scope].identifier, identifier);
        return false;
    }

    return TryGetPlace (*found, outPlace, outError);
}





////////////////////////////////////////////////////////////////////////////////
//
//  PascalWatchContext::TryGetPlace
//
//  The frame of a procedure this one is declared in is a static link away for
//  each level. The program's variables are where BASE points.
//
////////////////////////////////////////////////////////////////////////////////

bool PascalWatchContext::TryGetPlace (const PascalDeclarations::Found & found, PascalPlace & outPlace, std::string & outError) const
{
    const PascalVariable  & variable = *found.variable;
    Word                    mp       = m_frame->frame.mp;
    Word                    link     = 0;
    bool                    isCopy   = false;



    if (!variable.isPlaced)
    {
        outError = std::format ("{} is a unit's variable, and Casso can't find where the program has it.", variable.identifier);
        return false;
    }

    for (int at = m_scope; !found.scope->isGlobal && &m_declarations->scopes[(size_t) at] != found.scope; at = m_declarations->scopes[(size_t) at].parent)
    {
        if (m_declarations->scopes[(size_t) at].parent < 0 || !TryReadWord ((Word) (mp + PascalMachine::kStaticLink), link) || link <= mp)
        {
            outError = std::format ("{} is not active.", found.scope->identifier);
            return false;
        }

        mp = link;
    }

    mp               = found.scope->isGlobal ? m_view.registers.base : mp;
    outPlace         = {};
    outPlace.type    = variable.type;
    outPlace.address = (Word) (mp + PascalMachine::kFirstWord + variable.offset * kWordBytes);
    isCopy           = found.scope == &m_declarations->scopes[(size_t) m_scope] && IsBeforeCopy (variable);

    if (isCopy)
    {
        outPlace.isShared = true;
        outPlace.address  = (Word) (mp + PascalMachine::kFirstWord + variable.source * kWordBytes);
    }

    if ((isCopy || variable.isByReference) && !TryReadWord (outPlace.address, outPlace.address))
    {
        outError = std::format ("The address of {} can't be read.", variable.identifier);
        return false;
    }

    return true;
}





////////////////////////////////////////////////////////////////////////////////
//
//  PascalWatchContext::IsBeforeCopy
//
//  A procedure copies each structured value parameter with LLA of the copy, a
//  load of the address, and a move, before its first statement.
//
////////////////////////////////////////////////////////////////////////////////

bool PascalWatchContext::IsBeforeCopy (const PascalVariable & variable) const
{
    static constexpr const char   * kLoadAddress = "LLA";
    constexpr size_t                kMove        = 2;       // instructions after the LLA
    const PascalSegmentView       * segment      = m_view.FindSegment (m_frame->position.segment);
    std::vector<PCodeLine>          code;



    if (variable.source == 0 || segment == nullptr || segment->code == nullptr || segment->code->hash != m_frame->position.segmentHash)
    {
        return false;
    }

    segment->code->GetInstructions (m_frame->position.procedure, code);

    for (size_t i = 0; i + kMove < code.size(); i++)
    {
        if (code[i].mnemonic == kLoadAddress && code[i].first == variable.offset)
        {
            return m_frame->position.offset <= (int) code[i + kMove].offset;
        }
    }

    return false;
}





////////////////////////////////////////////////////////////////////////////////
//
//  PascalWatchContext::TryDeref
//
//  NEW takes a variable's words from the heap, which ends at NP.
//
////////////////////////////////////////////////////////////////////////////////

bool PascalWatchContext::TryDeref (const PascalPlace & pointer, PascalPlace & outPlace, std::string & outError) const
{
    int   target  = m_declarations->types.Get (pointer.type).base;
    Word  address = 0;
    int   end     = 0;



    if (!TryReadWord (pointer.address, address))
    {
        outError = "The pointer can't be read.";
        return false;
    }

    end = address + m_declarations->types.Get (target).size * kWordBytes;

    if (address == 0)
    {
        outError = "The pointer is NIL.";
        return false;
    }

    if (address < m_view.interpreter.GetHeapFirst() || end > m_view.registers.np)
    {
        outError = std::format ("${:04X} is outside the heap.", address);
        return false;
    }

    outPlace         = {};
    outPlace.type    = target;
    outPlace.address = address;
    return true;
}
