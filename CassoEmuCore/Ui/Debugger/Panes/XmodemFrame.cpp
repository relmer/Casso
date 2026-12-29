#include "Pch.h"

#include "Ui/Debugger/Panes/XmodemFrame.h"





////////////////////////////////////////////////////////////////////////////////
//
//  XmodemFrame::GetChecksum
//
////////////////////////////////////////////////////////////////////////////////

Byte XmodemFrame::GetChecksum (std::span<const Byte> data)
{
    return std::accumulate (data.begin(), data.end(), (Byte) 0, [] (Byte sum, Byte value) { return (Byte) (sum + value); });
}





////////////////////////////////////////////////////////////////////////////////
//
//  XmodemFrame::GetCrc
//
////////////////////////////////////////////////////////////////////////////////

Word XmodemFrame::GetCrc (std::span<const Byte> data)
{
    constexpr Word  kPolynomial = 0x1021;
    constexpr Word  kTopBit     = 0x8000;
    constexpr int   kByteBits   = 8;
    Word            crc         = 0;



    for (Byte value : data)
    {
        crc = (Word) (crc ^ (value << kByteBits));

        for (int bit = 0; bit < kByteBits; bit++)
        {
            crc = (Word) (((crc & kTopBit) != 0) ? (crc << 1) ^ kPolynomial : crc << 1);
        }
    }

    return crc;
}





////////////////////////////////////////////////////////////////////////////////
//
//  XmodemFrame::GetName
//
////////////////////////////////////////////////////////////////////////////////

