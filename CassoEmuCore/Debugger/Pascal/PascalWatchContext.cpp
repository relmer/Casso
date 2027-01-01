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
        outError = std::format ("There is no variable {} that {} can use.", identifier, m_declarations->scopes[(size_t) m_scope].identifier);
        return false;
    }

    return TryGetPlace (*found, outPlace, outError);
}





////////////////////////////////////////////////////////////////////////////////
//
//  PascalWatchContext::TryGetFrame
//
//  The frame of a procedure this one is declared in is a static link away for
//  each level. The program's variables are where BASE points.
//
////////////////////////////////////////////////////////////////////////////////

bool PascalWatchContext::TryGetFrame (const PascalScope & scope, Word & outMp, std::string & outError) const
{
    Word  mp   = m_frame->frame.mp;
    Word  link = 0;



    for (int at = m_scope; !scope.isGlobal && &m_declarations->scopes[(size_t) at] != &scope; at = m_declarations->scopes[(size_t) at].parent)
    {
        if (m_declarations->scopes[(size_t) at].parent < 0 || !TryReadWord ((Word) (mp + PascalMachine::kStaticLink), link) || link <= mp)
        {
            outError = std::format ("{} is not active.", scope.identifier);
            return false;
        }

        mp = link;
    }

    outMp = scope.isGlobal ? m_view.registers.base : mp;
    return true;
}





////////////////////////////////////////////////////////////////////////////////
//
//  PascalWatchContext::IsIn
//
//  A parameter that is an address, or that was copied from one, has the word with
//  the address too.
//
////////////////////////////////////////////////////////////////////////////////

bool PascalWatchContext::IsIn (const PascalScope & scope, const PascalVariable & variable, Word address) const
{
    PascalPlace  place;
    std::string  error;
    int          size  = m_declarations->types.Get (variable.type).size * kWordBytes;
    int          words = variable.isByReference ? kWordBytes : size;     // what the frame has of it
    Word         mp    = 0;
    int          at    = 0;



    if (!variable.isPlaced || !TryGetFrame (scope, mp, error))
    {
        return false;
    }

    at = address - mp - PascalMachine::kFirstWord;

    if (at >= variable.offset * kWordBytes && at < variable.offset * kWordBytes + words)
    {
        return true;
    }

    if (variable.source > 0 && at / kWordBytes == variable.source)
    {
        return true;
    }

    return TryGetPlace ({ &scope, &variable }, place, error) && address >= place.address && address < place.address + size;
}





////////////////////////////////////////////////////////////////////////////////
//
//  PascalWatchContext::FindIdentifierAt
//
//  The innermost procedure's variables are first, so the address of a variable
//  that a VAR parameter refers to is the parameter's. A variable with its
//  identifier declared again in between can't be used.
//
////////////////////////////////////////////////////////////////////////////////

std::string PascalWatchContext::FindIdentifierAt (Word address) const
{
    std::vector<int>  scopes;



    for (int at = m_scope; at >= 0; at = m_declarations->scopes[(size_t) at].parent)
    {
        scopes.push_back (at);
    }

    if (m_declarations != nullptr && m_scope >= 0)
    {
        scopes.insert (scopes.end(), m_declarations->extraScopes.begin(), m_declarations->extraScopes.end());
    }

    for (int each : scopes)
    {
        const PascalScope  & scope = m_declarations->scopes[(size_t) each];

        for (const PascalVariable & variable : scope.variables)
        {
            std::optional<PascalDeclarations::Found>  found = IsIn (scope, variable, address) ? m_declarations->FindVariable (m_scope, variable.identifier) : std::nullopt;

            if (found.has_value() && found->variable == &variable)
            {
                return variable.identifier;
            }
        }
    }

    return std::string();
}





////////////////////////////////////////////////////////////////////////////////
//
//  PascalWatchContext::TryGetPlace
//
////////////////////////////////////////////////////////////////////////////////

bool PascalWatchContext::TryGetPlace (const PascalDeclarations::Found & found, PascalPlace & outPlace, std::string & outError) const
{
    const PascalVariable  & variable = *found.variable;
    Word                    mp       = 0;
    bool                    isCopy   = false;



    if (!variable.isPlaced)
    {
        outError = std::format ("Can't find the address of {}, a variable in a unit.", variable.identifier);
        return false;
    }

    if (!TryGetFrame (*found.scope, mp, outError))
    {
        return false;
    }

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
