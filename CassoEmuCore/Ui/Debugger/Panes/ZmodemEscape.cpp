#include "Pch.h"

#include "Ui/Debugger/Panes/ZmodemEscape.h"





////////////////////////////////////////////////////////////////////////////////
//
//  ZmodemEscape::Add
//
////////////////////////////////////////////////////////////////////////////////

ZmodemEscape::Result ZmodemEscape::Add (
    Byte    value,
    Byte  & outValue)
{
    constexpr Byte  kCharacterMask = 0x7F;
    constexpr Byte  kXoff          = 0x13;
    constexpr Byte  kEscapeMask    = 0x60;
    constexpr Byte  kEscaped       = 0x40;
    constexpr Byte  kRubout        = 'l';
    constexpr Byte  kHighRubout    = 'm';
    Byte            character      = (Byte) (value & kCharacterMask);



    outValue = value;

    if (character == kXon || character == kXoff)
    {
        return Result::Pending;
    }

    if (!m_isEscaped)
    {
        m_isEscaped = value == kZdle;
        return m_isEscaped ? Result::Pending : Result::Value;
    }

    m_isEscaped = false;

    if (value >= kEndLast && value <= kEndWait)
    {
        return Result::End;
    }

    if (value == kRubout || value == kHighRubout)
    {
        outValue = (value == kRubout) ? 0x7F : 0xFF;
        return Result::Value;
    }

    outValue = (Byte) (value ^ kEscaped);

    return ((value & kEscapeMask) == kEscaped) ? Result::Value : Result::Invalid;
}
