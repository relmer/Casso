#pragma once

#include "Pch.h"





////////////////////////////////////////////////////////////////////////////////
//
//  PascalToken
//
//  One token of Pascal source. text is in upper case for an identifier, and
//  without its quotes for a string. column is from 0.
//
////////////////////////////////////////////////////////////////////////////////

struct PascalToken
{
    enum class Kind
    {
        Identifier,     // a reserved word too
        Number,
        String,
        Symbol,         // `:=`, `<=`, `>=`, `<>`, `..`, or one character
    };

    Kind         kind   = Kind::Symbol;
    std::string  text;
    size_t       column = 0;

    bool  Is (std::string_view word) const { return kind != Kind::String && text == word; }

    bool  operator== (const PascalToken & other) const = default;
};





////////////////////////////////////////////////////////////////////////////////
//
//  PascalTokenizer
//
//  Splits Pascal source into tokens a line at a time. A comment can go on for
//  several lines, so the tokenizer has its state from one line to the next.
//
////////////////////////////////////////////////////////////////////////////////

class PascalTokenizer
{
public:
    void  Tokenize (std::string_view line, std::vector<PascalToken> & outTokens);

    bool  IsInComment () const { return m_comment != Comment::None; }

    //  The compiler reads an identifier's first eight characters, without
    //  underscores.
    static std::string  GetSignificant (std::string_view identifier);

    //  A text with nothing but its tokens, and the significant characters of
    //  each identifier, so two texts of one variable are equal.
    static std::string  GetKey         (std::string_view text);

    //  The key of the variable whose identifier is at a column of a line, with
    //  what the line has before a field: `LIST^.VALUE`, `GRID[1].X`. Empty for
    //  none.
    static std::string  GetVariableAt  (std::string_view line, size_t column);

    static constexpr size_t  kSignificantChars = 8;

private:

    static std::string  MakeKey        (std::span<const PascalToken> tokens);

    enum class Comment
    {
        None,
        Brace,       // { }
        Paren,       // (* *)
    };

    size_t  SkipComment (std::string_view line, size_t from);
    size_t  AddToken    (std::string_view line, size_t from, std::vector<PascalToken> & ioTokens) const;

    Comment  m_comment = Comment::None;
};
