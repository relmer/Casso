#pragma once

#include "Pch.h"





////////////////////////////////////////////////////////////////////////////////
//
//  ZmodemEscape
//
//  ZMODEM's escapes, a byte at a time. A ZDLE is followed by a byte with bit 6
//  inverted, by the end of a run of data, or by a code for $7F or $FF. An XON or
//  XOFF between them is flow control and not data.
//
////////////////////////////////////////////////////////////////////////////////

class ZmodemEscape
{
public:
    static constexpr Byte  kZdle = 0x18;
    static constexpr Byte  kXon  = 0x11;

    //  The ends of a run of data. Another run follows the middle two.
    static constexpr Byte  kEndLast   = 'h';    // ZCRCE
    static constexpr Byte  kEndMore   = 'i';    // ZCRCG
    static constexpr Byte  kEndMoreAt = 'j';    // ZCRCQ
    static constexpr Byte  kEndWait   = 'k';    // ZCRCW, with an XON after it

    enum class Result : Byte
    {
        Pending,
        Value,
        End,
        Invalid,
    };

    Result  Add       (Byte value, Byte & outValue);

    //  Whether the last byte added was a ZDLE, with its byte yet to come.
    bool    IsPending () const { return m_isEscaped; }

private:
    bool  m_isEscaped = false;
};
