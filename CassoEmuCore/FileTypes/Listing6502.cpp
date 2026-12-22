#include "Pch.h"

#include "FileTypes/Listing6502.h"
#include "FileTypes/CodeWalk6502.h"
#include "FileTypes/Disassembler65816.h"
#include "FileTypes/ListingData.h"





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

    FindCode (state);
    Walk     (state);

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
//  Code is followed from the program's start, and each run of bytes on no
//  path is then decoded on trial. An address the program refers to is labeled
//  where a line starts there: at an instruction, or in data. An address
//  inside an instruction or an MLI call stays a number.
//
////////////////////////////////////////////////////////////////////////////////

void Listing6502::FindCode (State & state)
{
    CodeWalkHints  hints { .triesGaps = true };
    CodeWalk6502   walk  { state.bytes, state.origin, state.instructionSet, *state.options, hints };



    walk.FindCode();

    state.code     = walk.GetInstructions();
    state.mliCalls = walk.GetMliCalls();
    state.skipped  = walk.GetSkipped();

    for (uint32_t reference : walk.GetReferences())
    {
        if (walk.CanStartLine (reference))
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
    ioAddress += CodeWalk6502::kMliBytes;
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
