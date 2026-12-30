#include "Pch.h"

#include "Debugger/Pascal/PascalLongInteger.h"





////////////////////////////////////////////////////////////////////////////////
//
//  PascalLongInteger::PascalLongInteger
//
////////////////////////////////////////////////////////////////////////////////

PascalLongInteger::PascalLongInteger (int value) : PascalLongInteger (std::string_view (std::to_string (value)))
{
}





////////////////////////////////////////////////////////////////////////////////
//
//  PascalLongInteger::PascalLongInteger
//
////////////////////////////////////////////////////////////////////////////////

PascalLongInteger::PascalLongInteger (std::string_view text) : PascalLongInteger (text.starts_with ('-'), std::string (text.substr (text.starts_with ('-') ? 1 : 0)))
{
}





////////////////////////////////////////////////////////////////////////////////
//
//  PascalLongInteger::PascalLongInteger
//
////////////////////////////////////////////////////////////////////////////////

PascalLongInteger::PascalLongInteger (bool isNegative, std::string digits) : m_digits (std::move (digits))
{
    m_digits.erase (0, m_digits.find_first_not_of ('0'));
    m_digits     = m_digits.empty() ? "0" : m_digits;
    m_isNegative = isNegative && !IsZero();
}





////////////////////////////////////////////////////////////////////////////////
//
//  PascalLongInteger::GetText
//
////////////////////////////////////////////////////////////////////////////////

std::string PascalLongInteger::GetText() const
{
    return (m_isNegative ? "-" : "") + m_digits;
}





////////////////////////////////////////////////////////////////////////////////
//
//  PascalLongInteger::GetReal
//
////////////////////////////////////////////////////////////////////////////////

double PascalLongInteger::GetReal() const
{
    double  value = 0;



    for (char digit : m_digits)
    {
        value = value * kTen + (digit - '0');
    }

    return m_isNegative ? -value : value;
}





////////////////////////////////////////////////////////////////////////////////
//
//  PascalLongInteger::GetNegated
//
////////////////////////////////////////////////////////////////////////////////

PascalLongInteger PascalLongInteger::GetNegated() const
{
    return PascalLongInteger (!m_isNegative, m_digits);
}





////////////////////////////////////////////////////////////////////////////////
//
//  PascalLongInteger::Compare
//
////////////////////////////////////////////////////////////////////////////////

std::strong_ordering PascalLongInteger::Compare (const std::string & left, const std::string & right)
{
    return (left.size() != right.size()) ? left.size() <=> right.size() : left.compare (right) <=> 0;
}





////////////////////////////////////////////////////////////////////////////////
//
//  PascalLongInteger::Add
//
////////////////////////////////////////////////////////////////////////////////

std::string PascalLongInteger::Add (const std::string & left, const std::string & right)
{
    std::string  sum;
    int          carry = 0;



    for (size_t i = 0; i < left.size() || i < right.size() || carry != 0; i++)
    {
        carry += (i < left.size())  ? left[left.size() - 1 - i]   - '0' : 0;
        carry += (i < right.size()) ? right[right.size() - 1 - i] - '0' : 0;
        sum   += (char) ('0' + carry % kTen);
        carry /= kTen;
    }

    std::ranges::reverse (sum);
    return sum;
}





////////////////////////////////////////////////////////////////////////////////
//
//  PascalLongInteger::Subtract
//
//  The left number is the larger one, or they are equal.
//
////////////////////////////////////////////////////////////////////////////////

std::string PascalLongInteger::Subtract (const std::string & left, const std::string & right)
{
    std::string  difference;
    int          borrow = 0;



    for (size_t i = 0; i < left.size(); i++)
    {
        int  digit = left[left.size() - 1 - i] - '0' - borrow - ((i < right.size()) ? right[right.size() - 1 - i] - '0' : 0);



        borrow      = (digit < 0) ? 1 : 0;
        difference += (char) ('0' + digit + borrow * kTen);
    }

    std::ranges::reverse (difference);
    return difference;
}





////////////////////////////////////////////////////////////////////////////////
//
//  PascalLongInteger::operator+
//
////////////////////////////////////////////////////////////////////////////////

PascalLongInteger PascalLongInteger::operator+ (const PascalLongInteger & other) const
{
    bool  isLarger = Compare (m_digits, other.m_digits) >= 0;



    if (m_isNegative == other.m_isNegative)
    {
        return PascalLongInteger (m_isNegative, Add (m_digits, other.m_digits));
    }

    return isLarger ? PascalLongInteger (m_isNegative,       Subtract (m_digits, other.m_digits))
                    : PascalLongInteger (other.m_isNegative, Subtract (other.m_digits, m_digits));
}





////////////////////////////////////////////////////////////////////////////////
//
//  PascalLongInteger::operator-
//
////////////////////////////////////////////////////////////////////////////////

PascalLongInteger PascalLongInteger::operator- (const PascalLongInteger & other) const
{
    return *this + other.GetNegated();
}





////////////////////////////////////////////////////////////////////////////////
//
//  PascalLongInteger::operator*
//
////////////////////////////////////////////////////////////////////////////////

PascalLongInteger PascalLongInteger::operator* (const PascalLongInteger & other) const
{
    std::string  product = "0";
    std::string  zeros;



    for (size_t i = other.m_digits.size(); i > 0; i--)
    {
        for (char digit = '0'; digit < other.m_digits[i - 1]; digit++)
        {
            product = Add (product, m_digits + zeros);
        }

        zeros += '0';
    }

    return PascalLongInteger (m_isNegative != other.m_isNegative, product);
}





////////////////////////////////////////////////////////////////////////////////
//
//  PascalLongInteger::operator/
//
//  Long division: each digit of the quotient is how many times the divisor goes
//  into what is left.
//
////////////////////////////////////////////////////////////////////////////////

PascalLongInteger PascalLongInteger::operator/ (const PascalLongInteger & other) const
{
    std::string  quotient;
    std::string  rest;



    for (char next : m_digits)
    {
        char  digit = '0';



        rest += next;
        rest.erase (0, (std::min) (rest.find_first_not_of ('0'), rest.size() - 1));

        while (Compare (rest, other.m_digits) >= 0)
        {
            rest = Subtract (rest, other.m_digits);
            rest.erase (0, (std::min) (rest.find_first_not_of ('0'), rest.size() - 1));
            digit++;
        }

        quotient += digit;
    }

    return PascalLongInteger (m_isNegative != other.m_isNegative, quotient);
}





////////////////////////////////////////////////////////////////////////////////
//
//  PascalLongInteger::operator<=>
//
////////////////////////////////////////////////////////////////////////////////

std::strong_ordering PascalLongInteger::operator<=> (const PascalLongInteger & other) const
{
    if (m_isNegative != other.m_isNegative)
    {
        return m_isNegative ? std::strong_ordering::less : std::strong_ordering::greater;
    }

    return m_isNegative ? Compare (other.m_digits, m_digits) : Compare (m_digits, other.m_digits);
}
