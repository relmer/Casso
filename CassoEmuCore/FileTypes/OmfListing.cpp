#include "Pch.h"

#include "FileTypes/OmfListing.h"
#include "Core/TextEncoding.h"
#include "FileTypes/Disassembler65816.h"
#include "FileTypes/IigsCalls.h"





//  The opcodes whose absolute or long operand is the address code goes to:
//  JSR, JMP, JSL, JML and their indirect forms.
static constexpr Byte  s_kJumpOpcodes[] =
{
    0x20, 0x4C, 0x22, 0x5C, 0xFC, 0x6C, 0x7C, 0xDC,
};

//  The opcodes after which execution doesn't go on to the next byte: RTS,
//  RTL, RTI and the indirect JMPs.
static constexpr Byte  s_kEndOpcodes[] =
{
    0x60, 0x6B, 0x40, 0x6C, 0x7C, 0xDC,
};

//  BRK, COP, WDM and STP: rare in real code, and the usual result of
//  decoding zeros and other data.
static constexpr Byte  s_kStrayOpcodes[] =
{
    0x00, 0x02, 0x42, 0xDB,
};





////////////////////////////////////////////////////////////////////////////////
//
//  OmfListing::List
//
////////////////////////////////////////////////////////////////////////////////

void OmfListing::List (const OmfSegmentImage & image, uint32_t origin, bool code, std::vector<std::wstring> & outLines)
{
    State  state;



    state.image  = &image;
    state.origin = origin;
    state.labels = image.labels;

    CollectTargets (state);

    if (code)
    {
        FindCode (state);
        WalkCode (state);
        AddBranchLabels (state);
    }
    else
    {
        WalkData (state);
    }

    Emit (state, outLines);
}





////////////////////////////////////////////////////////////////////////////////
//
//  OmfListing::CollectTargets
//
//  A relocation in this segment of the address or its bank is a label at
//  the offset it refers to. A label no JSR, JMP, JSL or JML goes to that
//  starts a Pascal string is the string.
//
////////////////////////////////////////////////////////////////////////////////

