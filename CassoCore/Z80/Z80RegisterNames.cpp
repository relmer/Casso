#include "Pch.h"

#include "Z80/Z80RegisterNames.h"





////////////////////////////////////////////////////////////////////////////////
//
//  Z80RegisterNames::IsName
//
////////////////////////////////////////////////////////////////////////////////

bool Z80RegisterNames::IsName (const std::string & name)
{
    Word  value = 0;



    return TryGet (Z80Registers(), name, value);
}





////////////////////////////////////////////////////////////////////////////////
//
//  Z80RegisterNames::TryGet
//
////////////////////////////////////////////////////////////////////////////////

bool Z80RegisterNames::TryGet (const Z80Registers & registers, const std::string & name, Word & outValue)
{
    Z80Registers  copy    = registers;
    Word        * pair    = FindPair (copy, name);
    Byte        * single  = FindByte (copy, name);
    bool        * bit     = FindBit  (copy, name);
    std::string   half;
    bool          isHigh  = false;
    bool          isKnown = true;
    Byte          flag    = 0;



    if (pair != nullptr)
    {
        outValue = *pair;
    }
    else if (single != nullptr)
    {
        outValue = *single;
    }
    else if (bit != nullptr)
    {
        outValue = *bit ? 1 : 0;
    }
    else if (FindHalf (name, half, isHigh))
    {
        pair     = FindPair (copy, half);
        outValue = isHigh ? (Word) (*pair >> 8) : (Word) (*pair & 0xFF);
    }
    else if (name.size() == 3 && name.starts_with ("F.") && TryGetFlag (name[2], flag))
    {
        outValue = ((registers.af & flag) != 0) ? 1 : 0;
    }
    else
    {
        isKnown = false;
    }

    return isKnown;
}





////////////////////////////////////////////////////////////////////////////////
//
//  Z80RegisterNames::GetMost
//
////////////////////////////////////////////////////////////////////////////////

Word Z80RegisterNames::GetMost (const std::string & name)
{
    static constexpr Word  kMostMode = 2;
    Z80Registers           registers;
    std::string            half;
    bool                   isHigh    = false;
    Word                   most      = 0;



    if (FindPair (registers, name) != nullptr)
    {
        most = 0xFFFF;
    }
    else if (name == "IM")
    {
        most = kMostMode;
    }
    else if (FindByte (registers, name) != nullptr || FindHalf (name, half, isHigh))
    {
        most = 0xFF;
    }
    else if (FindBit (registers, name) != nullptr)
    {
        most = 1;
    }

    return most;
}





////////////////////////////////////////////////////////////////////////////////
//
//  Z80RegisterNames::TrySet
//
////////////////////////////////////////////////////////////////////////////////

bool Z80RegisterNames::TrySet (Z80Registers & registers, const std::string & name, Word value)
{
    Word         * pair   = FindPair (registers, name);
    Byte         * single = FindByte (registers, name);
    bool         * bit    = FindBit  (registers, name);
    Word           most   = GetMost  (name);
    std::string    half;
    bool           isHigh = false;



    if (most == 0 || value > most)
    {
        return false;
    }

    if (pair != nullptr)
    {
        *pair = value;
    }
    else if (single != nullptr)
    {
        *single = (Byte) value;
    }
    else if (bit != nullptr)
    {
        *bit = value != 0;
    }
    else if (FindHalf (name, half, isHigh))
    {
        pair  = FindPair (registers, half);
        *pair = isHigh ? (Word) ((*pair & 0x00FF) | (value << 8)) : (Word) ((*pair & 0xFF00) | value);
    }

    return true;
}





////////////////////////////////////////////////////////////////////////////////
//
//  Z80RegisterNames::TryGetFlag
//
////////////////////////////////////////////////////////////////////////////////

bool Z80RegisterNames::TryGetFlag (char letter, Byte & outBit)
{
    size_t  index = kFlagLetters.find (letter == 'V' ? 'P' : letter);



    if (index == std::string_view::npos)
    {
        return false;
    }

    outBit = (Byte) (1 << index);
    return true;
}





////////////////////////////////////////////////////////////////////////////////
//
//  Z80RegisterNames::FormatFlags
//
////////////////////////////////////////////////////////////////////////////////

std::string Z80RegisterNames::FormatFlags (Byte f)
{
    std::string  text;



    for (size_t i = kFlagLetters.size(); i-- > 0; )
    {
        text += ((f >> i) & 1) != 0 ? kFlagLetters[i] : '.';
    }

    return text;
}





////////////////////////////////////////////////////////////////////////////////
//
//  Z80RegisterNames::FindPair
//
////////////////////////////////////////////////////////////////////////////////

Word * Z80RegisterNames::FindPair (Z80Registers & registers, const std::string & name)
{
    const std::pair<const char *, Word *>  pairs[] =
    {
        { "AF",  &registers.af    }, { "BC",  &registers.bc    }, { "DE",  &registers.de    }, { "HL",  &registers.hl    },
        { "AF'", &registers.afAlt }, { "BC'", &registers.bcAlt }, { "DE'", &registers.deAlt }, { "HL'", &registers.hlAlt },
        { "IX",  &registers.ix    }, { "IY",  &registers.iy    }, { "SP",  &registers.sp    }, { "PC",  &registers.pc    },
    };



    for (const auto & [each, value] : pairs)
    {
        if (name == each)
        {
            return value;
        }
    }

    return nullptr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  Z80RegisterNames::FindByte
//
////////////////////////////////////////////////////////////////////////////////

Byte * Z80RegisterNames::FindByte (Z80Registers & registers, const std::string & name)
{
    return (name == "I")  ? &registers.i
         : (name == "R")  ? &registers.r
         : (name == "IM") ? &registers.interruptMode
         :                  nullptr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  Z80RegisterNames::FindBit
//
////////////////////////////////////////////////////////////////////////////////

bool * Z80RegisterNames::FindBit (Z80Registers & registers, const std::string & name)
{
    return (name == "IFF1") ? &registers.iff1
         : (name == "IFF2") ? &registers.iff2
         :                    nullptr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  Z80RegisterNames::FindHalf
//
//  The pair a one-letter register is half of.
//
////////////////////////////////////////////////////////////////////////////////

bool Z80RegisterNames::FindHalf (const std::string & name, std::string & outPair, bool & outIsHigh)
{
    static constexpr std::string_view  kHalves = "AFBCDEHL";
    size_t                             index   = (name.size() == 1) ? kHalves.find (name[0]) : std::string_view::npos;



    if (index == std::string_view::npos)
    {
        return false;
    }

    outPair   = kHalves.substr (index & ~(size_t) 1, 2);
    outIsHigh = (index & 1) == 0;
    return true;
}
