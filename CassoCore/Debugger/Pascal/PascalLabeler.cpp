#include "Pch.h"

#include "Debugger/Pascal/PascalLabeler.h"

#include "Debugger/Pascal/PascalDeclarationParser.h"
#include "Debugger/Pascal/PascalIdentifiers.h"





static constexpr char  s_kPointer = '^';
static constexpr char  s_kElement = '[';
static constexpr char  s_kField   = '.';





////////////////////////////////////////////////////////////////////////////////
//
//  PascalLabeler::FindScope
//
////////////////////////////////////////////////////////////////////////////////

PascalScope * PascalLabeler::FindScope (PascalDeclarations & declarations, const UserLabel & label)
{
    int  scope = declarations.FindScope (label.segment, label.procedure);



    return (scope >= 0) ? &declarations.scopes[(size_t) scope] : nullptr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  PascalLabeler::FindVariable
//
////////////////////////////////////////////////////////////////////////////////

const PascalVariable * PascalLabeler::FindVariable (const PascalDeclarations & declarations, const UserLabel & label)
{
    int  scope = declarations.FindScope (label.segment, label.procedure);
    auto found = std::vector<PascalVariable>::const_iterator();



    if (scope < 0)
    {
        return nullptr;
    }

    found = std::ranges::find (declarations.scopes[(size_t) scope].variables, label.offset, &PascalVariable::offset);

    return (found != declarations.scopes[(size_t) scope].variables.end()) ? &*found : nullptr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  PascalLabeler::FindVariable
//
////////////////////////////////////////////////////////////////////////////////

PascalVariable * PascalLabeler::FindVariable (PascalDeclarations & declarations, const UserLabel & label)
{
    PascalScope  * scope = FindScope (declarations, label);
    auto           found = std::vector<PascalVariable>::iterator();



    if (scope == nullptr)
    {
        return nullptr;
    }

    found = std::ranges::find (scope->variables, label.offset, &PascalVariable::offset);

    return (found != scope->variables.end()) ? &*found : nullptr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  PascalLabeler::TryParseNumber
//
////////////////////////////////////////////////////////////////////////////////

bool PascalLabeler::TryParseNumber (std::string_view text, int & outNumber)
{
    std::from_chars_result  read = std::from_chars (text.data(), text.data() + text.size(), outNumber);



    return read.ec == std::errc() && read.ptr == text.data() + text.size();
}





////////////////////////////////////////////////////////////////////////////////
//
//  PascalLabeler::FollowPath
//
//  The type at the end of a way, -1 when the types have no such way.
//
////////////////////////////////////////////////////////////////////////////////

int PascalLabeler::FollowPath (const PascalDeclarations & declarations, int type, std::string_view path)
{
    size_t  at = 0;



    while (at < path.size())
    {
        const PascalType  & of    = declarations.types.Get (type);
        char                step  = path[at++];
        size_t              index = 0;

        if (step != s_kField)
        {
            type = ((step == s_kPointer) == (of.kind == PascalType::Kind::Pointer)) ? of.base : -1;
        }
        else
        {
            while (at < path.size() && path[at] >= '0' && path[at] <= '9')
            {
                index = index * 10 + (size_t) (path[at++] - '0');
            }

            type = (index < of.fields.size()) ? of.fields[index].part.type : -1;
        }

        if (!declarations.types.IsType (type))
        {
            return -1;
        }
    }

    return type;
}





////////////////////////////////////////////////////////////////////////////////
//
//  PascalLabeler::TryFindPath
//
//  The shortest way to a record from a variable, and the variable.
//
////////////////////////////////////////////////////////////////////////////////

bool PascalLabeler::TryFindPath (const PascalDeclarations & declarations, int record, UserLabel & ioLabel)
{
    std::deque<std::pair<Way, UserLabel>>  ways;
    std::set<int>                          visited;



    for (const PascalScope & scope : declarations.scopes)
    {
        for (const PascalVariable & variable : scope.variables)
        {
            UserLabel  label;

            label.kind      = UserLabel::Kind::Field;
            label.segment   = scope.segment;
            label.procedure = scope.procedure;
            label.offset    = variable.offset;
            ways.push_back ({ { variable.type, std::string() }, label });
        }
    }

    while (!ways.empty())
    {
        auto                [way, label] = std::move (ways.front());
        const PascalType  & type         = declarations.types.Get (way.type);

        ways.pop_front();

        if (way.type == record)
        {
            label.path  = way.path;
            label.field = ioLabel.field;
            ioLabel     = label;
            return true;
        }

        if (!visited.insert (way.type).second)
        {
            continue;
        }

        if (type.kind == PascalType::Kind::Pointer || type.kind == PascalType::Kind::Array || type.kind == PascalType::Kind::File)
        {
            ways.push_back ({ { type.base, way.path + ((type.kind == PascalType::Kind::Pointer) ? s_kPointer : s_kElement) }, label });
        }

        for (size_t i = 0; i < type.fields.size(); i++)
        {
            ways.push_back ({ { type.fields[i].part.type, std::format ("{}{}{}", way.path, s_kField, i) }, label });
        }
    }

    return false;
}





////////////////////////////////////////////////////////////////////////////////
//
//  PascalLabeler::TryFindField
//
//  A field of a record, by the identifier it has now.
//
////////////////////////////////////////////////////////////////////////////////

bool PascalLabeler::TryFindField (const PascalDeclarations & generated, const PascalDeclarations & labeled, int record, std::string_view identifier, UserLabel & ioLabel, std::string & outError)
{
    const PascalType            & type   = labeled.types.Get (record);
    std::string                   wanted = PascalTokenizer::GetSignificant (identifier);
    auto                          found  = std::ranges::find_if (type.fields, [&wanted] (const PascalField & field) { return PascalTokenizer::GetSignificant (field.identifier) == wanted; });
    const std::vector<PascalField>  * fields = nullptr;



    if (found == type.fields.end())
    {
        outError = std::format ("There is no field {}.", identifier);
        return false;
    }

    if (record >= (int) generated.types.GetCount())
    {
        outError = std::format ("{} is in a type you entered. Change that type.", identifier);
        return false;
    }

    fields = &generated.types.Get (record).fields;

    for (size_t i = 0; i < fields->size(); i++)
    {
        const PascalPart  & part = (*fields)[i].part;

        if (part.offset == found->part.offset && part.bitOffset == found->part.bitOffset && (*fields)[i].variant == found->variant)
        {
            ioLabel.field = (int) i;
            return TryFindPath (generated, record, ioLabel);
        }
    }

    outError = std::format ("{} is the rest of a field whose type you entered.", identifier);
    return false;
}





////////////////////////////////////////////////////////////////////////////////
//
//  PascalLabeler::TryFindFieldOf
//
//  A field from a variable and the text after it: `^`, an index, and fields.
//
////////////////////////////////////////////////////////////////////////////////

bool PascalLabeler::TryFindFieldOf (const PascalDeclarations & generated, const PascalDeclarations & labeled, const PascalDeclarations::Found & variable, std::span<const PascalToken> tokens, UserLabel & ioLabel, std::string & outError)
{
    int   type    = variable.variable->type;
    int   record  = -1;
    bool  isField = false;



    for (size_t at = 0; at < tokens.size(); at++)
    {
        const PascalType  & of = labeled.types.Get (type);

        isField = false;

        if (tokens[at].Is ("^") && (of.kind == PascalType::Kind::Pointer || of.kind == PascalType::Kind::File))
        {
            type = of.base;
        }
        else if (tokens[at].Is ("[") && of.kind == PascalType::Kind::Array)
        {
            while (at < tokens.size() && !tokens[at].Is ("]"))
            {
                at++;
            }

            type = of.base;
        }
        else if (tokens[at].Is (".") && at + 1 < tokens.size() && of.kind == PascalType::Kind::Record)
        {
            std::string  wanted = PascalTokenizer::GetSignificant (tokens[at + 1].text);
            auto         found  = std::ranges::find_if (of.fields, [&wanted] (const PascalField & field) { return PascalTokenizer::GetSignificant (field.identifier) == wanted; });

            if (found == of.fields.end())
            {
                outError = std::format ("There is no field {}.", tokens[at + 1].text);
                return false;
            }

            record  = type;
            type    = found->part.type;
            isField = true;
            at++;
        }
        else
        {
            outError = std::format ("{} isn't expected there.", tokens[at].text);
            return false;
        }
    }

    if (!isField)
    {
        outError = "Enter a procedure, a variable, or a field.";
        return false;
    }

    return TryFindField (generated, labeled, record, tokens.back().text, ioLabel, outError);
}





////////////////////////////////////////////////////////////////////////////////
//
//  PascalLabeler::TryFindAnyField
//
//  A field by its identifier alone, when only one record has it.
//
////////////////////////////////////////////////////////////////////////////////

bool PascalLabeler::TryFindAnyField (const PascalDeclarations & generated, const PascalDeclarations & labeled, std::string_view identifier, UserLabel & ioLabel)
{
    std::string  wanted = PascalTokenizer::GetSignificant (identifier);
    std::string  error;
    int          record = -1;
    int          count  = 0;



    for (int type = 0; type < (int) generated.types.GetCount(); type++)
    {
        if (std::ranges::any_of (labeled.types.Get (type).fields, [&wanted] (const PascalField & field) { return PascalTokenizer::GetSignificant (field.identifier) == wanted; }))
        {
            record = type;
            count++;
        }
    }

    return count == 1 && TryFindField (generated, labeled, record, identifier, ioLabel, error);
}





////////////////////////////////////////////////////////////////////////////////
//
//  PascalLabeler::FindProcedure
//
////////////////////////////////////////////////////////////////////////////////

int PascalLabeler::FindProcedure (const PascalDeclarations & labeled, std::string_view identifier)
{
    std::string  wanted = PascalTokenizer::GetSignificant (identifier);
    auto         found  = std::ranges::find_if (labeled.scopes, [&wanted] (const PascalScope & scope) { return !scope.identifier.empty() && PascalTokenizer::GetSignificant (scope.identifier) == wanted; });



    return (found != labeled.scopes.end()) ? (int) (found - labeled.scopes.begin()) : -1;
}





////////////////////////////////////////////////////////////////////////////////
//
//  PascalLabeler::TryFind
//
////////////////////////////////////////////////////////////////////////////////

bool PascalLabeler::TryFind (const PascalDeclarations & generated, const PascalDeclarations & labeled, int scope, std::string_view target, UserLabel & outLabel, std::string & outError)
{
    std::vector<PascalToken>                  tokens;
    PascalTokenizer                           tokenizer;
    std::optional<PascalDeclarations::Found>  variable;
    size_t                                    at        = 0;
    size_t                                    dot       = target.find ('.');
    int                                       segment   = -1;
    int                                       number    = -1;
    int                                       procedure = -1;



    outLabel = UserLabel();

    if (dot != std::string_view::npos && TryParseNumber (target.substr (0, dot), segment) && TryParseNumber (target.substr (dot + 1), number))
    {
        outLabel.segment   = segment;
        outLabel.procedure = number;
        outError           = std::format ("There is no procedure {}.", target);
        return generated.FindScope (segment, number) >= 0;
    }

    tokenizer.Tokenize (target, tokens);

    if (tokens.empty() || tokens[0].kind != PascalToken::Kind::Identifier)
    {
        outError = "Enter a procedure, a variable, or a field.";
        return false;
    }

    variable  = labeled.FindVariable (scope, tokens[0].text);
    procedure = FindProcedure (labeled, tokens[0].text);

    //  A function's identifier is the function, not its result.
    if (procedure >= 0 && (!variable.has_value() || variable->variable->isResult))
    {
        outLabel.segment   = labeled.scopes[(size_t) procedure].segment;
        outLabel.procedure = labeled.scopes[(size_t) procedure].procedure;

        if (tokens.size() == 1)
        {
            return true;
        }

        if (tokens.size() < 3 || !tokens[1].Is (".") || labeled.scopes[(size_t) procedure].FindVariable (tokens[2].text) == nullptr)
        {
            outError = std::format ("{} has no variable {}.", tokens[0].text, tokens.back().text);
            return false;
        }

        variable = PascalDeclarations::Found { &labeled.scopes[(size_t) procedure], labeled.scopes[(size_t) procedure].FindVariable (tokens[2].text) };
        at       = 2;
    }

    if (!variable.has_value())
    {
        outError = std::format ("The program has no {}.", target);
        return tokens.size() == 1 && TryFindAnyField (generated, labeled, tokens[0].text, outLabel);
    }

    if (at + 1 < tokens.size())
    {
        return TryFindFieldOf (generated, labeled, *variable, std::span (tokens).subspan (at + 1), outLabel, outError);
    }

    outLabel.kind      = UserLabel::Kind::Variable;
    outLabel.segment   = variable->scope->segment;
    outLabel.procedure = variable->scope->procedure;
    outLabel.offset    = variable->variable->offset;

    if (FindVariable (generated, outLabel) == nullptr)
    {
        outError = std::format ("{} is the rest of a variable whose type you entered.", target);
        return false;
    }

    return true;
}





////////////////////////////////////////////////////////////////////////////////
//
//  PascalLabeler::ParseType
//
//  A type the user wrote is in a declaration as it was written. -1 for text that isn't
//  one.
//
////////////////////////////////////////////////////////////////////////////////

int PascalLabeler::ParseType (const std::string & text, int scope, PascalDeclarations & ioDeclarations)
{
    std::string  error;
    std::string  upper = text;
    int          type  = -1;
    int          count = (int) ioDeclarations.types.GetCount();



    if (!PascalDeclarationParser::TryParseType (text, scope, ioDeclarations, type, error) || type == PascalTypes::kUnknown)
    {
        return -1;
    }

    std::ranges::transform (upper, upper.begin(), [] (unsigned char ch) { return (char) std::toupper (ch); });

    return (type >= count && ioDeclarations.types.Get (type).identifier.empty()) ? ioDeclarations.types.SetIdentifier (type, upper) : type;
}





////////////////////////////////////////////////////////////////////////////////
//
//  PascalLabeler::MakeFiller
//
//  The words that are left of something whose new type has fewer.
//
////////////////////////////////////////////////////////////////////////////////

int PascalLabeler::MakeFiller (int words, PascalTypes & ioTypes)
{
    return (words <= 1) ? PascalTypes::kInteger : ioTypes.MakeArray (ioTypes.MakeSubrange (PascalTypes::kInteger, 1, words), PascalTypes::kInteger, false);
}





////////////////////////////////////////////////////////////////////////////////
//
//  PascalLabeler::GetRestIdentifier
//
//  The decompiler's identifier with another offset: `G5` for the second word of `G4`, and
//  `R1F3` for the one after `R1F2`.
//
////////////////////////////////////////////////////////////////////////////////

std::string PascalLabeler::GetRestIdentifier (const std::string & identifier, char prefix, int offset)
{
    size_t  start = identifier.rfind (prefix);
    size_t  end   = (start == std::string::npos) ? start : identifier.find_first_not_of ("0123456789", start + 1);



    if (start == std::string::npos)
    {
        return std::format ("W{}", offset);
    }

    return identifier.substr (0, start + 1) + std::to_string (offset) + ((end != std::string::npos) ? identifier.substr (end) : std::string());
}





////////////////////////////////////////////////////////////////////////////////
//
//  PascalLabeler::ApplyType
//
//  A variable with a type of more words has those of the ones after it, and one with a
//  type of fewer has the rest after it as a variable.
//
////////////////////////////////////////////////////////////////////////////////

void PascalLabeler::ApplyType (const UserLabel & label, PascalDeclarations & ioDeclarations)
{
    int               scope    = ioDeclarations.FindScope (label.segment, label.procedure);
    int               type     = ParseType (label.type, scope, ioDeclarations);
    PascalVariable  * variable = FindVariable (ioDeclarations, label);
    int               end      = 0;
    int               last     = 0;



    if (variable == nullptr || type < 0)
    {
        return;
    }

    end            = variable->offset + (std::max) (1, ioDeclarations.types.Get (type).size);
    last           = variable->offset + (std::max) (1, ioDeclarations.types.Get (variable->type).size);
    variable->type = type;

    if (variable->isParameter || variable->isResult)
    {
        return;
    }

    std::vector<PascalVariable>  & variables = ioDeclarations.scopes[(size_t) scope].variables;
    std::string                    rest      = variable->identifier;
    size_t                         at        = (size_t) (variable - variables.data()) + 1;

    while (at < variables.size() && variables[at].offset < end)
    {
        last = (std::max) (last, variables[at].offset + (std::max) (1, ioDeclarations.types.Get (variables[at].type).size));
        variables.erase (variables.begin() + (ptrdiff_t) at);
    }

    if (last > end)
    {
        PascalVariable  left;

        left.identifier = GetRestIdentifier (rest, rest[0], end);
        left.type       = MakeFiller (last - end, ioDeclarations.types);
        left.offset     = end;
        variables.insert (variables.begin() + (ptrdiff_t) at, std::move (left));
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  PascalLabeler::ApplyField
//
////////////////////////////////////////////////////////////////////////////////

void PascalLabeler::ApplyField (const UserLabel & label, PascalDeclarations & ioDeclarations)
{
    PascalVariable            * variable = FindVariable (ioDeclarations, label);
    int                         record   = (variable != nullptr) ? FollowPath (ioDeclarations, variable->type, label.path) : -1;
    std::vector<PascalField>    fields   = (record >= 0) ? ioDeclarations.types.Get (record).fields : std::vector<PascalField>();
    size_t                      at       = (size_t) label.field;
    int                         type     = -1;
    int                         end      = 0;
    int                         last     = 0;
    std::string                 rest;



    if (at >= fields.size())
    {
        return;
    }

    rest                  = fields[at].identifier;
    fields[at].identifier = label.identifier.empty() ? fields[at].identifier : label.identifier;
    type                  = label.type.empty() ? -1 : ParseType (label.type, ioDeclarations.FindScope (label.segment, label.procedure), ioDeclarations);

    if (type >= 0)
    {
        end                  = fields[at].part.offset + (std::max) (1, ioDeclarations.types.Get (type).size);
        last                 = fields[at].part.offset + (std::max) (1, ioDeclarations.types.Get (fields[at].part.type).size);
        fields[at].part.type = type;
    }

    //  A variant and packed bits have their words with others.
    if (type >= 0 && fields[at].variant.empty() && fields[at].part.bitWidth == 0)
    {
        at++;

        while (at < fields.size() && fields[at].part.offset < end)
        {
            last = (std::max) (last, fields[at].part.offset + (std::max) (1, ioDeclarations.types.Get (fields[at].part.type).size));
            fields.erase (fields.begin() + (ptrdiff_t) at);
        }

        if (last > end)
        {
            PascalField  left;

            left.identifier  = GetRestIdentifier (rest, 'F', end);
            left.part.type   = MakeFiller (last - end, ioDeclarations.types);
            left.part.offset = end;
            fields.insert (fields.begin() + (ptrdiff_t) at, std::move (left));
        }
    }

    ioDeclarations.types.SetFields (record, std::move (fields));
}





////////////////////////////////////////////////////////////////////////////////
//
//  PascalLabeler::Apply
//
//  The fields are first, since the way to one is through the decompiler's types. A
//  field's index is that of the record before any field of it has another type, so the
//  last fields are first.
//
////////////////////////////////////////////////////////////////////////////////

void PascalLabeler::Apply (std::span<const UserLabel> labels, PascalDeclarations & ioDeclarations)
{
    using Kind = UserLabel::Kind;

    std::vector<UserLabel>  ordered (labels.begin(), labels.end());



    std::ranges::stable_sort (ordered, [] (const UserLabel & a, const UserLabel & b)
    {
        bool  isOne   = a.kind == Kind::Field;
        bool  isOther = b.kind == Kind::Field;

        return (isOne != isOther) ? isOne : isOne ? std::pair (a.path.size(), a.field) > std::pair (b.path.size(), b.field) : a.offset > b.offset;
    });

    for (const UserLabel & label : ordered)
    {
        PascalScope  * scope = FindScope (ioDeclarations, label);

        if (label.kind == Kind::Field)
        {
            ApplyField (label, ioDeclarations);
        }

        if (label.kind == Kind::Variable && !label.type.empty())
        {
            ApplyType (label, ioDeclarations);
        }

        if (label.kind == Kind::Procedure && scope != nullptr && !label.identifier.empty())
        {
            scope->identifier = label.identifier;

            for (PascalVariable & variable : scope->variables)
            {
                variable.identifier = variable.isResult ? label.identifier : variable.identifier;
            }
        }
    }

    //  The rest of a variable is by the decompiler's identifier, so the user's
    //  are last.
    for (const UserLabel & label : ordered)
    {
        PascalVariable  * variable = (label.kind == Kind::Variable && !label.identifier.empty()) ? FindVariable (ioDeclarations, label) : nullptr;

        if (variable != nullptr)
        {
            variable->generated  = variable->identifier;
            variable->identifier = label.identifier;
        }
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  PascalLabeler::IsRelated
//
//  Whether one of two procedures is the other or is inside it.
//
////////////////////////////////////////////////////////////////////////////////

bool PascalLabeler::IsRelated (const PascalDeclarations & declarations, int a, int b)
{
    auto  isInside = [&declarations] (int inner, int outer)
    {
        while (inner >= 0 && inner != outer)
        {
            inner = declarations.scopes[(size_t) inner].parent;
        }

        return inner == outer;
    };



    return isInside (a, b) || isInside (b, a);
}





////////////////////////////////////////////////////////////////////////////////
//
//  PascalLabeler::CheckIdentifier
//
//  A label can't have the identifier of anything the same statements can use, or one of
//  them would be the other.
//
////////////////////////////////////////////////////////////////////////////////

bool PascalLabeler::CheckIdentifier (const PascalDeclarations & labeled, const UserLabel & label, std::string & outError)
{
    std::string  wanted = PascalTokenizer::GetSignificant (label.identifier);
    std::string  other;
    int          scope  = labeled.FindScope (label.segment, label.procedure);



    auto  isSame = [&] (const std::string & identifier)
    {
        bool  isEqual = PascalTokenizer::GetSignificant (identifier) == wanted;



        other = isEqual ? identifier : other;
        return isEqual;
    };



    if (!PascalIdentifiers::IsValid (label.identifier))
    {
        outError = std::format ("{} isn't a Pascal identifier. Use a letter, and then letters, digits, or underscores.", label.identifier);
        return false;
    }

    if (PascalIdentifiers::IsPredeclared (label.identifier))
    {
        outError = std::format ("Pascal has {} already.", label.identifier);
        return false;
    }

    if (label.kind == UserLabel::Kind::Field)
    {
        const PascalVariable  * variable = FindVariable (labeled, label);
        int                     record   = (variable != nullptr) ? FollowPath (labeled, variable->type, label.path) : -1;

        for (size_t i = 0; record >= 0 && i < labeled.types.Get (record).fields.size(); i++)
        {
            if ((int) i != label.field && isSame (labeled.types.Get (record).fields[i].identifier))
            {
                break;
            }
        }
    }

    for (int i = 0; i < (int) labeled.scopes.size() && label.kind != UserLabel::Kind::Field; i++)
    {
        const PascalScope  & each      = labeled.scopes[(size_t) i];
        bool                 isTarget  = i == scope;
        bool                 isVisible = each.parent < 0 || IsRelated (labeled, each.parent, (label.kind == UserLabel::Kind::Procedure) ? labeled.scopes[(size_t) scope].parent : scope);

        if (isVisible && !(isTarget && label.kind == UserLabel::Kind::Procedure))
        {
            (void) isSame (each.identifier);
        }

        for (const PascalVariable & variable : IsRelated (labeled, i, scope) ? each.variables : std::vector<PascalVariable>())
        {
            bool  isIt = isTarget && ((label.kind == UserLabel::Kind::Variable) ? variable.offset == label.offset : variable.isResult);

            if (!isIt)
            {
                (void) isSame (variable.identifier);
            }
        }

        for (const auto & [key, type] : each.types)
        {
            (void) isSame (labeled.types.Get (type).identifier);
        }
    }

    if (!other.empty())
    {
        outError = (other == label.identifier) ? std::format ("The program has {} already.", other)
                                               : std::format ("{} and {} are the same to Pascal, which reads only the first {} characters.", label.identifier, other, PascalTokenizer::kSignificantChars);
    }

    return other.empty();
}





////////////////////////////////////////////////////////////////////////////////
//
//  PascalLabeler::CheckType
//
////////////////////////////////////////////////////////////////////////////////

bool PascalLabeler::CheckType (const PascalDeclarations & generated, std::span<const UserLabel> labels, const UserLabel & label, std::string & outError)
{
    PascalDeclarations        declarations = generated;
    int                       scope        = declarations.FindScope (label.segment, label.procedure);
    PascalVariable          * variable     = FindVariable (declarations, label);
    int                       type         = -1;
    int                       size         = 0;
    int                       room         = 0;
    int                       first        = 0;
    std::string               error;
    bool                      isExact      = false;



    if (variable == nullptr || label.kind == UserLabel::Kind::Procedure)
    {
        outError = "A procedure has no type.";
        return false;
    }

    if (!PascalDeclarationParser::TryParseType (label.type, scope, declarations, type, error) || type == PascalTypes::kUnknown)
    {
        outError = std::format ("{} isn't a type Casso can read{}", label.type, error.empty() ? "." : std::format (": {}.", error));
        return false;
    }

    variable = FindVariable (declarations, label);
    size     = (std::max) (1, declarations.types.Get (type).size);

    if (label.kind == UserLabel::Kind::Variable)
    {
        const PascalScope  & owner = declarations.scopes[(size_t) scope];

        first   = variable->offset;
        isExact = (variable->isParameter && !variable->isByReference) || variable->isResult;
        room    = isExact ? declarations.types.Get (variable->type).size : variable->isByReference ? size : owner.parameterSize + owner.dataSize + 1 - first;
    }
    else
    {
        const PascalType   & record = declarations.types.Get (FollowPath (generated, FindVariable (generated, label)->type, label.path));
        const PascalField  & field  = record.fields[(size_t) label.field];

        first = field.part.offset;
        room  = record.size - first;

        if (field.part.bitWidth > 0 && (!declarations.types.IsOrdinal (type) || declarations.types.Get (type).bits == 0 || declarations.types.Get (type).bits > field.part.bitWidth))
        {
            outError = std::format ("The field has {} {} in a word, and {} doesn't fit there.", field.part.bitWidth, (field.part.bitWidth == 1) ? "bit" : "bits", label.type);
            return false;
        }
    }

    if (size > room || (isExact && size != room))
    {
        outError = std::format ("{} is {} {}, and there {} {}.", label.type, size, (size == 1) ? "word" : "words", (room == 1) ? "is" : "are", room);
        return false;
    }

    //  The words of something with a label aren't free for another.
    for (const UserLabel & other : labels)
    {
        bool  isBeside = other.kind == label.kind && other.segment == label.segment && other.procedure == label.procedure && other.path == label.path && !other.IsSameTarget (label);
        int   at       = other.offset;

        if (!isBeside || (label.kind == UserLabel::Kind::Field && other.offset != label.offset))
        {
            continue;
        }

        if (label.kind == UserLabel::Kind::Field)
        {
            int  record = FollowPath (generated, FindVariable (generated, label)->type, label.path);

            at = generated.types.Get (record).fields[(size_t) other.field].part.offset;
        }

        if (at > first && at < first + size && label.kind != UserLabel::Kind::Procedure && !(label.kind == UserLabel::Kind::Variable && variable->isByReference))
        {
            outError = std::format ("{} is {} words, and {} is in one of them.", label.type, size, other.identifier.empty() ? "another type you entered" : other.identifier);
            return false;
        }
    }

    return true;
}





////////////////////////////////////////////////////////////////////////////////
//
//  PascalLabeler::TryCheck
//
////////////////////////////////////////////////////////////////////////////////

bool PascalLabeler::TryCheck (const PascalDeclarations & generated, std::span<const UserLabel> labels, const UserLabel & label, std::string & outError)
{
    std::vector<UserLabel>  others;
    PascalDeclarations      labeled = generated;



    std::ranges::copy_if (labels, std::back_inserter (others), [&label] (const UserLabel & other) { return !other.IsSameTarget (label); });

    if (!label.type.empty() && !CheckType (generated, others, label, outError))
    {
        return false;
    }

    Apply (others, labeled);

    //  The decompiler's identifiers come back when a label is removed.
    return label.identifier.empty() || (CheckIdentifier (labeled, label, outError) && CheckIdentifier (generated, label, outError));
}





////////////////////////////////////////////////////////////////////////////////
//
//  PascalLabeler::GetTargetText
//
////////////////////////////////////////////////////////////////////////////////

std::string PascalLabeler::GetTargetText (const PascalDeclarations & generated, const UserLabel & label)
{
    int                     scope    = generated.FindScope (label.segment, label.procedure);
    const PascalVariable  * variable = FindVariable (generated, label);
    const PascalScope     * in       = (scope >= 0) ? &generated.scopes[(size_t) scope] : nullptr;
    int                     record   = -1;



    if (in == nullptr || label.kind == UserLabel::Kind::Procedure || variable == nullptr)
    {
        return (in != nullptr) ? in->identifier : std::format ("{}.{}", label.segment, label.procedure);
    }

    if (label.kind == UserLabel::Kind::Variable)
    {
        return (in->parent < 0) ? variable->identifier : in->identifier + "." + variable->identifier;
    }

    record = FollowPath (generated, variable->type, label.path);

    return (record >= 0 && (size_t) label.field < generated.types.Get (record).fields.size()) ? generated.types.Get (record).fields[(size_t) label.field].identifier : variable->identifier;
}





////////////////////////////////////////////////////////////////////////////////
//
//  PascalLabeler::TryGetCurrent
//
////////////////////////////////////////////////////////////////////////////////

bool PascalLabeler::TryGetCurrent (const PascalDeclarations & generated, const PascalDeclarations & labeled, const UserLabel & label, std::string & outIdentifier, std::string & outType)
{
    int                       scope    = labeled.FindScope (label.segment, label.procedure);
    const PascalVariable    * variable = FindVariable (labeled, label);
    const PascalVariable    * first    = FindVariable (generated, label);
    int                       record   = -1;
    std::vector<PascalField>  fields;



    outType.clear();

    if (label.kind == UserLabel::Kind::Procedure && scope >= 0)
    {
        outIdentifier = labeled.scopes[(size_t) scope].identifier;
        return true;
    }

    if (label.kind == UserLabel::Kind::Variable && variable != nullptr)
    {
        outIdentifier = variable->identifier;
        outType       = labeled.types.GetText (variable->type);
        return true;
    }

    record = (label.kind == UserLabel::Kind::Field && first != nullptr) ? FollowPath (generated, first->type, label.path) : -1;
    fields = (record >= 0) ? generated.types.Get (record).fields : fields;

    if ((size_t) label.field >= fields.size())
    {
        return false;
    }

    for (const PascalField & field : labeled.types.Get (record).fields)
    {
        const PascalField  & wanted = fields[(size_t) label.field];

        if (field.part.offset == wanted.part.offset && field.part.bitOffset == wanted.part.bitOffset && field.variant == wanted.variant)
        {
            outIdentifier = field.identifier;
            outType       = labeled.types.GetText (field.part.type);
            return true;
        }
    }

    return false;
}
