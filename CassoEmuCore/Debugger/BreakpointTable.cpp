#include "Pch.h"

#include "Debugger/BreakpointTable.h"
#include "Z80/Z80Disassembler.h"

#include "Debugger/ConditionContext.h"
#include "Debugger/DiskCallVector.h"
#include "Debugger/IDebugExpressionContext.h"
#include "Debugger/IDebugTarget.h"
#include "Debugger/DebugExpressionEvaluator.h"
#include "Debugger/RegisterChangeSpecText.h"





////////////////////////////////////////////////////////////////////////////////
//
//  BreakpointTable::BreakpointTable
//
////////////////////////////////////////////////////////////////////////////////

BreakpointTable::BreakpointTable (int & nextId) :
    m_nextId (nextId)
{
}





////////////////////////////////////////////////////////////////////////////////
//
//  BreakpointTable::AddAddress
//
////////////////////////////////////////////////////////////////////////////////

int BreakpointTable::AddAddress (const DebugAddress & first, Word last, const Expression & condition, DebugProcessor processor)
{
    Breakpoint  entry;



    entry.kind      = BreakpointKind::Address;
    entry.processor = processor;
    entry.first     = first.GetAddress();
    entry.space     = first;
    entry.last      = last;
    entry.condition = condition;
    return Add (entry);
}





////////////////////////////////////////////////////////////////////////////////
//
//  BreakpointTable::AddAddresses
//
//  The lowest address is first, and the rest follow it in moreAddresses.
//
////////////////////////////////////////////////////////////////////////////////

int BreakpointTable::AddAddresses (std::vector<Word> addresses, const Expression & condition, DebugProcessor processor)
{
    Breakpoint  entry;



    std::ranges::sort (addresses);
    addresses.erase (std::unique (addresses.begin(), addresses.end()), addresses.end());

    if (addresses.empty())
    {
        return -1;
    }

    entry.kind          = BreakpointKind::Address;
    entry.processor     = processor;
    entry.first         = addresses.front();
    entry.last          = addresses.front();
    entry.condition     = condition;
    entry.moreAddresses = std::vector<Word> (addresses.begin() + 1, addresses.end());
    return Add (entry);
}





////////////////////////////////////////////////////////////////////////////////
//
//  BreakpointTable::AddMemoryValue
//
//  Matched on the bus's write path, through the watchpoint table, which
//  watches the range's pages while the entry is enabled.
//
////////////////////////////////////////////////////////////////////////////////

int BreakpointTable::AddMemoryValue (const DebugAddress & first, Word last, Byte value, const Expression & condition, DebugProcessor processor)
{
    Breakpoint  entry;



    entry.kind      = BreakpointKind::MemoryValue;
    entry.processor = processor;
    entry.first     = first.GetAddress();
    entry.space     = first;
    entry.last      = last;
    entry.value     = value;
    entry.condition = condition;
    return Add (entry);
}





////////////////////////////////////////////////////////////////////////////////
//
//  BreakpointTable::AddOpcode
//
////////////////////////////////////////////////////////////////////////////////

int BreakpointTable::AddOpcode (Byte opcode)
{
    Breakpoint  entry;



    entry.kind   = BreakpointKind::Opcode;
    entry.opcode = opcode;
    return Add (entry);
}





////////////////////////////////////////////////////////////////////////////////
//
//  BreakpointTable::AddZ80Opcode
//
////////////////////////////////////////////////////////////////////////////////

int BreakpointTable::AddZ80Opcode (const Z80Opcode & opcode)
{
    Breakpoint  entry;



    entry.kind         = BreakpointKind::Opcode;
    entry.processor    = DebugProcessor::Z80;
    entry.opcode       = opcode.opcode;
    entry.opcodePrefix = opcode.prefix;
    return Add (entry);
}





////////////////////////////////////////////////////////////////////////////////
//
//  BreakpointTable::AddCondition
//
////////////////////////////////////////////////////////////////////////////////

int BreakpointTable::AddCondition (const Expression & condition, DebugProcessor processor)
{
    Breakpoint  entry;



    entry.kind      = BreakpointKind::Register;
    entry.processor = processor;
    entry.condition = condition;
    return Add (entry);
}





////////////////////////////////////////////////////////////////////////////////
//
//  BreakpointTable::AddBrk
//
////////////////////////////////////////////////////////////////////////////////

int BreakpointTable::AddBrk()
{
    Breakpoint  entry;



    entry.kind   = BreakpointKind::Brk;
    entry.opcode = kBrkOpcode;
    return Add (entry);
}





////////////////////////////////////////////////////////////////////////////////
//
//  BreakpointTable::AddInterrupt
//
//  An interrupt is dispatched inside the CPU step, so this entry is matched
//  by TryMatchInterrupt, before the first instruction of the handler.
//
////////////////////////////////////////////////////////////////////////////////

int BreakpointTable::AddInterrupt()
{
    Breakpoint  entry;



    entry.kind = BreakpointKind::Interrupt;
    return Add (entry);
}





