#pragma once

#include "Pch.h"

#include "Ui/Debugger/Panes/TransferFrame.h"





////////////////////////////////////////////////////////////////////////////////
//
//  XmodemFrame
//
//  An XMODEM block as it is on the line: SOH and 128 bytes, or STX and 1,024,
//  after the block's number and its complement, with a checksum of one byte or a
//  CRC of two at the end. The protocols made from XMODEM have the same block:
//
//      YMODEM, SEAlink   a block 0 with the file's name and size
//      Telink            the same, beginning with SYN in place of SOH
//      WXMODEM           SYNs before each block, and a DLE before a byte that is
//                        sent with bit 6 inverted
//
////////////////////////////////////////////////////////////////////////////////

class XmodemFrame : public ITransferFrame
{
public:
    static constexpr Byte  kSoh = 0x01;
    static constexpr Byte  kStx = 0x02;
    static constexpr Byte  kSyn = 0x16;

    explicit XmodemFrame (const TransferContext & context) : m_context (context) {}

    static bool            IsStart     (Byte value) { return value == kSoh || value == kStx || value == kSyn; }
    static Word            GetCrc      (std::span<const Byte> data);
    static const char    * GetName     (TransferContext::Modem modem);

    Status                 Add         (Byte value) override;
    bool                   IsRestart   (Byte value) const override { return m_isWxmodem && m_block.size() > 1 && value == kSyn; }
    Part                   GetPart     () const override;
    std::string            Format      () const override;

    //  Whether the block's number and its complement are there.
    bool                   HasHead     () const { return m_block.size() >= kHeadBytes; }

    bool                   IsWxmodem   () const { return m_isWxmodem; }
    bool                   IsTelink    () const { return m_block.front() == kSyn; }
    bool                   HasCrc      () const { return m_block.size() == kHeadBytes + GetDataBytes() + kCrcBytes; }
    Byte                   GetNumber   () const { return m_block[1]; }
    std::span<const Byte>  GetData     () const { return std::span<const Byte> (m_block).subspan (kHeadBytes, GetDataBytes()); }

    //  The name and size in a SEAlink or Telink block 0.
    static bool            TryParseLinkFile (std::span<const Byte> data, std::string & outFile);

private:
    static constexpr size_t  kHeadBytes  = 3;
    static constexpr size_t  kShortBytes = 128;
    static constexpr size_t  kLongBytes  = 1024;
    static constexpr size_t  kCrcBytes   = 2;

    size_t       GetDataBytes () const { return (m_block.front() == kStx) ? kLongBytes : kShortBytes; }
    Status       GetStatus    () const;
    std::string  FormatHeader () const;

    static Byte  GetChecksum  (std::span<const Byte> data);

    TransferContext    m_context;
    std::vector<Byte>  m_block;                // from its SOH, with WXMODEM's escapes decoded
    size_t             m_synCount  = 0;
    bool               m_isWxmodem = false;
    bool               m_isEscaped = false;
    Status             m_status    = Status::Partial;
};
