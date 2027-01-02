#include "Pch.h"

#include "Debugger/CallRecordCopies.h"





////////////////////////////////////////////////////////////////////////////////
//
//  CallRecordCopies::Pack
//
//  A first byte of flags, the cycle the record dates from, the frames, the
//  breaks, and the last return when there is one. Equal records pack to
//  equal bytes.
//
////////////////////////////////////////////////////////////////////////////////

void CallRecordCopies::Pack (
    const CallRecord   & record,
    std::vector<Byte>  & outBytes)
{
    Byte  flags = 0;



    outBytes.clear();

    if (record.isActive)
    {
        flags |= kIsActive;
    }

    if (record.lastReturn.has_value())
    {
        flags |= kHasLastReturn;
    }

    if (record.z80.isActive)
    {
        flags |= kHasZ80;
    }

    outBytes.push_back (flags);
    WriteNumber (outBytes, record.startCycle);

    WriteNumber (outBytes, record.frames.size());

    for (const CallStackFrame & frame : record.frames)
    {
        WriteFrame (outBytes, frame);
    }

    WriteNumber (outBytes, record.breaks.size());

    for (const CallStackRecorder::Break & each : record.breaks)
    {
        WriteBreak (outBytes, each);
    }

    if (record.lastReturn.has_value())
    {
        WriteFrame (outBytes, *record.lastReturn);
    }

    if (record.z80.isActive)
    {
        WriteZ80 (outBytes, record.z80);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  CallRecordCopies::Unpack
//
//  What Pack wrote, every byte of it; anything short, left over or out of
//  range is not a packed record.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT CallRecordCopies::Unpack (
    std::span<const Byte>   bytes,
    CallRecord            & outRecord)
{
    HRESULT  hr      = S_OK;
    Reader   reader  = { bytes, 0 };
    Byte     flags   = 0;
    size_t   count   = 0;
    size_t   i       = 0;
    bool     isWhole = false;



    outRecord = CallRecord();

    hr = ReadByte (reader, flags);
    CHR (hr);

    outRecord.isActive = (flags & kIsActive) != 0;

    hr = ReadNumber (reader, outRecord.startCycle);
    CHR (hr);

    hr = ReadCount (reader, count);
    CHR (hr);

    outRecord.frames.resize (count);

    for (i = 0; i < count; i++)
    {
        hr = ReadFrame (reader, outRecord.frames[i]);
        CHR (hr);
    }

    hr = ReadCount (reader, count);
    CHR (hr);

    outRecord.breaks.resize (count);

    for (i = 0; i < count; i++)
    {
        hr = ReadBreak (reader, outRecord.breaks[i]);
        CHR (hr);
    }

    if ((flags & kHasLastReturn) != 0)
    {
        outRecord.lastReturn.emplace();

        hr = ReadFrame (reader, *outRecord.lastReturn);
        CHR (hr);
    }

    if ((flags & kHasZ80) != 0)
    {
        hr = ReadZ80 (reader, outRecord.z80);
        CHR (hr);
    }

    isWhole = reader.at == reader.bytes.size();
    CBREx (isWhole, HRESULT_FROM_WIN32 (ERROR_INVALID_DATA));

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  CallRecordCopies::SetBudget
//
//  A smaller budget lets the oldest copies go now.
//
////////////////////////////////////////////////////////////////////////////////

void CallRecordCopies::SetBudget (size_t budgetBytes)
{
    m_budget = budgetBytes;

    Trim();
}





////////////////////////////////////////////////////////////////////////////////
//
//  CallRecordCopies::Clear
//
//  Every copy goes, and the memory with them.
//
////////////////////////////////////////////////////////////////////////////////

void CallRecordCopies::Clear()
{
    m_entries = std::vector<Entry>();
    m_arena   = std::vector<Byte>();
    m_first   = 0;
    m_garbage = 0;
}





////////////////////////////////////////////////////////////////////////////////
//
//  CallRecordCopies::Set
//
////////////////////////////////////////////////////////////////////////////////

void CallRecordCopies::Set (
    uint64_t                position,
    std::span<const Byte>   packed)
{
    bool  isAdded = Insert (position, packed, true);



    IGNORE_RETURN_VALUE (isAdded, false);
}





////////////////////////////////////////////////////////////////////////////////
//
//  CallRecordCopies::TryAdd
//
////////////////////////////////////////////////////////////////////////////////

bool CallRecordCopies::TryAdd (
    uint64_t                position,
    std::span<const Byte>   packed)
{
    return Insert (position, packed, false);
}





////////////////////////////////////////////////////////////////////////////////
//
//  CallRecordCopies::Drop
//
//  The copy at position, when one is kept there. The oldest goes without
//  moving the rest of the index.
//
////////////////////////////////////////////////////////////////////////////////

void CallRecordCopies::Drop (uint64_t position)
{
    size_t  index = FindAtOrAfter (position);



    if (index == m_entries.size() || m_entries[index].position != position)
    {
        return;
    }

    Release (m_entries[index]);

    if (index == m_first)
    {
        m_first++;
    }
    else
    {
        m_entries.erase (m_entries.begin() + (ptrdiff_t) index);
    }

    Trim();
}





////////////////////////////////////////////////////////////////////////////////
//
//  CallRecordCopies::TryFindAtOrBefore
//
////////////////////////////////////////////////////////////////////////////////

bool CallRecordCopies::TryFindAtOrBefore (
    uint64_t    position,
    uint64_t  & outPosition) const
{
    size_t  index   = FindAtOrAfter (position);
    bool    isFound = false;



    if (index < m_entries.size() && m_entries[index].position == position)
    {
        isFound = true;
    }
    else if (index > m_first)
    {
        index--;
        isFound = true;
    }

    if (isFound)
    {
        outPosition = m_entries[index].position;
    }

    return isFound;
}





////////////////////////////////////////////////////////////////////////////////
//
//  CallRecordCopies::GetPacked
//
//  A view into the arena, good until the copies next change.
//
////////////////////////////////////////////////////////////////////////////////

std::span<const Byte> CallRecordCopies::GetPacked (uint64_t position) const
{
    size_t                 index = FindAtOrAfter (position);
    std::span<const Byte>  packed;



    if (index < m_entries.size() && m_entries[index].position == position)
    {
        packed = std::span<const Byte> (m_arena.data() + m_entries[index].offset + kHeaderBytes,
                                        ReadField (m_entries[index].offset + kFieldBytes));
    }

    return packed;
}





////////////////////////////////////////////////////////////////////////////////
//
//  CallRecordCopies::GetByteCount
//
////////////////////////////////////////////////////////////////////////////////

size_t CallRecordCopies::GetByteCount() const
{
    return m_entries.capacity() * sizeof (Entry) + m_arena.capacity();
}





////////////////////////////////////////////////////////////////////////////////
//
//  CallRecordCopies::Insert
//
//  In position order, its bytes shared with the copy just before it when
//  they match; then the budget is kept.
//
////////////////////////////////////////////////////////////////////////////////

bool CallRecordCopies::Insert (
    uint64_t                position,
    std::span<const Byte>   packed,
    bool                    isReplacing)
{
    size_t  index  = FindAtOrAfter (position);
    size_t  offset = 0;



    if (index < m_entries.size() && m_entries[index].position == position)
    {
        if (!isReplacing)
        {
            return false;
        }

        Release (m_entries[index]);
        m_entries.erase (m_entries.begin() + (ptrdiff_t) index);
    }

    if (index > m_first && HasBytes (m_entries[index - 1].offset, packed))
    {
        offset = m_entries[index - 1].offset;
        WriteField (offset, ReadField (offset) + 1);
    }
    else
    {
        offset = Append (packed);
    }

    m_entries.insert (m_entries.begin() + (ptrdiff_t) index, Entry { position, offset });

    Trim();

    return true;
}





////////////////////////////////////////////////////////////////////////////////
//
//  CallRecordCopies::Append
//
//  A new block at the arena's end, used by one copy. An arena with no room
//  left is laid out again first when it holds bytes no copy uses; it grows
//  by doubling, but not past the budget unless the bytes need it.
//
////////////////////////////////////////////////////////////////////////////////

size_t CallRecordCopies::Append (std::span<const Byte> packed)
{
    size_t  offset = m_arena.size();
    size_t  needed = offset + kHeaderBytes + packed.size();



    if (needed > m_arena.capacity() && m_garbage > 0)
    {
        Compact();

        offset = m_arena.size();
        needed = offset + kHeaderBytes + packed.size();
    }

    if (needed > m_arena.capacity())
    {
        m_arena.reserve ((std::max) (needed, (std::min) (m_arena.capacity() * 2, m_budget)));
    }

    m_arena.resize (offset + kHeaderBytes);
    m_arena.insert (m_arena.end(), packed.begin(), packed.end());

    WriteField (offset,               1);
    WriteField (offset + kFieldBytes, (uint32_t) packed.size());

    return offset;
}





////////////////////////////////////////////////////////////////////////////////
//
//  CallRecordCopies::Release
//
//  One copy fewer uses the entry's block; a block none uses is garbage.
//
////////////////////////////////////////////////////////////////////////////////

void CallRecordCopies::Release (const Entry & entry)
{
    uint32_t  users = ReadField (entry.offset) - 1;



    WriteField (entry.offset, users);

    if (users == 0)
    {
        m_garbage += kHeaderBytes + ReadField (entry.offset + kFieldBytes);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  CallRecordCopies::Trim
//
//  The oldest copies go while the bytes in use are over the budget, and the
//  index sheds the copies dropped from its front once they are half of it.
//  The arena is laid out again once the bytes no copy uses are half of it,
//  and gives back what it holds past the budget once it uses less than half
//  of that.
//
////////////////////////////////////////////////////////////////////////////////

void CallRecordCopies::Trim()
{
    bool  isOversized = false;



    while (m_first < m_entries.size() && GetUsedByteCount() > m_budget)
    {
        Release (m_entries[m_first]);
        m_first++;
    }

    if (m_first * 2 > m_entries.size())
    {
        m_entries.erase (m_entries.begin(), m_entries.begin() + (ptrdiff_t) m_first);
        m_first = 0;
    }

    if (m_garbage * 2 > m_arena.size())
    {
        Compact();
    }

    isOversized = m_arena.capacity() > m_budget && m_arena.size() * 2 < m_arena.capacity();

    if (isOversized)
    {
        m_arena.shrink_to_fit();
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  CallRecordCopies::Compact
//
//  In place: every block still in use moves toward the arena's start, in
//  the order the blocks lie in it, over the bytes no copy uses, and a block
//  shared by several copies moves once. The index keeps its order and the
//  arena its allocation.
//
////////////////////////////////////////////////////////////////////////////////

void CallRecordCopies::Compact()
{
    std::vector<size_t>                 inUse;
    std::unordered_map<size_t, size_t>  moved;
    size_t                              to    = 0;
    size_t                              size  = 0;
    size_t                              index = 0;



    for (index = m_first; index < m_entries.size(); index++)
    {
        inUse.push_back (m_entries[index].offset);
    }

    std::ranges::sort (inUse);
    inUse.erase (std::unique (inUse.begin(), inUse.end()), inUse.end());

    for (size_t from : inUse)
    {
        size = kHeaderBytes + ReadField (from + kFieldBytes);

        if (from != to)
        {
            std::copy (m_arena.begin() + (ptrdiff_t) from, m_arena.begin() + (ptrdiff_t) (from + size), m_arena.begin() + (ptrdiff_t) to);
        }

        moved.emplace (from, to);
        to += size;
    }

    for (index = m_first; index < m_entries.size(); index++)
    {
        m_entries[index].offset = moved[m_entries[index].offset];
    }

    m_arena.resize (to);
    m_garbage = 0;
}





////////////////////////////////////////////////////////////////////////////////
//
//  CallRecordCopies::FindAtOrAfter
//
//  The index of the first copy at or after position; the index's end when
//  there is none.
//
////////////////////////////////////////////////////////////////////////////////

size_t CallRecordCopies::FindAtOrAfter (uint64_t position) const
{
    auto  found = std::lower_bound (m_entries.begin() + (ptrdiff_t) m_first, m_entries.end(), position,
                                    [] (const Entry & entry, uint64_t value) { return entry.position < value; });



    return (size_t) (found - m_entries.begin());
}





////////////////////////////////////////////////////////////////////////////////
//
//  CallRecordCopies::HasBytes
//
////////////////////////////////////////////////////////////////////////////////

bool CallRecordCopies::HasBytes (
    size_t                  offset,
    std::span<const Byte>   packed) const
{
    size_t  size = ReadField (offset + kFieldBytes);



    return size == packed.size() && std::equal (packed.begin(), packed.end(), m_arena.begin() + (ptrdiff_t) (offset + kHeaderBytes));
}





////////////////////////////////////////////////////////////////////////////////
//
//  CallRecordCopies::ReadField
//
////////////////////////////////////////////////////////////////////////////////

uint32_t CallRecordCopies::ReadField (size_t at) const
{
    uint32_t  value = 0;
    size_t    i     = 0;



    for (i = 0; i < kFieldBytes; i++)
    {
        value |= (uint32_t) m_arena[at + i] << (i * kByteBits);
    }

    return value;
}





////////////////////////////////////////////////////////////////////////////////
//
//  CallRecordCopies::WriteField
//
////////////////////////////////////////////////////////////////////////////////

void CallRecordCopies::WriteField (
    size_t    at,
    uint32_t  value)
{
    size_t  i = 0;



    for (i = 0; i < kFieldBytes; i++)
    {
        m_arena[at + i] = (Byte) (value >> (i * kByteBits));
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  CallRecordCopies::GetUsedByteCount
//
//  The bytes the copies kept use: their index entries and the blocks in use.
//
////////////////////////////////////////////////////////////////////////////////

size_t CallRecordCopies::GetUsedByteCount() const
{
    return (m_entries.size() - m_first) * sizeof (Entry) + m_arena.size() - m_garbage;
}





////////////////////////////////////////////////////////////////////////////////
//
//  CallRecordCopies::WriteWord
//
////////////////////////////////////////////////////////////////////////////////

void CallRecordCopies::WriteWord (
    std::vector<Byte>  & out,
    Word                 value)
{
    out.push_back ((Byte) value);
    out.push_back ((Byte) (value >> kByteBits));
}





////////////////////////////////////////////////////////////////////////////////
//
//  CallRecordCopies::WriteNumber
//
////////////////////////////////////////////////////////////////////////////////

void CallRecordCopies::WriteNumber (
    std::vector<Byte>  & out,
    uint64_t             value)
{
    while (value > kNumberMask)
    {
        out.push_back ((Byte) ((value & kNumberMask) | kMoreBit));
        value >>= kNumberBits;
    }

    out.push_back ((Byte) value);
}





////////////////////////////////////////////////////////////////////////////////
//
//  CallRecordCopies::WriteText
//
////////////////////////////////////////////////////////////////////////////////

void CallRecordCopies::WriteText (
    std::vector<Byte>   & out,
    const std::string   & text)
{
    WriteNumber (out, text.size());
    out.insert (out.end(), text.begin(), text.end());
}





////////////////////////////////////////////////////////////////////////////////
//
//  CallRecordCopies::WriteFrame
//
////////////////////////////////////////////////////////////////////////////////

void CallRecordCopies::WriteFrame (
    std::vector<Byte>      & out,
    const CallStackFrame   & frame)
{
    Byte  flags = 0;



    if (frame.isVerified)
    {
        flags |= kIsVerified;
    }

    if (frame.isRewritten)
    {
        flags |= kIsRewritten;
    }

    if (frame.hasRisen)
    {
        flags |= kHasRisen;
    }

    if (frame.softStackPointer.has_value() && frame.registers.has_value())
    {
        flags |= kHasSoftStack;
    }

    if (!frame.targetSpace.IsCurrentView())
    {
        flags |= kHasTargetBank;
    }

    WriteWord (out, frame.callSite);
    WriteWord (out, frame.target);

    out.push_back ((Byte) frame.kind);
    out.push_back ((Byte) frame.provenance);
    out.push_back ((Byte) frame.stackLevel);

    WriteAddress (out, frame.stack);
    WriteWord    (out, frame.source);
    WriteNumber  (out, frame.cycle);

    out.push_back (flags);

    WriteText (out, frame.symbol);
    WriteText (out, frame.note);

    if ((flags & kHasSoftStack) != 0)
    {
        WriteSoftStack (out, frame);
    }

    if ((flags & kHasTargetBank) != 0)
    {
        WriteAddress (out, frame.targetSpace);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  CallRecordCopies::WriteAddress
//
//  The space, the bank, and the address.
//
////////////////////////////////////////////////////////////////////////////////

void CallRecordCopies::WriteAddress (
    std::vector<Byte>    & out,
    const DebugAddress   & address)
{
    out.push_back ((Byte) address.GetSpace());
    out.push_back (address.GetBank());

    WriteWord (out, address.GetAddress());
}





////////////////////////////////////////////////////////////////////////////////
//
//  CallRecordCopies::WriteSoftStack
//
//  RS0, then A, X, Y, P, and the RC registers.
//
////////////////////////////////////////////////////////////////////////////////

void CallRecordCopies::WriteSoftStack (
    std::vector<Byte>      & out,
    const CallStackFrame   & frame)
{
    const CallRegisters  & registers = *frame.registers;



    WriteWord (out, *frame.softStackPointer);

    out.push_back (registers.a);
    out.push_back (registers.x);
    out.push_back (registers.y);
    out.push_back (registers.p);
    out.insert    (out.end(), registers.rc.begin(), registers.rc.end());
}





////////////////////////////////////////////////////////////////////////////////
//
//  CallRecordCopies::ReadByte
//
////////////////////////////////////////////////////////////////////////////////

HRESULT CallRecordCopies::ReadByte (
    Reader  & reader,
    Byte    & outValue)
{
    HRESULT  hr     = S_OK;
    bool     isLeft = reader.at < reader.bytes.size();



    CBREx (isLeft, HRESULT_FROM_WIN32 (ERROR_INVALID_DATA));

    outValue = reader.bytes[reader.at++];

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  CallRecordCopies::WriteBreak
//
////////////////////////////////////////////////////////////////////////////////

void CallRecordCopies::WriteBreak (
    std::vector<Byte>               & out,
    const CallStackRecorder::Break  & each)
{
    out.push_back ((Byte) each.info.kind);
    WriteWord (out, each.info.pc);
    out.push_back (each.info.opcode);
    WriteNumber (out, each.depth);
}





////////////////////////////////////////////////////////////////////////////////
//
//  CallRecordCopies::WriteZ80
//
////////////////////////////////////////////////////////////////////////////////

void CallRecordCopies::WriteZ80 (
    std::vector<Byte>    & out,
    const Z80CallRecord  & record)
{
    Byte  flags = 0;



    if (record.lastReturn.has_value())
    {
        flags |= kZ80HasLastReturn;
    }

    if (record.start.has_value())
    {
        flags |= kZ80HasStart;
    }

    if (record.hasRun)
    {
        flags |= kZ80HasRun;
    }

    out.push_back (flags);
    WriteNumber (out, record.frames.size());

    for (const CallStackFrame & frame : record.frames)
    {
        WriteZ80Frame (out, frame);
    }

    WriteNumber (out, record.breaks.size());

    for (const CallStackRecorder::Break & each : record.breaks)
    {
        WriteBreak (out, each);
        WriteWord  (out, each.sp);
    }

    if (record.lastReturn.has_value())
    {
        WriteZ80Frame (out, *record.lastReturn);
    }

    if (record.start.has_value())
    {
        WriteWord (out, record.start->store);
        WriteWord (out, record.start->pc);
    }

    WriteWord   (out, record.lastPc);
    WriteWord   (out, record.hostPc);
    WriteNumber (out, record.lastCycle);
    WriteNumber (out, record.lastPosition);
}





////////////////////////////////////////////////////////////////////////////////
//
//  CallRecordCopies::WriteZ80Frame
//
//  A 6502 frame's stack pointer is one byte, so the high byte of the Z80's is
//  after it.
//
////////////////////////////////////////////////////////////////////////////////

void CallRecordCopies::WriteZ80Frame (
    std::vector<Byte>     & out,
    const CallStackFrame  & frame)
{
    static constexpr int  kBitsPerByte = 8;



    WriteFrame (out, frame);
    out.push_back ((Byte) (frame.stackLevel >> kBitsPerByte));
}





////////////////////////////////////////////////////////////////////////////////
//
//  CallRecordCopies::ReadWord
//
////////////////////////////////////////////////////////////////////////////////

HRESULT CallRecordCopies::ReadWord (
    Reader  & reader,
    Word    & outValue)
{
    HRESULT  hr   = S_OK;
    Byte     low  = 0;
    Byte     high = 0;



    hr = ReadByte (reader, low);
    CHR (hr);

    hr = ReadByte (reader, high);
    CHR (hr);

    outValue = (Word) (low | (high << kByteBits));

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  CallRecordCopies::ReadNumber
//
////////////////////////////////////////////////////////////////////////////////

HRESULT CallRecordCopies::ReadNumber (
    Reader    & reader,
    uint64_t  & outValue)
{
    HRESULT  hr        = S_OK;
    Byte     each      = kMoreBit;
    int      shift     = 0;
    bool     isInRange = true;



    outValue = 0;

    while ((each & kMoreBit) != 0)
    {
        isInRange = shift < kNumberLimit;
        CBREx (isInRange, HRESULT_FROM_WIN32 (ERROR_INVALID_DATA));

        hr = ReadByte (reader, each);
        CHR (hr);

        outValue |= (uint64_t) (each & kNumberMask) << shift;
        shift    += kNumberBits;
    }

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  CallRecordCopies::ReadCount
//
//  A count of things each at least a byte long, so never more than the
//  bytes left.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT CallRecordCopies::ReadCount (
    Reader  & reader,
    size_t  & outCount)
{
    HRESULT   hr     = S_OK;
    uint64_t  count  = 0;
    bool      isRoom = false;



    hr = ReadNumber (reader, count);
    CHR (hr);

    isRoom = count <= reader.bytes.size() - reader.at;
    CBREx (isRoom, HRESULT_FROM_WIN32 (ERROR_INVALID_DATA));

    outCount = (size_t) count;

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  CallRecordCopies::ReadText
//
////////////////////////////////////////////////////////////////////////////////

HRESULT CallRecordCopies::ReadText (
    Reader        & reader,
    std::string   & outText)
{
    HRESULT  hr     = S_OK;
    size_t   length = 0;



    hr = ReadCount (reader, length);
    CHR (hr);

    outText.assign (reinterpret_cast<const char *> (reader.bytes.data() + reader.at), length);
    reader.at += length;

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  CallRecordCopies::ReadFrame
//
////////////////////////////////////////////////////////////////////////////////

HRESULT CallRecordCopies::ReadFrame (
    Reader           & reader,
    CallStackFrame   & outFrame)
{
    HRESULT  hr            = S_OK;
    Byte     kind          = 0;
    Byte     provenance    = 0;
    Byte     stackLevel    = 0;
    Byte     flags         = 0;
    bool     isKnownKind   = false;
    bool     isKnownSource = false;



    hr = ReadWord (reader, outFrame.callSite);
    CHR (hr);

    hr = ReadWord (reader, outFrame.target);
    CHR (hr);

    hr = ReadByte (reader, kind);
    CHR (hr);

    hr = ReadByte (reader, provenance);
    CHR (hr);

    isKnownKind   = kind <= (Byte) CallFrameKind::Rst;
    isKnownSource = provenance <= (Byte) CallProvenance::Guessed;
    CBREx (isKnownKind,   HRESULT_FROM_WIN32 (ERROR_INVALID_DATA));
    CBREx (isKnownSource, HRESULT_FROM_WIN32 (ERROR_INVALID_DATA));

    outFrame.kind       = (CallFrameKind) kind;
    outFrame.provenance = (CallProvenance) provenance;

    hr = ReadByte (reader, stackLevel);
    CHR (hr);

    outFrame.stackLevel = stackLevel;

    hr = ReadAddress (reader, outFrame.stack);
    CHR (hr);

    hr = ReadWord (reader, outFrame.source);
    CHR (hr);

    hr = ReadNumber (reader, outFrame.cycle);
    CHR (hr);

    hr = ReadByte (reader, flags);
    CHR (hr);

    outFrame.isVerified  = (flags & kIsVerified) != 0;
    outFrame.isRewritten = (flags & kIsRewritten) != 0;
    outFrame.hasRisen    = (flags & kHasRisen) != 0;

    hr = ReadText (reader, outFrame.symbol);
    CHR (hr);

    hr = ReadText (reader, outFrame.note);
    CHR (hr);

    if ((flags & kHasSoftStack) != 0)
    {
        hr = ReadSoftStack (reader, outFrame);
        CHR (hr);
    }

    if ((flags & kHasTargetBank) != 0)
    {
        hr = ReadAddress (reader, outFrame.targetSpace);
        CHR (hr);
    }

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  CallRecordCopies::ReadSoftStack
//
////////////////////////////////////////////////////////////////////////////////

HRESULT CallRecordCopies::ReadSoftStack (
    Reader           & reader,
    CallStackFrame   & outFrame)
{
    HRESULT        hr        = S_OK;
    Word           rs0       = 0;
    CallRegisters  registers;



    hr = ReadWord (reader, rs0);
    CHR (hr);

    hr = ReadByte (reader, registers.a);
    CHR (hr);

    hr = ReadByte (reader, registers.x);
    CHR (hr);

    hr = ReadByte (reader, registers.y);
    CHR (hr);

    hr = ReadByte (reader, registers.p);
    CHR (hr);

    for (Byte & each : registers.rc)
    {
        hr = ReadByte (reader, each);
        CHR (hr);
    }

    outFrame.softStackPointer = rs0;
    outFrame.registers        = registers;

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  CallRecordCopies::ReadAddress
//
//  The space, the bank, and the address.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT CallRecordCopies::ReadAddress (
    Reader        & reader,
    DebugAddress  & outAddress)
{
    HRESULT  hr      = S_OK;
    Byte     space   = 0;
    Byte     bank    = 0;
    Word     address = 0;



    hr = ReadByte (reader, space);
    CHR (hr);

    hr = ReadByte (reader, bank);
    CHR (hr);

    hr = ReadWord (reader, address);
    CHR (hr);

    switch ((DebugAddressSpace) space)
    {
    case DebugAddressSpace::CurrentView:
        outAddress = DebugAddress (address);
        break;

    case DebugAddressSpace::System:
        outAddress = DebugAddress::MakeSystem (address);
        break;

    case DebugAddressSpace::Bank:
        outAddress = DebugAddress::MakeBank (bank, address);
        break;

    case DebugAddressSpace::Rom:
        outAddress = DebugAddress::MakeRom (address);
        break;

    default:
        CBREx (false, HRESULT_FROM_WIN32 (ERROR_INVALID_DATA));
    }

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  CallRecordCopies::ReadBreak
//
////////////////////////////////////////////////////////////////////////////////

HRESULT CallRecordCopies::ReadBreak (
    Reader                     & reader,
    CallStackRecorder::Break   & outBreak)
{
    HRESULT   hr          = S_OK;
    Byte      kind        = 0;
    uint64_t  depth       = 0;
    bool      isKnownKind = false;



    hr = ReadByte (reader, kind);
    CHR (hr);

    isKnownKind = kind <= (Byte) CallBreakKind::Last;
    CBREx (isKnownKind, HRESULT_FROM_WIN32 (ERROR_INVALID_DATA));

    outBreak.info.kind = (CallBreakKind) kind;

    hr = ReadWord (reader, outBreak.info.pc);
    CHR (hr);

    hr = ReadByte (reader, outBreak.info.opcode);
    CHR (hr);

    hr = ReadNumber (reader, depth);
    CHR (hr);

    outBreak.depth = (size_t) depth;

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  CallRecordCopies::ReadZ80
//
////////////////////////////////////////////////////////////////////////////////

HRESULT CallRecordCopies::ReadZ80 (
    Reader         & reader,
    Z80CallRecord  & outRecord)
{
    HRESULT  hr    = S_OK;
    Byte     flags = 0;
    size_t   count = 0;
    size_t   i     = 0;



    hr = ReadByte (reader, flags);
    CHR (hr);

    outRecord.isActive = true;
    outRecord.hasRun   = (flags & kZ80HasRun) != 0;

    hr = ReadCount (reader, count);
    CHR (hr);

    outRecord.frames.resize (count);

    for (i = 0; i < count; i++)
    {
        hr = ReadZ80Frame (reader, outRecord.frames[i]);
        CHR (hr);
    }

    hr = ReadCount (reader, count);
    CHR (hr);

    outRecord.breaks.resize (count);

    for (i = 0; i < count; i++)
    {
        hr = ReadBreak (reader, outRecord.breaks[i]);
        CHR (hr);

        hr = ReadWord (reader, outRecord.breaks[i].sp);
        CHR (hr);

        outRecord.breaks[i].info.processor = DebugProcessor::Z80;
    }

    if ((flags & kZ80HasLastReturn) != 0)
    {
        outRecord.lastReturn.emplace();

        hr = ReadZ80Frame (reader, *outRecord.lastReturn);
        CHR (hr);
    }

    if ((flags & kZ80HasStart) != 0)
    {
        outRecord.start.emplace();

        hr = ReadWord (reader, outRecord.start->store);
        CHR (hr);

        hr = ReadWord (reader, outRecord.start->pc);
        CHR (hr);
    }

    hr = ReadWord (reader, outRecord.lastPc);
    CHR (hr);

    hr = ReadWord (reader, outRecord.hostPc);
    CHR (hr);

    hr = ReadNumber (reader, outRecord.lastCycle);
    CHR (hr);

    hr = ReadNumber (reader, outRecord.lastPosition);
    CHR (hr);

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  CallRecordCopies::ReadZ80Frame
//
////////////////////////////////////////////////////////////////////////////////

HRESULT CallRecordCopies::ReadZ80Frame (
    Reader          & reader,
    CallStackFrame  & outFrame)
{
    static constexpr int  kBitsPerByte = 8;
    HRESULT               hr           = S_OK;
    Byte                  high         = 0;



    hr = ReadFrame (reader, outFrame);
    CHR (hr);

    hr = ReadByte (reader, high);
    CHR (hr);

    outFrame.processor  = DebugProcessor::Z80;
    outFrame.stackLevel = (Word) (outFrame.stackLevel | (high << kBitsPerByte));

Error:
    return hr;
}
