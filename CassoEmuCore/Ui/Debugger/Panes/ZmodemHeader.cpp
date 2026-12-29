#include "Pch.h"

#include "Ui/Debugger/Panes/ZmodemHeader.h"

#include "Ui/Debugger/Panes/XmodemFrame.h"
#include "Update/ZipArchive.h"





////////////////////////////////////////////////////////////////////////////////
//
//  ZmodemHeader::GetName
//
////////////////////////////////////////////////////////////////////////////////

const char * ZmodemHeader::GetName (Byte type)
{
    static constexpr const char * kNames[] = { "ZRQINIT", "ZRINIT", "ZSINIT", "ZACK", "ZFILE",      "ZSKIP",  "ZNAK", "ZABORT",   "ZFIN",     "ZRPOS",
                                               "ZDATA",   "ZEOF",   "ZFERR",  "ZCRC", "ZCHALLENGE", "ZCOMPL", "ZCAN", "ZFREECNT", "ZCOMMAND", "ZSTDERR" };



    return (type < std::size (kNames)) ? kNames[type] : "header";
}





////////////////////////////////////////////////////////////////////////////////
//
//  ZmodemHeader::GetTail
//
//  A hex header's line end and XON, by their order. Some senders set the high
//  bit of the LF.
//
////////////////////////////////////////////////////////////////////////////////

int ZmodemHeader::GetTail (Byte value)
{
    constexpr Byte  kCharacterMask = 0x7F;



    switch (value & kCharacterMask)
    {
    case 0x0D: return 1;
    case 0x0A: return 2;
    case 0x11: return kTailXon;
    default:   return 0;
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  ZmodemHeader::AddHex
//
////////////////////////////////////////////////////////////////////////////////

ITransferFrame::Status ZmodemHeader::AddHex (Byte value)
{
    constexpr int  kDigitBits = 4;
    char           digit      = (char) (value & 0x7F);
    int            nibble     = (digit >= '0' && digit <= '9') ? digit - '0' : (digit >= 'a' && digit <= 'f') ? digit - 'a' + 10 : -1;



    if (nibble < 0)
    {
        return Status::None;
    }

    if (m_digit < 0)
    {
        m_digit = nibble;
        return Status::Partial;
    }

    m_bytes.push_back ((Byte) ((m_digit << kDigitBits) | nibble));
    m_digit = -1;

    return (m_bytes.size() == GetSize()) ? Status::Whole : Status::Partial;
}





////////////////////////////////////////////////////////////////////////////////
//
//  ZmodemHeader::Add
//
////////////////////////////////////////////////////////////////////////////////

ITransferFrame::Status ZmodemHeader::Add (Byte value)
{
    constexpr size_t      kMaxPads = 2;
    ZmodemEscape::Result  result   = ZmodemEscape::Result::Pending;
    Byte                  decoded  = 0;



    if (m_status == Status::Whole)
    {
        m_tail = GetTail (value);
    }
    else if (!m_hasZdle)
    {
        m_hasZdle   = m_padCount > 0 && value == ZmodemEscape::kZdle;
        m_padCount += (value == kPad) ? 1 : 0;
        m_status    = (m_hasZdle || (value == kPad && m_padCount <= kMaxPads)) ? Status::Partial : Status::None;
    }
    else if (m_format == 0)
    {
        m_format = value;
        m_status = (value == kHex || value == kBinary16 || value == kBinary32) ? Status::Partial : Status::None;
    }
    else if (m_format == kHex)
    {
        m_status = AddHex (value);
    }
    else
    {
        result = m_escape.Add (value, decoded);

        if (result == ZmodemEscape::Result::Value)
        {
            m_bytes.push_back (decoded);
        }

        m_status = (result == ZmodemEscape::Result::End || result == ZmodemEscape::Result::Invalid) ? Status::None
                 : (m_bytes.size() == GetSize())                                                    ? Status::Whole
                                                                                                    : Status::Partial;
    }

    return m_status;
}





////////////////////////////////////////////////////////////////////////////////
//
//  ZmodemHeader::IsCrcGood
//
//  A CRC of 32 bits is sent low byte first, and one of 16 bits high byte first.
//
////////////////////////////////////////////////////////////////////////////////

bool ZmodemHeader::IsCrcGood() const
{
    std::span<const Byte>  body = std::span<const Byte> (m_bytes).first (kBodyBytes);
    uint32_t               crc  = 0;



    if (!IsCrc32())
    {
        return XmodemFrame::GetCrc (body) == (Word) ((m_bytes[kBodyBytes] << 8) | m_bytes[kBodyBytes + 1]);
    }

    std::memcpy (&crc, m_bytes.data() + kBodyBytes, sizeof (crc));

    return ZipArchive::ComputeCrc32 (body) == crc;
}





////////////////////////////////////////////////////////////////////////////////
//
//  ZmodemHeader::Format
//
////////////////////////////////////////////////////////////////////////////////

std::string ZmodemHeader::Format() const
{
    std::string  text;



    if (m_status != Status::Whole)
    {
        return "ZMODEM header, incomplete";
    }

    text = std::string ("ZMODEM ") + GetName (GetType());

    if (HasPosition())
    {
        text += std::format (", offset {}", GetPosition());
    }

    return text + ", " + TransferFrame::FormatCheck (true, IsCrcGood());
}





////////////////////////////////////////////////////////////////////////////////
//
//  ZmodemHeader::GetPart
//
//  A hex digit or a ZDLE is part of the byte it begins.
//
////////////////////////////////////////////////////////////////////////////////

ITransferFrame::Part ZmodemHeader::GetPart() const
{
    size_t  count = m_bytes.size() + ((m_digit >= 0 || m_escape.IsPending()) ? 1 : 0);



    if (m_tail != 0)
    {
        return (m_tail == kTailXon) ? Part::Xon : Part::LineEnd;
    }

    if (count <= 1)
    {
        return (count == 0) ? Part::Start : Part::Type;
    }

    return (count > kBodyBytes) ? Part::Crc
         : HasPosition()        ? Part::Position
                                : Part::Flags;
}
