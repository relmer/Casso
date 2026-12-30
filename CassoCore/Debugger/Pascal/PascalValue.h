#pragma once

#include "Debugger/Pascal/PascalLongInteger.h"
#include "Debugger/Pascal/PascalValueText.h"





////////////////////////////////////////////////////////////////////////////////
//
//  PascalValue
//
//  The value of an expression.
//
//  type is that of an ordinal, a pointer, or a structure, and of a set's members.
//  It is PascalTypes::kUnknown for a word nothing declares, for NIL, and for the
//  members of [].
//
////////////////////////////////////////////////////////////////////////////////

struct PascalValue
{
    enum class Kind
    {
        Ordinal,
        Real,
        LongInteger,
        String,         // a packed array of characters too
        Set,
        Pointer,
        Structure,
    };

    Kind               kind    = Kind::Ordinal;
    int                type    = PascalTypes::kUnknown;
    int                ordinal = 0;
    float              real    = 0;
    PascalLongInteger  number;
    std::string        text;
    std::vector<Word>  words;     // a set's, or a structure's

    static PascalValue  MakeOrdinal (int type, int ordinal);
    static PascalValue  MakeReal    (double real);
    static PascalValue  MakeLong    (const PascalLongInteger & number);
    static PascalValue  MakeString  (std::string_view text);

    bool         IsMember    (int member) const { return member >= 0 && member / PascalTypes::kWordBits < (int) words.size() && ((words[(size_t) member / PascalTypes::kWordBits] >> (member % PascalTypes::kWordBits)) & 1) != 0; }
    void         AddMember   (int member);

    std::string  GetText     (const PascalTypes & types) const;
    std::string  GetTypeText (const PascalTypes & types) const;
};
