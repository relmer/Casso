#include "Pch.h"

#include "FileTypes/OmfListing.h"
#include "Core/TextEncoding.h"
#include "FileTypes/Disassembler65816.h"
#include "FileTypes/IigsCalls.h"
#include "FileTypes/ListingData.h"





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

//  Pascal strings, and plain text between double quotes.
static constexpr ListingDataStyle  s_kDataStyle = { true, false, '"', '"' };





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



    for (const OmfRelocation & relocation : state.image->relocations)
    {
        state.fields.emplace (relocation.offset, relocation);

        if (relocation.size == kPointerSize && relocation.shift == 0 && relocation.offset + kPointerSize <= bytes.size())
        {
            state.pointers.insert (relocation.offset);
        }

        if (relocation.segment != 0 || relocation.value >= bytes.size() || (relocation.shift != 0 && relocation.shift != kBankShift))
        {
            continue;
        }

        state.labels.emplace (relocation.value, ListingData::MakeLabel (state.origin + relocation.value));

        if (IsJumpOperand (bytes, relocation.offset))
        {
            jumps.insert (relocation.value);
        }
    }

    for (const auto & [offset, label] : state.labels)
    {
        size_t  length = 0;

        if (!jumps.contains (offset) && !state.pointers.contains (offset) && ListingData::TryGetPascalString (bytes, offset, length))
        {
            state.strings.emplace (offset, length);
        }
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  OmfListing::FindCode
//
//  Code is followed from the segment's start and each relocated jump target,
//  then each run of bytes on no path is decoded on trial, from each label in
//  it as well. Pointers and strings are data before any of it.
//
////////////////////////////////////////////////////////////////////////////////

void OmfListing::FindCode (State & state)
{
    TraceTarget         target { state };
    CodeTracer          tracer { target, 0, (uint32_t) state.image->bytes.size() };
    std::set<uint32_t>  starts;



    for (uint32_t pointer : state.pointers)
    {
        tracer.MarkData (pointer, kPointerSize);
    }

    for (const auto & [offset, length] : state.strings)
    {
        tracer.MarkData (offset, 1 + (uint32_t) length);
    }

    tracer.Follow (0);

    for (uint32_t jump : state.jumps)
    {
        tracer.Follow (jump);
    }

    for (const auto & [offset, label] : state.labels)
    {
        starts.insert (offset);
    }

    tracer.FollowGaps (starts);

    state.code = tracer.GetInstructions();

    for (const auto & [offset, length] : tracer.GetInlineData())
    {
        state.osCalls.insert (offset);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  OmfListing::TraceTarget::TryRead
//
////////////////////////////////////////////////////////////////////////////////

bool OmfListing::TraceTarget::TryRead (uint32_t address, Byte & outValue) const
{
    std::span<const Byte>  bytes = m_state.image->bytes;



    if (address >= bytes.size())
    {
        return false;
    }

    outValue = bytes[address];
    return true;
}





////////////////////////////////////////////////////////////////////////////////
//
//  OmfListing::TraceTarget::TryStep
//
//  A BRK, COP, WDM or STP is not code. A relocated JSR, JMP, JSL or JML
//  goes to its target in this segment. A JSL to GS/OS returns past its call
//  number and parameter block, except QUIT; a JSL to the toolbox after
//  LDX #SysFailMgr doesn't return.
//
////////////////////////////////////////////////////////////////////////////////

bool OmfListing::TraceTarget::TryStep (uint32_t address, CodeWidths & ioWidths, CodeStep & outStep) const
{
    std::span<const Byte>  bytes  = m_state.image->bytes;
    DisassembledLine       line;
    Byte                   opcode = 0;
    std::optional<Word>    branch;
    auto                   field  = m_state.fields.end();
    CodeWidths             widths = ioWidths;



    if (address >= bytes.size() || std::ranges::find (s_kStrayOpcodes, bytes[address]) != std::end (s_kStrayOpcodes))
    {
        return false;
    }

    if (!Disassembler65816::TryDecodeOne (bytes, address, (Word) m_state.origin, true, widths.wideM, widths.wideX, line) ||
        address + line.bytes.size() > GetNextBoundary (m_state, address))
    {
        return false;
    }

    ioWidths              = widths;
    opcode                = line.bytes[0];
    outStep.length        = (uint32_t) line.bytes.size();
    outStep.looksLikeData = !IsPlausible (m_state, address, line);
    outStep.stops         = std::ranges::find (s_kEndOpcodes, opcode) != std::end (s_kEndOpcodes);
    branch                = Disassembler65816::GetBranchTarget (line);

    if (branch.has_value())
    {
        uint32_t  offset = (Word) (*branch - (Word) m_state.origin);

        outStep.targets.push_back (offset);
        outStep.looksLikeData |= offset >= bytes.size();
        outStep.stops         |= opcode == kBra || opcode == kBrl;
    }

    if (opcode == kJsr || opcode == kJmp || opcode == kJsl || opcode == kJml)
    {
        field = m_state.fields.find (address + 1);

        if (field != m_state.fields.end() && field->second.segment == 0 && field->second.shift == 0)
        {
            outStep.targets.push_back (field->second.value);
        }

        outStep.stops |= opcode == kJmp || opcode == kJml;
    }

    if (opcode == kJsl)
    {
        uint32_t  entry = ReadField (line.bytes, 1, 3);
        uint32_t  next  = address + outStep.length;

        if (entry == IigsCalls::kOsEntry && next + kOsCallBytes <= bytes.size())
        {
            Word  number = (Word) ReadField (bytes, next, kOsCallSize);

            outStep.inlineData = kOsCallBytes;
            outStep.stops      = number == kQuitProDos16 || number == kQuitGsOs;
        }

        if ((entry == IigsCalls::kToolEntry || entry == IigsCalls::kToolEntryAlt) &&
            address >= kLdxBytes && bytes[address - kLdxBytes] == kLdxImmediate && ReadField (bytes, address - kLdxBytes + 1, 2) == kSysFailMgr)
        {
            outStep.stops = true;
        }
    }

    return true;
}





////////////////////////////////////////////////////////////////////////////////
//
//  OmfListing::IsPlausible
//
//  In relocatable code, each address in the program is a relocated field,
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
        Item        item   { at };
        auto        found  = state.code.find (at);
        CodeWidths  widths;
        uint32_t    before = at;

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
//  A pointer or a string at a label, or else the data up to the next label,
//  instruction or note.
//
////////////////////////////////////////////////////////////////////////////////

void OmfListing::AddDataItem (State & state, uint32_t & ioAt)
{
    Item  item { ioAt };



    if (TryAddDataItem (state, ioAt))
    {
        return;
    }

    item.line = ListingData::MakeLine (state.image->bytes, state.origin, ioAt, GetDataLimit (state, ioAt), s_kDataStyle);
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

        ListingData::ReplaceNumber (ioLine.operand, ((relocation.shift == kBankShift) ? "^" : "") + label->second);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  OmfListing::AddBranchLabels
//
//  A branch to the start of an item is written as that item's label, which
//  is made if the item doesn't have one yet.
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

        state.labels.emplace (offset, ListingData::MakeLabel (state.origin + offset));
        ListingData::ReplaceNumber (item.line.operand, state.labels.at (offset));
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
