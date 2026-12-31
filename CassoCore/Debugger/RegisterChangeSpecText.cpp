#include "Pch.h"

#include "Debugger/RegisterChangeSpecText.h"





//  Each register's words, in ChangedRegister's order: BPREG's word, its
//  letter, the Trigger column's text and the description's word.
struct RegisterChangeSpecText::Words
{
    const char  * word;
    const char  * letter;
    const char  * trigger;
    const char  * description;
};

static constexpr RegisterChangeSpecText::Words  s_kRegisterWords[] =
{
    { "ENV",  "E", "Environment", "environment" },
    { "BANK", "B", "Bank",        "bank"        },
    { "ZP",   "Z", "Zero page",   "zero page"   },
};





////////////////////////////////////////////////////////////////////////////////
//
//  RegisterChangeSpecText::TryParseRegister
//
////////////////////////////////////////////////////////////////////////////////

bool RegisterChangeSpecText::TryParseRegister (const std::string & word, ChangedRegister & reg)
{
    std::string  upper = word;



    std::transform (upper.begin(), upper.end(), upper.begin(), [] (char ch) { return (char) std::toupper ((unsigned char) ch); });

    for (size_t i = 0; i < std::size (s_kRegisterWords); i++)
    {
        if (upper == s_kRegisterWords[i].word || upper == s_kRegisterWords[i].letter)
        {
            reg = (ChangedRegister) i;
            return true;
        }
    }

    return false;
}





////////////////////////////////////////////////////////////////////////////////
//
//  RegisterChangeSpecText::FormatArguments
//
////////////////////////////////////////////////////////////////////////////////

std::string RegisterChangeSpecText::FormatArguments (const RegisterChangeSpec & spec)
{
    std::string  text = s_kRegisterWords[(size_t) spec.reg].word;



    if (spec.bit.has_value())
    {
        text += std::format (" BIT {}", *spec.bit);
    }

    if (spec.value.has_value())
    {
        text += spec.bit.has_value() ? std::format (" {}", *spec.value) : std::format (" {:02X}", *spec.value);
    }

    return text;
}





////////////////////////////////////////////////////////////////////////////////
//
//  RegisterChangeSpecText::GetDescription
//
////////////////////////////////////////////////////////////////////////////////

std::string RegisterChangeSpecText::GetDescription (const RegisterChangeSpec & spec)
{
    std::string  text = s_kRegisterWords[(size_t) spec.reg].description;



    if (spec.bit.has_value())
    {
        text += std::format (" bit {}", *spec.bit);
    }

    text += " change";

    if (spec.value.has_value())
    {
        text += spec.bit.has_value() ? std::format (" to {}", *spec.value) : std::format (" to ${:02X}", *spec.value);
    }

    return text;
}





////////////////////////////////////////////////////////////////////////////////
//
//  RegisterChangeSpecText::GetTriggerText
//
////////////////////////////////////////////////////////////////////////////////

const char * RegisterChangeSpecText::GetTriggerText (ChangedRegister reg)
{
    return s_kRegisterWords[(size_t) reg].trigger;
}





////////////////////////////////////////////////////////////////////////////////
//
//  RegisterChangeSpecText::GetLetter
//
////////////////////////////////////////////////////////////////////////////////

const char * RegisterChangeSpecText::GetLetter (ChangedRegister reg)
{
    return s_kRegisterWords[(size_t) reg].letter;
}





////////////////////////////////////////////////////////////////////////////////
//
//  RegisterChangeSpecText::IsMatch
//
////////////////////////////////////////////////////////////////////////////////

bool RegisterChangeSpecText::IsMatch (const RegisterChangeSpec & spec, Byte previous, Byte value)
{
    constexpr Byte  kAllBits = 0xFF;
    Byte            mask     = spec.bit.has_value() ? (Byte) (1u << *spec.bit) : kAllBits;
    bool            isOn     = (value & mask) != 0;



    if ((previous & mask) == (value & mask))
    {
        return false;
    }

    if (!spec.value.has_value())
    {
        return true;
    }

    return spec.bit.has_value() ? (isOn == (*spec.value != 0)) : (value == *spec.value);
}
