#include "Pch.h"

#include "Debugger/CDebug/CExpressionParser.h"
#include "Debugger/CDebug/CDebugInfo.h"
#include "Debugger/DebugExpressionEvaluator.h"





const CExpressionParser::BinaryLevel  CExpressionParser::s_kBinaryOperators[18] =
{
    { "||", COperator::LogicalOr,      1  },
    { "&&", COperator::LogicalAnd,     2  },
    { "|",  COperator::BitOr,          3  },
    { "^",  COperator::BitXor,         4  },
    { "&",  COperator::BitAnd,         5  },
    { "==", COperator::Equal,          6  },
    { "!=", COperator::NotEqual,       6  },
    { "<",  COperator::Less,           7  },
    { "<=", COperator::LessOrEqual,    7  },
    { ">",  COperator::Greater,        7  },
    { ">=", COperator::GreaterOrEqual, 7  },
    { "<<", COperator::ShiftLeft,      8  },
    { ">>", COperator::ShiftRight,     8  },
    { "+",  COperator::Add,            9  },
    { "-",  COperator::Subtract,       9  },
    { "*",  COperator::Multiply,       10 },
    { "/",  COperator::Divide,         10 },
    { "%",  COperator::Modulo,         10 },
};





////////////////////////////////////////////////////////////////////////////////
//
//  CExpressionParser::CExpressionParser
//
////////////////////////////////////////////////////////////////////////////////

CExpressionParser::CExpressionParser (const std::string & text, const CDebugInfo * info) :
    m_text (text),
    m_info (info)
{
}





////////////////////////////////////////////////////////////////////////////////
//
//  CExpressionParser::Parse
//
////////////////////////////////////////////////////////////////////////////////

