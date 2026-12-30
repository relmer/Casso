#pragma once

#include "Pch.h"
#include "Debugger/Basic/ApplesoftProgram.h"





////////////////////////////////////////////////////////////////////////////////
//
//  BasicReferenceText
//
//  A BASIC variable or array element whose subscripts are expressions, as in
//  S(I), N$(I + 1) or X(A(2),J * 4). A subscript has numbers, numeric
//  variables, elements of other arrays, + - * /, and parentheses. Functions
//  such as INT and PEEK are not accepted. ApplesoftProgram::TryParseReference
//  parses the same text with numbers as the only subscripts. With
//  hasLongNames, the text is Business BASIC's, whose names are read in full.
//
////////////////////////////////////////////////////////////////////////////////

class BasicReferenceText
{
public:
    //  The value of a variable or element as PRINT prints it, none for an
    //  element that does not exist.
    using ReadValue = std::function<std::optional<std::string> (const BasicReference &)>;

    //  Whether the text is a variable or an element, whatever its subscripts
    //  come to.
    static bool  IsReference (const std::string & text, bool hasLongNames = false);

    //  The variable or element with each subscript evaluated. False for text
    //  that is not one, and for a subscript with no value or one outside 0 to
    //  32767.
    static bool  TryResolve  (const std::string & text, const ReadValue & readValue, BasicReference & reference, bool hasLongNames = false);

private:
    static constexpr int  kMaxSubscript = 32767;
    static constexpr int  kMaxDepth     = 32;

    BasicReferenceText (const std::string & text, const ReadValue * readValue, bool hasLongNames);

    bool                   TryReadReference (BasicReference & reference, bool isSubscript);
    std::optional<double>  ReadSum          ();
    std::optional<double>  ReadProduct      ();
    std::optional<double>  ReadFactor       ();
    std::optional<double>  ReadNumber       ();
    std::optional<double>  ReadVariable     ();

    bool                   IsAt             (char ch) const { return m_at < m_text.size() && m_text[m_at] == ch; }

    //  Whether a name is a function's, and whether one contains a keyword,
    //  which Applesoft never stores as a variable.
    static bool            IsFunction       (const std::string & name);
    static bool            HasKeyword       (const std::string & name);

    std::string        m_text;                      // uppercase, with no spaces
    size_t             m_at           = 0;
    int                m_depth        = 0;
    const ReadValue  * m_readValue    = nullptr;    // null while only the text is checked
    bool               m_hasLongNames = false;
};
