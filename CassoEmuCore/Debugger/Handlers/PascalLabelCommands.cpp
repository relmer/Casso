#include "Pch.h"

#include "Debugger/Handlers/PascalLabelCommands.h"

#include "Debugger/AppleWinText.h"
#include "Debugger/DebugSession.h"
#include "Debugger/Pascal/PascalDebugger.h"
#include "Debugger/Pascal/PascalLabeler.h"





static constexpr std::string_view  s_kBlanks = " \t";





////////////////////////////////////////////////////////////////////////////////
//
//  PascalLabelCommands::TakeWord
//
//  The text up to a blank or one of `ends`, which are left in ioText.
//
////////////////////////////////////////////////////////////////////////////////

std::string PascalLabelCommands::TakeWord (std::string_view & ioText, std::string_view ends)
{
    size_t            start = (std::min) (ioText.find_first_not_of (s_kBlanks), ioText.size());
    size_t            end   = 0;
    std::string_view  word;



    ioText.remove_prefix (start);
    end  = (std::min) (ioText.find_first_of (std::string (s_kBlanks) + std::string (ends)), ioText.size());
    word = ioText.substr (0, end);
    ioText.remove_prefix (end);

    return std::string (word);
}





////////////////////////////////////////////////////////////////////////////////
//
//  PascalLabelCommands::Join
//
////////////////////////////////////////////////////////////////////////////////

std::string PascalLabelCommands::Join (const UserLabel & label)
{
    return label.identifier + ((label.identifier.empty() || label.type.empty()) ? "" : " : ") + label.type;
}





////////////////////////////////////////////////////////////////////////////////
//
//  PascalLabelCommands::GetTargetText
//
////////////////////////////////////////////////////////////////////////////////

std::string PascalLabelCommands::GetTargetText (DebugSession & session, const std::string & codeHash, const std::string & target, const UserLabel & label)
{
    std::shared_ptr<const PascalSource>  source = session.GetPascal().GetSources().FindDecompiled (codeHash);



    return (source != nullptr) ? PascalLabeler::GetTargetText (*source->generated, label) : target;
}





////////////////////////////////////////////////////////////////////////////////
//
//  PascalLabelCommands::List
//
////////////////////////////////////////////////////////////////////////////////

void PascalLabelCommands::List (DebugSession & session, Reply & reply)
{
    std::vector<std::string>  lines;



    for (const auto & [hash, labels] : session.GetPascal().GetLabels().GetAll())
    {
        std::shared_ptr<const PascalSource>  source = session.GetPascal().GetSources().FindDecompiled (hash);

        if (source == nullptr)
        {
            continue;
        }

        lines.push_back (source->path);

        for (const UserLabel & label : labels)
        {
            lines.push_back (std::format ("  {} = {}", PascalLabeler::GetTargetText (*source->generated, label), Join (label)));
        }
    }

    if (lines.empty())
    {
        lines.push_back ("There are no Pascal labels. PASCAL LABEL target identifier adds one.");
    }

    reply.data = MessageData { lines };
}





////////////////////////////////////////////////////////////////////////////////
//
//  PascalLabelCommands::Label
//
//  An identifier or a type that isn't there is the one the label has.
//
////////////////////////////////////////////////////////////////////////////////

void PascalLabelCommands::Label (DebugSession & session, const std::string & text, Reply & reply)
{
    std::string_view  rest       = text;
    std::string       word       = TakeWord (rest, "");
    std::string       target     = AppleWinText::ToUpper (TakeWord (rest, ""));
    std::string       identifier = AppleWinText::ToUpper (TakeWord (rest, ":"));
    size_t            colon      = rest.find_first_not_of (s_kBlanks);
    std::string       type;
    std::string       hash;
    std::string       error;
    UserLabel         label;



    if (target.empty())
    {
        List (session, reply);
        return;
    }

    if (colon != std::string_view::npos && rest[colon] == ':')
    {
        rest.remove_prefix (colon + 1);
        rest.remove_prefix ((std::min) (rest.find_first_not_of (s_kBlanks), rest.size()));
        type = AppleWinText::ToUpper (std::string (rest.substr (0, rest.find_last_not_of (s_kBlanks) + 1)));
        rest = {};
    }

    if ((identifier.empty() && type.empty()) || rest.find_first_not_of (s_kBlanks) != std::string_view::npos)
    {
        reply.SetError (CommandStatus::Error, "invalid arguments", "PASCAL LABEL takes a procedure, a variable, or a field, and then an identifier, and a type after a colon.");
        return;
    }

    if (!session.GetPascal().TryFindLabel (target, session.GetPascalFrame(), hash, label, error))
    {
        reply.SetError (CommandStatus::Error, "not found", error);
        return;
    }

    label.identifier = identifier.empty() ? label.identifier : identifier;
    label.type       = type.empty()       ? label.type       : type;

    if (!session.GetPascal().TryAddLabel (hash, label, error))
    {
        reply.SetError (CommandStatus::Error, "label not added", error);
        return;
    }

    session.OnStopConditionsChanged();
    reply.data = MessageData { { std::format ("{} is now {}.", GetTargetText (session, hash, target, label), Join (label)) } };
}





////////////////////////////////////////////////////////////////////////////////
//
//  PascalLabelCommands::Unlabel
//
////////////////////////////////////////////////////////////////////////////////

void PascalLabelCommands::Unlabel (DebugSession & session, const std::string & text, Reply & reply)
{
    std::string_view  rest   = text;
    std::string       word   = TakeWord (rest, "");
    std::string       target = AppleWinText::ToUpper (TakeWord (rest, ""));
    std::string       hash;
    std::string       error;
    UserLabel         label;



    if (target.empty())
    {
        reply.SetError (CommandStatus::Error, "invalid arguments", "PASCAL UNLABEL takes a procedure, a variable, or a field.");
        return;
    }

    if (!session.GetPascal().TryFindLabel (target, session.GetPascalFrame(), hash, label, error))
    {
        reply.SetError (CommandStatus::Error, "not found", error);
        return;
    }

    if (!session.GetPascal().RemoveLabel (hash, label))
    {
        reply.SetError (CommandStatus::Error, "no label", std::format ("{} has no label.", target));
        return;
    }

    session.OnStopConditionsChanged();
    reply.data = MessageData { { std::format ("Removed the label {} from {}.", Join (label), GetTargetText (session, hash, target, label)) } };
}
