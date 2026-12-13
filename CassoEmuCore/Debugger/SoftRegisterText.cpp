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
//  Eight registers, each with its own label and padded so the labels of RC0
//  and RC10 line up: `RC0:  00    RC1:  11    RC2:  22`.
//
////////////////////////////////////////////////////////////////////////////////

std::string SoftRegisterText::GetGroupLine (const CSoftRegisters::Bytes & bytes, bool isWord, size_t first, char separator, bool isLower)
{
    static constexpr size_t  kLabelWidth = 5;
    static constexpr char    kGap[]      = "    ";
    const char             * prefix      = isWord ? "RS" : "RC";
    std::string              line;
    std::string              label;



    for (size_t i = first; i < first + kPerLine; i++)
    {
        label = std::format ("{}{}{}", prefix, i, separator);
        line += (i == first) ? "" : kGap;
        line += isWord ? std::format ("{:<{}} {:04X}", label, kLabelWidth, CSoftRegisters::GetPair (bytes, i))
                       : std::format ("{:<{}} {:02X}", label, kLabelWidth, bytes[i]);
    }

    return GetCase (line, isLower);
}





