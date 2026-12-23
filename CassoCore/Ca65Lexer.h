#pragma once

#include "Ca65Token.h"





struct Ca65Features;
class  Ca65Diagnostics;
class  Ca65Listing;





////////////////////////////////////////////////////////////////////////////////
//
//  Ca65Lexer
//
//  Splits one file into tokens. A line is read when its first token is, so a
//  .feature line applies to the line after it.
//
////////////////////////////////////////////////////////////////////////////////

class Ca65Lexer
{
public:
    struct Source
    {
        std::string  file;              // empty for the main source
        int          fileIndex = 0;     // in the object file's list; 0 for the main source
        std::string  directory;         // where the file's includes are looked up first
        std::string  text;
        bool         isBuiltIn = false;
        int          depth     = 1;     // 1 for the main source
    };

    Ca65Lexer (Source                 source,
               const Ca65Features   & features,
               Ca65SourceLines      & lines,
               Ca65Listing          & listing,
               Ca65Diagnostics      & diagnostics);

    Ca65Token            Next         ();
    const std::string  & GetDirectory () const { return m_source.directory; }

private:
    static constexpr uint32_t  kDecimalBase = 10;
    static constexpr uint32_t  kHexBase     = 16;

    bool  TryReadLine           ();
    void  CheckEndOfFile        ();
    char  Peek                  (size_t ahead = 0) const;
    char  Take                  ();
    bool  TryTake               (char wanted);
    void  SkipBlanksAndComments ();
    void  SkipBlockComment      ();

    void       LexPunctuation     (Ca65Token & token);
    void       LexWord            (Ca65Token & token);
    void       LexKeyword         (Ca65Token & token);
    void       LexCheapLocal      (Ca65Token & token);
    void       LexNumber          (Ca65Token & token);
    void       LexPrefixedNumber  (Ca65Token & token, uint32_t base);
    void       LexQuoted          (Ca65Token & token);
    void       LexUnnamed         (Ca65Token & token);

    std::string  TakeIdentifier ();
    std::string  TakeDigits     (bool isHex);
    char         TakeCharacter  ();
    int32_t      ParseDigits    (const std::string & digits, uint32_t base, const Ca65Token & token);
    void         Report         (const Ca65Token & token, const std::string & message);

    static bool  IsIdentifierStart (char c);
    bool         IsIdentifierChar  (char c) const;
    static bool  IsHexDigit        (char c);

    Source                 m_source;
    const Ca65Features   & m_features;
    Ca65SourceLines      & m_lines;
    Ca65Listing          & m_listing;
    Ca65Diagnostics      & m_diagnostics;

    size_t                 m_nextLineAt = 0;
    int                    m_lineNumber = 0;
    int                    m_lineIndex  = -1;
    std::string            m_line;
    size_t                 m_at         = 0;
    bool                   m_isInLine   = false;
    bool                   m_isListed   = false;    // the listing has the row for the end of the file
};
