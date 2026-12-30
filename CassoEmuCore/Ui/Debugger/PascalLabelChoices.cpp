#include "Pch.h"

#include "Ui/Debugger/PascalLabelChoices.h"

#include "Core/TextEncoding.h"
#include "Debugger/Pascal/PascalLabeler.h"
#include "Debugger/Pascal/PascalSources.h"





////////////////////////////////////////////////////////////////////////////////
//
//  PascalLabelChoices::GetLine
//
////////////////////////////////////////////////////////////////////////////////

std::string PascalLabelChoices::GetLine (const PascalSource & source, int line)
{
    std::istringstream  rows (source.text);
    std::string         row;



    for (int at = 0; at < line; at++)
    {
        if (!std::getline (rows, row))
        {
            return std::string();
        }
    }

    return row;
}





////////////////////////////////////////////////////////////////////////////////
//
//  PascalLabelChoices::IsListed
//
////////////////////////////////////////////////////////////////////////////////

bool PascalLabelChoices::IsListed (const DebuggerViewSnapshot & snapshot, const PascalPosition & position)
{
    return std::ranges::any_of (*snapshot.source->pascalSources, [&position] (const std::shared_ptr<const PascalSource> & source)
    {
        return !source->IsDecompiled() && !source->FindProcedure (position).empty();
    });
}





////////////////////////////////////////////////////////////////////////////////
//
//  PascalLabelChoices::FindSource
//
////////////////////////////////////////////////////////////////////////////////

