#include "Pch.h"

#include "Debugger/Pascal/PascalDeclarationParser.h"
#include "Debugger/Pascal/PascalRecordLayout.h"





////////////////////////////////////////////////////////////////////////////////
//
//  PascalDeclarationParser::GetHomeSegment
//
//  The segment of the program or the unit. A unit has its number from the line
//  with INTERFACE on.
//
////////////////////////////////////////////////////////////////////////////////

int PascalDeclarationParser::GetHomeSegment (const PascalListing & listing, int & outFirstLine)
{
    PascalTokenizer           tokenizer;
    std::vector<PascalToken>  tokens;



    for (const PascalListingLine & line : listing.lines)
    {
        tokenizer.Tokenize (line.text, tokens);

        if (listing.isUnit && std::ranges::any_of (tokens, [] (const PascalToken & token) { return token.Is ("INTERFACE"); }))
        {
            outFirstLine = line.number;
            return line.segment;
        }
    }

    outFirstLine = 0;
    return listing.lines.front().segment;
}





////////////////////////////////////////////////////////////////////////////////
//
//  PascalDeclarationParser::FindUsesEnd
//
//  The number of the line that USES ends on, or 0.
//
////////////////////////////////////////////////////////////////////////////////

int PascalDeclarationParser::FindUsesEnd (const PascalListing & listing, int home)
{
    PascalTokenizer           tokenizer;
    std::vector<PascalToken>  tokens;
    bool                      isInUses = false;



    for (const PascalListingLine & line : listing.lines)
    {
        if (line.segment != home)
        {
            continue;
        }

        if (!line.isDeclaration || line.procedure != 1)
        {
            break;
        }

        tokenizer.Tokenize (line.text, tokens);

        for (const PascalToken & token : tokens)
        {
            if (isInUses && token.Is (";"))
            {
                return line.number;
            }

            isInUses = isInUses || token.Is ("USES");
        }
    }

    return 0;
}





////////////////////////////////////////////////////////////////////////////////
//
//  PascalDeclarationParser::Parse
//
//  A listing has nothing that indicates the machine it is from, but the offsets
//  of the variables after a file fit the sizes of one machine only.
//
////////////////////////////////////////////////////////////////////////////////

PascalDeclarations PascalDeclarationParser::Parse (const PascalListing & listing)
{
    PascalDeclarations  apple2 = ParseWith (listing, {});
    PascalDeclarations  apple3;



    if (apple2.problems.empty())
    {
        return apple2;
    }

    apple3.types.SetApple3();
    apple3 = ParseWith (listing, std::move (apple3));

    return (apple3.problems.size() < apple2.problems.size()) ? apple3 : apple2;
}





////////////////////////////////////////////////////////////////////////////////
//
//  PascalDeclarationParser::ParseWith
//
//  The compiler prints the interface of each unit that a program uses before the
//  line that ends USES, with the unit's segment number.
//
////////////////////////////////////////////////////////////////////////////////

PascalDeclarations PascalDeclarationParser::ParseWith (const PascalListing & listing, PascalDeclarations declarations)
{
    PascalDeclarationParser  parser (declarations);
    Lines                    lines;
    std::map<int, Lines>     interfaces;
    std::vector<int>         order;
    int                      home      = 0;
    int                      firstLine = 0;
    int                      usesEnd   = 0;



    if (listing.lines.empty())
    {
        return declarations;
    }

    home    = GetHomeSegment (listing, firstLine);
    usesEnd = FindUsesEnd    (listing, home);

    for (const PascalListingLine & line : listing.lines)
    {
        bool  isInterface = line.number < usesEnd && line.number >= firstLine && line.segment != home;



        if (isInterface && !interfaces.contains (line.segment))
        {
            order.push_back (line.segment);
        }

        (isInterface ? interfaces[line.segment] : lines).push_back (&line);
    }

    for (int segment : order)
    {
        int  scope = -1;



        parser.SetLines (interfaces[segment]);
        scope = parser.AddScope (std::string(), *interfaces[segment].front(), -1, true);
        declarations.extraScopes.insert (declarations.extraScopes.begin(), scope);
        parser.ParseBlock (scope, true, 0);
    }

    parser.SetLines (std::move (lines));
    parser.ParseProgram (home);
    return declarations;
}





////////////////////////////////////////////////////////////////////////////////
//
//  PascalDeclarationParser::TryParseType
//
////////////////////////////////////////////////////////////////////////////////

