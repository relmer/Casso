#include "Pch.h"

#include "Ui/Debugger/Panes/ZmodemData.h"

#include "Ui/Debugger/Panes/XmodemFrame.h"
#include "Ui/Debugger/Panes/ZmodemHeader.h"
#include "Update/ZipArchive.h"





////////////////////////////////////////////////////////////////////////////////
//
//  ZmodemData::Add
//
////////////////////////////////////////////////////////////////////////////////

ITransferFrame::Status ZmodemData::Add (Byte value)
{
    ZmodemEscape::Result  result  = ZmodemEscape::Result::Pending;
    Byte                  decoded = 0;



    if (m_status == Status::Whole)
    {
        m_hasXon = true;
        return m_status;
    }

    result = m_escape.Add (value, decoded);

    if (result == ZmodemEscape::Result::Value)
    {
        ((m_end == 0) ? m_data : m_crc).push_back (decoded);
    }
    else if (result == ZmodemEscape::Result::End && m_end == 0)
    {
        m_end = decoded;
    }
    else if (result != ZmodemEscape::Result::Pending)
    {
        m_status = Status::None;
        return m_status;
    }

    m_status = (m_data.size() > kMaxBytes)      ? Status::None
             : (m_crc.size() == GetCrcBytes()) ? Status::Whole
                                                : Status::Partial;

    return m_status;
}





////////////////////////////////////////////////////////////////////////////////
//
//  ZmodemData::GetPart
//
//  A ZDLE is part of the byte it begins.
//
////////////////////////////////////////////////////////////////////////////////

ITransferFrame::Part ZmodemData::GetPart() const
{
    if (m_hasXon)
    {
        return Part::None;
    }

    if (m_end == 0)
    {
        return Part::Data;
    }

    return (m_crc.empty() && !m_escape.IsPending()) ? Part::End : Part::Crc;
}





////////////////////////////////////////////////////////////////////////////////
//
//  ZmodemData::IsCrcGood
//
////////////////////////////////////////////////////////////////////////////////

bool ZmodemData::IsCrcGood() const
{
    std::vector<Byte>  bytes = m_data;
    uint32_t           crc   = 0;



    bytes.push_back (m_end);

    if (!m_context.isCrc32)
    {
        return XmodemFrame::GetCrc (bytes) == (Word) ((m_crc[0] << 8) | m_crc[1]);
    }

    std::memcpy (&crc, m_crc.data(), sizeof (crc));

    return ZipArchive::ComputeCrc32 (bytes) == crc;
}





////////////////////////////////////////////////////////////////////////////////
//
//  ZmodemData::Format
//
////////////////////////////////////////////////////////////////////////////////

std::string ZmodemData::Format() const
{
    std::string  text = "ZMODEM data";
    std::string  file;



    if (m_context.headerType == ZmodemHeader::kFile && TransferFrame::TryParseFile (m_data, file))
    {
        text = "ZMODEM file " + file;
    }
    else
    {
        text += (m_context.headerType == ZmodemHeader::kData) ? std::format (" at offset {}", m_context.offset) : std::string();
        text += std::format (", {} byte{}", m_data.size(), (m_data.size() == 1) ? "" : "s");
    }

    return text + ", " + ((m_status == Status::Whole) ? TransferFrame::FormatCheck (true, IsCrcGood()) : "incomplete");
}
