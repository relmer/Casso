#pragma once





////////////////////////////////////////////////////////////////////////////////
//
//  Ld65ConfigToken
//
////////////////////////////////////////////////////////////////////////////////

struct Ld65ConfigToken
{
    enum class Kind
    {
        End,
        Name,
        Number,
        Text,            // in quotes
        StartAddress,    // %S
        Mark,            // one punctuation character
        Invalid,         // `text` has the problem
    };

    Kind         kind  = Kind::End;
    std::string  text;
    uint32_t     value = 0;
    uint32_t     line  = 1;

    bool  IsMark (char mark) const { return kind == Kind::Mark && text[0] == mark; }
};





////////////////////////////////////////////////////////////////////////////////
//
//  Ld65ConfigScanner
//
//  Splits a linker configuration into tokens. %O is replaced with the output
//  file.
//
////////////////////////////////////////////////////////////////////////////////

class Ld65ConfigScanner
{
public:
    Ld65ConfigScanner (const std::string & text, const std::string & outputFile);

    Ld65ConfigToken  Read();

private:
    void  SkipSpace   ();
    void  ReadName    (Ld65ConfigToken & token);
    void  ReadNumber  (Ld65ConfigToken & token);
    void  ReadText    (Ld65ConfigToken & token);
    void  ReadPercent (Ld65ConfigToken & token);
    char  Peek        (size_t ahead = 0) const;
    void  SetInvalid  (Ld65ConfigToken & token, const std::string & problem);

    const std::string  & m_text;
    const std::string  & m_outputFile;
    size_t               m_position = 0;
    uint32_t             m_line     = 1;
};
