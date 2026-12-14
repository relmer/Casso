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
//  and RC10 line up: `RC0:  00    RC1:  11    RC2:  22`. An RS cell is two
//  digits wider than an RC cell, so its gap is two spaces narrower and the RS
//  columns line up under the RC columns. A label, its padding and its value
//  are joined by no-break spaces, so a console that wraps the line breaks only
//  in the gaps between registers.
//
////////////////////////////////////////////////////////////////////////////////

std::string SoftRegisterText::GetGroupLine (const CSoftRegisters::Bytes & bytes, bool isWord, size_t first, char separator, bool isLower)
{
    static constexpr size_t  kLabelWidth = 5;
    static constexpr char    kRcGap[]    = "    ";
    static constexpr char    kRsGap[]    = "  ";
    const char             * prefix      = isWord ? "RS" : "RC";
    const char             * gap         = isWord ? kRsGap : kRcGap;
    std::string              line;
    std::string              label;
    std::string              value;
    size_t                   padCount    = 0;



    for (size_t i = first; i < first + kPerLine; i++)
    {
        label    = std::format ("{}{}{}", prefix, i, separator);
        value    = isWord ? std::format ("{:04X}", CSoftRegisters::GetPair (bytes, i))
                          : std::format ("{:02X}", bytes[i]);
        padCount = (kLabelWidth > label.size() ? kLabelWidth - label.size() : 0) + 1;

        line += (i == first) ? "" : gap;
        line += label;

        for (size_t pad = 0; pad < padCount; pad++)
        {
            line += kNoBreakSpace;
        }

        line += value;
    }

    return GetCase (line, isLower);
}