////////////////////////////////////////////////////////////////////////////////
//
//  BreakpointTable::TryClear
//
////////////////////////////////////////////////////////////////////////////////

bool BreakpointTable::TryClear (int id)
{
    size_t  removed = std::erase_if (m_entries, [id] (const Breakpoint & entry) { return entry.id == id; });



    RebuildAddressBits();
    return removed > 0;
}





////////////////////////////////////////////////////////////////////////////////
//
//  BreakpointTable::ClearAll
//
////////////////////////////////////////////////////////////////////////////////

void BreakpointTable::ClearAll()
{
    m_entries.clear();
    RebuildAddressBits();
}





////////////////////////////////////////////////////////////////////////////////
//
//  BreakpointTable::ClearKind
//
////////////////////////////////////////////////////////////////////////////////

void BreakpointTable::ClearKind (BreakpointKind kind)
{
    std::erase_if (m_entries, [kind] (const Breakpoint & entry) { return entry.kind == kind; });
    RebuildAddressBits();
}





////////////////////////////////////////////////////////////////////////////////
//
//  BreakpointTable::HasBrk
//
////////////////////////////////////////////////////////////////////////////////

bool BreakpointTable::HasBrk() const
{
    return std::any_of (m_entries.begin(), m_entries.end(), [] (const Breakpoint & entry) { return entry.kind == BreakpointKind::Brk; });
}





////////////////////////////////////////////////////////////////////////////////
//
//  BreakpointTable::HasOpcode
//
////////////////////////////////////////////////////////////////////////////////

bool BreakpointTable::HasOpcode (Byte opcode) const
{
    return std::any_of (m_entries.begin(), m_entries.end(),
                        [opcode] (const Breakpoint & entry) { return entry.kind == BreakpointKind::Opcode && entry.processor == DebugProcessor::M6502 && entry.opcode == opcode; });
}





////////////////////////////////////////////////////////////////////////////////
//
//  BreakpointTable::TrySetEnabled
//
////////////////////////////////////////////////////////////////////////////////

bool BreakpointTable::TrySetEnabled (int id, bool enabled)
{
    bool  isFound = false;



    for (Breakpoint & entry : m_entries)
    {
        if (entry.id == id)
        {
            entry.enabled         = enabled;
            entry.isFailureLogged = false;
            isFound               = true;
        }
    }

    RebuildAddressBits();
    return isFound;
}





////////////////////////////////////////////////////////////////////////////////
//
//  BreakpointTable::TrySetFlags
//
////////////////////////////////////////////////////////////////////////////////

bool BreakpointTable::TrySetFlags (int id, bool temporary, bool stops)
{
    bool  isFound = false;



    for (Breakpoint & entry : m_entries)
    {
        if (entry.id == id)
        {
            entry.temporary = temporary;
            entry.stops     = stops;
            isFound         = true;
        }
    }

    return isFound;
}





////////////////////////////////////////////////////////////////////////////////
//
//  BreakpointTable::TrySetSymbol
//
////////////////////////////////////////////////////////////////////////////////

bool BreakpointTable::TrySetGroup (int id, const std::string & group)
{
    auto  found = std::ranges::find_if (m_entries, [id] (const Breakpoint & entry) { return entry.id == id; });



    if (found != m_entries.end())
    {
        found->group = group;
    }

    return found != m_entries.end();
}





////////////////////////////////////////////////////////////////////////////////
//
//  BreakpointTable::IsSameGroup
//
////////////////////////////////////////////////////////////////////////////////

bool BreakpointTable::IsSameGroup (const std::string & left, const std::string & right)
{
    return left.size() == right.size() && _stricmp (left.c_str(), right.c_str()) == 0;
}





////////////////////////////////////////////////////////////////////////////////
//
//  BreakpointTable::TrySetName
//
////////////////////////////////////////////////////////////////////////////////

bool BreakpointTable::TrySetName (int id, const std::string & name)
{
    auto  found = std::ranges::find_if (m_entries, [id] (const Breakpoint & entry) { return entry.id == id; });



    if (found != m_entries.end())
    {
        found->name = name;
    }

    return found != m_entries.end();
}





////////////////////////////////////////////////////////////////////////////////
//
//  BreakpointTable::TrySetLog
//
////////////////////////////////////////////////////////////////////////////////

bool BreakpointTable::TrySetLog (int id, const std::string & log)
{
    auto  found = std::ranges::find_if (m_entries, [id] (const Breakpoint & entry) { return entry.id == id; });



    if (found != m_entries.end())
    {
        found->log = log;
    }

    return found != m_entries.end();
}





////////////////////////////////////////////////////////////////////////////////
//
//  BreakpointTable::TrySetLevel
//
////////////////////////////////////////////////////////////////////////////////

bool BreakpointTable::TrySetLevel (int id, ProjectLevel level)
{
    auto  found = std::ranges::find_if (m_entries, [id] (const Breakpoint & entry) { return entry.id == id; });



    if (found != m_entries.end())
    {
        found->level = level;
    }

    return found != m_entries.end();
}





