#pragma once

#include "Debugger/CSoftRegisters.h"





////////////////////////////////////////////////////////////////////////////////
//
//  SoftRegisterText
//
//  The imaginary registers as lines of a register reply: RC0-RC31 and
//  RS0-RS15 eight to a line, or the one register that a command specified.
//  Each dialect's formatter passes the separator and the letter case it uses
//  for the registers it lists.
//
////////////////////////////////////////////////////////////////////////////////

class SoftRegisterText
{
public:
    static std::vector<std::string>  GetLines (const CSoftRegisters::Bytes & bytes, const std::string & only, char separator, bool isLower);

    //  Whether `only` is one imaginary register, which a reply lists without
    //  the CPU's registers.
    static bool                      IsRegisterName (const std::string & only);

private:
    static constexpr size_t  kPerLine        = 8;
    static constexpr char    kNoBreakSpace[] = "\xC2\xA0";   // U+00A0 in UTF-8

    static std::string  GetCase       (const std::string & text, bool isLower);
    static std::string  GetOneLine    (const CSoftRegisters::Bytes & bytes, const CRegister & reg, char separator, bool isLower);
    static std::string  GetGroupLine  (const CSoftRegisters::Bytes & bytes, bool isWord, size_t first, char separator, bool isLower);
};
