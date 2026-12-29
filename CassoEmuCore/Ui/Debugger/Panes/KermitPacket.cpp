#include "Pch.h"

#include "Ui/Debugger/Panes/KermitPacket.h"





////////////////////////////////////////////////////////////////////////////////
//
//  KermitPacket::GetSize
//
////////////////////////////////////////////////////////////////////////////////

size_t KermitPacket::GetSize() const
{
    constexpr int  kLongRadix = 95;



    if (m_bytes.size() <= kLengthAt)
    {
        return 0;
    }

    if (!IsLong())
    {
        return kSequenceAt + GetNumber (kLengthAt);
    }

    return (m_bytes.size() < kLongHeadBytes) ? 0 : kLongHeadBytes + GetNumber (kLongLengthAt) * kLongRadix + GetNumber (kLongLengthAt + 1);
}





////////////////////////////////////////////////////////////////////////////////
//
//  KermitPacket::Add
//
////////////////////////////////////////////////////////////////////////////////

ITransferFrame::Status KermitPacket::Add (Byte value)
{
    constexpr int  kLeastLength = 3;
    Byte           character    = GetCharacter (value);
    size_t         at           = m_bytes.size();
    size_t         headBytes    = (at > kLengthAt && IsLong()) ? kLongHeadBytes : kTypeAt;
    bool           isValid      = false;



    if (m_status == Status::Whole)
    {
        m_hasLineEnd = true;
        return m_status;
    }

    m_bytes.push_back (value);

    //  The type is a letter, and the rest of the head is printable. Some
    //  programs send control characters in the data, but one with no start of
    //  the transfer in the log is more likely the end of a line of text.
    isValid = (at == 0)                        ? character == kSoh
            : (at == kTypeAt)                  ? character >= 'A' && character <= 'Z'
            : (at < kTypeAt || at < headBytes) ? character >= ' ' && character < 0x7F
                                               : character >= ' ' || m_context.check != 0;

    if (at == kLengthAt)
    {
        isValid = isValid && (IsLong() || GetNumber (kLengthAt) >= kLeastLength);
    }

    m_status = !isValid                       ? Status::None
             : (m_bytes.size() == GetSize()) ? Status::Whole
                                              : Status::Partial;

    //  With no start of the transfer in the log, only a good check makes the
    //  bytes a packet.
    if (m_status == Status::Whole && GetCheckType() == 0)
    {
        m_status = Status::None;
    }

    return m_status;
}





////////////////////////////////////////////////////////////////////////////////
//
//  KermitPacket::GetCheckType
//
//  A transfer begins with a check of one character, until its first packet is
//  acknowledged.
//
////////////////////////////////////////////////////////////////////////////////

char KermitPacket::GetCheckType() const
{
    char  type = GetType();



    if (type == 'S' || type == 'I' || type == 'R' || type == 'G' || type == 'C')
    {
        return '1';
    }

    if (m_context.check != 0)
    {
        return m_context.check;
    }

    for (char each : { '3', '2', '1' })
    {
        if (IsCheckGood (each))
        {
            return each;
        }
    }

    return 0;
}





////////////////////////////////////////////////////////////////////////////////
//
//  KermitPacket::IsCheckGood
//
//  Type 1 is the sum's low six bits with its top two added, type 2 its low 12,
//  and type 3 a CRC of 16. `isMasked` is for a sender that adds parity after it
//  works out the check.
//
////////////////////////////////////////////////////////////////////////////////

