#pragma once

#include "Pch.h"





////////////////////////////////////////////////////////////////////////////////
//
//  PascalLongInteger
//
//  A whole number of any length, for the arithmetic of Apple Pascal's INTEGER[n].
//  It is a sign and its decimal digits, with no zero before them but in 0 itself.
//
////////////////////////////////////////////////////////////////////////////////

class PascalLongInteger
{
public:
    PascalLongInteger() = default;
    explicit PascalLongInteger (int value);

    //  The text has digits, after a minus sign for a negative number.
    explicit PascalLongInteger (std::string_view text);

    std::string          GetText    () const;
    double               GetReal    () const;
    bool                 IsZero     () const { return m_digits == "0"; }
    size_t               GetLength  () const { return m_digits.size(); }

    PascalLongInteger    GetNegated () const;
    PascalLongInteger    operator+  (const PascalLongInteger & other) const;
    PascalLongInteger    operator-  (const PascalLongInteger & other) const;
    PascalLongInteger    operator*  (const PascalLongInteger & other) const;

    //  A quotient has no fraction and is toward 0. The other one isn't 0.
    PascalLongInteger    operator/  (const PascalLongInteger & other) const;

    std::strong_ordering operator<=> (const PascalLongInteger & other) const;
    bool                 operator==  (const PascalLongInteger & other) const = default;

private:
    static constexpr int  kTen = 10;

    PascalLongInteger (bool isNegative, std::string digits);

    static std::strong_ordering  Compare  (const std::string & left, const std::string & right);
    static std::string           Add      (const std::string & left, const std::string & right);
    static std::string           Subtract (const std::string & left, const std::string & right);

    bool         m_isNegative = false;
    std::string  m_digits     = "0";
};
