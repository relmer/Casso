#include "Pch.h"

#include "Debugger/Pascal/PascalUseCheck.h"

#include "Debugger/Pascal/PascalCodeImage.h"
#include "Debugger/Pascal/PascalDeclarationParser.h"
#include "Debugger/Pascal/PascalListingLines.h"
#include "Debugger/Pascal/PascalListingReader.h"
#include "Debugger/Pascal/PascalValueText.h"
#include "Debugger/Pascal/PCodeCalleeTable.h"
#include "Debugger/Pascal/PCodeDialect.h"
#include "Debugger/Pascal/PCodeFlowGraph.h"





//  What a line of code has before the next statement.
static constexpr std::string_view  s_kStatementEnds[] =
{
    ";", ":", "BEGIN", "DO", "ELSE", "OF", "REPEAT", "THEN",
};



//  What a line has only when it declares something.
static constexpr std::string_view  s_kSections[] =
{
    "CONST", "FUNCTION", "LABEL", "PROCEDURE", "TYPE", "VAR",
};





////////////////////////////////////////////////////////////////////////////////
//
//  PascalUseCheck::PascalUseCheck
//
////////////////////////////////////////////////////////////////////////////////

PascalUseCheck::PascalUseCheck (const PascalListing & listing, const PascalListingCheck::Segments & segments) :
    m_listing      (listing),
    m_segments     (segments),
    m_declarations (PascalDeclarationParser::Parse (listing))
{
    PascalTokenizer  tokenizer;
    bool             isLabels  = false;



    for (const auto & [number, code] : segments)
    {
        m_numbers[code->number] = number;
    }

    for (size_t type = 0; type < m_declarations.types.GetCount(); type++)
    {
        for (const PascalField & field : m_declarations.types.Get ((int) type).fields)
        {
            m_fields.insert (PascalTokenizer::GetSignificant (field.identifier));
        }
    }

    for (const PascalListingLine & line : listing.lines)
    {
        m_tokens.emplace_back();
        tokenizer.Tokenize (line.text, m_tokens.back());

        for (const PascalToken & token : m_tokens.back())
        {
            isLabels = token.Is ("LABEL") || (isLabels && !token.Is (";"));

            if (isLabels && token.kind == PascalToken::Kind::Number)
            {
                m_gotoLabels.insert (atoi (token.text.c_str()));
            }
        }
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  PascalUseCheck::IsFinished
//
////////////////////////////////////////////////////////////////////////////////

bool PascalUseCheck::IsFinished (const PascalToken & token)
{
    return std::ranges::any_of (s_kStatementEnds, [&token] (std::string_view word) { return token.Is (word); });
}





////////////////////////////////////////////////////////////////////////////////
//
//  PascalUseCheck::GetGroups
//
//  A statement on several lines is in one group, since any of its code can be any of
//  its lines'.
//
////////////////////////////////////////////////////////////////////////////////

std::vector<PascalUseCheck::Group> PascalUseCheck::GetGroups (int segment, int procedure) const
{
    std::vector<Group>  groups;
    bool                isDone = true;



    for (size_t i = 0; i < m_listing.lines.size(); i++)
    {
        const PascalListingLine         & line       = m_listing.lines[i];
        const std::vector<PascalToken>  & tokens     = m_tokens[i];
        bool                              hasCode    = !line.isDeclaration || std::ranges::any_of (tokens, [] (const PascalToken & token) { return token.Is ("BEGIN"); });
        bool                              isDeclared = line.isDeclaration || std::ranges::any_of (tokens, [] (const PascalToken & token)
        {
            return std::ranges::any_of (s_kSections, [&token] (std::string_view word) { return token.Is (word); });
        });

        if (line.segment != segment || line.procedure != procedure || !hasCode || tokens.empty())
        {
            continue;
        }

        if (isDone || groups.empty())
        {
            groups.push_back ({ line.number });
        }

        groups.back().tokens.append_range (tokens);
        groups.back().isOpen = groups.back().isOpen || isDeclared;
        isDone               = IsFinished (tokens.back());
    }

    return groups;
}





////////////////////////////////////////////////////////////////////////////////
//
//  PascalUseCheck::GetGlobalScope
//
//  The scope whose variables are the words from BASE, or -1.
//
////////////////////////////////////////////////////////////////////////////////

int PascalUseCheck::GetGlobalScope (int scope) const
{
    while (scope >= 0 && !m_declarations.scopes[(size_t) scope].isGlobal)
    {
        scope = m_declarations.scopes[(size_t) scope].parent;
    }

    return scope;
}





////////////////////////////////////////////////////////////////////////////////
//
//  PascalUseCheck::IsKnown
//
//  Whether the code has a scope's variables at the words the listing does. The Linker
//  moves a unit's, and the words of a unit the program uses aren't in the listing.
//
////////////////////////////////////////////////////////////////////////////////

bool PascalUseCheck::IsKnown (int scope) const
{
    bool  isExtra = std::ranges::find (m_declarations.extraScopes, scope) != m_declarations.extraScopes.end();



    return scope >= 0 && !isExtra && !(m_listing.isUnit && m_declarations.scopes[(size_t) scope].isGlobal);
}





////////////////////////////////////////////////////////////////////////////////
//
//  PascalUseCheck::FindProcedure
//
//  The procedure an identifier calls in a scope, or -1.
//
////////////////////////////////////////////////////////////////////////////////

int PascalUseCheck::FindProcedure (int scope, const std::string & identifier) const
{
    std::string  significant = PascalTokenizer::GetSignificant (identifier);



    for (int outer = scope; outer >= 0; outer = m_declarations.scopes[(size_t) outer].parent)
    {
        for (size_t i = 0; i < m_declarations.scopes.size(); i++)
        {
            const PascalScope  & each = m_declarations.scopes[i];

            if ((each.parent == outer || (int) i == outer) && each.parent >= 0 && PascalTokenizer::GetSignificant (each.identifier) == significant)
            {
                return (int) i;
            }
        }
    }

    return -1;
}





////////////////////////////////////////////////////////////////////////////////
//
//  PascalUseCheck::IsWord
//
//  Whether an assignment to a variable is one store of a word.
//
////////////////////////////////////////////////////////////////////////////////

bool PascalUseCheck::IsWord (const PascalVariable & variable) const
{
    return !variable.isByReference && (m_declarations.types.IsOrdinal (variable.type) || m_declarations.types.Get (variable.type).kind == PascalType::Kind::Pointer);
}





////////////////////////////////////////////////////////////////////////////////
//
//  PascalUseCheck::HasPart
//
//  Whether a type is of a kind, or has a part that is.
//
////////////////////////////////////////////////////////////////////////////////

bool PascalUseCheck::HasPart (int type, PascalType::Kind kind) const
{
    const PascalType  & of = m_declarations.types.Get (type);



    return of.kind == kind || (of.kind == PascalType::Kind::Array && HasPart (of.base, kind)) ||
           std::ranges::any_of (of.fields, [this, kind] (const PascalField & field) { return HasPart (field.part.type, kind); });
}





////////////////////////////////////////////////////////////////////////////////
//
//  PascalUseCheck::GetUse
//
//  A negative number is without its sign: the compiler writes the number and a
//  negate for some, so a changed sign is a changed length.
//
////////////////////////////////////////////////////////////////////////////////

PascalUse PascalUseCheck::GetUse (const PascalConstant & constant)
{
    PascalUse  use;



    switch (constant.kind)
    {
        case PascalConstant::Kind::Ordinal:
            use = { (constant.type == PascalTypes::kChar) ? PascalUse::Kind::Char : PascalUse::Kind::Number, std::abs (constant.ordinal) };
            break;

        case PascalConstant::Kind::Real:
            use = { PascalUse::Kind::Real, 0, 0, constant.real };
            break;

        default:
            use = { PascalUse::Kind::String, 0, 0, 0, constant.text };
            break;
    }

    return use;
}





////////////////////////////////////////////////////////////////////////////////
//
//  PascalUseCheck::TryGetConstant
//
//  A number or a string of the text. A long integer is not one the check has.
//
////////////////////////////////////////////////////////////////////////////////

bool PascalUseCheck::TryGetConstant (const PascalToken & token, PascalConstant & outConstant)
{
    bool  isReal = token.text.find_first_of (".E") != std::string::npos;



    outConstant = {};

    if (token.kind == PascalToken::Kind::String)
    {
        outConstant.kind    = (token.text.size() == 1) ? PascalConstant::Kind::Ordinal : PascalConstant::Kind::String;
        outConstant.type    = PascalTypes::kChar;
        outConstant.ordinal = token.text.empty() ? 0 : (Byte) token.text.front();
        outConstant.text    = token.text;
        return true;
    }

    outConstant.kind    = isReal ? PascalConstant::Kind::Real : PascalConstant::Kind::Ordinal;
    outConstant.type    = isReal ? PascalTypes::kReal : PascalTypes::kInteger;
    outConstant.real    = atof (token.text.c_str());
    outConstant.ordinal = isReal ? 0 : (int) (std::min) (outConstant.real, (double) INT_MAX);

    return token.kind == PascalToken::Kind::Number && isdigit ((Byte) token.text.front()) && (isReal || outConstant.ordinal <= INT16_MAX);
}





////////////////////////////////////////////////////////////////////////////////
//
//  PascalUseCheck::ReadIdentifier
//
//  A variable, a constant or a call. A WITH's record and what can be a field of it
//  are without code at times.
//
////////////////////////////////////////////////////////////////////////////////

void PascalUseCheck::ReadIdentifier (int scope, const Group & group, size_t at, bool isSoft, Uses & ioText, Uses & ioOptional) const
{
    const PascalToken                         & token     = group.tokens[at];
    bool                                        isTarget  = at + 1 < group.tokens.size() && group.tokens[at + 1].Is (":=");
    bool                                        isField   = m_fields.contains (PascalTokenizer::GetSignificant (token.text));
    int                                         procedure = FindProcedure (scope, token.text);
    std::optional<PascalDeclarations::Found>    variable  = m_declarations.FindVariable (scope, token.text);
    const PascalConstant                      * constant  = m_declarations.FindConstant (scope, token.text);
    bool                                        isCall    = procedure >= 0 && !isTarget && (!variable.has_value() || variable->variable->isResult);
    PascalUse                                   use;



    if (isField)
    {
        ioOptional[PascalUse { PascalUse::Kind::Field }]++;
    }

    if (isCall)
    {
        bool  isListed = m_segments.contains (m_declarations.scopes[(size_t) procedure].segment);

        (isSoft || isField || !isListed ? ioOptional : ioText)[PascalUse { PascalUse::Kind::Call, procedure }]++;
    }
    else if (variable.has_value())
    {
        int     of     = (int) (variable->scope - m_declarations.scopes.data());
        Uses  & target = (isSoft || isField || !IsKnown (of)) ? ioOptional : ioText;

        use = { PascalUse::Kind::Variable, of, variable->variable->offset };
        target[use]++;
        use.kind = PascalUse::Kind::Write;
        (isTarget && IsWord (*variable->variable) ? target : ioOptional)[use]++;
    }
    else if (constant != nullptr && constant->kind != PascalConstant::Kind::LongInteger)
    {
        (isSoft || isField ? ioOptional : ioText)[GetUse (*constant)]++;
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  PascalUseCheck::ReadText
//
//  The words of a CASE's table are its labels, so a label is apart from the constants
//  its statements use.
//
////////////////////////////////////////////////////////////////////////////////

void PascalUseCheck::ReadText (int scope, Group & ioGroup, std::map<int, int> & ioLabels) const
{
    std::vector<Nest>  nests;
    bool               isWith = false;



    for (size_t i = 0; i < ioGroup.tokens.size(); i++)
    {
        const PascalToken     & token      = ioGroup.tokens[i];
        PascalToken             before     = (i > 0) ? ioGroup.tokens[i - 1] : PascalToken();
        PascalToken             after      = (i + 1 < ioGroup.tokens.size()) ? ioGroup.tokens[i + 1] : PascalToken();
        bool                    isIdent    = token.kind == PascalToken::Kind::Identifier;
        bool                    isInSet    = std::ranges::any_of (nests, &Nest::isSet);
        bool                    isSkipped  = std::ranges::any_of (nests, &Nest::isSkipped);
        const PascalConstant  * identifier = isIdent ? m_declarations.FindConstant (scope, token.text) : nullptr;
        PascalConstant          constant;
        bool                    isConstant = (!isIdent && token.kind != PascalToken::Kind::Symbol && TryGetConstant (token, constant)) || identifier != nullptr;
        bool                    isLabel    = isConstant && nests.empty() && !isWith && (after.Is (",") || after.Is (":"));

        constant = (identifier != nullptr) ? *identifier : constant;
        isWith   = token.Is ("WITH") || (isWith && !token.Is ("DO"));

        if (token.Is ("(") || token.Is ("["))
        {
            bool  isIndex = before.Is ("]") || before.Is ("^") || (before.kind == PascalToken::Kind::Identifier && !before.Is ("IN"));

            nests.push_back ({ token.Is ("[") && !isIndex, before.Is ("EXIT") || before.Is ("SIZEOF") });
        }
        else if ((token.Is (")") || token.Is ("]")) && !nests.empty())
        {
            nests.pop_back();
        }
        else if (isLabel)
        {
            ioLabels[constant.ordinal * (before.Is ("-") ? -1 : 1)]++;
        }
        else if (isIdent && before.Is ("."))
        {
            ioGroup.optional[PascalUse { PascalUse::Kind::Field }]++;
        }
        else if (isIdent && !isSkipped)
        {
            ReadIdentifier (scope, ioGroup, i, isWith || isInSet, ioGroup.text, ioGroup.optional);
        }
        else if (isConstant && !isSkipped && !before.Is ("GOTO"))
        {
            (isInSet ? ioGroup.optional : ioGroup.text)[GetUse (constant)]++;
        }
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  PascalUseCheck::AddVariable
//
//  The variable with a word of a scope. A word nothing declares is the compiler's.
//
////////////////////////////////////////////////////////////////////////////////

void PascalUseCheck::AddVariable (int scope, int word, bool isWrite, Uses & ioCode) const
{
    if (!IsKnown (scope))
    {
        return;
    }

    for (const PascalVariable & variable : m_declarations.scopes[(size_t) scope].variables)
    {
        int  size = variable.isByReference ? 1 : m_declarations.types.Get (variable.type).size;

        if ((word >= variable.offset && word < variable.offset + size) || (variable.source != 0 && word == variable.source))
        {
            ioCode[PascalUse { PascalUse::Kind::Variable, scope, variable.offset }]++;

            if (isWrite && IsWord (variable))
            {
                ioCode[PascalUse { PascalUse::Kind::Write, scope, variable.offset }]++;
            }
        }
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  PascalUseCheck::ReadCode
//
////////////////////////////////////////////////////////////////////////////////

void PascalUseCheck::ReadCode (int scope, int segment, const PCodeLine & line, Uses & ioCode) const
{
    static constexpr size_t  kRealWords = 2;
    PCodeOp                  op         = (PCodeOp) line.opcode;
    int                      outer      = scope;
    int                      callee     = -1;



    auto  addNumber = [&ioCode] (int number)
    {
        ioCode[PascalUse { PascalUse::Kind::Number, std::abs (number) }]++;
        ioCode[PascalUse { PascalUse::Kind::Char,   number }]++;
    };



    if (line.opcode < (Byte) PCodeOp::Abi)
    {
        addNumber (line.opcode);
        return;
    }

    if (line.opcode >= (Byte) PCodeOp::Sldl && line.opcode < (Byte) PCodeOp::Sind)
    {
        bool  isGlobal = line.opcode >= (Byte) PCodeOp::Sldo;

        AddVariable (isGlobal ? GetGlobalScope (scope) : scope, line.opcode - (Byte) (isGlobal ? PCodeOp::Sldo : PCodeOp::Sldl) + 1, false, ioCode);
        return;
    }

    switch (op)
    {
        case PCodeOp::Ldci:
            addNumber ((int16_t) line.first);
            break;

        case PCodeOp::Ldc:
            if (line.words.size() == kRealWords)
            {
                ioCode[PascalUse { PascalUse::Kind::Real, 0, 0, PascalValueText::GetReal (std::vector<Word> (line.words.rbegin(), line.words.rend())) }]++;
            }

            break;

        case PCodeOp::Lsa:
        case PCodeOp::Lpa:
            ioCode[PascalUse { PascalUse::Kind::String, 0, 0, 0, line.chars }]++;

            if (line.chars.size() == 1)
            {
                ioCode[PascalUse { PascalUse::Kind::Char, (Byte) line.chars.front() }]++;
            }

            break;

        case PCodeOp::Ldl:
        case PCodeOp::Lla:
        case PCodeOp::Stl:
            AddVariable (scope, line.first, op == PCodeOp::Stl, ioCode);
            break;

        case PCodeOp::Ldo:
        case PCodeOp::Lao:
        case PCodeOp::Sro:
            AddVariable (GetGlobalScope (scope), line.first, op == PCodeOp::Sro, ioCode);
            break;

        case PCodeOp::Lod:
        case PCodeOp::Lda:
        case PCodeOp::Str:
            for (int level = 0; level < line.first && outer >= 0; level++)
            {
                outer = m_declarations.scopes[(size_t) outer].parent;
            }

            AddVariable (outer, line.second, op == PCodeOp::Str, ioCode);
            break;

        case PCodeOp::Clp:
        case PCodeOp::Cgp:
        case PCodeOp::Cip:
        case PCodeOp::Cbp:
            callee = m_declarations.FindScope (segment, line.first);
            break;

        case PCodeOp::Cxp:
            callee = m_numbers.contains (line.first) ? m_declarations.FindScope (m_numbers.at (line.first), line.second) : -1;
            break;

        default:
            break;
    }

    if (callee >= 0)
    {
        ioCode[PascalUse { PascalUse::Kind::Call, callee }]++;
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  PascalUseCheck::Count
//
////////////////////////////////////////////////////////////////////////////////

int PascalUseCheck::Count (const Uses & uses, const PascalUse & use)
{
    auto  found = uses.find (use);
    int   count = (found != uses.end()) ? found->second : 0;



    if (use.kind == PascalUse::Kind::Real)
    {
        count = 0;

        for (const auto & [each, times] : uses)
        {
            count += (each.kind == use.kind && std::abs (each.real - use.real) <= std::abs (use.real) * kRealTolerance) ? times : 0;
        }
    }

    return count;
}





////////////////////////////////////////////////////////////////////////////////
//
//  PascalUseCheck::IsLimit
//
//  Whether a constant is one of the two a range check or an EXIT has, which aren't
//  in the text.
//
////////////////////////////////////////////////////////////////////////////////

bool PascalUseCheck::IsLimit (const std::vector<PCodeLine> & lines, size_t at)
{
    static constexpr size_t  kLimits = 2;



    auto  isConstant = [&lines] (size_t index) { return lines[index].opcode < (Byte) PCodeOp::Abi || (PCodeOp) lines[index].opcode == PCodeOp::Ldci; };
    auto  isUser     = [&lines] (size_t index)
    {
        PCodeOp  op = (PCodeOp) lines[index].opcode;



        return op == PCodeOp::Chk || (op == PCodeOp::Csp && lines[index].first == (int) PCodeStandard::Exit);
    };



    for (size_t i = at; i < at + kLimits && i + 1 < lines.size() && isConstant (i); i++)
    {
        if (isUser (i + 1))
        {
            return true;
        }
    }

    return false;
}





////////////////////////////////////////////////////////////////////////////////
//
//  PascalUseCheck::GetText
//
////////////////////////////////////////////////////////////////////////////////

std::string PascalUseCheck::GetText (const PascalUse & use) const
{
    const PascalScope  * scope = (use.kind <= PascalUse::Kind::Call) ? &m_declarations.scopes[(size_t) use.a] : nullptr;
    std::string          text;



    switch (use.kind)
    {
        case PascalUse::Kind::Variable:
        case PascalUse::Kind::Write:
            for (const PascalVariable & variable : scope->variables)
            {
                text = (variable.offset == use.b) ? variable.identifier : text;
            }

            text = (use.kind == PascalUse::Kind::Write) ? std::format ("an assignment to {}", text) : text;
            break;

        case PascalUse::Kind::Call:
            text = scope->identifier;
            break;

        case PascalUse::Kind::Char:
            text = m_declarations.types.GetOrdinalText (PascalTypes::kChar, use.a);
            break;

        case PascalUse::Kind::Real:
            text = std::format ("{}", use.real);
            break;

        case PascalUse::Kind::String:
            text = "'" + use.text + "'";
            break;

        default:
            text = std::to_string (use.a);
            break;
    }

    return text;
}





////////////////////////////////////////////////////////////////////////////////
//
//  PascalUseCheck::CheckGroups
//
////////////////////////////////////////////////////////////////////////////////

bool PascalUseCheck::CheckGroups (const std::vector<Group> & groups, std::string & outReason) const
{
    for (size_t i = 0; i < groups.size(); i++)
    {
        const Group  & group    = groups[i];
        bool           hasField = group.optional.contains (PascalUse { PascalUse::Kind::Field });

        if (group.isOpen)
        {
            continue;
        }

        for (const auto & [use, times] : group.text)
        {
            if (Count (group.code, use) < times)
            {
                outReason = std::format ("line {} has {}, which is not in its p-code", group.line, GetText (use));
                return false;
            }
        }

        for (const auto & [use, times] : group.code)
        {
            const PascalVariable  * variable = nullptr;

            if (use.kind > PascalUse::Kind::Call || group.text.contains (use) || group.optional.contains (use))
            {
                continue;
            }

            for (const PascalVariable & each : m_declarations.scopes[(size_t) use.a].variables)
            {
                variable = (use.kind != PascalUse::Kind::Call && each.offset == use.b) ? &each : variable;
            }

            //  A field in a WITH has the record's words, a file is opened and closed
            //  with its procedure, and a structured parameter is copied before the
            //  first statement, which 1.0 counts as the statement's code.
            if (variable != nullptr && ((hasField && HasPart (variable->type, PascalType::Kind::Record)) || HasPart (variable->type, PascalType::Kind::File) || (i <= 1 && variable->source != 0)))
            {
                continue;
            }

            outReason = std::format ("the p-code of line {} has {}, which is not in the line", group.line, GetText (use));
            return false;
        }
    }

    return true;
}





////////////////////////////////////////////////////////////////////////////////
//
//  PascalUseCheck::CheckLabels
//
////////////////////////////////////////////////////////////////////////////////

bool PascalUseCheck::CheckLabels (int procedure, const std::vector<PCodeLine> & lines, const std::map<int, int> & labels, std::string & outReason) const
{
    std::map<int, int>  arms;
    std::map<int, int>  values;



    auto  count = [] (const std::map<int, int> & of, int value)
    {
        auto  found = of.find (value);



        return (found != of.end()) ? found->second : 0;
    };



    for (size_t i = 0; i + 1 < lines.size(); i++)
    {
        if (lines[i].isCase || (PCodeOp) lines[i].opcode != PCodeOp::Xjp)
        {
            continue;
        }

        for (size_t word = i + 2; word < lines.size() && lines[word].isCase; word++)
        {
            int  value = (int16_t) lines[i].first + (int) (word - i - 2);

            values[value]++;
            arms[value] += (lines[word].target.value_or (0) != lines[i + 1].offset) ? 1 : 0;
        }
    }

    for (const auto & [arm, times] : arms)
    {
        if (count (labels, arm) < times)
        {
            outReason = std::format ("the p-code of procedure {} has a CASE label {}, which is not in the listing", procedure, arm);
            return false;
        }
    }

    for (const auto & [label, times] : labels)
    {
        if (count (values, label) < times && !m_gotoLabels.contains (label))
        {
            outReason = std::format ("the listing of procedure {} has a CASE label {}, which is not in its p-code", procedure, label);
            return false;
        }
    }

    return true;
}





////////////////////////////////////////////////////////////////////////////////
//
//  PascalUseCheck::Check
//
////////////////////////////////////////////////////////////////////////////////

bool PascalUseCheck::Check (int segment, const PascalCodeSegment & code, std::string & outReason) const
{
    PCodeCalleeTable                              callees;
    std::vector<PascalLineRange>                  ranges;
    std::map<int, std::vector<PascalLineRange>>   procedures;
    std::vector<PCodeLine>                        lines;



    for (const auto & [number, each] : m_segments)
    {
        callees.AddSegment (*each);
    }

    PascalListingLines::AddRanges (m_listing, segment, code, callees, ranges);

    for (const PascalLineRange & range : ranges)
    {
        procedures[range.first.procedure].push_back (range);
    }

    for (const auto & [procedure, lineRanges] : procedures)
    {
        int                 scope  = m_declarations.FindScope (segment, procedure);
        std::vector<Group>  groups = GetGroups (segment, procedure);
        std::map<int, int>  labels;
        PCodeFlowGraph      graph;
        const PCodeLine   * last   = nullptr;

        code.GetInstructions (procedure, lines);
        last = code.FindReturn (procedure, lines);
        graph.Build (lines, last);

        //  After the return is the jump table.
        lines.resize ((last != nullptr) ? (size_t) (last - lines.data()) + 1 : lines.size());

        if (scope < 0 || groups.empty() || graph.GetProblem() != PCodeFlowGraph::Problem::None)
        {
            continue;
        }

        for (Group & group : groups)
        {
            ReadText (scope, group, labels);
        }

        for (size_t i = 0; i < lines.size(); i++)
        {
            const PCodeLine  & line  = lines[i];
            auto               range = std::ranges::find_if (lineRanges, [&line] (const PascalLineRange & each) { return (int) line.offset >= each.first.offset && (int) line.offset < each.end; });
            size_t             at    = 0;

            if (line.isCase || range == lineRanges.end() || IsLimit (lines, i))
            {
                continue;
            }

            while (at + 1 < groups.size() && groups[at + 1].line <= range->line)
            {
                at++;
            }

            ReadCode (scope, segment, line, groups[at].code);
        }

        if (!CheckGroups (groups, outReason) || !CheckLabels (procedure, lines, labels, outReason))
        {
            return false;
        }
    }

    return true;
}
