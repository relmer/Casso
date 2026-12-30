#pragma once

#include "Debugger/Pascal/PascalType.h"





////////////////////////////////////////////////////////////////////////////////
//
//  PascalValueText
//
//  The value of a variable as a Pascal program writes it, and such a text back to
//  a value. A value is the words of its type, and one in a packed record or
//  array is a word with its bits moved to the low end.
//
////////////////////////////////////////////////////////////////////////////////

class PascalValueText
{
public:

    using Words = std::vector<Word>;

    //  A value of type `word`, which nothing declares.
    static std::string  FormatWord  (Word value);

    static std::string  FormatPointer (Word address);

    //  The members of a set, by the type of its members. A member with no type
    //  is a number.
    static std::string  FormatMembers (const PascalTypes & types, int member, std::span<const Word> value);

    //  The characters of a string or of a packed array of them.
    static std::string  GetChars      (std::span<const Word> value, size_t first, size_t count);
    static bool         IsCharArray   (const PascalTypes & types, int type);

    //  Characters as a string constant. One that can't be printed is a dot.
    static std::string  Quote         (std::string_view chars);

    static std::string  Format      (const PascalTypes & types, int type, std::span<const Word> value);

    //  The number of a value's Real words, and those of a number.
    static float        GetReal     (std::span<const Word> value);
    static void         SetReal     (float number, Words & outValue);

    //  Whether the text of a value can be parsed: an array, a record, or a file
    //  is changed by its parts, but for a packed array of characters.
    static bool         IsEditable  (const PascalTypes & types, int type);

    //  The value the text is of, put in `ioValue`, which has the words that are
    //  there now. False with outError, and nothing changed, for a text that is
    //  not a value of the type.
    static bool         TryParse    (const PascalTypes & types, int type, std::string_view text, Words & ioValue, std::string & outError);

    //  An ordinal constant: a number, a character, or an identifier.
    static bool         TryParseOrdinal (const PascalTypes & types, int type, std::string_view text, int & outOrdinal);

    static Byte         GetByte     (std::span<const Word> value, size_t index);
    static void         SetByte     (Words & ioValue, size_t index, Byte byte);

    //  The words of a file variable's state.
    static constexpr int  kFileBuffer  = 0;     // the address of the buffer variable
    static constexpr int  kFileEoln    = 1;
    static constexpr int  kFileEof     = 2;
    static constexpr int  kFileIsOpen  = 5;

    static constexpr Word  kNil        = 0;

private:

    //  The text of an array or a record stops here.
    static constexpr size_t  kMaxChars     = 60;
    static constexpr size_t  kNoLimit      = SIZE_MAX;
    static constexpr int     kDigitBits    = 4;
    static constexpr Byte    kNegativeSign = 0xFF;

    static Word         GetPart       (std::span<const Word> value, const PascalPart & part);
    static std::string  FormatReal    (std::span<const Word> value);
    static std::string  FormatLong    (std::span<const Word> value);
    static std::string  FormatString  (const PascalType & type, std::span<const Word> value);
    static std::string  FormatArray   (const PascalTypes & types, int type, std::span<const Word> value);
    static std::string  FormatRecord  (const PascalTypes & types, const PascalType & type, std::span<const Word> value);
    static std::string  FormatPart    (const PascalTypes & types, const PascalPart & part, std::span<const Word> value);

    static bool              TryParseReal    (std::string_view text, Words & ioValue);
    static bool              TryParseLong    (const PascalType & type, std::string_view text, Words & ioValue);
    static bool              TryParseQuoted  (std::string_view text, std::string & outChars);
    static bool              TryParseSet     (const PascalTypes & types, const PascalType & type, std::string_view text, Words & ioValue);
    static bool              TryParseChars   (const PascalTypes & types, int type, std::string_view text, Words & ioValue);
    static bool              TryParsePointer (std::string_view text, Words & ioValue);
    static std::string_view  Trim            (std::string_view text);
};