bool PascalDeclarationParser::TryParseType (std::string_view text, int scope, PascalDeclarations & ioDeclarations, int & outType, std::string & outError)
{
    std::vector<std::string>  problems = std::move (ioDeclarations.problems);
    PascalDeclarationParser   parser (ioDeclarations);
    PascalTokenizer           tokenizer;



    ioDeclarations.problems.clear();
    AddTokens (text, nullptr, tokenizer, parser.m_tokens);
    outType = parser.ParseType (scope, 0);
    parser.ResolvePointers (scope);

    if (ioDeclarations.problems.empty() && !parser.IsAtEnd())
    {
        parser.AddProblem (std::format ("{} is not expected", parser.Peek().text));
    }

    outError                = ioDeclarations.problems.empty() ? std::string() : ioDeclarations.problems.front();
    ioDeclarations.problems = std::move (problems);
    return outError.empty();
}





////////////////////////////////////////////////////////////////////////////////
//
//  PascalDeclarationParser::AddTokens
//
////////////////////////////////////////////////////////////////////////////////

void PascalDeclarationParser::AddTokens (std::string_view text, const PascalListingLine * line, PascalTokenizer & ioTokenizer, std::vector<Token> & ioTokens)
{
    std::vector<PascalToken>  tokens;



    ioTokenizer.Tokenize (text, tokens);

    for (PascalToken & token : tokens)
    {
        ioTokens.push_back ({ std::move (token), line });
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  PascalDeclarationParser::SetLines
//
////////////////////////////////////////////////////////////////////////////////

void PascalDeclarationParser::SetLines (Lines lines)
{
    PascalTokenizer  tokenizer;



    m_lines = std::move (lines);
    m_at    = 0;
    m_tokens.clear();

    for (const PascalListingLine * line : m_lines)
    {
        AddTokens (line->text, line, tokenizer, m_tokens);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  PascalDeclarationParser::Peek
//
//  An empty symbol after the last token.
//
////////////////////////////////////////////////////////////////////////////////

const PascalToken & PascalDeclarationParser::Peek (size_t ahead) const
{
    static const PascalToken  kEnd;



    return (m_at + ahead < m_tokens.size()) ? m_tokens[m_at + ahead].token : kEnd;
}





////////////////////////////////////////////////////////////////////////////////
//
//  PascalDeclarationParser::GetLine
//
//  The line of the next token, or of the last one.
//
////////////////////////////////////////////////////////////////////////////////

const PascalListingLine * PascalDeclarationParser::GetLine() const
{
    return m_tokens.empty() ? nullptr : m_tokens[(std::min) (m_at, m_tokens.size() - 1)].line;
}





////////////////////////////////////////////////////////////////////////////////
//
//  PascalDeclarationParser::Accept
//
////////////////////////////////////////////////////////////////////////////////

bool PascalDeclarationParser::Accept (std::string_view word)
{
    bool  isNext = Peek().Is (word);



    m_at += isNext ? 1 : 0;
    return isNext;
}





////////////////////////////////////////////////////////////////////////////////
//
//  PascalDeclarationParser::TryTakeIdentifiers
//
//  A list with commas, and the symbol after it.
//
////////////////////////////////////////////////////////////////////////////////

bool PascalDeclarationParser::TryTakeIdentifiers (std::string_view end, std::vector<std::string> & outIdentifiers)
{
    outIdentifiers.clear();

    do
    {
        if (!IsIdentifier (Peek()))
        {
            return false;
        }

        outIdentifiers.push_back (Peek().text);
        m_at++;
    }
    while (Accept (","));

    return Accept (end);
}





////////////////////////////////////////////////////////////////////////////////
//
//  PascalDeclarationParser::IsSection
//
//  The words that end a list of declarations.
//
////////////////////////////////////////////////////////////////////////////////

bool PascalDeclarationParser::IsSection (const PascalToken & token)
{
    static constexpr std::string_view  kWords[] =
    {
        "LABEL", "CONST", "TYPE", "VAR", "SEGMENT", "PROCEDURE", "FUNCTION", "BEGIN", "END", "USES", "INTERFACE", "IMPLEMENTATION",
    };



    return token.kind == PascalToken::Kind::Identifier && std::ranges::find (kWords, token.text) != std::end (kWords);
}





////////////////////////////////////////////////////////////////////////////////
//
//  PascalDeclarationParser::SkipPastSemicolon
//
//  The one after a record is past its END.
//
////////////////////////////////////////////////////////////////////////////////

void PascalDeclarationParser::SkipPastSemicolon()
{
    int  depth = 0;



    while (!IsAtEnd())
    {
        bool  isOpen  = Peek().Is ("(") || Peek().Is ("[") || Peek().Is ("RECORD");
        bool  isClose = Peek().Is (")") || Peek().Is ("]") || Peek().Is ("END");



        depth += isOpen ? 1 : (isClose && depth > 0) ? -1 : 0;

        if (depth == 0 && Accept (";"))
        {
            return;
        }

        m_at++;
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  PascalDeclarationParser::SkipBody
//
//  The statements from BEGIN to its END.
//
////////////////////////////////////////////////////////////////////////////////

void PascalDeclarationParser::SkipBody()
{
    int  depth = 0;



    do
    {
        depth += (Peek().Is ("BEGIN") || Peek().Is ("CASE")) ? 1 : Peek().Is ("END") ? -1 : 0;
        m_at++;
    }
    while (depth > 0 && !IsAtEnd());
}





////////////////////////////////////////////////////////////////////////////////
//
//  PascalDeclarationParser::AddProblem
//
////////////////////////////////////////////////////////////////////////////////

void PascalDeclarationParser::AddProblem (const std::string & text)
{
    const PascalListingLine  * line = GetLine();



    m_declarations.problems.push_back ((line != nullptr) ? std::format ("line {}: {}", line->number, text) : text);
}





////////////////////////////////////////////////////////////////////////////////
//
//  PascalDeclarationParser::AddScope
//
//  A procedure that was declared FORWARD, or in an interface, has its scope.
//
////////////////////////////////////////////////////////////////////////////////

int PascalDeclarationParser::AddScope (const std::string & identifier, const PascalListingLine & line, int parent, bool isGlobal)
{
    int          found = m_declarations.FindScope (line.segment, line.procedure);
    PascalScope  scope;



    if (found >= 0)
    {
        return found;
    }

    scope.segment    = line.segment;
    scope.procedure  = line.procedure;
    scope.parent     = parent;
    scope.isGlobal   = isGlobal;
    scope.identifier = identifier;
    m_declarations.scopes.push_back (std::move (scope));
    return (int) m_declarations.scopes.size() - 1;
}





////////////////////////////////////////////////////////////////////////////////
//
//  PascalDeclarationParser::ParseProgram
//
//  The listing can start after the heading, when the program turns the listing on
//  later.
//
////////////////////////////////////////////////////////////////////////////////

void PascalDeclarationParser::ParseProgram (int home)
{
    std::string  identifier;
    bool         isUnit = false;
    int          scope  = -1;
    auto         first  = std::ranges::find_if (m_lines, [home] (const PascalListingLine * line) { return line->segment == home && line->procedure == 1; });



    while (Accept (";") || Accept ("SEPARATE"))
    {
    }

    if (Peek().Is ("PROGRAM") || Peek().Is ("UNIT"))
    {
        isUnit     = Peek().Is ("UNIT");
        identifier = Peek (1).text;
        SkipPastSemicolon();
    }

    //  INTRINSIC CODE and DATA with their segment numbers.
    while (isUnit && !IsAtEnd() && !Peek().Is ("INTERFACE"))
    {
        m_at++;
    }

    if (first == m_lines.end())
    {
        return;
    }

    scope = AddScope (identifier, **first, -1, true);
    ParseBlock (scope, isUnit, 0);
}





////////////////////////////////////////////////////////////////////////////////
//
//  PascalDeclarationParser::ParseBlock
//
//  The declarations of a procedure, up to and with its body. The procedures of an
//  interface have no bodies.
//
////////////////////////////////////////////////////////////////////////////////

void PascalDeclarationParser::ParseBlock (int scope, bool isInterface, int depth)
{
    while (!IsAtEnd())
    {
        if (Accept ("INTERFACE") || Accept ("IMPLEMENTATION"))
        {
            isInterface = m_tokens[m_at - 1].token.Is ("INTERFACE");

            m_declarations.scopes[(size_t) scope].interfaceCount = m_declarations.scopes[(size_t) scope].variables.size();
        }
        else if (Accept ("LABEL") || Accept ("USES"))
        {
            SkipPastSemicolon();
        }
        else if (Accept ("CONST"))
        {
            ParseConstants (scope);
        }
        else if (Accept ("TYPE"))
        {
            ParseTypes (scope);
        }
        else if (Accept ("VAR"))
        {
            ParseVariables (scope);
        }
        else if (Peek().Is ("SEGMENT") || Peek().Is ("PROCEDURE") || Peek().Is ("FUNCTION"))
        {
            ParseProcedure (scope, isInterface, depth);
        }
        else if (Peek().Is ("BEGIN"))
        {
            SkipBody();
            return;
        }
        else if (Accept ("END"))
        {
            return;     // of a unit with no statements
        }
        else
        {
            AddProblem (std::format ("{} is not expected", Peek().text));
            SkipPastSemicolon();
        }
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  PascalDeclarationParser::TryParseNumber
//
////////////////////////////////////////////////////////////////////////////////

bool PascalDeclarationParser::TryParseNumber (const std::string & text, bool isNegative, PascalConstant & outConstant)
{
    bool                    isWhole = text.find_first_not_of ("0123456789") == std::string::npos;
    int                     value   = 0;
    std::from_chars_result  result  = {};



    if (!isWhole)
    {
        result            = std::from_chars (text.data(), text.data() + text.size(), outConstant.real);
        outConstant.kind  = PascalConstant::Kind::Real;
        outConstant.real *= isNegative ? -1 : 1;
        return result.ec == std::errc() && result.ptr == text.data() + text.size();
    }

    result = std::from_chars (text.data(), text.data() + text.size(), value);

    if (result.ec == std::errc() && value <= INT16_MAX)
    {
        outConstant.kind    = PascalConstant::Kind::Ordinal;
        outConstant.type    = PascalTypes::kInteger;
        outConstant.ordinal = isNegative ? -value : value;
        return true;
    }

    outConstant.kind = PascalConstant::Kind::LongInteger;
    outConstant.text = (isNegative ? "-" : "") + text;
    return !text.empty();
}





////////////////////////////////////////////////////////////////////////////////
//
//  PascalDeclarationParser::TryParseConstant
//
////////////////////////////////////////////////////////////////////////////////

bool PascalDeclarationParser::TryParseConstant (int scope, PascalConstant & outConstant)
{
    bool                    isNegative = Peek().Is ("-");
    bool                    isSigned   = isNegative || Peek().Is ("+");
    const PascalToken       token      = Peek (isSigned ? 1 : 0);
    const PascalConstant  * found      = nullptr;



    m_at        += isSigned ? 2 : 1;
    outConstant  = PascalConstant();

    if (token.kind == PascalToken::Kind::Number)
    {
        return TryParseNumber (token.text, isNegative, outConstant);
    }

    if (token.kind == PascalToken::Kind::String && !isSigned)
    {
        outConstant.kind    = (token.text.size() == 1) ? PascalConstant::Kind::Ordinal : PascalConstant::Kind::String;
        outConstant.type    = (token.text.size() == 1) ? PascalTypes::kChar : PascalTypes::kUnknown;
        outConstant.ordinal = (token.text.size() == 1) ? (Byte) token.text[0] : 0;
        outConstant.text    = token.text;
        return true;
    }

    found = IsIdentifier (token) ? m_declarations.FindConstant (scope, token.text) : nullptr;

    if (found == nullptr)
    {
        return false;
    }

    outConstant = *found;

    if (isNegative)
    {
        outConstant.ordinal = -outConstant.ordinal;
        outConstant.real    = -outConstant.real;
        outConstant.text    = outConstant.text.starts_with ('-') ? outConstant.text.substr (1) : "-" + outConstant.text;
    }

    return true;
}





////////////////////////////////////////////////////////////////////////////////
//
//  PascalDeclarationParser::ParseConstants
//
////////////////////////////////////////////////////////////////////////////////

void PascalDeclarationParser::ParseConstants (int scope)
{
    while (IsIdentifier (Peek()))
    {
        std::string     identifier = Peek().text;
        PascalConstant  constant;



        m_at++;

        if (Accept ("=") && TryParseConstant (scope, constant))
        {
            GetScope (scope).constants[PascalTokenizer::GetSignificant (identifier)] = constant;
        }
        else
        {
            AddProblem (std::format ("the constant {} can't be read", identifier));
        }

        SkipPastSemicolon();
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  PascalDeclarationParser::ParseTypes
//
////////////////////////////////////////////////////////////////////////////////

void PascalDeclarationParser::ParseTypes (int scope)
{
    while (IsIdentifier (Peek()))
    {
        std::string  identifier = Peek().text;
        int          type       = PascalTypes::kUnknown;
        size_t       start      = m_at;



        m_at++;

        if (Accept ("="))
        {
            int  parsed = ParseType (scope, 0);



            type = m_declarations.types.SetIdentifier (parsed, identifier);

            //  A second identifier for a pointer whose target comes later.
            if (type != parsed && !m_pointers.empty() && m_pointers.back().type == parsed)
            {
                m_pointers.push_back ({ type, m_pointers.back().target });
            }
        }
        else
        {
            AddProblem (std::format ("the type {} can't be read", identifier));
        }

        GetScope (scope).types[PascalTokenizer::GetSignificant (identifier)] = type;
        m_at = (type == PascalTypes::kUnknown) ? start : m_at;
        SkipPastSemicolon();
    }

    ResolvePointers (scope);
}





////////////////////////////////////////////////////////////////////////////////
//
//  PascalDeclarationParser::ResolvePointers
//
//  A pointer can be to a type that comes after it.
//
////////////////////////////////////////////////////////////////////////////////

void PascalDeclarationParser::ResolvePointers (int scope)
{
    for (const Pointer & pointer : m_pointers)
    {
        int  target = m_declarations.FindType (scope, pointer.target);



        if (target < 0)
        {
            AddProblem (std::format ("the type {} is not declared", pointer.target));
            target = PascalTypes::kUnknown;
        }

        m_declarations.types.SetTarget (pointer.type, target);
    }

    m_pointers.clear();
}





////////////////////////////////////////////////////////////////////////////////
//
//  PascalDeclarationParser::FindNextOffset
//
//  The offset on the next declaration line of the same procedure, or -1.
//
////////////////////////////////////////////////////////////////////////////////

int PascalDeclarationParser::FindNextOffset (const PascalListingLine & after) const
{
    for (const PascalListingLine * line : m_lines)
    {
        if (line->number > after.number && line->segment == after.segment && line->procedure == after.procedure)
        {
            return line->isDeclaration ? line->offset : -1;
        }
    }

    return -1;
}





////////////////////////////////////////////////////////////////////////////////
//
//  PascalDeclarationParser::TakeOffset
//
//  Goes on at the word the listing has. The variables of a type that couldn't be
//  read share the words up to it.
//
////////////////////////////////////////////////////////////////////////////////

void PascalDeclarationParser::TakeOffset (int scope, int offset)
{
    PascalScope  & to    = GetScope (scope);
    int            next  = to.parameterSize + to.dataSize + 1;
    int            count = (int) to.variables.size() - (int) m_unknown.first;
    int            start = next - count;
    int            size  = (m_unknown.line != nullptr && count > 0) ? (offset - start) / count : 0;



    if (size > 0)
    {
        int  type = m_declarations.types.MakeUnknown (size);



        //  The list was placed from its last variable.
        for (int i = 0; i < count; i++)
        {
            PascalVariable  & variable = to.variables[to.variables.size() - 1 - (size_t) i];



            variable.type   = type;
            variable.offset = start + i * size;
        }
    }
    else if (offset != next && !(to.isGlobal && to.variables.empty()))
    {
        AddProblem (std::format ("the next variable is at word {}, not {}", offset, next));
    }

    to.dataSize    = offset - 1 - to.parameterSize;
    m_unknown.line = nullptr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  PascalDeclarationParser::ParseVariables
//
////////////////////////////////////////////////////////////////////////////////

void PascalDeclarationParser::ParseVariables (int scope)
{
    const PascalListingLine   * line   = nullptr;     // of the declaration before
    std::vector<std::string>    identifiers;



    m_unknown.line = nullptr;

    while (IsIdentifier (Peek()))
    {
        int     type  = PascalTypes::kUnknown;
        size_t  first = GetScope (scope).variables.size();
        size_t  start = m_at;



        if (GetLine() != line && GetLine()->isDeclaration)
        {
            TakeOffset (scope, GetLine()->offset);
        }

        line = GetLine();

        if (TryTakeIdentifiers (":", identifiers))
        {
            type = ParseType (scope, 0);
        }
        else
        {
            AddProblem ("a variable's declaration can't be read");
        }

        for (const std::string & identifier : identifiers)
        {
            PascalVariable  variable;



            variable.identifier = identifier;
            variable.type       = type;
            GetScope (scope).variables.push_back (variable);
        }

        for (size_t i = GetScope (scope).variables.size(); i > first; i--)
        {
            PascalScope  & to = GetScope (scope);



            to.variables[i - 1].offset  = to.parameterSize + to.dataSize + 1;
            to.dataSize                += m_declarations.types.Get (type).size;
        }

        m_unknown = { first, (type == PascalTypes::kUnknown) ? GetLine() : nullptr };
        m_at      = (type == PascalTypes::kUnknown) ? start : m_at;
        SkipPastSemicolon();
    }

    ResolvePointers (scope);

    if (m_unknown.line != nullptr)
    {
        int  offset = FindNextOffset (*m_unknown.line);



        if (offset > 0)
        {
            TakeOffset (scope, offset);
        }
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  PascalDeclarationParser::ParseParameters
//
////////////////////////////////////////////////////////////////////////////////

void PascalDeclarationParser::ParseParameters (int scope, bool isFunction)
{
    std::vector<std::string>  identifiers;
    PascalVariable            result;



    if (Accept ("("))
    {
        do
        {
            bool  isByReference = Accept ("VAR");
            bool  isRead        = TryTakeIdentifiers (":", identifiers);
            int   type          = isRead ? ParseType (scope, 0) : PascalTypes::kUnknown;



            if (!isRead)
            {
                AddProblem ("a parameter's declaration can't be read");
                break;
            }

            for (const std::string & identifier : identifiers)
            {
                PascalVariable  parameter;



                parameter.identifier    = identifier;
                parameter.type          = type;
                parameter.isParameter   = true;
                parameter.isByReference = isByReference;
                GetScope (scope).variables.push_back (parameter);
            }
        }
        while (Accept (";"));

        if (!Accept (")"))
        {
            AddProblem ("the parameters have no end");
        }
    }

    if (isFunction)
    {
        result.identifier = GetScope (scope).identifier;
        result.type       = Accept (":") ? ParseType (scope, 0) : PascalTypes::kUnknown;
        result.offset     = 1;
        result.isResult   = true;
        GetScope (scope).variables.insert (GetScope (scope).variables.begin(), result);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  PascalDeclarationParser::PlaceParameters
//
//  The last parameter is in the first word, after the two words of a function's
//  result. The copies of structured values come after the parameters, again from
//  the last.
//
////////////////////////////////////////////////////////////////////////////////

void PascalDeclarationParser::PlaceParameters (int scope)
{
    constexpr int   kResultWords = 2;
    PascalScope   & to           = GetScope (scope);
    PascalTypes   & types        = m_declarations.types;
    int             next         = 1;



    for (size_t i = to.variables.size(); i > 0; i--)
    {
        PascalVariable  & variable = to.variables[i - 1];



        if (variable.isResult)
        {
            continue;
        }

        if (next == 1 && to.variables.front().isResult)
        {
            next += kResultWords;
        }

        if (!variable.isByReference && types.IsStructured (variable.type))
        {
            variable.source = next++;
            continue;
        }

        variable.offset  = next;
        next            += variable.isByReference ? 1 : types.Get (variable.type).size;
    }

    if (next == 1 && !to.variables.empty())
    {
        next += kResultWords;     // a function with no parameters
    }

    to.parameterSize = next - 1;

    for (size_t i = to.variables.size(); i > 0; i--)
    {
        PascalVariable  & variable = to.variables[i - 1];



        if (variable.source != 0)
        {
            variable.offset  = next;
            next            += types.Get (variable.type).size;
        }
    }

    to.dataSize = next - 1 - to.parameterSize;
}





////////////////////////////////////////////////////////////////////////////////
//
//  PascalDeclarationParser::ParseProcedure
//
//  The line of a heading has the numbers of its procedure. One declared before
//  has no parameters in its second heading.
//
////////////////////////////////////////////////////////////////////////////////

void PascalDeclarationParser::ParseProcedure (int scope, bool isInterface, int depth)
{
    bool                       isFunction = false;
    int                        procedure  = -1;
    const PascalListingLine  * line       = nullptr;
    size_t                     before     = m_declarations.scopes.size();



    Accept ("SEGMENT");
    isFunction = Peek().Is ("FUNCTION");
    m_at++;
    line = GetLine();

    if (!IsIdentifier (Peek()) || depth > kMaxDepth)
    {
        AddProblem ("a procedure's heading can't be read");
        SkipPastSemicolon();
        return;
    }

    procedure = AddScope (Peek().text, *line, scope, false);
    m_at++;

    if (m_declarations.scopes.size() > before)
    {
        ParseParameters (procedure, isFunction);
        PlaceParameters (procedure);
    }

    SkipPastSemicolon();

    if (isInterface)
    {
        return;
    }

    if (Accept ("FORWARD") || Accept ("EXTERNAL"))
    {
        SkipPastSemicolon();
        return;
    }

    ParseBlock (procedure, false, depth + 1);
    Accept (";");
}





////////////////////////////////////////////////////////////////////////////////
//
//  PascalDeclarationParser::TryParseLength
//
//  A number in brackets.
//
////////////////////////////////////////////////////////////////////////////////

bool PascalDeclarationParser::TryParseLength (int scope, int & outLength)
{
    PascalConstant  constant;
    bool            isRead = Accept ("[") && TryParseConstant (scope, constant) && constant.kind == PascalConstant::Kind::Ordinal && Accept ("]");



    outLength = constant.ordinal;
    return isRead;
}





////////////////////////////////////////////////////////////////////////////////
//
//  PascalDeclarationParser::ParseEnumeration
//
//  The parenthesis is taken. The identifiers become constants of the scope.
//
////////////////////////////////////////////////////////////////////////////////

int PascalDeclarationParser::ParseEnumeration (int scope)
{
    std::vector<std::string>  identifiers;
    int                       type        = PascalTypes::kUnknown;



    if (!TryTakeIdentifiers (")", identifiers))
    {
        AddProblem ("an enumeration can't be read");
        return type;
    }

    type = m_declarations.types.MakeEnumeration (identifiers);

    for (size_t i = 0; i < identifiers.size() && scope >= 0; i++)
    {
        GetScope (scope).constants[PascalTokenizer::GetSignificant (identifiers[i])] = { PascalConstant::Kind::Ordinal, type, (int) i };
    }

    return type;
}





////////////////////////////////////////////////////////////////////////////////
//
//  PascalDeclarationParser::ParseSubrange
//
////////////////////////////////////////////////////////////////////////////////

int PascalDeclarationParser::ParseSubrange (int scope)
{
    PascalConstant  first;
    PascalConstant  last;
    int             type  = PascalTypes::kUnknown;
    std::string     text  = Peek().text;



    if (TryParseConstant (scope, first) && Accept ("..") && TryParseConstant (scope, last) &&
        first.kind == PascalConstant::Kind::Ordinal && last.kind == first.kind && last.type == first.type)
    {
        type = m_declarations.types.MakeSubrange (first.type, first.ordinal, last.ordinal);
    }

    if (type == PascalTypes::kUnknown)
    {
        AddProblem (std::format ("the type {} can't be read", text));
    }

    return type;
}





////////////////////////////////////////////////////////////////////////////////
//
//  PascalDeclarationParser::ParseSimpleType
//
////////////////////////////////////////////////////////////////////////////////

int PascalDeclarationParser::ParseSimpleType (int scope)
{
    int   type       = PascalTypes::kUnknown;
    int   length     = 0;
    bool  isSubrange = !IsIdentifier (Peek()) || Peek (1).Is ("..");



    if (Accept ("("))
    {
        return ParseEnumeration (scope);
    }

    type = isSubrange ? -1 : m_declarations.FindType (scope, Peek().text);

    if (type < 0)
    {
        return ParseSubrange (scope);
    }

    m_at++;

    if (!Peek().Is ("[") || (type != PascalTypes::kInteger && type != PascalTypes::kString))
    {
        return type;
    }

    if (TryParseLength (scope, length))
    {
        type = (type == PascalTypes::kInteger) ? m_declarations.types.MakeLongInteger (length) : m_declarations.types.MakeString (length);
    }
    else
    {
        type = PascalTypes::kUnknown;
    }

    if (type == PascalTypes::kUnknown)
    {
        AddProblem ("a type's length can't be read");
    }

    return type;
}





////////////////////////////////////////////////////////////////////////////////
//
//  PascalDeclarationParser::ParseArray
//
//  An array of two dimensions is an array of arrays.
//
////////////////////////////////////////////////////////////////////////////////

int PascalDeclarationParser::ParseArray (int scope, bool isPacked, int depth)
{
    std::vector<int>  indexes;
    int               type    = PascalTypes::kUnknown;
    bool              isRead  = Accept ("[");



    while (isRead)
    {
        indexes.push_back (ParseSimpleType (scope));

        if (!Accept (","))
        {
            isRead = Accept ("]") && Accept ("OF");
            break;
        }
    }

    if (!isRead)
    {
        AddProblem ("an array can't be read");
        return type;
    }

    type = ParseType (scope, depth + 1);

    //  An element of an unknown type has an unknown size.
    for (size_t i = indexes.size(); i > 0 && type != PascalTypes::kUnknown; i--)
    {
        type = m_declarations.types.MakeArray (indexes[i - 1], type, isPacked);
    }

    return type;
}





////////////////////////////////////////////////////////////////////////////////
//
//  PascalDeclarationParser::TryParseVariants
//
//  CASE is taken. The tag is a field when it has an identifier. A label is a
//  constant, and is written as the program has it.
//
////////////////////////////////////////////////////////////////////////////////

bool PascalDeclarationParser::TryParseVariants (int scope, int depth, PascalRecordLayout & ioLayout)
{
    std::vector<std::string>  tag;
    int                       type = PascalTypes::kUnknown;



    if (Peek (1).Is (":"))
    {
        tag.push_back (Peek().text);
        m_at += 2;
    }

    type = ParseSimpleType (scope);

    if (type == PascalTypes::kUnknown || !Accept ("OF"))
    {
        return false;
    }

    ioLayout.AddFields (tag, type, std::string());
    ioLayout.BeginVariants();

    while (!Peek().Is ("END") && !Peek().Is (")") && !IsAtEnd())
    {
        std::string  labels;



        if (Accept (";"))
        {
            continue;
        }

        do
        {
            PascalConstant  label;



            if (!TryParseConstant (scope, label) || label.kind != PascalConstant::Kind::Ordinal)
            {
                return false;
            }

            labels += (labels.empty() ? "" : ", ") + m_declarations.types.GetOrdinalText (label.type, label.ordinal);
        }
        while (Accept (","));

        ioLayout.BeginVariant();

        if (!Accept (":") || !Accept ("(") || !TryParseFields (scope, labels, depth, ioLayout) || !Accept (")"))
        {
            return false;
        }
    }

    ioLayout.EndVariants();
    return true;
}





////////////////////////////////////////////////////////////////////////////////
//
//  PascalDeclarationParser::TryParseFields
//
////////////////////////////////////////////////////////////////////////////////

bool PascalDeclarationParser::TryParseFields (int scope, const std::string & variant, int depth, PascalRecordLayout & ioLayout)
{
    std::vector<std::string>  identifiers;



    while (!Peek().Is ("END") && !Peek().Is (")"))
    {
        int  type = PascalTypes::kUnknown;



        if (Accept (";"))
        {
            continue;
        }

        if (Accept ("CASE"))
        {
            return depth < kMaxDepth && TryParseVariants (scope, depth + 1, ioLayout);
        }

        type = TryTakeIdentifiers (":", identifiers) ? ParseType (scope, depth + 1) : PascalTypes::kUnknown;

        if (type == PascalTypes::kUnknown)
        {
            return false;
        }

        ioLayout.AddFields (identifiers, type, variant);
    }

    return true;
}





////////////////////////////////////////////////////////////////////////////////
//
//  PascalDeclarationParser::ParseRecord
//
////////////////////////////////////////////////////////////////////////////////

int PascalDeclarationParser::ParseRecord (int scope, bool isPacked, int depth)
{
    PascalRecordLayout  layout (m_declarations.types, isPacked);
    bool                isRead = TryParseFields (scope, std::string(), depth, layout) && Accept ("END");
    int                 size   = layout.GetSize();



    if (!isRead)
    {
        AddProblem ("a record can't be read");
        return PascalTypes::kUnknown;
    }

    return m_declarations.types.MakeRecord (layout.TakeFields(), size, isPacked);
}





////////////////////////////////////////////////////////////////////////////////
//
//  PascalDeclarationParser::ParseType
//
////////////////////////////////////////////////////////////////////////////////

int PascalDeclarationParser::ParseType (int scope, int depth)
{
    PascalTypes  & types    = m_declarations.types;
    bool           isPacked = Accept ("PACKED");
    int            type     = PascalTypes::kUnknown;



    if (depth > kMaxDepth)
    {
        AddProblem ("a type is too deep");
        return type;
    }

    if (Accept ("ARRAY"))
    {
        return ParseArray (scope, isPacked, depth);
    }

    if (Accept ("RECORD"))
    {
        return ParseRecord (scope, isPacked, depth);
    }

    if (Accept ("SET"))
    {
        return Accept ("OF") ? types.MakeSet (ParseSimpleType (scope)) : type;
    }

    if (Accept ("FILE"))
    {
        return types.MakeFile (Accept ("OF") ? ParseType (scope, depth + 1) : -1);
    }

    if (Accept ("^"))
    {
        type = types.MakePointer (type);
        m_pointers.push_back ({ type, Peek().text });
        m_at++;
        return type;
    }

    return ParseSimpleType (scope);
}
