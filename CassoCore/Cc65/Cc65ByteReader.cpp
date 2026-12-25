#include "Pch.h"

#include "Cc65/Cc65ByteReader.h"





////////////////////////////////////////////////////////////////////////////////
//
//  Cc65ByteReader::Cc65ByteReader
//
////////////////////////////////////////////////////////////////////////////////

Cc65ByteReader::Cc65ByteReader (std::span<const Byte> data) :
    m_data (data)
{
}





////////////////////////////////////////////////////////////////////////////////
//
//  Cc65ByteReader::Seek
//
////////////////////////////////////////////////////////////////////////////////

void Cc65ByteReader::Seek (size_t position)
{
    if (position > m_data.size())
    {
        m_hasFailed = true;
        position    = m_data.size();
    }

    m_position = position;
}





////////////////////////////////////////////////////////////////////////////////
//
//  Cc65ByteReader::Read8
//
////////////////////////////////////////////////////////////////////////////////

Byte Cc65ByteReader::Read8()
{
    Byte  value = 0;



    if (m_position < m_data.size())
    {
        value = m_data[m_position++];
    }
    else
    {
        m_hasFailed = true;
    }

    return value;
}





////////////////////////////////////////////////////////////////////////////////
//
//  Cc65ByteReader::Read16
//
//  Little endian.
//
////////////////////////////////////////////////////////////////////////////////

uint16_t Cc65ByteReader::Read16()
{
    uint16_t  low  = Read8();
    uint16_t  high = Read8();



    return (uint16_t) (low | (high << 8));
}





////////////////////////////////////////////////////////////////////////////////
//
//  Cc65ByteReader::Read32
//
////////////////////////////////////////////////////////////////////////////////

uint32_t Cc65ByteReader::Read32()
{
    uint32_t  low  = Read16();
    uint32_t  high = Read16();



    return low | (high << 16);
}





////////////////////////////////////////////////////////////////////////////////
//
//  Cc65ByteReader::ReadVar
//
//  Seven bits in each byte, low bits first. The high bit is set when another
//  byte follows.
//
////////////////////////////////////////////////////////////////////////////////

uint32_t Cc65ByteReader::ReadVar()
{
    uint32_t  value   = 0;
    int       count   = 0;
    bool      hasMore = true;



    while (hasMore && !m_hasFailed)
    {
        Byte  chunk = Read8();

        if (count >= kMaxVarBytes)
        {
            m_hasFailed = true;
            break;
        }

        value   |= (uint32_t) (chunk & 0x7F) << (kVarBits * count);
        hasMore  = (chunk & 0x80) != 0;
        count++;
    }

    return m_hasFailed ? 0 : value;
}





////////////////////////////////////////////////////////////////////////////////
//
//  Cc65ByteReader::ReadCount
//
////////////////////////////////////////////////////////////////////////////////

uint32_t Cc65ByteReader::ReadCount()
{
    uint32_t  count = ReadVar();



    if (count > GetRemaining())
    {
        m_hasFailed = true;
        count       = 0;
    }

    return count;
}





////////////////////////////////////////////////////////////////////////////////
//
//  Cc65ByteReader::ReadString
//
//  A length, then the characters.
//
////////////////////////////////////////////////////////////////////////////////

std::string Cc65ByteReader::ReadString()
{
    std::string  text;
    uint32_t     length = ReadCount();



    if (!m_hasFailed)
    {
        text.assign ((const char *) m_data.data() + m_position, length);
        m_position += length;
    }

    return text;
}





////////////////////////////////////////////////////////////////////////////////
//
//  Cc65ByteReader::ReadBytes
//
////////////////////////////////////////////////////////////////////////////////

bool Cc65ByteReader::ReadBytes (size_t count, std::vector<Byte> & bytes)
{
    bool  fits = !m_hasFailed && count <= GetRemaining();



    if (fits)
    {
        bytes.assign (m_data.begin() + m_position, m_data.begin() + m_position + count);
        m_position += count;
    }
    else
    {
        m_hasFailed = true;
    }

    return fits;
}
