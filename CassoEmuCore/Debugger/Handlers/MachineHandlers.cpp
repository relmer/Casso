#include "Pch.h"

#include "Debugger/Handlers/MachineHandlers.h"

#include "Core/TextEncoding.h"
#include "Debugger/Channel/HostAccessPolicy.h"
#include "Debugger/DebugSession.h"
#include "Debugger/IMachineControl.h"
#include "Debugger/Reverse/DivergenceGate.h"
#include "resource.h"





////////////////////////////////////////////////////////////////////////////////
//
//  MachineHandlers::TryExecute
//
////////////////////////////////////////////////////////////////////////////////

bool MachineHandlers::TryExecute (DebugSession & session, const DebugCommand & command, Reply & reply)
{
    switch (command.verb)
    {
    case DebugVerb::ResetMachine:   Reset      (session, command, reply); return true;
    case DebugVerb::PasteText:      Paste      (session, command, reply); return true;
    case DebugVerb::ShowScreen:     Screen     (session, command, reply); return true;
    case DebugVerb::SaveScreenshot: Screenshot (session, command, reply); return true;
    case DebugVerb::ExitCasso:      Exit       (session, command, reply); return true;
    default:                        return false;
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  MachineHandlers::GetControl
//
////////////////////////////////////////////////////////////////////////////////

IMachineControl * MachineHandlers::GetControl (DebugSession & session, const DebugCommand & command, Reply & reply)
{
    IMachineControl  * control = session.GetMachineControl();



    if (control == nullptr)
    {
        reply.SetError (CommandStatus::NotAvailable, "command not available",
                        std::format ("{} requires the emulator's machine.", command.sourceName));
    }

    return control;
}





////////////////////////////////////////////////////////////////////////////////
//
//  MachineHandlers::Reset
//
////////////////////////////////////////////////////////////////////////////////

void MachineHandlers::Reset (DebugSession & session, const DebugCommand & command, Reply & reply)
{
    std::string        kind    = command.text;
    IMachineControl  * control = nullptr;
    bool               isPower = false;



    std::ranges::transform (kind, kind.begin(), [] (char c) { return (char) std::toupper ((unsigned char) c); });

    if (!kind.empty() && kind != "SOFT" && kind != "POWER")
    {
        reply.SetError (CommandStatus::Error, "invalid arguments", "RESET takes SOFT or POWER.");
        return;
    }

    control = GetControl (session, command, reply);

    if (control == nullptr)
    {
        return;
    }

    isPower = kind == "POWER";

    if (TryMakeChangeReply (*control, isPower ? IDM_MACHINE_POWERCYCLE : IDM_MACHINE_RESET, isPower ? "Power cycling the machine." : "Resetting the machine.", reply))
    {
        control->Reset (isPower);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  MachineHandlers::TryMakeChangeReply
//
//  The change itself is posted to the CPU thread's queue, and the reply goes
//  out before it runs. The history is cut here, so the reply has the result.
//
////////////////////////////////////////////////////////////////////////////////

bool MachineHandlers::TryMakeChangeReply (IMachineControl & control, WORD id, const std::string & text, Reply & reply)
{
    HRESULT      hr      = S_OK;
    MessageData  message { { text } };



    if (control.IsBehindLive())
    {
        hr = control.DiscardHistory();
        CHRF (hr, reply.SetError (CommandStatus::Error, "history kept", TextEncoding::WideToNarrow (DivergenceGate::FormatNotCut (id))));

        message.lines.push_back (kpszHistoryDiscarded);
        message.isHistoryDiscarded = true;
    }

    reply.data = message;

Error:
    return SUCCEEDED (hr);
}





////////////////////////////////////////////////////////////////////////////////
//
//  MachineHandlers::Paste
//
////////////////////////////////////////////////////////////////////////////////

void MachineHandlers::Paste (DebugSession & session, const DebugCommand & command, Reply & reply)
{
    std::wstring       text;
    IMachineControl  * control = nullptr;



    //  With no text, what the guest hasn't read of the text pasted before.
    if (command.text.find_first_not_of (" \t") == std::string::npos)
    {
        control = GetControl (session, command, reply);

        if (control != nullptr)
        {
            reply.data = MessageData { { std::format ("{} characters left to type.", control->GetPasteRemaining()) } };
        }

        return;
    }

    if (!TryUnescape (command.text, text))
    {
        reply.SetError (CommandStatus::Error, "invalid arguments", "PASTE takes \\n, \\r, \\t, \\\" and \\\\ as escapes.");
        return;
    }

    if (text.empty())
    {
        reply.SetError (CommandStatus::Error, "invalid arguments", "PASTE requires the text to type.");
        return;
    }

    control = GetControl (session, command, reply);

    if (control == nullptr)
    {
        return;
    }

    control->PasteText (text);
    reply.data = MessageData { { std::format ("Typing {} characters.", text.size()) } };
}





////////////////////////////////////////////////////////////////////////////////
//
//  MachineHandlers::TryUnescape
//
////////////////////////////////////////////////////////////////////////////////

bool MachineHandlers::TryUnescape (const std::string & text, std::wstring & outText)
{
    std::string  body     = text;
    bool         isQuoted = body.size() >= 2 && body.front() == '"' && body.back() == '"';



    outText.clear();

    if (isQuoted)
    {
        body = body.substr (1, body.size() - 2);
    }

    for (size_t i = 0; i < body.size(); i++)
    {
        if (body[i] != '\\')
        {
            outText.push_back ((wchar_t) (unsigned char) body[i]);
            continue;
        }

        if (++i >= body.size())
        {
            return false;
        }

        switch (body[i])
        {
        case 'n':
        case 'r':  outText.push_back (L'\r'); break;
        case 't':  outText.push_back (L'\t'); break;
        case '"':  outText.push_back (L'"');  break;
        case '\\': outText.push_back (L'\\'); break;
        default:   return false;
        }
    }

    return true;
}





////////////////////////////////////////////////////////////////////////////////
//
//  MachineHandlers::Screen
//
////////////////////////////////////////////////////////////////////////////////

void MachineHandlers::Screen (DebugSession & session, const DebugCommand & command, Reply & reply)
{
    IMachineControl  * control = GetControl (session, command, reply);
    TextScreenData     screen;



    if (control == nullptr)
    {
        return;
    }

    if (!control->GetScreenText (screen.columns, screen.rows))
    {
        reply.SetError (CommandStatus::NotAvailable, "command not available", "The machine has no text screen to read.");
        return;
    }

    reply.data = std::move (screen);
}





////////////////////////////////////////////////////////////////////////////////
//
//  MachineHandlers::Screenshot
//
////////////////////////////////////////////////////////////////////////////////

void MachineHandlers::Screenshot (DebugSession & session, const DebugCommand & command, Reply & reply)
{
    IMachineControl  * control = GetControl (session, command, reply);
    std::string        name    = command.text;
    SYSTEMTIME         now     = {};
    ScreenshotData     shot;
    std::wstring       path;
    HRESULT            hr      = S_OK;



    if (control == nullptr)
    {
        return;
    }

    if (name.size() >= 2 && name.front() == '"' && name.back() == '"')
    {
        name = name.substr (1, name.size() - 2);
    }

    if (name.empty())
    {
        GetLocalTime (&now);
        name = GetDefaultScreenshotName (now);
    }

    path = session.GetHostFiles().ResolvePath (name);

    if (!session.GetHostFiles().CheckHostAccess (path, HostAccess::Write, reply))
    {
        return;
    }

    hr = control->SaveScreenshot (path, shot.width, shot.height);

    if (FAILED (hr))
    {
        reply.SetError (CommandStatus::Error, "screenshot failed", std::format ("The screenshot could not be saved to {} (0x{:08X}).", TextEncoding::WideToNarrow (path), (uint32_t) hr));
        return;
    }

    shot.path  = TextEncoding::WideToNarrow (path);
    reply.files.push_back (shot.path);
    reply.data = std::move (shot);
}





////////////////////////////////////////////////////////////////////////////////
//
//  MachineHandlers::GetDefaultScreenshotName
//
////////////////////////////////////////////////////////////////////////////////

std::string MachineHandlers::GetDefaultScreenshotName (const SYSTEMTIME & when)
{
    return std::format ("casso-screenshot-{:04}{:02}{:02}-{:02}{:02}{:02}-{:03}.png",
                        when.wYear, when.wMonth, when.wDay, when.wHour, when.wMinute, when.wSecond, when.wMilliseconds);
}





////////////////////////////////////////////////////////////////////////////////
//
//  MachineHandlers::Exit
//
////////////////////////////////////////////////////////////////////////////////

void MachineHandlers::Exit (DebugSession & session, const DebugCommand & command, Reply & reply)
{
    ExitRequest       request;
    ExitOutcome       outcome;
    MessageData       message { { "Closing Casso." } };
    IMachineControl * control = nullptr;



    if (!TryParseExit (command.text, request))
    {
        reply.SetError (CommandStatus::Error, "invalid arguments", "EXIT takes KEEP, REPLACE, or ASK, and COPY, DISCARD, or FAIL.");
        return;
    }

    //  Nobody may be at the window for a client of the debug channel, so a
    //  dialog about a disk that can't be saved must not open.
    if (!request.unsavedDisks.has_value() && session.GetHostFiles().GetHostAccessGuard() != nullptr)
    {
        request.unsavedDisks = UnsavedDisksChoice::Copy;
    }

    control = GetControl (session, command, reply);

    if (control == nullptr)
    {
        return;
    }

    outcome = control->Exit (request);

    if (!outcome.IsClosing())
    {
        reply.SetError (CommandStatus::Error, "not closed", outcome.problem);
        return;
    }

    message.lines.insert (message.lines.end(), outcome.lines.begin(), outcome.lines.end());
    reply.data = message;
}





////////////////////////////////////////////////////////////////////////////////
//
//  MachineHandlers::TryParseExit
//
//  The two choices are in either order, in any case, and each can be omitted.
//
////////////////////////////////////////////////////////////////////////////////

bool MachineHandlers::TryParseExit (const std::string & text, ExitRequest & request)
{
    static constexpr std::pair<const char *, SavedStateChoice>    kStates[] = { { "KEEP", SavedStateChoice::Keep },   { "REPLACE", SavedStateChoice::Replace },     { "ASK",  SavedStateChoice::Ask    } };
    static constexpr std::pair<const char *, UnsavedDisksChoice>  kDisks[]  = { { "COPY", UnsavedDisksChoice::Copy }, { "DISCARD", UnsavedDisksChoice::Discard }, { "FAIL", UnsavedDisksChoice::Fail } };
    std::istringstream                                            words (text);
    std::string                                                   word;
    bool                                                          isValid = true;



    while (isValid && words >> word)
    {
        std::ranges::transform (word, word.begin(), [] (char c) { return (char) std::toupper ((unsigned char) c); });

        auto  state = std::ranges::find_if (kStates, [&word] (const auto & entry) { return word == entry.first; });
        auto  disks = std::ranges::find_if (kDisks,  [&word] (const auto & entry) { return word == entry.first; });

        if (state != std::end (kStates) && !request.savedState.has_value())
        {
            request.savedState = state->second;
        }
        else if (disks != std::end (kDisks) && !request.unsavedDisks.has_value())
        {
            request.unsavedDisks = disks->second;
        }
        else
        {
            isValid = false;
        }
    }

    return isValid;
}
