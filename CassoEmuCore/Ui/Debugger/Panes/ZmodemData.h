#pragma once

#include "Pch.h"

#include "Ui/Debugger/Panes/TransferFrame.h"
#include "Ui/Debugger/Panes/ZmodemEscape.h"





////////////////////////////////////////////////////////////////////////////////
//
//  ZmodemData
//
//  A run of data after a ZMODEM header: up to 8K of it, then a code for what
//  follows it and a CRC of the data and the code.
//
////////////////////////////////////////////////////////////////////////////////

class ZmodemData : public ITransferFrame
{
public:
    explicit ZmodemData (const TransferContext & context) : m_context (context) {}

    Status       Add      (Byte value) override;
    bool         IsTail   (Byte value) const override { return !IsEnded() && value == ZmodemEscape::kXon; }
    bool         IsEnded  () const override { return m_end != ZmodemEscape::kEndWait || m_hasXon; }
    Part         GetPart  () const override { return m_hasXon ? Part::None : (m_end != 0) ? Part::Check : Part::Data; }
    std::string  Format   () const override;

    size_t       GetSize  () const { return m_data.size(); }

    //  Whether more data follows it, and not a header.
    bool         HasMore  () const { return m_end == ZmodemEscape::kEndMore || m_end == ZmodemEscape::kEndMoreAt; }

private:
    static constexpr size_t  kMaxBytes = 8192;

    size_t       GetCrcBytes () const { return m_context.isCrc32 ? sizeof (uint32_t) : sizeof (Word); }
    bool         IsCrcGood   () const;

    TransferContext    m_context;
    ZmodemEscape       m_escape;
    std::vector<Byte>  m_data;
    std::vector<Byte>  m_crc;
    Byte               m_end    = 0;
    bool               m_hasXon = false;
    Status             m_status = Status::Partial;
};