const char * XmodemFrame::GetName (TransferContext::Modem modem)
{
    switch (modem)
    {
    case TransferContext::Modem::Ymodem:  return "YMODEM";
    case TransferContext::Modem::YmodemG: return "YMODEM-G";
    case TransferContext::Modem::Sealink: return "SEAlink";
    case TransferContext::Modem::Telink:  return "Telink";
    case TransferContext::Modem::Wxmodem: return "WXMODEM";
    default:                              return "XMODEM";
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  XmodemFrame::Add
//
//  A SYN at the start is Telink's block 0 when the block's number follows it,
//  and WXMODEM's when an SOH or another SYN does.
//
////////////////////////////////////////////////////////////////////////////////

ITransferFrame::Status XmodemFrame::Add (Byte value)
{
    constexpr Byte  kDle     = 0x10;
    constexpr Byte  kXon     = 0x11;
    constexpr Byte  kXoff    = 0x13;
    constexpr Byte  kEscape  = 0x40;



    if (m_block.empty() && value == kSyn)
    {
        m_synCount++;
        return m_status;
    }

    if (m_synCount > 0 && m_block.empty())
    {
        m_isWxmodem = value == kSoh;

        if (!m_isWxmodem && (m_synCount > 1 || value != 0))
        {
            m_status = Status::None;
            return m_status;
        }

        if (!m_isWxmodem)
        {
            m_block.push_back (kSyn);
        }
    }
    else if (m_isWxmodem && !m_isEscaped && (value == kDle || value == kXon || value == kXoff))
    {
        m_isEscaped = value == kDle;
        return m_status;
    }
    else if (m_isEscaped)
    {
        value       = (Byte) (value ^ kEscape);
        m_isEscaped = false;
    }

    m_block.push_back (value);
    m_status = GetStatus();

    return m_status;
}





////////////////////////////////////////////////////////////////////////////////
//
//  XmodemFrame::GetStatus
//
//  A checksum and a CRC differ in the first byte after the data. When
//  that doesn't settle it, the block has what the ones before it had. Telink's
//  block 0 always has a checksum.
//
////////////////////////////////////////////////////////////////////////////////

ITransferFrame::Status XmodemFrame::GetStatus() const
{
    constexpr int  kByteBits = 8;
    size_t         size      = kHeadBytes + GetDataBytes();
    Byte           last      = m_block.back();



    if (!IsStart (m_block.front()) || (m_block.size() >= kHeadBytes && (Byte) (m_block[1] ^ m_block[2]) != 0xFF))
    {
        return Status::None;
    }

    if (m_block.size() <= size)
    {
        return Status::Partial;
    }

    //  The byte after the data is all of a checksum, or the first half of a CRC.
    if (m_block.size() == size + 1 && !m_isWxmodem)
    {
        bool  isCrcByte  = (Byte) (GetCrc (GetData()) >> kByteBits) == last;
        bool  isSum      = GetChecksum (GetData()) == last;
        bool  isExpected = m_context.isChecksum || IsTelink();

        return ((isSum && isExpected) || (!isCrcByte && (isSum || !m_context.isCrc))) ? Status::Whole : Status::Partial;
    }

    return (m_block.size() == size + kCrcBytes) ? Status::Whole : Status::Partial;
}





////////////////////////////////////////////////////////////////////////////////
//
//  XmodemFrame::TryParseLinkFile
//
//  The size in four bytes, the time and date in four, and the name in up to 17,
//  padded with zeros. Telink pads it with spaces.
//
////////////////////////////////////////////////////////////////////////////////

bool XmodemFrame::TryParseLinkFile (
    std::span<const Byte>    data,
    std::string            & outFile)
{
    constexpr size_t  kSizeBytes      = 4;
    constexpr size_t  kNameAt         = 8;
    constexpr size_t  kNameBytes      = 16;
    constexpr Byte    kFirstPrintable = 0x20;
    constexpr Byte    kLastPrintable  = 0x7E;
    uint32_t          size            = 0;
    std::string       name;



    outFile.clear();

    //  A file has less than 16 MB, and YMODEM's name begins here.
    if (data.size() < kNameAt + kNameBytes || data[kSizeBytes - 1] != 0)
    {
        return false;
    }

    std::span<const Byte>  field = data.subspan (kNameAt, kNameBytes);
    auto                   end   = std::ranges::find (field, (Byte) 0);

    if (!std::all_of (field.begin(), end, [] (Byte value) { return value >= kFirstPrintable && value <= kLastPrintable; })
        || !std::all_of (end, field.end(), [] (Byte value) { return value == 0; }))
    {
        return false;
    }

    name.assign (field.begin(), end);
    name.erase  (name.find_last_not_of (' ') + 1);
    std::memcpy (&size, data.data(), kSizeBytes);

    outFile = TransferFrame::FormatFile (name, size);
    return !name.empty();
}





////////////////////////////////////////////////////////////////////////////////
//
//  XmodemFrame::FormatHeader
//
////////////////////////////////////////////////////////////////////////////////

std::string XmodemFrame::FormatHeader() const
{
    std::string  file;
    bool         isLink = m_context.modem == TransferContext::Modem::Sealink || m_context.modem == TransferContext::Modem::Telink;
    bool         isFile = isLink ? TryParseLinkFile (GetData(), file) : TransferFrame::TryParseFile (GetData(), file);



    return isFile ? ", " + file : ", end of batch";
}





////////////////////////////////////////////////////////////////////////////////
//
//  XmodemFrame::Format
//
////////////////////////////////////////////////////////////////////////////////

std::string XmodemFrame::Format() const
{
    std::string  text;
    bool         isGood = false;
    size_t       at     = kHeadBytes;



    if (m_block.size() < kHeadBytes)
    {
        return std::string();
    }

    text = std::format ("{} block {}", GetName (m_context.modem), GetNumber());

    if (m_status != Status::Whole)
    {
        return text + ", incomplete";
    }

    at     += GetDataBytes();
    isGood  = HasCrc() ? GetCrc (GetData()) == (Word) ((m_block[at] << 8) | m_block[at + 1]) : GetChecksum (GetData()) == m_block[at];

    return text + (m_context.isHeader ? FormatHeader() : std::string()) + ", " + TransferFrame::FormatCheck (HasCrc(), isGood);
}





////////////////////////////////////////////////////////////////////////////////
//
//  XmodemFrame::GetPart
//
//  WXMODEM's DLE is part of the byte after it.
//
////////////////////////////////////////////////////////////////////////////////

ITransferFrame::Part XmodemFrame::GetPart() const
{
    constexpr size_t  kNumberCount = 2;
    size_t            count        = m_block.size() + (m_isEscaped ? 1 : 0);



    if (count == 0)
    {
        return Part::Sync;
    }

    if (count == 1)
    {
        return (m_block.front() == kStx) ? Part::Stx : Part::Soh;
    }

    if (count <= kHeadBytes)
    {
        return (count == kNumberCount) ? Part::Number : Part::Complement;
    }

    if (count <= kHeadBytes + GetDataBytes())
    {
        return Part::Data;
    }

    return (m_status == Status::Whole && !HasCrc()) ? Part::Checksum : Part::Crc;
}
