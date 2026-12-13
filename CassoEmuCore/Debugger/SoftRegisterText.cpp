#include "Pch.h"

#include "Debugger/SoftRegisterText.h"





////////////////////////////////////////////////////////////////////////////////
//
//  SoftRegisterText::GetLines
//
//  With `only` the name of an imaginary register, its one line; otherwise
//  every RC register and then every RS register.
//
////////////////////////////////////////////////////////////////////////////////

std::vector<std::string> SoftRegisterText::GetLines (const CSoftRegisters::Bytes & bytes, const std::string & only, char separator, bool isLower)
{
    std::vector<std::string>  lines;
    CRegister                 reg;



    if (CRegisterMap::TryParseName (only, reg))
    {
        lines.push_back (GetOneLine (bytes, reg, separator, isLower));
        return lines;
    }

    for (size_t first = 0; first < CSoftRegisters::kRcCount; first += kPerLine)
    {
        lines.push_back (GetGroupLine (bytes, false, first, separator, isLower));
    }

    for (size_t first = 0; first < CSoftRegisters::kRsCount; first += kPerLine)
    {
        lines.push_back (GetGroupLine (bytes, true, first, separator, isLower));
    }

    return lines;
}





////////////////////////////////////////////////////////////////////////////////
//
//  SoftRegisterText::IsRegisterName
//
////////////////////////////////////////////////////////////////////////////////

bool SoftRegisterText::IsRegisterName (const std::string & only)
{
    CRegister  reg;



    return CRegisterMap::TryParseName (only, reg);
}





////////////////////////////////////////////////////////////////////////////////
//
//  SoftRegisterText::GetCase
//
////////////////////////////////////////////////////////////////////////////////

std::string SoftRegisterText::GetCase (const std::string & text, bool isLower)
{
    std::string  result = text;



    if (isLower)
    {
        std::ranges::transform (result, result.begin(), [] (unsigned char c) { return (char) std::tolower (c); });
    }

    return result;
}





////////////////////////////////////////////////////////////////////////////////
//
//  SoftRegisterText::GetOneLine
//
////////////////////////////////////////////////////////////////////////////////

std::string SoftRegisterText::GetOneLine (const CSoftRegisters::Bytes & bytes, const CRegister & reg, char separator, bool isLower)
{
    bool         isWord = reg.kind == CRegisterKind::Rs;
    std::string  line   = isWord ? std::format ("RS{}{}{:04X}", reg.index, separator, CSoftRegisters::GetPair (bytes, reg.index))
                                 : std::format ("RC{}{}{:02X}", reg.index, separator, bytes[reg.index]);



    return GetCase (line, isLower);
}





////////////////////////////////////////////////////////////////////////////////
//
//  SoftRegisterText::GetGroupLine
//
//  A label with the range, and the values: `RC8-RC15:  00 00 ...`.
//
////////////////////////////////////////////////////////////////////////////////

std::string SoftRegisterText::GetGroupLine (const CSoftRegisters::Bytes & bytes, bool isWord, size_t first, char separator, bool isLower)
{
    static constexpr size_t  kLabelWidth = 10;
    const char             * prefix      = isWord ? "RS" : "RC";
    size_t                   last        = first + kPerLine - 1;
    std::string              label       = std::format ("{}{}-{}{}{}", prefix, first, prefix, last, separator);
    std::string              values;



    for (size_t i = first; i <= last; i++)
    {
        values += isWord ? std::format (" {:04X}", CSoftRegisters::GetPair (bytes, i))
                         : std::format (" {:02X}", bytes[i]);
    }

    return GetCase (std::format ("{:<{}}{}", label, kLabelWidth, values), isLower);
}





