#include "Pch.h"

#include "Debugger/CDebug/ByteCursor.h"





////////////////////////////////////////////////////////////////////////////////
//
//  ByteCursor
//
////////////////////////////////////////////////////////////////////////////////

ByteCursor::ByteCursor (std::span<const Byte> bytes, size_t offset) :
    m_bytes  (bytes),
    m_offset (offset)
{
    if (offset > bytes.size())
    {
        m_failed = true;
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  ReadUnsigned
//
//  A little-endian unsigned value of up to 8 bytes. A larger size fails.
//
////////////////////////////////////////////////////////////////////////////////

uint64_t ByteCursor::ReadUnsigned (size_t size)
{
    uint64_t  value = 0;



    if (size > GetRemaining() || size > sizeof (uint64_t) || m_failed)
    {
        m_failed = true;
        m_offset = m_bytes.size();
        return 0;
    }

    for (size_t i = 0; i < size; i++)
    {
        value |= (uint64_t) m_bytes[m_offset + i] << (i * kBitsPerByte);
    }

    m_offset += size;
    return value;
}





////////////////////////////////////////////////////////////////////////////////
//
//  ReadU8
//
////////////////////////////////////////////////////////////////////////////////

uint8_t ByteCursor::ReadU8()
{
    return (uint8_t) ReadUnsigned (sizeof (uint8_t));
}





////////////////////////////////////////////////////////////////////////////////
//
//  ReadU16
//
////////////////////////////////////////////////////////////////////////////////

uint16_t ByteCursor::ReadU16()
{
    return (uint16_t) ReadUnsigned (sizeof (uint16_t));
}





////////////////////////////////////////////////////////////////////////////////
//
//  ReadU24
//
////////////////////////////////////////////////////////////////////////////////

uint32_t ByteCursor::ReadU24()
{
    constexpr size_t  kU24Size = 3;



    return (uint32_t) ReadUnsigned (kU24Size);
}





////////////////////////////////////////////////////////////////////////////////
//
//  ReadU32
//
////////////////////////////////////////////////////////////////////////////////

uint32_t ByteCursor::ReadU32()
{
    return (uint32_t) ReadUnsigned (sizeof (uint32_t));
}





////////////////////////////////////////////////////////////////////////////////
//
//  ReadU64
//
////////////////////////////////////////////////////////////////////////////////

uint64_t ByteCursor::ReadU64()
{
    return ReadUnsigned (sizeof (uint64_t));
}





////////////////////////////////////////////////////////////////////////////////
//
//  ReadUleb128
//
//  An unsigned LEB128 number. Padded encodings, with extra 0x80 bytes before
//  the last one, are valid and read to the same value.
//
////////////////////////////////////////////////////////////////////////////////

uint64_t ByteCursor::ReadUleb128()
{
    uint64_t  value = 0;
    int       shift = 0;
    Byte      b     = kLebMore;



    while ((b & kLebMore) != 0)
    {
        b = ReadU8();

        if (m_failed)
        {
            return 0;
        }

        if (shift < kU64Bits)
        {
            value |= (uint64_t) (b & kLebPayload) << shift;
            shift += kLebPayloadBits;
        }
    }

    return value;
}





////////////////////////////////////////////////////////////////////////////////
//
//  ReadSleb128
//
////////////////////////////////////////////////////////////////////////////////

int64_t ByteCursor::ReadSleb128()
{
    uint64_t  value = 0;
    int       shift = 0;
    Byte      b     = kLebMore;



    while ((b & kLebMore) != 0)
    {
        b = ReadU8();

        if (m_failed)
        {
            return 0;
        }

        if (shift < kU64Bits)
        {
            value |= (uint64_t) (b & kLebPayload) << shift;
            shift += kLebPayloadBits;
        }
    }

    if (shift < kU64Bits && (b & kLebSign) != 0)
    {
        value |= ~(uint64_t) 0 << shift;
    }

    return (int64_t) value;
}





////////////////////////////////////////////////////////////////////////////////
//
//  ReadCString
//
//  A zero-terminated string. A string without its terminator fails.
//
////////////////////////////////////////////////////////////////////////////////

std::string ByteCursor::ReadCString()
{
    size_t       end  = m_offset;
    std::string  text;



    while (end < m_bytes.size() && m_bytes[end] != 0)
    {
        end++;
    }

    if (end >= m_bytes.size() || m_failed)
    {
        m_failed = true;
        m_offset = m_bytes.size();
        return {};
    }

    text.assign ((const char *) m_bytes.data() + m_offset, end - m_offset);
    m_offset = end + 1;
    return text;
}





////////////////////////////////////////////////////////////////////////////////
//
//  ReadBytes
//
////////////////////////////////////////////////////////////////////////////////

std::span<const Byte> ByteCursor::ReadBytes (size_t count)
{
    std::span<const Byte>  bytes;



    if (count > GetRemaining() || m_failed)
    {
        m_failed = true;
        m_offset = m_bytes.size();
        return {};
    }

    bytes     = m_bytes.subspan (m_offset, count);
    m_offset += count;
    return bytes;
}





////////////////////////////////////////////////////////////////////////////////
//
//  Skip
//
////////////////////////////////////////////////////////////////////////////////

void ByteCursor::Skip (size_t count)
{
    ReadBytes (count);
}





////////////////////////////////////////////////////////////////////////////////
//
//  SetOffset
//
////////////////////////////////////////////////////////////////////////////////

void ByteCursor::SetOffset (size_t offset)
{
    if (offset > m_bytes.size())
    {
        m_failed = true;
        m_offset = m_bytes.size();
        return;
    }

    m_offset = offset;
}