void OmfListing::CollectTargets (State & state)
{
    std::span<const Byte>  bytes = state.image->bytes;
    std::set<uint32_t> &   jumps = state.jumps;



    state.covered.assign (bytes.size(), false);

    for (const OmfRelocation & relocation : state.image->relocations)
    {
        state.fields.emplace (relocation.offset, relocation);

        if (relocation.size == kPointerSize && relocation.shift == 0 && relocation.offset + kPointerSize <= bytes.size())
        {
            state.pointers.insert (relocation.offset);
            std::fill_n (state.covered.begin() + relocation.offset, kPointerSize, true);
        }

        if (relocation.segment != 0 || relocation.value >= bytes.size() || (relocation.shift != 0 && relocation.shift != kBankShift))
        {
            continue;
        }

        state.labels.emplace (relocation.value, MakeLabel (state.origin + relocation.value));

        if (IsJumpOperand (bytes, relocation.offset))
        {
            jumps.insert (relocation.value);
        }
    }

    for (const auto & [offset, label] : state.labels)
    {
        size_t  length = 0;

        if (!jumps.contains (offset) && !state.pointers.contains (offset) && TryGetPascalString (bytes, offset, length))
        {
            state.strings.emplace (offset, length);
            std::fill_n (state.covered.begin() + offset, 1 + length, true);
        }
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  OmfListing::FindCode
//
//  Code is followed from the segment's start and each relocated jump target,
//  then each run of bytes not reached is tried, until no trial succeeds.
//
////////////////////////////////////////////////////////////////////////////////

void OmfListing::FindCode (State & state)
{
    bool  found = true;



    TryTrace (state, 0, false);

    for (uint32_t target : state.jumps)
    {
        TryTrace (state, target, false);
    }

    while (found)
    {
        found = false;

        for (uint32_t start : GetTrialStarts (state))
        {
            if (!state.covered[start] && TryTrace (state, start, true))
            {
                found = true;
            }
        }
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  OmfListing::GetTrialStarts
//
//  In each run of bytes not yet reached: its first byte, its first byte that
//  isn't zero, and each label in it.
//
////////////////////////////////////////////////////////////////////////////////

std::vector<uint32_t> OmfListing::GetTrialStarts (const State & state)
{
    std::span<const Byte>  bytes = state.image->bytes;
    std::vector<uint32_t>  starts;
    uint32_t               at    = 0;



    while (at < bytes.size())
    {
        uint32_t  end     = at;
        uint32_t  nonzero = at;

        if (state.covered[at])
        {
            at++;
            continue;
        }

        for (; end < bytes.size() && !state.covered[end]; end++)
        {
        }

        for (; nonzero < end && bytes[nonzero] == 0; nonzero++)
        {
        }

        starts.push_back (at);

        if (nonzero != at && nonzero < end)
        {
            starts.push_back (nonzero);
        }

        for (auto label = state.labels.upper_bound (at); label != state.labels.end() && label->first < end; ++label)
        {
            starts.push_back (label->first);
        }

        at = end;
    }

    return starts;
}





////////////////////////////////////////////////////////////////////////////////
//
//  OmfListing::TryTrace
//
//  Follows code from `start` along each branch. A trial succeeds only if
//  every path ends in a return, a jump or code already found, and nothing on
//  the way looks like data; what it found is kept only then. Following
//  code that isn't a trial always succeeds, keeping what it reached.
//
////////////////////////////////////////////////////////////////////////////////

bool OmfListing::TryTrace (State & state, uint32_t start, bool trial)
{
    Trace  trace;



    if (start >= state.covered.size())
    {
        return false;
    }

    trace.covered = state.covered;
    trace.pending.push_back (Pending { start });

    while (!trace.pending.empty())
    {
        Pending  from = trace.pending.back();

        trace.pending.pop_back();

        if (!TracePath (state, from, trial, trace))
        {
            return false;
        }
    }

    state.covered = std::move (trace.covered);
    state.code.merge (trace.code);
    state.osCalls.merge (trace.osCalls);

    return true;
}





////////////////////////////////////////////////////////////////////////////////
//
//  OmfListing::TracePath
//
//  Decodes from `from` until the code returns or jumps, adding each branch
//  and relocated call target to the pending list. A JSL to GS/OS returns
//  past its call number and parameter block, except QUIT; a JSL to the
//  toolbox with SysFailMgr in X doesn't return.
//
////////////////////////////////////////////////////////////////////////////////

bool OmfListing::TracePath (const State & state, const Pending & from, bool trial, Trace & ioTrace)
{
    std::span<const Byte>  bytes  = state.image->bytes;
    uint32_t               at     = from.offset;
    Widths                 widths = from.widths;
    std::optional<Word>    loadX;



    while (true)
    {
        DisassembledLine     line;
        Widths               start  = widths;
        Byte                 opcode = 0;
        uint32_t             next   = 0;
        std::optional<Word>  target;
        auto                 field  = state.fields.end();

        if (at >= bytes.size())
        {
            return !trial;
        }

        if (ioTrace.code.contains (at) || state.code.contains (at))
        {
            return true;
        }

        opcode = bytes[at];

        if (ioTrace.covered[at] ||
            std::ranges::find (s_kStrayOpcodes, opcode) != std::end (s_kStrayOpcodes) ||
            !Disassembler65816::TryDecodeOne (bytes, at, (Word) state.origin, true, widths.wideM, widths.wideX, line) ||
            at + line.bytes.size() > GetNextBoundary (state, at) ||
            std::any_of (ioTrace.covered.begin() + at + 1, ioTrace.covered.begin() + at + line.bytes.size(), [] (bool b) { return b; }) ||
            (trial && !IsPlausible (state, at, line)))
        {
            return !trial;
        }

        if (trial && ++ioTrace.count > kMaxTrialCount)
        {
            return false;
        }

        ioTrace.code.emplace (at, start);
        std::fill_n (ioTrace.covered.begin() + at, line.bytes.size(), true);
        next   = at + (uint32_t) line.bytes.size();
        target = Disassembler65816::GetBranchTarget (line);

        if (target.has_value())
        {
            uint32_t  offset = (Word) (*target - (Word) state.origin);

            if (offset < bytes.size())
            {
                ioTrace.pending.push_back (Pending { offset, widths });
            }
            else if (trial)
            {
                return false;
            }

            if (opcode == kBra || opcode == kBrl)
            {
                return true;
            }
        }

        if (std::ranges::find (s_kEndOpcodes, opcode) != std::end (s_kEndOpcodes))
        {
            return true;
        }

        if (opcode == kJsr || opcode == kJmp || opcode == kJsl || opcode == kJml)
        {
            field = state.fields.find (at + 1);

            if (field != state.fields.end() && field->second.segment == 0 && field->second.shift == 0 && field->second.value < bytes.size())
            {
                ioTrace.pending.push_back (Pending { field->second.value, widths });
            }

            if (opcode == kJmp || opcode == kJml)
            {
                return true;
            }
        }

        if (opcode == kJsl)
        {
            uint32_t  entry = ReadField (line.bytes, 1, 3);

            if (entry == IigsCalls::kOsEntry && next + kOsCallBytes <= bytes.size())
            {
                Word  number = (Word) ReadField (bytes, next, kOsCallSize);

                ioTrace.osCalls.insert (next);
                std::fill_n (ioTrace.covered.begin() + next, kOsCallBytes, true);
                next += kOsCallBytes;

                if (number == kQuitProDos16 || number == kQuitGsOs)
                {
                    return true;
                }
            }

            if ((entry == IigsCalls::kToolEntry || entry == IigsCalls::kToolEntryAlt) && loadX == kSysFailMgr)
            {
                return true;
            }
        }

        loadX = (opcode == kLdxImmediate && line.bytes.size() == 3) ? std::optional<Word> ((Word) ReadField (line.bytes, 1, 2)) : std::nullopt;
        at    = next;
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  OmfListing::IsPlausible
//
//  Relocatable code reaches its own addresses only through relocated fields,
//  so an unrelocated absolute operand below the I/O space, or an
//  unrelocated JSL or JML outside the toolbox's banks, is data decoded as
//  code. PEA, PER and BRL operands are constants and offsets.
//
////////////////////////////////////////////////////////////////////////////////

bool OmfListing::IsPlausible (const State & state, uint32_t at, const DisassembledLine & line)
{
    Byte                 opcode    = line.bytes[0];
    const std::string  & operand   = line.operand;
    bool                 relocated = state.fields.contains (at + 1);
    bool                 absolute  = false;



    if (relocated)
    {
        return true;
    }

    if ((opcode == kJsl || opcode == kJml) && line.bytes.size() == 4)
    {
        return line.bytes[3] == kToolBankLow || line.bytes[3] == kToolBankHigh;
    }

    absolute = line.bytes.size() == 3 && opcode != kPea && opcode != kPer && opcode != kBrl &&
               operand.size() >= 5 && operand[0] == '$' &&
               std::all_of (operand.begin() + 1, operand.begin() + 5, [] (char c) { return std::isxdigit ((unsigned char) c) != 0; }) &&
               (operand.size() == 5 || operand[5] == ',');

    return !absolute || ReadField (line.bytes, 1, 2) >= kIoBase;
}





////////////////////////////////////////////////////////////////////////////////
//
//  OmfListing::WalkCode
//
//  Each instruction FindCode found is decoded with the widths it found for
//  it; everything else is data.
//
////////////////////////////////////////////////////////////////////////////////

void OmfListing::WalkCode (State & state)
{
    std::span<const Byte>  bytes = state.image->bytes;
    uint32_t               at    = 0;
    std::optional<Word>    loadX;



    while (at < bytes.size())
    {
        Item      item   { at };
        auto      found  = state.code.find (at);
        Widths    widths;
        uint32_t  before = at;

        if (found == state.code.end())
        {
            if (state.osCalls.contains (at))
            {
                AddOsCall (state, at);
            }

            if (at == before)
            {
                AddDataItem (state, at);
            }

            loadX.reset();
            continue;
        }

        widths = found->second;
        Disassembler65816::TryDecodeOne (bytes, at, (Word) state.origin, true, widths.wideM, widths.wideX, item.line);
        ApplyRelocations (state, at + 1, item.line);
        at += (uint32_t) item.line.bytes.size();

        if (item.line.bytes[0] == kJsl)
        {
            uint32_t  target = ReadField (item.line.bytes, 1, 3);

            if ((target == IigsCalls::kToolEntry || target == IigsCalls::kToolEntryAlt) && loadX.has_value())
            {
                item.line.comment = IigsCalls::GetToolCallName (*loadX);
            }
        }

        loadX = (item.line.bytes[0] == kLdxImmediate && item.line.bytes.size() == 3) ? std::optional<Word> ((Word) ReadField (item.line.bytes, 1, 2)) : std::nullopt;
        state.items.push_back (std::move (item));
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  OmfListing::WalkData
//
////////////////////////////////////////////////////////////////////////////////

void OmfListing::WalkData (State & state)
{
    std::span<const Byte>  bytes = state.image->bytes;
    uint32_t               at    = 0;



    while (at < bytes.size())
    {
        AddDataItem (state, at);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  OmfListing::AddDataItem
//
//  The data at `ioAt`, up to the next label, code or note: a pointer or a
//  string, a run of zeros as DS, a run of text as ASC, or else up to eight
//  bytes as HEX, ending where a run of zeros or text starts.
//
////////////////////////////////////////////////////////////////////////////////

void OmfListing::AddDataItem (State & state, uint32_t & ioAt)
{
    std::span<const Byte>  bytes  = state.image->bytes;
    Item                   item   { ioAt };
    uint32_t               limit  = 0;
    size_t                 length = 0;
    uint32_t               end    = ioAt;



    if (TryAddDataItem (state, ioAt))
    {
        return;
    }

    limit             = GetDataLimit (state, ioAt);
    item.line.address = (Word) (state.origin + ioAt);

    if (TryGetPascalString (bytes, ioAt, length) && length >= kMinText && ioAt + 1 + length <= limit)
    {
        item.line.mnemonic = "STR";
        item.line.operand  = "\"" + std::string (bytes.begin() + ioAt + 1, bytes.begin() + ioAt + 1 + length) + "\"";
        ioAt += 1 + (uint32_t) length;
    }
    else if ((length = CountZeros (bytes, ioAt, limit)) >= kMinZeroRun)
    {
        item.line.mnemonic = "DS";
        item.line.operand  = std::to_string (length);
        ioAt += (uint32_t) length;
    }
    else if ((length = CountText (bytes, ioAt, limit)) >= kMinText)
    {
        item.line.mnemonic = "ASC";
        item.line.operand  = "\"" + std::string (bytes.begin() + ioAt, bytes.begin() + ioAt + length) + "\"";
        ioAt += (uint32_t) length;
    }
    else
    {
        for (end = ioAt + 1; end < limit && end - ioAt < kHexPerLine; end++)
        {
            if (CountZeros (bytes, end, limit) >= kMinZeroRun || CountText (bytes, end, limit) >= kMinText)
            {
                break;
            }
        }

        item.line.mnemonic = "HEX";

        for (; ioAt < end; ioAt++)
        {
            item.line.operand += Disassembler::FormatHexByte (bytes[ioAt]);
        }
    }

    state.items.push_back (std::move (item));
}





////////////////////////////////////////////////////////////////////////////////
//
//  OmfListing::GetDataLimit
//
//  The end of the data at `at`: the next boundary, instruction or GS/OS
//  call, or the end of the bytes.
//
////////////////////////////////////////////////////////////////////////////////

uint32_t OmfListing::GetDataLimit (const State & state, uint32_t at)
{
    uint32_t  limit = std::min (GetNextBoundary (state, at), (uint32_t) state.image->bytes.size());
    auto      code  = state.code.upper_bound (at);
    auto      call  = state.osCalls.upper_bound (at);



    limit = (code != state.code.end())    ? std::min (limit, code->first) : limit;
    limit = (call != state.osCalls.end()) ? std::min (limit, *call)       : limit;

    return limit;
}





////////////////////////////////////////////////////////////////////////////////
//
//  OmfListing::CountZeros
//
////////////////////////////////////////////////////////////////////////////////

size_t OmfListing::CountZeros (std::span<const Byte> bytes, uint32_t at, uint32_t limit)
{
    uint32_t  end = at;



    for (; end < limit && bytes[end] == 0; end++)
    {
    }

    return end - at;
}





////////////////////////////////////////////////////////////////////////////////
//
//  OmfListing::CountText
//
//  Printable characters other than a quotation mark.
//
////////////////////////////////////////////////////////////////////////////////

size_t OmfListing::CountText (std::span<const Byte> bytes, uint32_t at, uint32_t limit)
{
    uint32_t  end = at;



    for (; end < limit && bytes[end] >= kFirstPrintable && bytes[end] <= kLastPrintable && bytes[end] != '"'; end++)
    {
    }

    return end - at;
}





////////////////////////////////////////////////////////////////////////////////
//
//  OmfListing::TryAddDataItem
//
//  A pointer at `ioAt` as ADRL, or a string as STR.
//
////////////////////////////////////////////////////////////////////////////////

bool OmfListing::TryAddDataItem (State & state, uint32_t & ioAt)
{
    std::span<const Byte>  bytes = state.image->bytes;
    Item                   item  { ioAt };
    auto                   text  = state.strings.find (ioAt);



    if (state.pointers.contains (ioAt) && ioAt + kPointerSize <= bytes.size())
    {
        item.line.address  = (Word) (state.origin + ioAt);
        item.line.bytes.assign (bytes.begin() + ioAt, bytes.begin() + ioAt + kPointerSize);
        item.line.mnemonic = "ADRL";
        item.line.operand  = std::format ("${:08X}", ReadField (bytes, ioAt, kPointerSize));
        ApplyRelocations (state, ioAt, item.line);
        state.items.push_back (std::move (item));
        ioAt += kPointerSize;
        return true;
    }

    if (text != state.strings.end())
    {
        item.line.address  = (Word) (state.origin + ioAt);
        item.line.mnemonic = "STR";
        item.line.operand  = "\"" + std::string (bytes.begin() + ioAt + 1, bytes.begin() + ioAt + 1 + text->second) + "\"";
        state.items.push_back (std::move (item));
        ioAt += 1 + (uint32_t) text->second;
        return true;
    }

    return false;
}





////////////////////////////////////////////////////////////////////////////////
//
//  OmfListing::AddOsCall
//
//  A JSL to $E100A8 returns past the call number and the parameter block's
//  address. A relocated address is listed by TryAddDataItem.
//
////////////////////////////////////////////////////////////////////////////////

void OmfListing::AddOsCall (State & state, uint32_t & ioAt)
{
    std::span<const Byte>  bytes  = state.image->bytes;
    Item                   call   { ioAt };
    Item                   block;
    Word                   number = 0;



    if (ioAt + kOsCallSize > bytes.size() || GetNextBoundary (state, ioAt) < ioAt + kOsCallSize)
    {
        return;
    }

    number = (Word) ReadField (bytes, ioAt, kOsCallSize);

    call.line.address  = (Word) (state.origin + ioAt);
    call.line.bytes    = { bytes[ioAt], bytes[ioAt + 1] };
    call.line.mnemonic = Disassembler::kWordDirective;
    call.line.operand  = "$" + Disassembler::FormatHexWord (number);
    call.line.comment  = IigsCalls::GetOsCallName (number);
    state.items.push_back (std::move (call));
    ioAt += kOsCallSize;

    if (state.pointers.contains (ioAt) || ioAt + kPointerSize > bytes.size() || GetNextBoundary (state, ioAt) < ioAt + kPointerSize)
    {
        return;
    }

    block.offset        = ioAt;
    block.line.address  = (Word) (state.origin + ioAt);
    block.line.bytes.assign (bytes.begin() + ioAt, bytes.begin() + ioAt + kPointerSize);
    block.line.mnemonic = "ADRL";
    block.line.operand  = std::format ("${:08X}", ReadField (bytes, ioAt, kPointerSize));
    state.items.push_back (std::move (block));
    ioAt += kPointerSize;
}





////////////////////////////////////////////////////////////////////////////////
//
//  OmfListing::ApplyRelocations
//
//  The relocated field at `fieldOffset` is written as its label in the operand,
//  with ^ before it when the field is the address's bank. A reference to
//  another segment is a comment.
//
////////////////////////////////////////////////////////////////////////////////

void OmfListing::ApplyRelocations (const State & state, uint32_t fieldOffset, DisassembledLine & ioLine)
{
    auto  [first, last] = state.fields.equal_range (fieldOffset);



    for (auto it = first; it != last; ++it)
    {
        const OmfRelocation  & relocation = it->second;
        auto                   label      = state.labels.find (relocation.value);

        if (relocation.segment != 0)
        {
            ioLine.comment = std::format ("segment {} + ${:X}", relocation.segment, relocation.value);
            continue;
        }

        if (label == state.labels.end() || (relocation.shift != 0 && relocation.shift != kBankShift))
        {
            continue;
        }

        ReplaceNumber (ioLine.operand, ((relocation.shift == kBankShift) ? "^" : "") + label->second);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  OmfListing::AddBranchLabels
//
//  A branch to the start of an item is written as that item's label, made
//  when it has none.
//
////////////////////////////////////////////////////////////////////////////////

void OmfListing::AddBranchLabels (State & state)
{
    std::set<uint32_t>  starts;



    for (const Item & item : state.items)
    {
        starts.insert (item.offset);
    }

    for (Item & item : state.items)
    {
        std::optional<Word>  target = Disassembler65816::GetBranchTarget (item.line);
        uint32_t             offset = 0;

        if (!target.has_value() || !item.line.isDefined)
        {
            continue;
        }

        offset = (Word) (*target - state.origin);

        if (!starts.contains (offset))
        {
            continue;
        }

        state.labels.emplace (offset, MakeLabel (state.origin + offset));
        ReplaceNumber (item.line.operand, state.labels.at (offset));
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  OmfListing::Emit
//
//  A note or label at an offset no item starts at, past the last byte, is
//  listed at the end.
//
////////////////////////////////////////////////////////////////////////////////

void OmfListing::Emit (const State & state, std::vector<std::wstring> & outLines)
{
    auto  note  = state.image->notes.begin();
    auto  label = state.labels.begin();



    for (const Item & item : state.items)
    {
        for (; note != state.image->notes.end() && note->first <= item.offset; ++note)
        {
            for (const std::string & text : note->second)
            {
                outLines.push_back (TextEncoding::NarrowToWide ("; " + text));
            }
        }

        for (; label != state.labels.end() && label->first <= item.offset; ++label)
        {
            if (label->first == item.offset)
            {
                outLines.push_back (TextEncoding::NarrowToWide (kLabelIndent + label->second));
            }
        }

        outLines.push_back (TextEncoding::NarrowToWide (Disassembler::FormatLine (item.line, Disassembler::kLongBytesWidth)));
    }

    for (; note != state.image->notes.end(); ++note)
    {
        for (const std::string & text : note->second)
        {
            outLines.push_back (TextEncoding::NarrowToWide ("; " + text));
        }
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  OmfListing::GetNextBoundary
//
//  The first offset past `at` an instruction can't run over: a label, a
//  pointer, a string or a note.
//
////////////////////////////////////////////////////////////////////////////////

uint32_t OmfListing::GetNextBoundary (const State & state, uint32_t at)
{
    uint32_t  next     = UINT32_MAX;
    auto      label    = state.labels.upper_bound (at);
    auto      pointer  = state.pointers.upper_bound (at);
    auto      text     = state.strings.upper_bound (at);
    auto      note     = state.image->notes.upper_bound (at);



    next = (label   != state.labels.end())        ? std::min (next, label->first)   : next;
    next = (pointer != state.pointers.end())      ? std::min (next, *pointer)       : next;
    next = (text    != state.strings.end())       ? std::min (next, text->first)    : next;
    next = (note    != state.image->notes.end())  ? std::min (next, note->first)    : next;

    return next;
}





////////////////////////////////////////////////////////////////////////////////
//
//  OmfListing::TryGetPascalString
//
//  A length byte, then that many printable characters, none of them a
//  quotation mark.
//
////////////////////////////////////////////////////////////////////////////////

bool OmfListing::TryGetPascalString (std::span<const Byte> bytes, uint32_t at, size_t & outLength)
{
    size_t  length = (at < bytes.size()) ? bytes[at] : 0;



    if (length < kMinString || at + 1 + length > bytes.size())
    {
        return false;
    }

    for (size_t i = at + 1; i <= at + length; i++)
    {
        if (bytes[i] < kFirstPrintable || bytes[i] > kLastPrintable || bytes[i] == '"')
        {
            return false;
        }
    }

    outLength = length;
    return true;
}





////////////////////////////////////////////////////////////////////////////////
//
//  OmfListing::IsJumpOperand
//
////////////////////////////////////////////////////////////////////////////////

bool OmfListing::IsJumpOperand (std::span<const Byte> bytes, uint32_t fieldOffset)
{
    Byte  opcode = (fieldOffset > 0 && fieldOffset <= bytes.size()) ? bytes[fieldOffset - 1] : 0;



    return fieldOffset > 0 && std::ranges::find (s_kJumpOpcodes, opcode) != std::end (s_kJumpOpcodes);
}





////////////////////////////////////////////////////////////////////////////////
//
//  OmfListing::MakeLabel
//
////////////////////////////////////////////////////////////////////////////////

std::string OmfListing::MakeLabel (uint32_t address)
{
    return (address < kWordLimit) ? std::format ("L{:04X}", address) : std::format ("L{:06X}", address);
}





////////////////////////////////////////////////////////////////////////////////
//
//  OmfListing::ReplaceNumber
//
//  The operand's first $ and the hex digits after it become `text`.
//
////////////////////////////////////////////////////////////////////////////////

void OmfListing::ReplaceNumber (std::string & ioOperand, const std::string & text)
{
    size_t  start = ioOperand.find ('$');
    size_t  end   = start;



    if (start == std::string::npos)
    {
        return;
    }

    for (end = start + 1; end < ioOperand.size() && std::isxdigit ((unsigned char) ioOperand[end]); end++)
    {
    }

    ioOperand.replace (start, end - start, text);
}





////////////////////////////////////////////////////////////////////////////////
//
//  OmfListing::ReadField
//
//  Low byte first; a field past the end of the bytes reads as zero.
//
////////////////////////////////////////////////////////////////////////////////

uint32_t OmfListing::ReadField (std::span<const Byte> bytes, uint32_t at, size_t size)
{
    uint32_t  value = 0;



    for (size_t i = 0; i < size && at + i < bytes.size(); i++)
    {
        value |= (uint32_t) bytes[at + i] << (8 * i);
    }

    return value;
}
