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
    std::set<uint32_t>     jumps;



    for (const OmfRelocation & relocation : state.image->relocations)
    {
        state.fields.emplace (relocation.offset, relocation);

        if (relocation.size == kPointerSize && relocation.shift == 0)
        {
            state.pointers.insert (relocation.offset);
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
        }
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  OmfListing::WalkCode
//
//  An instruction that would run over a label, a pointer or a string is
//  listed as a DFB of its first byte, and the walk goes on from the next.
//
////////////////////////////////////////////////////////////////////////////////

void OmfListing::WalkCode (State & state)
{
    std::span<const Byte>  bytes = state.image->bytes;
    uint32_t               at    = 0;
    bool                   wideM = true;
    bool                   wideX = true;
    std::optional<Word>    loadX;



    while (at < bytes.size())
    {
        Item  item   { at };
        bool  savedM = wideM;
        bool  savedX = wideX;
        bool  fits   = false;

        if (TryAddDataItem (state, at))
        {
            loadX.reset();
            continue;
        }

        fits = Disassembler65816::TryDecodeOne (bytes, at, (Word) state.origin, true, wideM, wideX, item.line) &&
               at + item.line.bytes.size() <= GetNextBoundary (state, at);

        if (!fits)
        {
            wideM               = savedM;
            wideX               = savedX;
            item.line           = DisassembledLine();
            item.line.address   = (Word) (state.origin + at);
            item.line.bytes     = { bytes[at] };
            item.line.mnemonic  = Disassembler::kByteDirective;
            item.line.operand   = "$" + Disassembler::FormatHexByte (bytes[at]);
            state.items.push_back (std::move (item));
            loadX.reset();
            at++;
            continue;
        }

        ApplyRelocations (state, at + 1, item.line);
        at += (uint32_t) item.line.bytes.size();

        if (item.line.bytes[0] == kJsl)
        {
            uint32_t  target = ReadField (item.line.bytes, 1, 3);

            if ((target == IigsCalls::kToolEntry || target == IigsCalls::kToolEntryAlt) && loadX.has_value())
            {
                item.line.comment = IigsCalls::GetToolCallName (*loadX);
            }

            state.items.push_back (std::move (item));

            if (target == IigsCalls::kOsEntry)
            {
                AddOsCall (state, at);
            }

            loadX.reset();
            continue;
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
        Item      item { at };
        uint32_t  end  = 0;

        if (TryAddDataItem (state, at))
        {
            continue;
        }

        end = std::min ({ GetNextBoundary (state, at), (uint32_t) bytes.size(), at + (uint32_t) kHexPerLine });

        item.line.address  = (Word) (state.origin + at);
        item.line.mnemonic = "HEX";

        for (; at < end; at++)
        {
            item.line.operand += Disassembler::FormatHexByte (bytes[at]);
        }

        state.items.push_back (std::move (item));
    }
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