HRESULT CExpressionParser::Parse (const std::string & text, const CDebugInfo * info, CExpression & expression, std::string & error)
{
    HRESULT            hr       = S_OK;
    CExpressionParser  parser     (text, info);
    int                root     = -1;
    bool               isParsed = false;
    bool               isEnd    = false;
    bool               isClose  = false;



    expression      = CExpression();
    expression.text = text;
    error.clear();

    isParsed = parser.TryTokenize (error);
    CBR (isParsed);

    isParsed = parser.TryParseBinary (kLowestPrecedence, root, error);
    CBR (isParsed);

    isEnd   = parser.m_tokens[parser.m_next].kind == Token::Kind::End;
    isClose = parser.IsPunctuator (")");

    CBRF (!isClose, error = "The parentheses do not balance.");
    CBRF (isEnd,    error = std::format ("Unexpected '{}'.", parser.m_tokens[parser.m_next].text));

    expression.nodes = std::move (parser.m_nodes);
    expression.root  = root;

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  CExpressionParser::HasCVariable
//
//  Text that doesn't read as C tokens has no C variable in it.
//
////////////////////////////////////////////////////////////////////////////////

bool CExpressionParser::HasCVariable (const CDebugInfo & info, const std::string & text)
{
    CExpressionParser  parser (text, &info);
    std::string        error;



    if (!parser.TryTokenize (error))
    {
        return false;
    }

    for (size_t i = 0; i < parser.m_tokens.size(); i++)
    {
        if (parser.IsVariableAt (i))
        {
            return true;
        }
    }

    return false;
}





////////////////////////////////////////////////////////////////////////////////
//
//  CExpressionParser::IsCCondition
//
//  A register letter alone is the register, whatever variables the program
//  has, so `x == 5` tests X. A cast, as in `(int) x == 5`, is only in C's
//  grammar, so the letter in it is the variable.
//
////////////////////////////////////////////////////////////////////////////////

bool CExpressionParser::IsCCondition (const CDebugInfo & info, const std::string & text)
{
    CExpressionParser  parser      (text, &info);
    Expression         classic;
    std::string        error;
    bool               hasVariable = false;
    HRESULT            hr          = S_OK;



    if (!parser.TryTokenize (error))
    {
        return false;
    }

    for (size_t i = 0; i < parser.m_tokens.size(); i++)
    {
        if (!parser.IsVariableAt (i))
        {
            continue;
        }

        if (!parser.IsRegisterAt (i))
        {
            return true;
        }

        hasVariable = true;
    }

    if (!hasVariable)
    {
        return false;
    }

    hr = DebugExpressionEvaluator::Parse (text, classic, error);
    return FAILED (hr);
}





////////////////////////////////////////////////////////////////////////////////
//
//  CExpressionParser::IsVariableAt
//
//  Whether the token is a C variable of the program, not a member after `.`
//  or `->`.
//
////////////////////////////////////////////////////////////////////////////////

bool CExpressionParser::IsVariableAt (size_t index) const
{
    const Token  & token    = m_tokens[index];
    bool           isMember = index > 0 && (m_tokens[index - 1].text == "." || m_tokens[index - 1].text == "->");



    if (token.kind != Token::Kind::Name || isMember)
    {
        return false;
    }

    return token.file.empty() ? IsVariableName (token.text) : m_info->FindGlobal (token.file, token.text) >= 0;
}





////////////////////////////////////////////////////////////////////////////////
//
//  CExpressionParser::IsRegisterAt
//
//  Whether the token is A, X, Y, P, S or PC in either case, as the other
//  expressions read it: alone, with a width such as `x.b`, or a flag such as
//  `P.C`. A letter before `->`, `[` or any other member is a variable.
//
////////////////////////////////////////////////////////////////////////////////

bool CExpressionParser::IsRegisterAt (size_t index) const
{
    static constexpr std::string_view  kFlags       = "CZIDBVN";
    const Token                      & token        = m_tokens[index];
    std::string                        next         = (index + 1 < m_tokens.size()) ? m_tokens[index + 1].text : std::string();
    std::string                        member       = (index + 2 < m_tokens.size()) ? m_tokens[index + 2].text : std::string();
    bool                               isWidth      = member == "b" || member == "w" || member == "B" || member == "W";
    bool                               isFlag       = false;



    if (!token.file.empty() || !DebugExpressionEvaluator::IsRegisterLetter (token.text) || next == "->" || next == "[")
    {
        return false;
    }

    isFlag = _stricmp (token.text.c_str(), "P") == 0 && member.size() == 1 && kFlags.contains ((char) toupper ((unsigned char) member[0]));
    return next != "." || isWidth || isFlag;
}





////////////////////////////////////////////////////////////////////////////////
//
//  CExpressionParser::TryTokenize
//
////////////////////////////////////////////////////////////////////////////////

bool CExpressionParser::TryTokenize (std::string & error)
{
    size_t  pos = 0;



    m_tokens.clear();

    while (pos < m_text.size())
    {
        Token  token;
        char   ch     = m_text[pos];
        bool   isRead = true;

        if (std::isspace ((unsigned char) ch))
        {
            pos++;
            continue;
        }

        token.begin = pos;

        if (std::isdigit ((unsigned char) ch))
        {
            isRead = TryReadNumber (pos, token, error);
        }
        else if (ch == '$')
        {
            isRead = TryReadDollar (pos, token, error);
        }
        else if (ch == '\'')
        {
            isRead = TryReadCharacter (pos, token, error);
        }
        else if (ch == '@')
        {
            isRead = TryReadRegister (pos, token, error);
        }
        else if (std::isalpha ((unsigned char) ch) || ch == '_')
        {
            isRead = TryReadName (pos, token);
        }
        else
        {
            ReadPunctuator (pos, token);
            isRead = !token.text.empty();

            if (!isRead)
            {
                error = std::format ("'{}' isn't part of a C expression.", ch);
            }
        }

        if (!isRead)
        {
            return false;
        }

        token.end = pos;
        m_tokens.push_back (token);
    }

    m_tokens.push_back (Token { .begin = m_text.size(), .end = m_text.size() });
    return true;
}





////////////////////////////////////////////////////////////////////////////////
//
//  CExpressionParser::TryReadNumber
//
//  `0x` hex, a leading 0 octal, else decimal, with any `u` and `l`
//  suffixes.
//
////////////////////////////////////////////////////////////////////////////////

bool CExpressionParser::TryReadNumber (size_t & pos, Token & token, std::string & error) const
{
    constexpr int  kHex       = 16;
    constexpr int  kOctal     = 8;
    constexpr int  kDecimal   = 10;
    size_t         start      = pos;
    int            base       = kDecimal;
    uint64_t       value      = 0;
    bool           isUnsigned = false;
    bool           isLong     = false;



    if (m_text.compare (pos, 2, "0x") == 0 || m_text.compare (pos, 2, "0X") == 0)
    {
        base = kHex;
        pos += 2;
    }
    else if (m_text[pos] == '0')
    {
        base = kOctal;
    }

    while (pos < m_text.size() && std::isxdigit ((unsigned char) m_text[pos]))
    {
        int  digit = GetDigitValue (m_text[pos]);

        if (digit >= base)
        {
            if (base == kOctal && digit < kDecimal)
            {
                error = std::format ("'{}' isn't an octal digit.", m_text[pos]);
                return false;
            }

            break;
        }

        value = value * (uint64_t) base + (uint64_t) digit;
        pos++;
    }

    while (pos < m_text.size() && std::strchr ("uUlL", m_text[pos]) != nullptr)
    {
        isUnsigned |= std::toupper ((unsigned char) m_text[pos]) == 'U';
        isLong     |= std::toupper ((unsigned char) m_text[pos]) == 'L';
        pos++;
    }

    if ((base == kHex && pos == start + 2) || (pos < m_text.size() && (std::isalnum ((unsigned char) m_text[pos]) || m_text[pos] == '_')))
    {
        error = std::format ("'{}' isn't a number.", m_text.substr (start, pos + 1 - start));
        return false;
    }

    token.kind = Token::Kind::Number;
    token.text = m_text.substr (start, pos - start);
    SetLiteralType (value, base == kDecimal, isUnsigned, isLong, token);
    return true;
}





////////////////////////////////////////////////////////////////////////////////
//
//  CExpressionParser::TryReadDollar
//
//  `$` and the characters after it are a variable's name when the program
//  has one called that, else a hex number.
//
////////////////////////////////////////////////////////////////////////////////

bool CExpressionParser::TryReadDollar (size_t & pos, Token & token, std::string & error) const
{
    constexpr int  kHex  = 16;
    size_t         start = pos;
    std::string    text;
    uint64_t       value = 0;



    pos++;

    while (pos < m_text.size() && (std::isalnum ((unsigned char) m_text[pos]) || m_text[pos] == '_' || m_text[pos] == '$'))
    {
        pos++;
    }

    text = m_text.substr (start, pos - start);

    if (IsVariableName (text))
    {
        token.kind = Token::Kind::Name;
        token.text = text;
        return true;
    }

    if (text.size() == 1 || text.find_first_not_of ("0123456789ABCDEFabcdef", 1) != std::string::npos)
    {
        error = std::format ("'{}' isn't a number.", text);
        return false;
    }

    for (size_t i = 1; i < text.size(); i++)
    {
        value = value * kHex + (uint64_t) GetDigitValue (text[i]);
    }

    token.kind = Token::Kind::Number;
    token.text = text;
    SetLiteralType (value, false, false, false, token);
    return true;
}





////////////////////////////////////////////////////////////////////////////////
//
//  CExpressionParser::TryReadCharacter
//
//  A character in single quotes, with C's escapes; an `int`.
//
////////////////////////////////////////////////////////////////////////////////

bool CExpressionParser::TryReadCharacter (size_t & pos, Token & token, std::string & error) const
{
    static constexpr std::pair<char, char>  kEscapes[] =
    {
        { 'n', '\n' }, { 't', '\t' }, { 'r', '\r' }, { '0', '\0' }, { 'a', '\a' }, { 'b', '\b' }, { 'f', '\f' }, { 'v', '\v' },
    };
    constexpr int                           kHex       = 16;
    size_t                                  start      = pos;
    int64_t                                 value      = 0;



    pos++;

    if (pos < m_text.size() && m_text[pos] == '\\' && pos + 1 < m_text.size())
    {
        pos++;

        if (m_text[pos] == 'x')
        {
            pos++;

            while (pos < m_text.size() && std::isxdigit ((unsigned char) m_text[pos]))
            {
                value = value * kHex + GetDigitValue (m_text[pos]);
                pos++;
            }
        }
        else
        {
            value = (Byte) m_text[pos];

            for (const auto & [letter, code] : kEscapes)
            {
                if (letter == m_text[pos])
                {
                    value = (Byte) code;
                    break;
                }
            }

            pos++;
        }
    }
    else if (pos < m_text.size())
    {
        value = (Byte) m_text[pos];
        pos++;
    }

    if (pos >= m_text.size() || m_text[pos] != '\'')
    {
        error = std::format ("'{}' isn't a character constant.", m_text.substr (start, pos - start));
        return false;
    }

    pos++;
    token.kind   = Token::Kind::Number;
    token.text   = m_text.substr (start, pos - start);
    token.number = value;
    return true;
}





////////////////////////////////////////////////////////////////////////////////
//
//  CExpressionParser::TryReadName
//
//  An identifier, or `file.c::name` for a global or file static of one
//  source file.
//
////////////////////////////////////////////////////////////////////////////////

bool CExpressionParser::TryReadName (size_t & pos, Token & token) const
{
    constexpr std::string_view  kFileChars = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789_./\\-";
    size_t                      fileEnd    = m_text.find_first_not_of (kFileChars, pos);
    auto                        isNameChar = [this] (size_t at) { return at < m_text.size() && (std::isalnum ((unsigned char) m_text[at]) || m_text[at] == '_' || m_text[at] == '$'); };
    size_t                      start      = pos;



    fileEnd = fileEnd == std::string::npos ? m_text.size() : fileEnd;

    if (m_text.compare (fileEnd, 2, "::") == 0 && fileEnd + 2 < m_text.size() &&
        (std::isalpha ((unsigned char) m_text[fileEnd + 2]) || m_text[fileEnd + 2] == '_'))
    {
        token.file = m_text.substr (pos, fileEnd - pos);
        pos        = fileEnd + 2;
        start      = pos;
    }

    while (isNameChar (pos))
    {
        pos++;
    }

    token.kind = Token::Kind::Name;
    token.text = m_text.substr (start, pos - start);
    return true;
}





////////////////////////////////////////////////////////////////////////////////
//
//  CExpressionParser::TryReadRegister
//
////////////////////////////////////////////////////////////////////////////////

bool CExpressionParser::TryReadRegister (size_t & pos, Token & token, std::string & error) const
{
    static constexpr const char  * kRegisters[] = { "A", "X", "Y", "P", "S", "PC" };
    std::string                    name;



    pos++;

    while (pos < m_text.size() && std::isalnum ((unsigned char) m_text[pos]))
    {
        name += (char) std::toupper ((unsigned char) m_text[pos]);
        pos++;
    }

    if (std::ranges::none_of (kRegisters, [&name] (const char * reg) { return name == reg; }))
    {
        error = std::format ("'{}' isn't a register.", "@" + name);
        return false;
    }

    token.kind = Token::Kind::Register;
    token.text = name;
    return true;
}





////////////////////////////////////////////////////////////////////////////////
//
//  CExpressionParser::ReadPunctuator
//
//  The longest operator at the position; none for a character that isn't
//  part of one.
//
////////////////////////////////////////////////////////////////////////////////

void CExpressionParser::ReadPunctuator (size_t & pos, Token & token) const
{
    static constexpr const char  * kPunctuators[] =
    {
        "<<=", ">>=", "->", "<<", ">>", "<=", ">=", "==", "!=", "&&", "||", "++", "--",
        "+=", "-=", "*=", "/=", "%=", "&=", "|=", "^=",
        "+", "-", "*", "/", "%", "<", ">", "=", "!", "~", "&", "|", "^", "(", ")", "[", "]", ".", ",", "?", ":",
    };



    for (const char * punctuator : kPunctuators)
    {
        size_t  length = std::strlen (punctuator);

        if (m_text.compare (pos, length, punctuator) == 0)
        {
            token.kind = Token::Kind::Punctuator;
            token.text = punctuator;
            pos       += length;
            return;
        }
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  CExpressionParser::IsVariableName
//
////////////////////////////////////////////////////////////////////////////////

bool CExpressionParser::IsVariableName (const std::string & name) const
{
    return m_info != nullptr &&
           std::ranges::any_of (m_info->variables, [&name] (const CVariable & variable) { return variable.name == name; });
}





////////////////////////////////////////////////////////////////////////////////
//
//  CExpressionParser::SetLiteralType
//
//  The first of C's types for a literal that holds the value: `int`,
//  `long`, then `long long` for a decimal; for hex and octal, the unsigned
//  type of each size too. `u` keeps to the unsigned types, and `l` starts
//  at `long`.
//
////////////////////////////////////////////////////////////////////////////////

void CExpressionParser::SetLiteralType (uint64_t value, bool isDecimal, bool isUnsignedSuffix, bool isLongSuffix, Token & token)
{
    struct Candidate
    {
        uint32_t  size;
        bool      isSigned;
    };

    static constexpr int        kBitsPerByte  = 8;
    static constexpr Candidate  kCandidates[] =
    {
        { sizeof (Word), true }, { sizeof (Word), false }, { kLongSize, true }, { kLongSize, false }, { kLongLongSize, true }, { kLongLongSize, false },
    };



    token.number   = (int64_t) value;
    token.size     = kLongLongSize;
    token.isSigned = false;

    for (const Candidate & candidate : kCandidates)
    {
        uint32_t  bits  = candidate.size * kBitsPerByte - (candidate.isSigned ? 1 : 0);
        bool      isFit = bits >= sizeof (uint64_t) * kBitsPerByte || value < ((uint64_t) 1 << bits);

        if ((isUnsignedSuffix && candidate.isSigned) || (isLongSuffix && candidate.size < kLongSize) ||
            (isDecimal && !isUnsignedSuffix && !candidate.isSigned) || !isFit)
        {
            continue;
        }

        token.size     = candidate.size;
        token.isSigned = candidate.isSigned;
        return;
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  CExpressionParser::GetDigitValue
//
////////////////////////////////////////////////////////////////////////////////

int CExpressionParser::GetDigitValue (char ch)
{
    constexpr int  kFirstLetterValue = 10;



    return std::isdigit ((unsigned char) ch) ? ch - '0' : std::toupper ((unsigned char) ch) - 'A' + kFirstLetterValue;
}





////////////////////////////////////////////////////////////////////////////////
//
//  CExpressionParser::IsPunctuator
//
////////////////////////////////////////////////////////////////////////////////

bool CExpressionParser::IsPunctuator (const char * text) const
{
    const Token  & token = m_tokens[m_next];



    return token.kind == Token::Kind::Punctuator && token.text == text;
}





////////////////////////////////////////////////////////////////////////////////
//
//  CExpressionParser::IsAssignment
//
////////////////////////////////////////////////////////////////////////////////

bool CExpressionParser::IsAssignment() const
{
    static constexpr const char  * kAssignments[] = { "=", "+=", "-=", "*=", "/=", "%=", "&=", "|=", "^=", "<<=", ">>=", "++", "--" };
    const Token                  & token          = m_tokens[m_next];



    return token.kind == Token::Kind::Punctuator &&
           std::ranges::any_of (kAssignments, [&token] (const char * text) { return token.text == text; });
}





////////////////////////////////////////////////////////////////////////////////
//
//  CExpressionParser::TryAddNode
//
//  The node's text runs from its first token to the last one read. Fails when
//  the tree under the node has more than kMaxTreeDepth levels.
//
////////////////////////////////////////////////////////////////////////////////

bool CExpressionParser::TryAddNode (CExpressionNode node, size_t firstToken, int & index, std::string & error)
{
    size_t  begin = m_tokens[firstToken].begin;
    size_t  end   = m_tokens[m_next > 0 ? m_next - 1 : 0].end;
    int     depth = 1 + std::max (node.left  >= 0 ? m_treeDepths[node.left]  : 0,
                                  node.right >= 0 ? m_treeDepths[node.right] : 0);



    if (depth > kMaxTreeDepth)
    {
        error = kpszTooDeep;
        return false;
    }

    node.text = m_text.substr (begin, end > begin ? end - begin : 0);
    m_nodes.push_back (std::move (node));
    m_treeDepths.push_back (depth);
    index = (int) m_nodes.size() - 1;
    return true;
}





////////////////////////////////////////////////////////////////////////////////
//
//  CExpressionParser::TryParseBinary
//
//  TryParseOperand, one level deeper.
//
////////////////////////////////////////////////////////////////////////////////

bool CExpressionParser::TryParseBinary (int precedence, int & node, std::string & error)
{
    bool  isParsed = false;



    if (m_parseDepth >= kMaxParseDepth)
    {
        error = kpszTooDeep;
        return false;
    }

    m_parseDepth++;
    isParsed = TryParseOperand (precedence, node, error);
    m_parseDepth--;
    return isParsed;
}





////////////////////////////////////////////////////////////////////////////////
//
//  CExpressionParser::TryParseOperand
//
//  Precedence climbing: operators of `precedence` and tighter, each
//  binding left to right.
//
////////////////////////////////////////////////////////////////////////////////

bool CExpressionParser::TryParseOperand (int precedence, int & node, std::string & error)
{
    size_t  first = m_next;



    if (!TryParseUnary (node, error))
    {
        return false;
    }

    for (;;)
    {
        const BinaryLevel  * level = nullptr;
        CExpressionNode      binary;
        int                  right = -1;

        if (IsAssignment())
        {
            error = kpszAssignmentError;
            return false;
        }

        for (const BinaryLevel & candidate : s_kBinaryOperators)
        {
            if (IsPunctuator (candidate.text))
            {
                level = &candidate;
                break;
            }
        }

        if (level == nullptr || level->precedence < precedence)
        {
            return true;
        }

        m_next++;

        if (!TryParseBinary (level->precedence + 1, right, error))
        {
            return false;
        }

        binary.kind  = CExpressionNode::Kind::Binary;
        binary.op    = level->op;
        binary.left  = node;
        binary.right = right;

        if (!TryAddNode (binary, first, node, error))
        {
            return false;
        }
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  CExpressionParser::TryParseUnary
//
//  TryParsePrefixed, one level deeper.
//
////////////////////////////////////////////////////////////////////////////////

bool CExpressionParser::TryParseUnary (int & node, std::string & error)
{
    bool  isParsed = false;



    if (m_parseDepth >= kMaxParseDepth)
    {
        error = kpszTooDeep;
        return false;
    }

    m_parseDepth++;
    isParsed = TryParsePrefixed (node, error);
    m_parseDepth--;
    return isParsed;
}





////////////////////////////////////////////////////////////////////////////////
//
//  CExpressionParser::TryParsePrefixed
//
//  A unary operator and its operand, a cast, or a postfix expression.
//
////////////////////////////////////////////////////////////////////////////////

bool CExpressionParser::TryParsePrefixed (int & node, std::string & error)
{
    static constexpr std::pair<const char *, COperator>  kUnary[] =
    {
        { "-", COperator::Negate }, { "+", COperator::Plus }, { "!", COperator::LogicalNot },
        { "~", COperator::Complement }, { "*", COperator::Dereference }, { "&", COperator::AddressOf },
    };
    size_t                                               first  = m_next;
    CExpressionNode                                      unary;
    bool                                                 isCast = false;



    if (IsPunctuator ("++") || IsPunctuator ("--"))
    {
        error = kpszAssignmentError;
        return false;
    }

    for (const auto & [unaryText, op] : kUnary)
    {
        if (!IsPunctuator (unaryText))
        {
            continue;
        }

        m_next++;

        if (!TryParseUnary (unary.left, error))
        {
            return false;
        }

        unary.kind = CExpressionNode::Kind::Unary;
        unary.op   = op;
        return TryAddNode (unary, first, node, error);
    }

    if (!TryParseCast (node, isCast, error))
    {
        return false;
    }

    return isCast || TryParsePostfix (node, error);
}





////////////////////////////////////////////////////////////////////////////////
//
//  CExpressionParser::TryParseCast
//
//  `(type-name) operand`, where the type is a base type, a struct, union,
//  or enum, or a typedef of the program, with `*`s after it.
//
////////////////////////////////////////////////////////////////////////////////

bool CExpressionParser::TryParseCast (int & node, bool & isCast, std::string & error)
{
    size_t                    first  = m_next;
    std::vector<std::string>  words;
    CExpressionNode           cast;
    std::string               typeText;



    isCast = IsPunctuator ("(") && IsTypeStart (m_next + 1);

    if (!isCast)
    {
        return true;
    }

    m_next++;

    while (m_tokens[m_next].kind == Token::Kind::Name)
    {
        words.push_back (m_tokens[m_next].text);
        typeText += (typeText.empty() ? "" : " ") + m_tokens[m_next].text;
        m_next++;
    }

    while (IsPunctuator ("*"))
    {
        cast.castPointers++;
        m_next++;
    }

    if (!IsPunctuator (")"))
    {
        error = "The parentheses do not balance.";
        return false;
    }

    m_next++;

    if (!TryResolveType (words, cast.castType, cast.castSize, cast.isSigned) || (cast.castType < 0 && cast.castSize == 0 && cast.castPointers == 0))
    {
        error = std::format ("'{}' isn't a type in the program.", typeText);
        return false;
    }

    if (!TryParseUnary (cast.left, error))
    {
        return false;
    }

    cast.kind = CExpressionNode::Kind::Cast;
    return TryAddNode (cast, first, node, error);
}





////////////////////////////////////////////////////////////////////////////////
//
//  CExpressionParser::IsTypeStart
//
//  A keyword of a type, or a typedef of the program that isn't also a
//  variable's name.
//
////////////////////////////////////////////////////////////////////////////////

bool CExpressionParser::IsTypeStart (size_t index) const
{
    static constexpr const char  * kKeywords[] = { "struct", "union", "enum", "const", "volatile", "signed", "unsigned", "char", "short", "int", "long", "_Bool", "void" };
    const Token                  & token       = m_tokens[index];



    if (token.kind != Token::Kind::Name || !token.file.empty())
    {
        return false;
    }

    if (std::ranges::any_of (kKeywords, [&token] (const char * keyword) { return token.text == keyword; }))
    {
        return true;
    }

    return m_info != nullptr && !IsVariableName (token.text) && m_info->FindType (token.text, CType::Kind::Typedef) >= 0;
}





////////////////////////////////////////////////////////////////////////////////
//
//  CExpressionParser::TryResolveType
//
//  The program's type for the words of a type name. A base type the
//  program doesn't have is -1 with its size and signedness, and `void` is
//  -1 with a size of 0.
//
////////////////////////////////////////////////////////////////////////////////

bool CExpressionParser::TryResolveType (const std::vector<std::string> & words, int & type, uint32_t & size, bool & isSigned) const
{
    std::vector<std::string>  typeWords;
    std::string               base;
    bool                      isUnsigned = false;
    int                       longs      = 0;
    bool                      isChar     = false;
    bool                      isShort    = false;
    bool                      isBool     = false;
    bool                      isVoid     = false;



    type     = -1;
    size     = 0;
    isSigned = true;

    std::ranges::copy_if (words, std::back_inserter (typeWords), [] (const std::string & word) { return word != "const" && word != "volatile"; });

    if (typeWords.empty())
    {
        return false;
    }

    if (typeWords[0] == "struct" || typeWords[0] == "union" || typeWords[0] == "enum")
    {
        CType::Kind  kind = typeWords[0] == "struct" ? CType::Kind::Struct : typeWords[0] == "union" ? CType::Kind::Union : CType::Kind::Enum;

        type = (typeWords.size() == 2 && m_info != nullptr) ? m_info->FindType (typeWords[1], kind) : -1;
        return type >= 0;
    }

    if (typeWords.size() == 1 && m_info != nullptr && m_info->FindType (typeWords[0], CType::Kind::Typedef) >= 0)
    {
        type = m_info->FindType (typeWords[0], CType::Kind::Typedef);
        return true;
    }

    for (const std::string & word : typeWords)
    {
        if      (word == "unsigned") { isUnsigned = true; }
        else if (word == "signed")   { }
        else if (word == "long")     { longs++; }
        else if (word == "char")     { isChar = true; }
        else if (word == "short")    { isShort = true; }
        else if (word == "_Bool")    { isBool = true; }
        else if (word == "void")     { isVoid = true; }
        else if (word != "int")      { return false; }
    }

    if (isVoid)
    {
        return typeWords.size() == 1;
    }

    base     = isBool ? "_Bool" : isChar ? "char" : isShort ? "short" : longs == 1 ? "long" : longs > 1 ? "long long" : "int";
    size     = isBool || isChar ? 1 : isShort ? sizeof (Word) : longs == 1 ? kLongSize : longs > 1 ? kLongLongSize : sizeof (Word);
    isSigned = !isUnsigned && !isBool;

    if (isUnsigned)
    {
        base = "unsigned " + base;
    }
    else if (isChar && std::ranges::find (typeWords, "signed") != typeWords.end())
    {
        base = "signed char";
    }

    type = m_info != nullptr ? m_info->FindType (base, CType::Kind::Base) : -1;
    return true;
}





////////////////////////////////////////////////////////////////////////////////
//
//  CExpressionParser::TryParsePostfix
//
////////////////////////////////////////////////////////////////////////////////

bool CExpressionParser::TryParsePostfix (int & node, std::string & error)
{
    size_t  first = m_next;



    if (!TryParsePrimary (node, error))
    {
        return false;
    }

    for (;;)
    {
        CExpressionNode  postfix;

        postfix.left = node;

        if (IsPunctuator ("("))
        {
            error = kpszCallError;
            return false;
        }

        if (IsPunctuator ("++") || IsPunctuator ("--"))
        {
            error = kpszAssignmentError;
            return false;
        }

        if (IsPunctuator ("["))
        {
            m_next++;

            if (!TryParseBinary (kLowestPrecedence, postfix.right, error))
            {
                return false;
            }

            if (!IsPunctuator ("]"))
            {
                error = "The brackets do not balance.";
                return false;
            }

            m_next++;
            postfix.kind = CExpressionNode::Kind::Index;

            if (!TryAddNode (postfix, first, node, error))
            {
                return false;
            }

            continue;
        }

        if (!IsPunctuator (".") && !IsPunctuator ("->"))
        {
            return true;
        }

        postfix.kind = IsPunctuator (".") ? CExpressionNode::Kind::Member : CExpressionNode::Kind::Arrow;
        m_next++;

        if (m_tokens[m_next].kind != Token::Kind::Name || !m_tokens[m_next].file.empty())
        {
            error = std::format ("A member name has to follow '{}'.", postfix.kind == CExpressionNode::Kind::Member ? "." : "->");
            return false;
        }

        postfix.name = m_tokens[m_next].text;
        m_next++;

        if (!TryAddNode (postfix, first, node, error))
        {
            return false;
        }
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  CExpressionParser::TryParsePrimary
//
////////////////////////////////////////////////////////////////////////////////

bool CExpressionParser::TryParsePrimary (int & node, std::string & error)
{
    const Token      & token = m_tokens[m_next];
    size_t             first = m_next;
    CExpressionNode    primary;



    switch (token.kind)
    {
        case Token::Kind::End:
            error = "The expression is incomplete.";
            return false;

        case Token::Kind::Number:
            primary.kind     = CExpressionNode::Kind::Number;
            primary.number   = token.number;
            primary.size     = token.size;
            primary.isSigned = token.isSigned;
            break;

        case Token::Kind::Name:
            primary.kind = CExpressionNode::Kind::Name;
            primary.name = token.text;
            primary.file = token.file;
            break;

        case Token::Kind::Register:
            primary.kind = CExpressionNode::Kind::Register;
            primary.name = token.text;
            break;

        case Token::Kind::Punctuator:
            if (token.text != "(")
            {
                error = token.text == ")" ? std::string ("The parentheses do not balance.") : std::format ("Unexpected '{}'.", token.text);
                return false;
            }

            m_next++;

            if (!TryParseBinary (kLowestPrecedence, node, error))
            {
                return false;
            }

            if (!IsPunctuator (")"))
            {
                error = m_tokens[m_next].kind == Token::Kind::End ? std::string ("The parentheses do not balance.") : std::format ("Unexpected '{}'.", m_tokens[m_next].text);
                return false;
            }

            m_next++;
            return true;
    }

    m_next++;
    return TryAddNode (primary, first, node, error);
}
