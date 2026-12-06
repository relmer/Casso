#include "Pch.h"

#include "FileTypes/Listing6502.h"
#include "FileTypes/Disassembler65816.h"
#include "FileTypes/ListingData.h"





//  The branches, which go to the address their operand refers to: the
//  6502's, the 65C02's BRA, and the Rockwell and WDC bit branches.
static constexpr const char *  s_kBranches[] =
{
    "BPL", "BMI", "BVC", "BVS", "BCC", "BCS", "BNE", "BEQ", "BRA",
};

static constexpr const char *  s_kBitBranchPrefixes[] =
{
    "BBR", "BBS",
};

//  The instructions after which execution doesn't go on to the next byte.
static constexpr const char *  s_kEnds[] =
{
    "RTS", "RTI", "JMP", "BRA",
};

//  Text as Merlin writes it: between double quotes with the high bit set,
//  single quotes without.
static constexpr ListingDataStyle  s_kDataStyle = { false, true, '\'', '"' };





////////////////////////////////////////////////////////////////////////////////
//
//  Listing6502::List
//
////////////////////////////////////////////////////////////////////////////////

void Listing6502::List (
    std::span<const Byte>                  bytes,
    Word                                   origin,
    const Microcode                      * instructionSet,
    const DisassemblyContext             & options,
    std::vector<DisassembledInstruction> & outLines,
    std::map<Word, std::string>          & outLabels)
{
    State  state;



    state.bytes          = bytes;
    state.origin         = origin;
    state.instructionSet = instructionSet;
    state.options        = &options;

    if (instructionSet == nullptr || bytes.empty())
    {
        return;
    }

    FindCode  (state);
    AddLabels (state);
    Walk      (state);

    outLines = std::move (state.lines);

    for (const auto & [address, label] : state.labels)
    {
        outLabels.emplace ((Word) address, label);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  Listing6502::FindCode
//
//  Code is followed from the program's start, then each run of bytes on no
//  path is decoded on trial, from each address in it that the code refers
//  to as well. When a branch goes into the middle of an instruction, the
//  bytes it goes past aren't 6502 code, so the code is found again with
//  those bytes left out.
//
////////////////////////////////////////////////////////////////////////////////

void Listing6502::FindCode (State & state)
{
    bool  retrace = true;



    while (retrace)
    {
        TraceTarget  target { state };
        CodeTracer   tracer { target, state.origin, state.origin + (uint32_t) state.bytes.size() };

        for (const auto & [start, end] : state.skipped)
        {
            tracer.MarkData (start, end - start);
        }

        tracer.Follow (state.origin);

        state.code = tracer.GetInstructions();
        state.mliCalls.clear();
        tracer.FollowGaps (GetReferences (state));

        state.code = tracer.GetInstructions();

        for (const auto & [address, length] : tracer.GetInlineData())
        {
            state.mliCalls.insert (address);
        }

        retrace = AddSkips (state);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  Listing6502::AddSkips
//
//  Each branch, JSR or JMP into the middle of an instruction. The bytes it
//  goes past start after the branch when it is a few bytes ahead, as when
//  a IIgs check skips one 65816 instruction, or else at the instruction it
//  lands in. Returns whether any are new.
//
////////////////////////////////////////////////////////////////////////////////

bool Listing6502::AddSkips (State & state)
{
    bool  added = false;



    for (const auto & [address, widths] : state.code)
    {
        DisassembledInstruction  line;
        std::optional<Word>      operand;
        auto                     before  = state.code.end();
        uint32_t                 next    = 0;
        uint32_t                 start   = 0;

        if (!Disassembler::TryDecodeOne (state.bytes, address - state.origin, state.origin, state.instructionSet, *state.options, line))
        {
            continue;
        }

        operand = Disassembler::GetOperandAddress (state.instructionSet, line);
        next    = address + (uint32_t) line.bytes.size();

        if (!operand.has_value() || !IsInProgram (state, *operand) || state.code.contains (*operand) ||
            (!IsBranch (line) && line.bytes[0] != kJsr && line.bytes[0] != kJmp))
        {
            continue;
        }

        before = state.code.upper_bound (*operand);

        if (before == state.code.begin())
        {
            continue;
        }

        --before;

        if (!Disassembler::TryDecodeOne (state.bytes, before->first - state.origin, state.origin, state.instructionSet, *state.options, line) ||
            *operand >= before->first + line.bytes.size())
        {
            continue;
        }

        start = (next <= before->first && *operand - next <= kMaxSkip) ? next : before->first;

        if (!state.skipped.contains (start))
        {
            state.skipped.emplace (start, *operand);
            added = true;
        }
    }

    return added;
}





////////////////////////////////////////////////////////////////////////////////
//
//  Listing6502::GetReferences
//
//  The addresses in the program that its code and MLI parameter lists refer
//  to.
//
////////////////////////////////////////////////////////////////////////////////

std::set<uint32_t> Listing6502::GetReferences (const State & state)
{
    std::set<uint32_t>  references;



    for (const auto & [address, widths] : state.code)
    {
        DisassembledInstruction  line;
        std::optional<Word>      operand;

        if (!Disassembler::TryDecodeOne (state.bytes, address - state.origin, state.origin, state.instructionSet, *state.options, line))
        {
            continue;
        }

        operand = Disassembler::GetOperandAddress (state.instructionSet, line);

        if (operand.has_value() && IsInProgram (state, *operand))
        {
            references.insert (*operand);
        }
    }

    for (uint32_t call : state.mliCalls)
    {
        uint32_t  at = call - state.origin;

        if (at + kMliBytes <= state.bytes.size())
        {
            Word  list = (Word) (state.bytes[at + 1] | (state.bytes[at + 2] << 8));

            if (IsInProgram (state, list))
            {
                references.insert (list);
            }
        }
    }

    return references;
}





////////////////////////////////////////////////////////////////////////////////
//
//  Listing6502::AddLabels
//
//  An address the program refers to is labeled where a line starts there: at
//  an instruction, or in data. An address inside an instruction or an MLI
//  call stays a number.
//
////////////////////////////////////////////////////////////////////////////////

void Listing6502::AddLabels (State & state)
{
    for (uint32_t reference : GetReferences (state))
    {
        auto                     before = state.code.upper_bound (reference);
        DisassembledInstruction  line;
        bool                     inside = false;

        if (!state.code.contains (reference) && before != state.code.begin())
        {
            --before;
            inside = Disassembler::TryDecodeOne (state.bytes, before->first - state.origin, state.origin, state.instructionSet, *state.options, line) &&
                     reference < before->first + line.bytes.size();
        }

        for (uint32_t call : state.mliCalls)
        {
            inside |= reference > call && reference < call + kMliBytes;
        }

        if (!inside)
        {
            state.labels.emplace (reference, ListingData::MakeLabel (reference));
        }
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  Listing6502::Walk
//
////////////////////////////////////////////////////////////////////////////////

void Listing6502::Walk (State & state)
{
    uint32_t  address = state.origin;
    uint32_t  end     = state.origin + (uint32_t) state.bytes.size();



    while (address < end)
    {
        DisassembledInstruction  line;
        uint32_t                 at   = address - state.origin;

        if (state.code.contains (address))
        {
            Disassembler::TryDecodeOne (state.bytes, at, state.origin, state.instructionSet, *state.options, line);
            ApplyLabel (state, line);
            state.lines.push_back (line);
            address += (uint32_t) line.bytes.size();
            continue;
        }

        if (state.mliCalls.contains (address))
        {
            AddMliCall (state, address);
            continue;
        }

        if (state.skipped.contains (address))
        {
            AddSkipped (state, address);
            continue;
        }

        line = ListingData::MakeLine (state.bytes, state.origin, at, GetDataLimit (state, address) - state.origin, s_kDataStyle);
        state.lines.push_back (line);
        address = state.origin + at;
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  Listing6502::AddMliCall
//
//  The call number, with the call's name, and the parameter list's address.
//
////////////////////////////////////////////////////////////////////////////////

void Listing6502::AddMliCall (State & state, uint32_t & ioAddress)
{
    uint32_t                 at         = ioAddress - state.origin;
    DisassembledInstruction  call;
    DisassembledInstruction  parameters;
    Word                     list       = 0;
    auto                     label      = state.labels.end();



    call.address   = (Word) ioAddress;
    call.bytes     = { state.bytes[at] };
    call.mnemonic  = Disassembler::kByteDirective;
    call.operand   = "$" + Disassembler::FormatHexByte (state.bytes[at]);
    call.isDefined = true;

    if (state.options->mliCalls != nullptr && state.options->mliCalls->contains (state.bytes[at]))
    {
        call.comment = state.options->mliCalls->at (state.bytes[at]);
    }

    list  = (Word) (state.bytes[at + 1] | (state.bytes[at + 2] << 8));
    label = state.labels.find (list);

    parameters.address   = (Word) (ioAddress + 1);
    parameters.bytes     = { state.bytes[at + 1], state.bytes[at + 2] };
    parameters.mnemonic  = Disassembler::kWordDirective;
    parameters.operand   = (label != state.labels.end()) ? label->second : "$" + Disassembler::FormatHexWord (list);
    parameters.isDefined = true;

    state.lines.push_back (call);
    state.lines.push_back (parameters);
    ioAddress += kMliBytes;
}





////////////////////////////////////////////////////////////////////////////////
//
//  Listing6502::AddSkipped
//
//  Bytes a branch goes past, as one 65816 instruction when they decode as
//  exactly one, or else as data.
//
////////////////////////////////////////////////////////////////////////////////

void Listing6502::AddSkipped (State & state, uint32_t & ioAddress)
{
    uint32_t  end = state.skipped.at (ioAddress);
    uint32_t  at  = ioAddress - state.origin;



    for (bool wide : { true, false })
    {
        DisassembledInstruction  line;
        bool                     wideM = wide;
        bool                     wideX = wide;

        if (Disassembler65816::TryDecodeOne (state.bytes, at, state.origin, false, wideM, wideX, line) && line.bytes.size() == end - ioAddress)
        {
            line.comment = "65816";
            state.lines.push_back (line);
            ioAddress = end;
            return;
        }
    }

    while (state.origin + at < end)
    {
        state.lines.push_back (ListingData::MakeLine (state.bytes, state.origin, at, end - state.origin, s_kDataStyle));
    }

    ioAddress = end;
}





////////////////////////////////////////////////////////////////////////////////
//
//  Listing6502::ApplyLabel
//
////////////////////////////////////////////////////////////////////////////////

void Listing6502::ApplyLabel (const State & state, DisassembledInstruction & ioLine)
{
    std::optional<Word>  operand = Disassembler::GetOperandAddress (state.instructionSet, ioLine);
    auto                 label   = operand.has_value() ? state.labels.find (*operand) : state.labels.end();



    if (label != state.labels.end())
    {
        ListingData::ReplaceNumber (ioLine.operand, label->second);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  Listing6502::GetDataLimit
//
//  The end of the data at `address`: the next label, instruction or MLI
//  call, or the end of the program.
//
////////////////////////////////////////////////////////////////////////////////

uint32_t Listing6502::GetDataLimit (const State & state, uint32_t address)
{
    uint32_t  limit = state.origin + (uint32_t) state.bytes.size();
    auto      label = state.labels.upper_bound (address);
    auto      code  = state.code.upper_bound (address);
    auto      call  = state.mliCalls.upper_bound (address);
    auto      skip  = state.skipped.upper_bound (address);



    limit = (label != state.labels.end())   ? (std::min) (limit, label->first) : limit;
    limit = (code  != state.code.end())     ? (std::min) (limit, code->first)  : limit;
    limit = (call  != state.mliCalls.end()) ? (std::min) (limit, *call)        : limit;
    limit = (skip  != state.skipped.end())  ? (std::min) (limit, skip->first)  : limit;

    return limit;
}





////////////////////////////////////////////////////////////////////////////////
//
//  Listing6502::IsBranch
//
////////////////////////////////////////////////////////////////////////////////

bool Listing6502::IsBranch (const DisassembledInstruction & line)
{
    return std::ranges::any_of (s_kBranches,          [&] (const char * name)   { return line.mnemonic == name; }) ||
           std::ranges::any_of (s_kBitBranchPrefixes, [&] (const char * prefix) { return line.mnemonic.starts_with (prefix); });
}





////////////////////////////////////////////////////////////////////////////////
//
//  Listing6502::TraceTarget::TryRead
//
////////////////////////////////////////////////////////////////////////////////

bool Listing6502::TraceTarget::TryRead (uint32_t address, Byte & outValue) const
{
    if (!IsInProgram (m_state, address))
    {
        return false;
    }

    outValue = m_state.bytes[address - m_state.origin];
    return true;
}





////////////////////////////////////////////////////////////////////////////////
//
//  Listing6502::TraceTarget::TryStep
//
//  A BRK, or an opcode the processor doesn't have, is not code.
//
////////////////////////////////////////////////////////////////////////////////

bool Listing6502::TraceTarget::TryStep (uint32_t address, CodeWidths & ioWidths, CodeStep & outStep) const
{
    DisassembledInstruction  line;
    std::optional<Word>      operand;
    Byte                     opcode  = 0;
    uint32_t                 at      = address - m_state.origin;



    (void) ioWidths;

    if (!IsInProgram (m_state, address) || m_state.bytes[at] == kBrk ||
        !Disassembler::TryDecodeOne (m_state.bytes, at, m_state.origin, m_state.instructionSet, *m_state.options, line))
    {
        return false;
    }

    opcode                = line.bytes[0];
    operand               = Disassembler::GetOperandAddress (m_state.instructionSet, line);
    outStep.length        = (uint32_t) line.bytes.size();
    outStep.looksLikeData = Disassembler::IsUndocumented (m_state.instructionSet, opcode);
    outStep.stops         = std::ranges::any_of (s_kEnds, [&] (const char * name) { return line.mnemonic == name; });

    if (IsBranch (line) && operand.has_value())
    {
        outStep.targets.push_back (*operand);
        outStep.looksLikeData |= !IsInProgram (m_state, *operand);
    }

    if ((opcode == kJsr || opcode == kJmp) && operand.has_value())
    {
        outStep.targets.push_back (*operand);
        outStep.looksLikeData |= !IsInProgram (m_state, *operand) && !IsOutsideCall (*operand);

        if (opcode == kJsr && m_state.options->mliEntry.has_value() && *operand == *m_state.options->mliEntry)
        {
            outStep.inlineData = kMliBytes;
        }
    }

    return true;
}





////////////////////////////////////////////////////////////////////////////////
//
//  Listing6502::TraceTarget::IsOutsideCall
//
//  Whether a JSR or JMP outside the program goes somewhere code is: the ROM
//  and I/O, page 3's vectors, the ProDOS global page and BASIC.SYSTEM's, or
//  an address with a name.
//
////////////////////////////////////////////////////////////////////////////////

bool Listing6502::TraceTarget::IsOutsideCall (Word target) const
{
    const std::map<Word, std::string>  * symbols = m_state.options->symbols;



    return target >= kGlobals || (target >= kPage3 && target < kPage4) || (symbols != nullptr && symbols->contains (target));
}