bool KermitPacket::IsCheckGood (
    char  type,
    bool  isMasked) const
{
    constexpr Word  kPolynomial = 0x8408;
    constexpr int   kByteBits   = 8;
    constexpr int   kSixBits    = 0x3F;
    size_t          checkBytes  = (type == '1') ? 1 : (type == '3') ? 3 : 2;
    size_t          end         = m_bytes.size() - checkBytes;
    int             sum         = 0;
    Word            crc         = 0;



    if (m_bytes.size() <= kTypeAt + checkBytes)
    {
        return false;
    }

    for (size_t i = kLengthAt; i < end; i++)
    {
        Byte  value = isMasked ? GetCharacter (m_bytes[i]) : m_bytes[i];

        sum += value;
        crc  = (Word) (crc ^ value);

        for (int bit = 0; bit < kByteBits; bit++)
        {
            crc = (Word) (((crc & 1) != 0) ? (crc >> 1) ^ kPolynomial : crc >> 1);
        }
    }

    switch (type)
    {
    case '1': return GetNumber (end) == ((sum + ((sum & 0xC0) >> 6)) & kSixBits);
    case '2': return GetNumber (end) == ((sum >> 6) & kSixBits) && GetNumber (end + 1) == (sum & kSixBits);
    case 'B': return GetNumber (end) - 1 == ((sum >> 6) & kSixBits) && GetNumber (end + 1) - 1 == (sum & kSixBits);
    default:  return GetNumber (end) == (crc >> 12) && GetNumber (end + 1) == ((crc >> 6) & kSixBits) && GetNumber (end + 2) == (crc & kSixBits);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  KermitPacket::GetData
//
////////////////////////////////////////////////////////////////////////////////

std::string KermitPacket::GetData() const
{
    size_t       checkBytes = GetCheckSize();
    size_t       first      = IsLong() ? kLongHeadBytes : kTypeAt + 1;
    std::string  data;



    for (size_t i = first; i + checkBytes < m_bytes.size(); i++)
    {
        data += (char) GetCharacter (m_bytes[i]);
    }

    return data;
}





////////////////////////////////////////////////////////////////////////////////
//
//  KermitPacket::Decode
//
//  Text without its prefixes: a repeat count, and the quote ahead of a control
//  character or of a prefix itself.
//
////////////////////////////////////////////////////////////////////////////////

std::string KermitPacket::Decode (const std::string & data) const
{
    constexpr char  kControl = 0x40;
    std::string     text;
    size_t          i        = 0;
    int             count    = 0;
    char            value    = 0;



    while (i < data.size())
    {
        count = 1;

        if (m_context.repeat != 0 && data[i] == m_context.repeat && i + 2 < data.size())
        {
            count  = data[i + 1] - ' ';
            i     += 2;
        }

        value = data[i++];

        if (value == m_context.quote && i < data.size())
        {
            value = data[i++];
            value = (value >= '?' && value <= '_') ? (char) (value ^ kControl) : value;
        }

        text.append ((size_t) std::max (0, count), (value >= ' ' && value < 0x7F) ? value : ' ');
    }

    text.erase (text.find_last_not_of (' ') + 1);

    return text;
}





////////////////////////////////////////////////////////////////////////////////
//
//  KermitPacket::FormatType
//
////////////////////////////////////////////////////////////////////////////////

std::string KermitPacket::FormatType() const
{
    std::string  text = Decode (GetData());



    switch (GetType())
    {
    case 'S': return "send init";
    case 'I': return "init";
    case 'F': return "file " + text;
    case 'X': return text.empty() ? "text" : "text " + text;
    case 'A': return "attributes";
    case 'D': return "data";
    case 'Z': return "end of file";
    case 'B': return "end of transfer";
    case 'Y': return "ACK";
    case 'N': return "NAK";
    case 'E': return "error: " + text;
    case 'R': return "get " + text;
    case 'G': return "server command";
    case 'C': return "command " + text;
    default:  return std::string ("type ") + GetType();
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  KermitPacket::FormatCheck
//
////////////////////////////////////////////////////////////////////////////////

std::string KermitPacket::FormatCheck() const
{
    char  type = GetCheckType();



    return ", " + TransferFrame::FormatCheck (type == '3', IsCheckGood (type));
}





////////////////////////////////////////////////////////////////////////////////
//
//  KermitPacket::Format
//
////////////////////////////////////////////////////////////////////////////////

std::string KermitPacket::Format() const
{
    if (m_status != Status::Whole && m_context.check == 0)
    {
        return std::string();
    }

    if (m_bytes.size() <= kTypeAt)
    {
        return "Kermit packet, incomplete";
    }

    if (m_status != Status::Whole)
    {
        return std::format ("Kermit packet {}, incomplete", GetSequence());
    }

    return std::format ("Kermit packet {}, {}{}", GetSequence(), FormatType(), FormatCheck());
}





////////////////////////////////////////////////////////////////////////////////
//
//  KermitPacket::GetCheckSize
//
////////////////////////////////////////////////////////////////////////////////

size_t KermitPacket::GetCheckSize() const
{
    char  type = GetCheckType();



    return (type == '3') ? 3 : (type == '2' || type == 'B') ? 2 : 1;
}





////////////////////////////////////////////////////////////////////////////////
//
//  KermitPacket::GetPart
//
////////////////////////////////////////////////////////////////////////////////

ITransferFrame::Part KermitPacket::GetPart() const
{
    static constexpr Part  kHead[kLongHeadBytes] = { Part::Soh, Part::Length, Part::Sequence, Part::Type, Part::Length, Part::Length, Part::HeaderCheck };
    size_t                 count                 = m_bytes.size();
    size_t                 head                  = (count > kLengthAt && IsLong()) ? kLongHeadBytes : kTypeAt + 1;



    if (m_hasLineEnd)
    {
        return Part::LineEnd;
    }

    if (count <= head)
    {
        return kHead[count - 1];
    }

    return (count + GetCheckSize() <= GetSize()) ? Part::Data
         : (GetCheckType() == '3')               ? Part::Crc
                                                 : Part::Checksum;
}