std::shared_ptr<const PascalSource> PascalLabelChoices::FindSource (const DebuggerViewSnapshot & snapshot, const PascalPosition & position)
{
    if (!snapshot.source.has_value() || snapshot.source->pascalSources == nullptr || IsListed (snapshot, position))
    {
        return nullptr;
    }

    for (const std::shared_ptr<const PascalSource> & source : *snapshot.source->pascalSources)
    {
        if (source->IsDecompiled() && source->FindScope (position) >= 0)
        {
            return source;
        }
    }

    return nullptr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  PascalLabelChoices::Add
//
//  `key` is a variable with what is after it, as `L3` or `G5^.R1F0`, or an identifier
//  alone.
//
////////////////////////////////////////////////////////////////////////////////

void PascalLabelChoices::Add (int scope, const std::string & key)
{
    const PascalDeclarations                & labeled  = *m_source->declarations;
    size_t                                    end      = key.find_first_of (".^[");
    std::optional<PascalDeclarations::Found>  variable = labeled.FindVariable (scope, key.substr (0, end));
    std::string                               target   = key;
    std::string                               error;
    UserLabel                                 label;



    if (!PascalLabeler::TryFind (*m_source->generated, labeled, scope, key, label, error))
    {
        return;
    }

    //  With the procedure that declares it, the variable is the same one wherever
    //  the program is.
    if (label.kind == UserLabel::Kind::Procedure)
    {
        target = std::format ("{}.{}", label.segment, label.procedure);
    }
    else if (variable.has_value())
    {
        target = variable->scope->identifier + "." + key;
    }

    for (size_t open = target.find ('['); open != std::string::npos; open = target.find ('[', open + 1))
    {
        target.erase (open + 1, target.find (']', open) - open - 1);
    }

    Add (label, m_source->path + "/" + target);
}





////////////////////////////////////////////////////////////////////////////////
//
//  PascalLabelChoices::Add
//
////////////////////////////////////////////////////////////////////////////////

void PascalLabelChoices::Add (const UserLabel & label, const std::string & target)
{
    PascalLabelChoice  choice;
    bool               isKnown = std::ranges::any_of (m_choices, [&label] (const PascalLabelChoice & each) { return each.label.IsSameTarget (label); });



    if (isKnown || !PascalLabeler::TryGetCurrent (*m_source->generated, *m_source->declarations, label, choice.identifier, choice.type))
    {
        return;
    }

    choice.label    = label;
    choice.target   = target;
    choice.hasLabel = std::ranges::any_of (m_source->labels, [&label] (const UserLabel & each) { return each.IsSameTarget (label); });
    m_choices.push_back (std::move (choice));
}





////////////////////////////////////////////////////////////////////////////////
//
//  PascalLabelChoices::AddProcedure
//
////////////////////////////////////////////////////////////////////////////////

void PascalLabelChoices::AddProcedure (int scope)
{
    const PascalScope  & of = m_source->declarations->scopes[(size_t) scope];



    Add (scope, std::format ("{}.{}", of.segment, of.procedure));
}





////////////////////////////////////////////////////////////////////////////////
//
//  PascalLabelChoices::FindInLine
//
////////////////////////////////////////////////////////////////////////////////

PascalLabelChoices PascalLabelChoices::FindInLine (const DebuggerViewSnapshot & snapshot, int file, int line, int column)
{
    PascalLabelChoices        choices;
    PascalTokenizer           tokenizer;
    std::vector<PascalToken>  tokens;
    std::string               text;
    int                       scope = -1;



    if (!snapshot.source.has_value() || snapshot.source->pascalSources == nullptr)
    {
        return choices;
    }

    for (const std::shared_ptr<const PascalSource> & source : *snapshot.source->pascalSources)
    {
        choices.m_source = (source->IsDecompiled() && DebuggerViewSnapshot::SourceState::kFirstPascalFileId + source->id == file) ? source : choices.m_source;
    }

    if (choices.m_source == nullptr)
    {
        return choices;
    }

    text  = GetLine (*choices.m_source, line);
    scope = choices.m_source->FindScopeAt (line);
    tokenizer.Tokenize (text, tokens);

    for (const PascalToken & token : tokens)
    {
        size_t  before = choices.m_choices.size();

        if (token.kind != PascalToken::Kind::Identifier)
        {
            continue;
        }

        choices.Add (scope, PascalTokenizer::GetVariableAt (text, token.column));

        if (column >= (int) token.column && column <= (int) (token.column + token.text.size()) && choices.m_choices.size() > before)
        {
            choices.m_selected = before;
        }
    }

    if (scope >= 0)
    {
        choices.AddProcedure (scope);
    }

    return choices;
}





////////////////////////////////////////////////////////////////////////////////
//
//  PascalLabelChoices::FindProcedure
//
////////////////////////////////////////////////////////////////////////////////

PascalLabelChoices PascalLabelChoices::FindProcedure (const DebuggerViewSnapshot & snapshot, const PascalPosition & position)
{
    PascalLabelChoices  choices;



    choices.m_source = FindSource (snapshot, position);

    if (choices.m_source != nullptr)
    {
        choices.AddProcedure (choices.m_source->FindScope (position));
    }

    return choices;
}





////////////////////////////////////////////////////////////////////////////////
//
//  PascalLabelChoices::FindVariable
//
//  A row of the Locals pane, in the selected frame.
//
////////////////////////////////////////////////////////////////////////////////

PascalLabelChoices PascalLabelChoices::FindVariable (const DebuggerViewSnapshot & snapshot, const std::string & path)
{
    PascalLabelChoices  choices;
    PascalPosition      position;



    if (snapshot.pascalView == nullptr || snapshot.pascalFrame >= snapshot.pascalView->frames.size())
    {
        return choices;
    }

    position         = snapshot.pascalView->frames[snapshot.pascalFrame].position;
    choices.m_source = FindSource (snapshot, position);

    if (choices.m_source != nullptr && !path.empty())
    {
        choices.Add (choices.m_source->FindScope (position), PascalTokenizer::GetKey (path));
    }

    return choices;
}





////////////////////////////////////////////////////////////////////////////////
//
//  PascalLabelChoices::GetText
//
////////////////////////////////////////////////////////////////////////////////

std::wstring PascalLabelChoices::GetText (const PascalLabelChoice & choice)
{
    static constexpr const char  * kKinds[] = { "Procedure", "Variable", "Field" };



    static_assert (std::size (kKinds) == (size_t) UserLabel::Kind::Count_);



    return TextEncoding::NarrowToWide (std::format ("{} {}", kKinds[(size_t) choice.label.kind], choice.identifier));
}





////////////////////////////////////////////////////////////////////////////////
//
//  PascalLabelChoices::GetDecompiled
//
//  The identifier or the type the decompiler made for a choice.
//
////////////////////////////////////////////////////////////////////////////////

std::string PascalLabelChoices::GetDecompiled (const PascalLabelChoice & choice, bool isType) const
{
    std::string  identifier;
    std::string  type;
    bool         isFound = PascalLabeler::TryGetCurrent (*m_source->generated, *m_source->generated, choice.label, identifier, type);



    return !isFound ? std::string() : isType ? type : identifier;
}





////////////////////////////////////////////////////////////////////////////////
//
//  PascalLabelChoices::Make
//
//  Text that is the decompiler's, or empty, is not part of the label.
//
////////////////////////////////////////////////////////////////////////////////

UserLabel PascalLabelChoices::Make (size_t choice, const std::string & identifier, const std::string & type) const
{
    const PascalLabelChoice  & of    = m_choices[choice];
    UserLabel                  label = of.label;



    auto  clean = [] (const std::string & text)
    {
        size_t       first = text.find_first_not_of (" \t");
        size_t       last  = text.find_last_not_of (" \t");
        std::string  upper = (first != std::string::npos) ? text.substr (first, last - first + 1) : std::string();



        std::ranges::transform (upper, upper.begin(), [] (unsigned char ch) { return (char) std::toupper (ch); });
        return upper;
    };



    label.identifier = clean (identifier);
    label.type       = clean (type);
    label.identifier = (label.identifier == GetDecompiled (of, false)) ? std::string() : label.identifier;
    label.type       = (label.type == GetDecompiled (of, true) || label.kind == UserLabel::Kind::Procedure) ? std::string() : label.type;

    return label;
}





////////////////////////////////////////////////////////////////////////////////
//
//  PascalLabelChoices::TryCheck
//
////////////////////////////////////////////////////////////////////////////////

bool PascalLabelChoices::TryCheck (size_t choice, const std::string & identifier, const std::string & type, std::string & outError) const
{
    UserLabel  label = Make (choice, identifier, type);



    return (label.identifier.empty() && label.type.empty()) || PascalLabeler::TryCheck (*m_source->generated, m_source->labels, label, outError);
}





////////////////////////////////////////////////////////////////////////////////
//
//  PascalLabelChoices::GetCommands
//
//  A part that isn't in the command is as it was, so a label is removed first when a
//  part of it goes away.
//
////////////////////////////////////////////////////////////////////////////////

std::vector<std::string> PascalLabelChoices::GetCommands (size_t choice, const std::string & identifier, const std::string & type) const
{
    const PascalLabelChoice   & of    = m_choices[choice];
    UserLabel                   label = Make (choice, identifier, type);
    UserLabel                   old   = of.label;
    std::vector<std::string>    commands;
    auto                        found = std::ranges::find_if (m_source->labels, [&label] (const UserLabel & each) { return each.IsSameTarget (label); });



    old = (found != m_source->labels.end()) ? *found : old;

    if (label == old)
    {
        return commands;
    }

    if ((label.identifier.empty() && !old.identifier.empty()) || (label.type.empty() && !old.type.empty()))
    {
        commands = GetRemoval (choice);
    }

    if (!label.identifier.empty() || !label.type.empty())
    {
        //  After its label is removed, a target is the decompiler's identifier.
        commands.push_back (std::format ("LABEL {}{}{}{}{}", commands.empty() ? of.target : GetDecompiledTarget (of), label.identifier.empty() ? "" : " ", label.identifier,
                                         label.type.empty() ? "" : " : ", label.type));
    }

    return commands;
}





////////////////////////////////////////////////////////////////////////////////
//
//  PascalLabelChoices::GetRemoval
//
////////////////////////////////////////////////////////////////////////////////

std::vector<std::string> PascalLabelChoices::GetRemoval (size_t choice) const
{
    return { "UNLABEL " + m_choices[choice].target };
}





////////////////////////////////////////////////////////////////////////////////
//
//  PascalLabelChoices::GetDecompiledTarget
//
////////////////////////////////////////////////////////////////////////////////

std::string PascalLabelChoices::GetDecompiledTarget (const PascalLabelChoice & choice) const
{
    size_t  end = choice.target.find_last_of ("/.");



    return (choice.label.kind == UserLabel::Kind::Procedure) ? choice.target : choice.target.substr (0, end + 1) + GetDecompiled (choice, false);
}