////////////////////////////////////////////////////////////////////////////////
//
//  BreakpointTable::NoteLog
//
////////////////////////////////////////////////////////////////////////////////

void BreakpointTable::NoteLog (const Breakpoint & entry, const IDebugExpressionContext & context)
{
    if (!entry.log.empty())
    {
        m_logs.push_back (FormatLog (entry.id, entry.log, context));
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  BreakpointTable::FormatLog
//
////////////////////////////////////////////////////////////////////////////////

std::string BreakpointTable::FormatLog (int id, const std::string & log, const IDebugExpressionContext & context)
{
    static constexpr int32_t  kByteMax = 0xFF;
    std::string               text     = std::format ("Breakpoint #{}: ", id);
    size_t                    at       = 0;



    while (at < log.size())
    {
        size_t       open  = log.find ('{', at);
        size_t       close = (open == std::string::npos) ? std::string::npos : log.find ('}', open);
        std::string  expression;
        std::string  error;
        int32_t      value = 0;
        HRESULT      hr    = S_OK;



        if (close == std::string::npos)
        {
            text += log.substr (at);
            break;
        }

        text      += log.substr (at, open - at);
        expression = log.substr (open + 1, close - open - 1);
        hr         = DebugExpressionEvaluator::ParseAndEvaluate (expression, context, value, error);

        if (FAILED (hr))
        {
            text += "{?" + expression + "}";
        }
        else
        {
            text += (value >= 0 && value <= kByteMax) ? std::format ("${:02X}", value) : std::format ("${:04X}", (Word) value);
        }

        at = close + 1;
    }

    return text;
}





////////////////////////////////////////////////////////////////////////////////
//
//  BreakpointTable::FormatFailure
//
////////////////////////////////////////////////////////////////////////////////

std::string BreakpointTable::FormatFailure (int id, const std::string & condition, const std::string & error)
{
    return std::format ("Breakpoint #{} didn't stop: IF {} can't be evaluated: {}.", id, condition, error);
}





////////////////////////////////////////////////////////////////////////////////
//
//  BreakpointTable::NoteFailure
//
//  Written once until the condition is set again or the breakpoint enabled,
//  since the address may be passed at every turn of a loop.
//
////////////////////////////////////////////////////////////////////////////////

void BreakpointTable::NoteFailure (Breakpoint & entry, const std::string & error)
{
    if (!error.empty() && !entry.isFailureLogged)
    {
        entry.isFailureLogged = true;
        m_logs.push_back (FormatFailure (entry.id, entry.condition.text, error));
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  BreakpointTable::IsFailureSeen
//
////////////////////////////////////////////////////////////////////////////////

bool BreakpointTable::IsFailureSeen (Breakpoint & entry, const IDebugExpressionContext & context, const std::string & error)
{
    bool  isFailure = !error.empty() && (entry.condition.isPascal || context.IsPascalExpression (entry.condition.text));
    bool  isSeen    = isFailure && entry.isFailureLogged;



    entry.isFailureLogged = entry.isFailureLogged || isFailure;
    return isSeen;
}





////////////////////////////////////////////////////////////////////////////////
//
//  BreakpointTable::TrySetCondition
//
////////////////////////////////////////////////////////////////////////////////

bool BreakpointTable::TrySetCondition (int id, const Expression & condition)
{
    auto  found = std::ranges::find_if (m_entries, [id] (const Breakpoint & entry) { return entry.id == id; });



    if (found != m_entries.end())
    {
        found->condition       = condition;
        found->isFailureLogged = false;
    }

    return found != m_entries.end();
}





////////////////////////////////////////////////////////////////////////////////
//
//  BreakpointTable::TrySetSymbol
//
////////////////////////////////////////////////////////////////////////////////

bool BreakpointTable::TrySetSymbol (int id, const std::string & symbol)
{
    bool  isFound = false;



    for (Breakpoint & entry : m_entries)
    {
        if (entry.id == id)
        {
            entry.symbol = symbol;
            isFound      = true;
        }
    }

    return isFound;
}





////////////////////////////////////////////////////////////////////////////////
//
//  BreakpointTable::TryMove
//
//  The entry starts at firstAt, in its bank, its range the same length.
//
////////////////////////////////////////////////////////////////////////////////

bool BreakpointTable::TryMove (int id, const DebugAddress & firstAt)
{
    Word  first   = firstAt.GetAddress();
    bool  isFound = false;



    for (Breakpoint & entry : m_entries)
    {
        if (entry.id == id)
        {
            for (Word & address : entry.moreAddresses)
            {
                address = (Word) (address + (first - entry.first));
            }

            entry.last  = (Word) (first + (entry.last - entry.first));
            entry.first = first;
            entry.space = firstAt;
            isFound     = true;
        }
    }

    RebuildAddressBits();
    return isFound;
}





////////////////////////////////////////////////////////////////////////////////
//
//  BreakpointTable::AddDisk
//
//  The condition is the user's IF alone: an RWTS or driver breakpoint's
//  request is in its spec, never in its condition.
//
////////////////////////////////////////////////////////////////////////////////

int BreakpointTable::AddDisk (const DiskBreakSpec & spec, const Expression & condition)
{
    Breakpoint  entry;



    entry.kind      = BreakpointKind::Disk;
    entry.disk      = spec;
    entry.condition = condition;
    return Add (entry);
}





////////////////////////////////////////////////////////////////////////////////
//
//  BreakpointTable::AddBasicLine
//
////////////////////////////////////////////////////////////////////////////////

int BreakpointTable::AddBasicLine (Word line)
{
    Breakpoint  entry;



    entry.kind  = BreakpointKind::BasicLine;
    entry.first = line;
    entry.last  = line;
    return Add (entry);
}





////////////////////////////////////////////////////////////////////////////////
//
//  BreakpointTable::AddBasicVariable
//
////////////////////////////////////////////////////////////////////////////////

int BreakpointTable::AddBasicVariable (const std::string & name)
{
    Breakpoint  entry;



    entry.kind      = BreakpointKind::BasicVariable;
    entry.basicName = name;
    return Add (entry);
}





////////////////////////////////////////////////////////////////////////////////
//
//  BreakpointTable::AddBasicError
//
////////////////////////////////////////////////////////////////////////////////

int BreakpointTable::AddBasicError()
{
    Breakpoint  entry;



    entry.kind = BreakpointKind::BasicError;
    return Add (entry);
}





////////////////////////////////////////////////////////////////////////////////
//
//  BreakpointTable::AddRegisterChange
//
////////////////////////////////////////////////////////////////////////////////

int BreakpointTable::AddRegisterChange (const RegisterChangeSpec & spec, const Expression & condition)
{
    Breakpoint  entry;



    entry.kind           = BreakpointKind::RegisterChange;
    entry.registerChange = spec;
    entry.condition      = condition;
    return Add (entry);
}





////////////////////////////////////////////////////////////////////////////////
//
//  BreakpointTable::AddPascal
//
////////////////////////////////////////////////////////////////////////////////

int BreakpointTable::AddPascal (const PascalBreakSpec & spec)
{
    static constexpr BreakpointKind  kKinds[] = { BreakpointKind::PascalCode, BreakpointKind::PascalLine, BreakpointKind::PascalChange, BreakpointKind::PascalError };
    Breakpoint                       entry;



    entry.kind       = kKinds[(int) spec.kind];
    entry.pascalSpec = spec;
    return Add (entry);
}





////////////////////////////////////////////////////////////////////////////////
//
//  BreakpointTable::SetPascalSpec
//
//  Moves a Pascal breakpoint to where its line's code is now.
//
////////////////////////////////////////////////////////////////////////////////

void BreakpointTable::SetPascalSpec (int id, const PascalBreakSpec & spec)
{
    auto  found = std::ranges::find (m_entries, id, &Breakpoint::id);



    if (found != m_entries.end())
    {
        found->pascalSpec = spec;
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  BreakpointTable::TryMatchInterpreter
//
////////////////////////////////////////////////////////////////////////////////

bool BreakpointTable::TryMatchInterpreter (const std::function<bool (const Breakpoint &)> & isMatch, const IDebugExpressionContext & context, int & hitId)
{
    bool                    isHit = false;
    std::optional<int32_t>  value;
    std::string             error;



    for (Breakpoint & entry : m_entries)
    {
        if (!entry.enabled || (!entry.IsBasic() && !entry.IsPascal()) || !isMatch (entry))
        {
            continue;
        }

        if (!ConditionContext::IsMet (entry.condition, context, std::nullopt, std::nullopt, value, error))
        {
            NoteFailure (entry, error);
            continue;
        }

        if (IsFailureSeen (entry, context, error))
        {
            continue;
        }

        ++entry.hits;
        NoteLog (entry, context);

        if (!entry.stops || isHit)
        {
            continue;
        }

        hitId = entry.id;
        isHit = true;
        m_lastConditionValue.reset();
        m_lastConditionError = error;
    }

    return isHit;
}





////////////////////////////////////////////////////////////////////////////////
//
//  BreakpointTable::TryMatchRegisterChange
//
////////////////////////////////////////////////////////////////////////////////

bool BreakpointTable::TryMatchRegisterChange (
    ChangedRegister                 reg,
    Byte                            previous,
    Byte                            value,
    const IDebugExpressionContext & context,
    int                           & hitId)
{
    bool                    isHit          = false;
    std::optional<int32_t>  conditionValue;



    for (Breakpoint & entry : m_entries)
    {
        bool  isEntry = entry.enabled && entry.kind == BreakpointKind::RegisterChange && entry.registerChange.has_value() &&
                        entry.registerChange->reg == reg;



        if (!isEntry || !RegisterChangeSpecText::IsMatch (*entry.registerChange, previous, value) ||
            !ConditionContext::IsMet (entry.condition, context, std::nullopt, std::nullopt, conditionValue))
        {
            continue;
        }

        ++entry.hits;
        NoteLog (entry, context);

        if (!entry.stops || isHit)
        {
            continue;
        }

        hitId                = entry.id;
        m_lastConditionValue = conditionValue;
        isHit                = true;
    }

    return isHit;
}





////////////////////////////////////////////////////////////////////////////////
//
//  BreakpointTable::HasRegisterChange
//
////////////////////////////////////////////////////////////////////////////////

bool BreakpointTable::HasRegisterChange() const
{
    return std::ranges::any_of (m_entries, [] (const Breakpoint & entry) { return entry.enabled && entry.kind == BreakpointKind::RegisterChange; });
}





////////////////////////////////////////////////////////////////////////////////
//
//  BreakpointTable::IsInterpreterStop
//
////////////////////////////////////////////////////////////////////////////////

bool BreakpointTable::IsInterpreterStop (const std::function<bool (const Breakpoint &)> & isMatch, const IDebugExpressionContext & context) const
{
    std::optional<int32_t>  value;
    std::string             error;



    //  A Pascal condition with no value stopped the machine once at the most.
    return std::ranges::any_of (m_entries, [&] (const Breakpoint & entry)
    {
        return entry.enabled && entry.stops && (entry.IsBasic() || entry.IsPascal()) && isMatch (entry) &&
               ConditionContext::IsMet (entry.condition, context, std::nullopt, std::nullopt, value, error) && (error.empty() || !entry.isFailureLogged);
    });
}





////////////////////////////////////////////////////////////////////////////////
//
//  BreakpointTable::TrySetResolved
//
//  An RWTS or driver breakpoint's routine: the address its vector has now.
//
////////////////////////////////////////////////////////////////////////////////

bool BreakpointTable::TrySetResolved (int id, std::optional<Word> routine)
{
    auto  found = std::find_if (m_entries.begin(), m_entries.end(), [id] (const Breakpoint & entry) { return entry.id == id; });
    bool  isCall = found != m_entries.end() && found->IsDiskCall();



    if (isCall)
    {
        found->resolved = routine;
    }

    return isCall;
}





////////////////////////////////////////////////////////////////////////////////
//
//  BreakpointTable::TryMatchDisk
//
////////////////////////////////////////////////////////////////////////////////

bool BreakpointTable::TryMatchDisk (
    const std::function<bool (const Breakpoint &)> & isMatch,
    const IDebugExpressionContext                   & context,
    int                                             & hitId,
    std::optional<int32_t>                          & conditionValue)
{
    bool                    isHit = false;
    std::optional<int32_t>  entryValue;
    std::string             error;



    for (Breakpoint & entry : m_entries)
    {
        bool  isTarget = entry.enabled && entry.kind == BreakpointKind::Disk && isMatch (entry);



        if (!isTarget)
        {
            continue;
        }

        if (!ConditionContext::IsMet (entry.condition, context, std::nullopt, std::nullopt, entryValue, error))
        {
            NoteFailure (entry, error);
            continue;
        }

        if (IsFailureSeen (entry, context, error))
        {
            continue;
        }

        ++entry.hits;
        NoteLog (entry, context);

        if (!entry.stops || isHit)
        {
            continue;
        }

        hitId          = entry.id;
        conditionValue = entryValue;
        isHit          = true;
    }

    return isHit;
}





////////////////////////////////////////////////////////////////////////////////
//
//  BreakpointTable::IsDiskStop
//
//  TryMatchDisk for a replay of history: no hit is counted.
//
////////////////////////////////////////////////////////////////////////////////

bool BreakpointTable::IsDiskStop (const std::function<bool (const Breakpoint &)> & isMatch, const IDebugExpressionContext & context) const
{
    std::optional<int32_t>  entryValue;



    return std::any_of (m_entries.begin(), m_entries.end(), [&] (const Breakpoint & entry)
    {
        return entry.enabled && entry.stops && entry.kind == BreakpointKind::Disk && isMatch (entry) &&
               ConditionContext::IsMet (entry.condition, context, std::nullopt, std::nullopt, entryValue);
    });
}





////////////////////////////////////////////////////////////////////////////////
//
//  BreakpointTable::AddCopy
//
////////////////////////////////////////////////////////////////////////////////

int BreakpointTable::AddCopy (const Breakpoint & entry)
{
    Breakpoint  copy = entry;



    copy.hits            = 0;
    copy.isFailureLogged = false;
    return Add (copy);
}





////////////////////////////////////////////////////////////////////////////////
//
//  BreakpointTable::TryAdopt
//
////////////////////////////////////////////////////////////////////////////////

bool BreakpointTable::TryAdopt (const Breakpoint & entry)
{
    Breakpoint  existing;



    if (TryFind (entry.id, existing))
    {
        return false;
    }

    m_entries.push_back (entry);
    std::sort (m_entries.begin(), m_entries.end(), [] (const Breakpoint & a, const Breakpoint & b) { return a.id < b.id; });
    RebuildAddressBits();
    return true;
}





////////////////////////////////////////////////////////////////////////////////
//
//  BreakpointTable::TryChangeId
//
////////////////////////////////////////////////////////////////////////////////

bool BreakpointTable::TryChangeId (int from, int to)
{
    Breakpoint  existing;
    auto  found = std::ranges::find_if (m_entries, [from] (const Breakpoint & entry) { return entry.id == from; });



    if (found == m_entries.end() || (from != to && TryFind (to, existing)))
    {
        return false;
    }

    found->id = to;
    std::sort (m_entries.begin(), m_entries.end(), [] (const Breakpoint & a, const Breakpoint & b) { return a.id < b.id; });
    RebuildAddressBits();
    return true;
}





////////////////////////////////////////////////////////////////////////////////
//
//  BreakpointTable::TryFind
//
////////////////////////////////////////////////////////////////////////////////

bool BreakpointTable::TryFind (int id, Breakpoint & entry) const
{
    for (const Breakpoint & candidate : m_entries)
    {
        if (candidate.id == id)
        {
            entry = candidate;
            return true;
        }
    }

    return false;
}





////////////////////////////////////////////////////////////////////////////////
//
//  BreakpointTable::HasEnabledStopCondition
//
////////////////////////////////////////////////////////////////////////////////

bool BreakpointTable::HasEnabledStopCondition() const
{
    return std::any_of (m_entries.begin(), m_entries.end(), [] (const Breakpoint & entry) { return entry.enabled; });
}





////////////////////////////////////////////////////////////////////////////////
//
//  BreakpointTable::TryMatchBeforeInstruction
//
//  Two passes keep the order of precedence: address entries first, through
//  the bitmap, then every other kind. A disk entry other than a call stops
//  only after an event, so it is passed over here without a test.
//
////////////////////////////////////////////////////////////////////////////////

bool BreakpointTable::TryMatchBeforeInstruction (
    Word                            pc,
    std::optional<Byte>             opcode,
    const IDebugExpressionContext & context,
    int                           & hitId)
{
    std::optional<Z80Opcode>  read;



    if (!m_addressBits[pc] && !m_has6502Other)
    {
        return false;
    }

    if (opcode.has_value())
    {
        read = Z80Opcode { 0, *opcode };
    }

    return TryMatchProcessor (DebugProcessor::M6502, pc, read, context, hitId);
}





////////////////////////////////////////////////////////////////////////////////
//
//  BreakpointTable::TryMatchBeforeZ80Instruction
//
////////////////////////////////////////////////////////////////////////////////

bool BreakpointTable::TryMatchBeforeZ80Instruction (Word pc, bool isHalted, int & hitId)
{
    return m_z80Context != nullptr && TryMatchProcessor (DebugProcessor::Z80, pc, ReadZ80Opcode (pc, isHalted), *m_z80Context, hitId);
}





////////////////////////////////////////////////////////////////////////////////
//
//  BreakpointTable::ReadZ80Opcode
//
//  The opcode at pc, read only when an enabled entry is for one.
//
////////////////////////////////////////////////////////////////////////////////

std::optional<Z80Opcode> BreakpointTable::ReadZ80Opcode (Word pc, bool isHalted) const
{
    std::array<Byte, Z80Disassembler::kMaxInstructionBytes>  bytes  = {};
    size_t                                                   count  = 0;
    Z80Opcode                                                opcode;



    if (!m_hasZ80Opcode || isHalted || m_z80Context == nullptr)
    {
        return std::nullopt;
    }

    while (count < bytes.size() && m_z80Context->TryPeek ((Word) (pc + count), bytes[count]))
    {
        count++;
    }

    return Z80Opcode::TryRead (std::span<const Byte> (bytes.data(), count), opcode) ? std::optional<Z80Opcode> (opcode) : std::nullopt;
}





////////////////////////////////////////////////////////////////////////////////
//
//  BreakpointTable::TryMatchProcessor
//
////////////////////////////////////////////////////////////////////////////////

bool BreakpointTable::TryMatchProcessor (
    DebugProcessor                  processor,
    Word                            pc,
    std::optional<Z80Opcode>        opcode,
    const IDebugExpressionContext & context,
    int                           & hitId)
{
    bool                    isAddressPass  = (processor == DebugProcessor::Z80) ? m_z80AddressBits[pc] : m_addressBits[pc];
    bool                    isHit          = false;
    std::optional<int32_t>  conditionValue;
    std::string             conditionError;



    for (int pass = isAddressPass ? 0 : 1; pass < 2; ++pass)
    {
        for (Breakpoint & entry : m_entries)
        {
            bool  isAddressKind = entry.kind == BreakpointKind::Address;
            bool  isDiskEvent   = entry.kind == BreakpointKind::Disk && !entry.IsDiskCall();



            if (!entry.enabled || entry.processor != processor || isAddressKind != (pass == 0) || isDiskEvent)
            {
                continue;
            }

            if (TryMatchEntry (entry, entry.resolved, pc, opcode, context, conditionValue, conditionError))
            {
                if (IsFailureSeen (entry, context, conditionError))
                {
                    continue;
                }

                ++entry.hits;
                NoteLog (entry, context);

                if (!entry.stops || isHit)
                {
                    continue;
                }

                hitId                = entry.id;
                m_lastConditionValue = conditionValue;
                m_lastConditionError = conditionError;
                isHit                = true;
            }
            else
            {
                NoteFailure (entry, conditionError);
            }
        }
    }

    return isHit;
}





////////////////////////////////////////////////////////////////////////////////
//
//  BreakpointTable::TryMatchInterrupt
//
////////////////////////////////////////////////////////////////////////////////

bool BreakpointTable::TryMatchInterrupt (const IDebugExpressionContext & context, int & hitId)
{
    bool                    isHit = false;
    std::optional<int32_t>  value;
    std::string             error;



    for (Breakpoint & entry : m_entries)
    {
        if (!entry.enabled || entry.kind != BreakpointKind::Interrupt)
        {
            continue;
        }

        if (!ConditionContext::IsMet (entry.condition, context, std::nullopt, std::nullopt, value, error))
        {
            NoteFailure (entry, error);
            continue;
        }

        if (IsFailureSeen (entry, context, error))
        {
            continue;
        }

        ++entry.hits;
        NoteLog (entry, context);

        if (!entry.stops || isHit)
        {
            continue;
        }

        hitId = entry.id;
        isHit = true;
        m_lastConditionValue.reset();
        m_lastConditionError = error;
    }

    return isHit;
}





////////////////////////////////////////////////////////////////////////////////
//
//  BreakpointTable::TryMatchWrite
//
//  The write has already happened, so the address holds value; ACCESS and
//  VALUE give the address and the byte to the IF expression.
//
////////////////////////////////////////////////////////////////////////////////

bool BreakpointTable::TryMatchWrite (
    const ProcessorAddress        & address,
    Byte                            value,
    const IDebugExpressionContext & context,
    int                           & hitId,
    std::optional<int32_t>        & conditionValue)
{
    bool                    isHit = false;
    std::optional<int32_t>  entryValue;
    std::string             error;



    for (Breakpoint & entry : m_entries)
    {
        bool                             isTarget  = entry.enabled && entry.kind == BreakpointKind::MemoryValue && address.IsInRange (entry.processor, entry.first, entry.last) && entry.value == value &&
                                                     IsInSpace (entry, address);
        const IDebugExpressionContext  & registers = GetContext (entry, context);



        if (!isTarget)
        {
            continue;
        }

        if (!ConditionContext::IsMet (entry.condition, registers, address.Get (entry.processor), value, entryValue, error))
        {
            NoteFailure (entry, error);
            continue;
        }

        if (IsFailureSeen (entry, context, error))
        {
            continue;
        }

        ++entry.hits;
        NoteLog (entry, registers);

        if (!entry.stops || isHit)
        {
            continue;
        }

        hitId          = entry.id;
        conditionValue = entryValue;
        isHit          = true;
    }

    return isHit;
}





////////////////////////////////////////////////////////////////////////////////
//
//  BreakpointTable::TryFindStopBefore
//
////////////////////////////////////////////////////////////////////////////////

bool BreakpointTable::TryFindStopBefore (
    Word                               pc,
    std::optional<Byte>                opcode,
    const IDebugExpressionContext    & context,
    const std::map<int, Word>        * routines,
    int                              & outId,
    std::optional<int32_t>           & outConditionValue) const
{
    std::optional<Z80Opcode>  read = opcode.has_value() ? std::optional<Z80Opcode> ({ 0, *opcode }) : std::nullopt;
    std::string               conditionError;



    for (const Breakpoint & entry : m_entries)
    {
        auto                 found       = (routines != nullptr) ? routines->find (entry.id) : std::map<int, Word>::const_iterator();
        std::optional<Word>  routine     = (routines == nullptr) ? entry.resolved
                                         : (found != routines->end()) ? std::optional<Word> (found->second)
                                         :                              std::nullopt;
        bool                 isDiskEvent = entry.kind == BreakpointKind::Disk && !entry.IsDiskCall();



        if (entry.enabled && entry.stops && entry.processor == DebugProcessor::M6502 && !isDiskEvent && TryMatchEntry (entry, routine, pc, read, context, outConditionValue, conditionError))
        {
            outId = entry.id;
            return true;
        }
    }

    return false;
}





////////////////////////////////////////////////////////////////////////////////
//
//  BreakpointTable::TryFindStopBeforeZ80
//
////////////////////////////////////////////////////////////////////////////////

bool BreakpointTable::TryFindStopBeforeZ80 (
    Word                       pc,
    bool                       isHalted,
    int                      & outId,
    std::optional<int32_t>   & outConditionValue) const
{
    std::optional<Z80Opcode>  opcode = ReadZ80Opcode (pc, isHalted);
    std::string               conditionError;



    if (m_z80Context == nullptr)
    {
        return false;
    }

    for (const Breakpoint & entry : m_entries)
    {
        if (entry.enabled && entry.stops && entry.processor == DebugProcessor::Z80 &&
            TryMatchEntry (entry, entry.resolved, pc, opcode, *m_z80Context, outConditionValue, conditionError))
        {
            outId = entry.id;
            return true;
        }
    }

    return false;
}





////////////////////////////////////////////////////////////////////////////////
//
//  BreakpointTable::TryFindStopOnWrite
//
////////////////////////////////////////////////////////////////////////////////

bool BreakpointTable::TryFindStopOnWrite (
    const ProcessorAddress           & address,
    Byte                               value,
    const IDebugExpressionContext    & context,
    int                              & outId,
    std::optional<int32_t>           & outConditionValue) const
{
    for (const Breakpoint & entry : m_entries)
    {
        bool  isTarget = entry.enabled && entry.stops && entry.kind == BreakpointKind::MemoryValue && address.IsInRange (entry.processor, entry.first, entry.last) &&
                         entry.value == value && IsInSpace (entry, address);



        if (isTarget && ConditionContext::IsMet (entry.condition, GetContext (entry, context), address.Get (entry.processor), value, outConditionValue))
        {
            outId = entry.id;
            return true;
        }
    }

    return false;
}





////////////////////////////////////////////////////////////////////////////////
//
//  BreakpointTable::TryMatchEntry
//
//  An address entry's IF expression is evaluated only once PC is in its
//  range, so a false one costs nothing elsewhere. An RWTS or driver entry
//  matches at its routine when the call's request equals its spec's, and
//  only then is its IF expression evaluated.
//
////////////////////////////////////////////////////////////////////////////////

bool BreakpointTable::TryMatchEntry (
    const Breakpoint              & entry,
    std::optional<Word>             routine,
    Word                            pc,
    std::optional<Z80Opcode>        opcode,
    const IDebugExpressionContext & context,
    std::optional<int32_t>        & conditionValue,
    std::string                   & conditionError) const
{
    int32_t      value = 0;
    std::string  error;
    HRESULT      hr    = S_OK;



    conditionValue.reset();
    conditionError.clear();

    switch (entry.kind)
    {
    case BreakpointKind::Address:
        return entry.IsExecutionAt (pc) && IsInSpace (entry, pc) &&
               ConditionContext::IsMet (entry.condition, context, std::nullopt, std::nullopt, conditionValue, conditionError);

    case BreakpointKind::Opcode:
    case BreakpointKind::Brk:
        return opcode == Z80Opcode { entry.opcodePrefix, entry.opcode } &&
               ConditionContext::IsMet (entry.condition, context, std::nullopt, std::nullopt, conditionValue, conditionError);

    case BreakpointKind::Register:
        hr = DebugExpressionEvaluator::Evaluate (entry.condition, context, value, error);
        return SUCCEEDED (hr) && value != 0;

    case BreakpointKind::Disk:
        return entry.IsDiskCall() && routine == pc && DiskCallVector::IsRequestMatch (*entry.disk, m_mainDiskSlot, context) &&
               ConditionContext::IsMet (entry.condition, context, std::nullopt, std::nullopt, conditionValue, conditionError);

    default:
        return false;
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  BreakpointTable::Add
//
////////////////////////////////////////////////////////////////////////////////

int BreakpointTable::Add (Breakpoint entry)
{
    entry.id = m_nextId++;
    m_entries.push_back (entry);
    RebuildAddressBits();
    return entry.id;
}





////////////////////////////////////////////////////////////////////////////////
//
//  BreakpointTable::RebuildAddressBits
//
////////////////////////////////////////////////////////////////////////////////

void BreakpointTable::RebuildAddressBits()
{
    std::ranges::fill (m_addressBits,    false);
    std::ranges::fill (m_z80AddressBits, false);
    m_hasZ80Opcode = std::ranges::any_of (m_entries, [] (const Breakpoint & entry) { return entry.enabled && entry.kind == BreakpointKind::Opcode && entry.processor == DebugProcessor::Z80; });
    m_has6502Other = std::ranges::any_of (m_entries, [] (const Breakpoint & entry) { return entry.enabled && entry.kind != BreakpointKind::Address && entry.processor == DebugProcessor::M6502; });

    for (const Breakpoint & entry : m_entries)
    {
        if (!entry.enabled || entry.kind != BreakpointKind::Address)
        {
            continue;
        }

        std::vector<bool>  & bits = (entry.processor == DebugProcessor::Z80) ? m_z80AddressBits : m_addressBits;



        for (int address = entry.first; address <= entry.last; ++address)
        {
            bits[address] = true;
        }

        for (Word address : entry.moreAddresses)
        {
            bits[address] = true;
        }
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  BreakpointTable::IsInSpace
//
//  An entry in the current view matches its addresses in every bank. One in
//  a bank or space matches only when the access resolves there; the target
//  is asked only for such an entry, so a machine without banks pays nothing.
//
////////////////////////////////////////////////////////////////////////////////

bool BreakpointTable::IsInSpace (const Breakpoint & entry, const ProcessorAddress & address) const
{
    if (entry.space.IsCurrentView())
    {
        return true;
    }

    return m_target != nullptr && address.m6502.has_value() && entry.space.IsInScope (m_target->ResolveCurrentView (*address.m6502));
}




