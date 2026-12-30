#pragma once

#include "Pch.h"

#include "Ui/Debugger/Panes/TransferFrame.h"
#include "Ui/Debugger/Panes/ZmodemEscape.h"





////////////////////////////////////////////////////////////////////////////////
//
//  ZmodemHeader
//
//  A ZMODEM header: one or two asterisks, a ZDLE, the format, a type, four bytes
//  for a position or flags, and a CRC. The format is hex digits with a line end
//  after them, or bytes with a CRC of 16 or 32 bits.
//
////////////////////////////////////////////////////////////////////////////////

class ZmodemHeader : public ITransferFrame
{
public:
    static constexpr Byte  kPad = '*';

    enum Type : Byte
    {
        kSinit   = 2,
        kAck     = 3,
        kFile    = 4,
        kRpos    = 9,
        kData    = 10,
        kEof     = 11,
        kCommand = 18,
        kStderr  = 19,
    };

    Status       Add         (Byte value) override;
    bool         IsTail      (Byte value) const override { return m_format == kHex && GetTail (value) > m_tail; }
    bool         IsEnded     () const override { return m_format != kHex || m_tail == kTailXon; }
    Part         GetPart     () const override;
    std::string  Format      () const override;

    Byte         GetType     () const { return m_bytes[0]; }
    uint32_t     GetPosition () const { return m_bytes[1] | (m_bytes[2] << 8) | (m_bytes[3] << 16) | ((uint32_t) m_bytes[4] << 24); }
    bool         IsCrc32     () const { return m_format == kBinary32; }

    //  Whether a run of data follows a header of the type.
    static bool  HasData     (Byte type) { return type == kSinit || type == kFile || type == kData || type == kCommand || type == kStderr; }

private:
    static constexpr Byte  kHex      = 'B';
    static constexpr Byte  kBinary16 = 'A';
    static constexpr Byte  kBinary32 = 'C';

    static constexpr size_t  kBodyBytes = 5;    // the type and the position

    static constexpr int  kTailXon = 3;

    static int           GetTail    (Byte value);
    static const char  * GetName    (Byte type);

    //  Whether the four bytes after the type are an offset in the file, and
    //  not flags.
    bool                 HasPosition () const { return GetType() == kAck || GetType() == kRpos || GetType() == kData || GetType() == kEof; }

    size_t               GetSize    () const { return kBodyBytes + (IsCrc32() ? sizeof (uint32_t) : sizeof (Word)); }
    Status               AddHex     (Byte value);
    bool                 IsCrcGood  () const;

    std::vector<Byte>    m_bytes;                          // the type, the position and the CRC
    ZmodemEscape         m_escape;
    Byte                 m_format   = 0;
    size_t               m_padCount = 0;
    bool                 m_hasZdle  = false;
    int                  m_digit    = -1;                  // the first of a pair
    int                  m_tail     = 0;
    Status               m_status   = Status::Partial;
};
