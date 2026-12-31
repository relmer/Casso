#include "Pch.h"

#include "Debugger/Handlers/ConfigHandlers.h"

#include "Version.h"
#include "Config/IFileSystem.h"
#include "Core/TextEncoding.h"
#include "Debugger/AppleWinCommandTable.h"
#include "Debugger/Channel/HostAccessPolicy.h"
#include "Debugger/AppleWinArgumentForms.h"
#include "Debugger/CommandModeHelp.h"
#include "Debugger/CommandModeNames.h"
#include "Debugger/DebugExpressionEvaluator.h"
#include "Debugger/DebugSession.h"
#include "Debugger/DiagnosticsSnapshot.h"
#include "Debugger/IDiagnosticsProvider.h"
#include "Debugger/IMachineControl.h"
#include "resource.h"
#include "Debugger/ITapeControl.h"
#include "Debugger/Handlers/BreakpointHandlers.h"
#include "Debugger/Handlers/BrkHandlers.h"
#include "Debugger/Handlers/MachineHandlers.h"
#include "Debugger/Handlers/WatchHandlers.h"
#include "Debugger/WinDbgParser.h"
#include "Devices/Tape/ITapeAudioDecoder.h"
#include "Devices/Tape/TapeDeck.h"
#include "Devices/Tape/TapeImageLoader.h"
#include "Machines/Apple2/Common/CassetteDiagnostics.h"





////////////////////////////////////////////////////////////////////////////////
//
//  ConfigHandlers::TryExecute
//
////////////////////////////////////////////////////////////////////////////////

bool ConfigHandlers::TryExecute (DebugSession & session, const DebugCommand & command, Reply & reply)
{
    switch (command.verb)
    {
    case DebugVerb::PrintDirectory:       PrintDirectory  (session, reply);          return true;
    case DebugVerb::ChangeDirectory:      ChangeDirectory (session, command, reply); return true;
    case DebugVerb::RunScript:            RunFile         (session, command.text, std::nullopt, reply);        return true;
    case DebugVerb::LoadConfig:           RunFile         (session, command.text, CommandMode::AppleWin, reply); return true;
    case DebugVerb::LoadBreakpoints:      RunFile         (session, command.text, CommandMode::AppleWin, reply); return true;
    case DebugVerb::RunStartup:           RunFile         (session, kStartupScript, std::nullopt, reply);      return true;
    case DebugVerb::SaveConfig:           SaveAll         (session, command, reply); return true;
    case DebugVerb::DiskCommand:          Disk            (session, command, reply); return true;
    case DebugVerb::TapeCommand:          Tape            (session, command, reply); return true;
    case DebugVerb::Log:                  Log             (session, command, reply); return true;
    case DebugVerb::Echo:                 Echo            (command, reply);          return true;
    case DebugVerb::Print:                Print           (session, command, reply); return true;
    case DebugVerb::PrintFormatted:       PrintFormatted  (session, command, reply); return true;
    case DebugVerb::Calculate:            reply.data = CalcData { command.a1 };      return true;
    case DebugVerb::Help:                 Help            (session, command, reply); return true;
    case DebugVerb::ShowVersion:          reply.data = MessageData { { "Casso " VERSION_STRING } }; return true;
    case DebugVerb::ShowOutputFormat:
    case DebugVerb::SetOutputFormat:      Output          (session, command, reply); return true;

    case DebugVerb::ShowMessageOfTheDay:  MessageOfTheDay (session, reply);          return true;

    //  The window runs PANEL LIST, OPEN and CLOSE itself, so one handled
    //  here came from batch or the pipe. Listing and printing a panel work
    //  without the window; opening and closing one don't.
    case DebugVerb::ListPanels:           ListPanels      (session, reply);          return true;
    case DebugVerb::ShowPanel:            ShowPanel       (session, command, reply); return true;

    case DebugVerb::OpenPanel:
    case DebugVerb::ClosePanel:
        reply.SetError (CommandStatus::NotAvailable, "command not available", "PANEL is available only in the debugger window.");
        return true;

    default:
        return false;
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  ConfigHandlers::RunScript
//
//  Each line's text is rendered as it runs and kept in order; the first line
//  that fails sets the script's status, and the lines after it run too.
//  After a line that starts a run that goes on, as G does in the window,
//  or a move through history, as LIVE and SEEK make, the rest of the script
//  waits in the session, for the host to run once the machine stops or the
//  move lands.
//
////////////////////////////////////////////////////////////////////////////////

void ConfigHandlers::RunScript (DebugSession & session, const std::string & content, std::optional<CommandMode> mode, Reply & result)
{
    size_t       start      = 0;
    CommandMode  lineMode   = mode.value_or (session.GetLineMode());
    CommandMode  modeBefore = lineMode;



    result.isFormatted = true;

    while (start <= content.size())
    {
        size_t       end  = content.find ('\n', start);
        std::string  line = content.substr (start, end == std::string::npos ? std::string::npos : end - start);
        size_t       firstNonBlank = line.find_first_not_of (" \t\r");
        bool         isBlank       = firstNonBlank == std::string::npos;



        if (!line.empty() && line.back() == '\r')
        {
            line.pop_back();
        }

        if (end == std::string::npos && line.empty())
        {
            break;
        }

        //  A blank line only ends the line assembler, as in batch.
        if ((!isBlank || session.GetInterpreter().IsAssembling()) && (isBlank || line[firstNonBlank] != ';'))
        {
            modeBefore = session.GetMode();
            RunScriptLine (session, line, lineMode, result);

            //  A MODE line in a RUN or STARTUP script changes the mode of the
            //  lines after it; LOAD's lines stay AppleWin lines.
            if (!mode.has_value() && session.GetMode() != modeBefore)
            {
                lineMode = session.GetMode();
            }

            if (session.IsScriptHeld() && end != std::string::npos &&
                content.find_first_not_of (" \t\r\n", end + 1) != std::string::npos)
            {
                session.SetPendingScript ({ content.substr (end + 1), mode.has_value() ? mode : std::optional<CommandMode> (lineMode) });
                result.data = MessageData { result.text };
                return;
            }
        }

        if (end == std::string::npos)
        {
            break;
        }

        start = end + 1;
    }

    //  An A block the script leaves open ends with it, as a blank line
    //  would end it, so the next line typed is a command again.
    if (session.GetInterpreter().IsAssembling())
    {
        RunScriptLine (session, "", lineMode, result);
    }

    result.data = MessageData { result.text };
}





////////////////////////////////////////////////////////////////////////////////
//
//  ConfigHandlers::RunScriptLine
//
//  One script line, in the given mode or the session's. The first line that
//  fails gives the script its status.
//
////////////////////////////////////////////////////////////////////////////////

void ConfigHandlers::RunScriptLine (DebugSession & session, const std::string & line, std::optional<CommandMode> mode, Reply & result)
{
    CommandMode  lineMode = mode.value_or (session.GetMode());
    Reply        reply;



    if (session.GetScriptLineRunner())
    {
        reply = session.GetScriptLineRunner() (line, lineMode);
    }
    else
    {
        reply = session.ExecuteLine (line, lineMode);
        session.FormatReply (reply);
    }

    result.text.insert (result.text.end(), reply.text.begin(), reply.text.end());
    result.files.insert (result.files.end(), reply.files.begin(), reply.files.end());

    if (result.status == CommandStatus::Ok)
    {
        result.status = reply.status;
        result.error  = reply.error;
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  ConfigHandlers::PrintDirectory
//
//  The directory a relative path is opened from: the one CD set or, with
//  none, the process's, as DebugSession::ResolvePath takes it.
//
////////////////////////////////////////////////////////////////////////////////

void ConfigHandlers::PrintDirectory (DebugSession & session, Reply & reply)
{
    std::wstring     directory = session.GetHostFiles().GetCurrentDirectory();
    std::error_code  code;



    if (directory.empty())
    {
        directory = std::filesystem::current_path (code).wstring();
    }

    reply.data = MessageData { { TextEncoding::WideToNarrow (directory) } };
}





////////////////////////////////////////////////////////////////////////////////
//
//  ConfigHandlers::ChangeDirectory
//
//  A relative path is taken from the current directory; . and .. are
//  resolved, so the directory prints as a plain path.
//
////////////////////////////////////////////////////////////////////////////////

void ConfigHandlers::ChangeDirectory (DebugSession & session, const DebugCommand & command, Reply & reply)
{
    std::wstring  directory = session.GetHostFiles().ResolvePath (command.text);



    //  A quoted empty name resolves to nothing, as no name does.
    if (directory.empty())
    {
        reply.SetError (CommandStatus::Error, "invalid arguments", "CD takes a directory.");
        return;
    }

    directory = std::filesystem::path (directory).lexically_normal().wstring();

    if (directory.size() > 3 && directory.ends_with (L'\\'))
    {
        directory.pop_back();
    }

    if (!session.GetHostFiles().CheckHostAccess (directory, HostAccess::Read, reply))
    {
        return;
    }

    session.GetHostFiles().SetCurrentDirectory (directory);
    PrintDirectory (session, reply);
}





////////////////////////////////////////////////////////////////////////////////
//
//  ConfigHandlers::HasTextAfterQuotedName
//
//  Whether a name that starts with a quote has text after its closing quote,
//  as "file" 3A00 does.
//
////////////////////////////////////////////////////////////////////////////////

bool ConfigHandlers::HasTextAfterQuotedName (const std::string & name)
{
    size_t  first = name.find_first_not_of (" \t");
    size_t  close = std::string::npos;



    if (first == std::string::npos || (name[first] != '"' && name[first] != '\''))
    {
        return false;
    }

    close = name.find (name[first], first + 1);

    return close != std::string::npos && name.find_first_not_of (" \t\r\n", close + 1) != std::string::npos;
}





////////////////////////////////////////////////////////////////////////////////
//
//  ConfigHandlers::RemoveUnavailable
//
//  A saved script without the breaks this machine's CPU can't have. LOAD and
//  BPLOAD skip those lines; a script RUN runs has them, and they fail.
//
////////////////////////////////////////////////////////////////////////////////

std::string ConfigHandlers::RemoveUnavailable (const DebugSession & session, const std::string & content)
{
    std::istringstream  in (content);
    std::string         line;
    std::string         rest;



    while (std::getline (in, line))
    {
        if (!BrkHandlers::IsUnavailable (session, line))
        {
            rest += line + "\n";
        }
    }

    return rest;
}





////////////////////////////////////////////////////////////////////////////////
//
//  ConfigHandlers::RunFile
//
//  LOAD runs its lines as AppleWin lines, which is what SAVE writes; RUN
//  and STARTUP run theirs in the mode of the line that ran them. The reply
//  carries the first failing line's status.
//
////////////////////////////////////////////////////////////////////////////////

void ConfigHandlers::RunFile (DebugSession & session, const std::string & name, std::optional<CommandMode> mode, Reply & reply)
{
    IFileSystem  * files = session.GetHostFiles().GetFileSystem();
    std::string    content;
    HRESULT        hr    = S_OK;
    auto           outer = std::optional<DebugProcessor>();



    if (name.empty())
    {
        reply.SetError (CommandStatus::Error, "invalid arguments", "Type the name of the script file to run.");
        return;
    }

    if (HasTextAfterQuotedName (name))
    {
        reply.SetError (CommandStatus::Error, "invalid arguments",
                        "LOAD and RUN run a script and take only its name. BLOAD \"file\" addr reads a file into memory.");
        return;
    }

    if (files == nullptr)
    {
        reply.SetError (CommandStatus::Error, "no file access", "This session cannot read or write host files.");
        return;
    }

    session.GetHostFiles().NoteScriptRun (session.GetHostFiles().ResolvePath (name));

    hr = files->ReadAllText (session.GetHostFiles().ResolvePath (name), content);

    if (FAILED (hr))
    {
        reply.SetError (CommandStatus::Error, "file not found", std::format ("{} could not be read.", session.GetHostFiles().GetFullPath (name)));
        return;
    }

    if (s_scriptDepth >= kMaxScriptDepth)
    {
        reply.SetError (CommandStatus::Error, "scripts nested too deeply", std::format ("{} is nested more than {} scripts deep.", name, kMaxScriptDepth));
        return;
    }

    if (content.starts_with ("\xEF\xBB\xBF"))
    {
        content.erase (0, 3);
    }

    //  A saved line with no processor's prefix is the 6502's.
    if (mode.has_value())
    {
        content = RemoveUnavailable (session, content);
        outer   = session.SetScriptProcessor (DebugProcessor::M6502);
    }

    s_scriptDepth++;
    RunScript (session, content, mode, reply);
    s_scriptDepth--;

    if (mode.has_value())
    {
        session.SetScriptProcessor (outer);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  ConfigHandlers::SaveAll
//
//  The four scripts, breakpoints first, as one file LOAD replays.
//
////////////////////////////////////////////////////////////////////////////////

void ConfigHandlers::SaveAll (DebugSession & session, const DebugCommand & command, Reply & reply)
{
    IFileSystem  * files  = session.GetHostFiles().GetFileSystem();
    std::string    script;
    HRESULT        hr     = S_OK;



    if (command.text.empty())
    {
        reply.SetError (CommandStatus::Error, "invalid arguments", "SAVE takes a file name.");
        return;
    }

    if (files == nullptr)
    {
        reply.SetError (CommandStatus::Error, "no file access", "This session cannot read or write host files.");
        return;
    }

    script  = BreakpointHandlers::MakeScript (session);
    script += WatchHandlers::MakeScript (session, WatchListKind::Watch);
    script += WatchHandlers::MakeScript (session, WatchListKind::ZeroPage);
    script += WatchHandlers::MakeScript (session, WatchListKind::Bookmark);

    hr = files->WriteAllText (session.GetHostFiles().ResolvePath (command.text), script);

    if (FAILED (hr))
    {
        reply.SetError (CommandStatus::Error, "file not written", std::format ("{} could not be written.", session.GetHostFiles().GetFullPath (command.text)));
        return;
    }

    reply.data = MessageData { { std::format ("Saved the breakpoints, watches, zero-page pointers, and bookmarks{}.", session.GetHostFiles().GetPathEcho (command.text, "to", reply)) } };
}





////////////////////////////////////////////////////////////////////////////////
//
//  ConfigHandlers::Disk
//
//  DISK and DISK INFO list the drives; DISK SLOT reports the slot. EJECT,
//  INSERT and PROTECT change the machine and need the emulator's disk
//  manager, which this session does not have.
//
////////////////////////////////////////////////////////////////////////////////

void ConfigHandlers::Disk (DebugSession & session, const DebugCommand & command, Reply & reply)
{
    std::istringstream  stream (ToUpper (command.text));
    std::string         verb;
    DebugMachineInfo    info = session.GetTarget().GetMachineInfo();
    MessageData         message;
    bool                hasDiskPort = info.machineId.starts_with ("Apple3");      // its drives are on its disk port, not on a card in a slot



    stream >> verb;

    if ((verb.empty() || verb == "INFO") && info.disks.empty())
    {
        reply.data = MessageData { { "No disk drives." } };
    }
    else if (verb == "SLOT" && (info.disks.empty() || hasDiskPort))
    {
        reply.data = MessageData { { "No Disk II card." } };
    }
    else if (verb.empty() || verb == "INFO")
    {
        for (size_t drive = 0; drive < info.disks.size(); ++drive)
        {
            std::string  disk = info.disks[drive].empty() ? "empty" : info.disks[drive];

            message.lines.push_back (hasDiskPort ? std::format ("Drive {}: {}", drive + 1, disk)
                                                 : std::format ("Slot {}, drive {}: {}", kDiskSlot, drive + 1, disk));
        }

        for (const DebugSecondCardDisk & disk : info.secondCardDisks)
        {
            message.lines.push_back (std::format ("Slot {}, drive {}: {}", disk.slot, disk.drive + 1, disk.path.empty() ? "empty" : disk.path));
        }

        reply.data = message;
    }
    else if (verb == "SLOT")
    {
        reply.data = MessageData { { std::format ("Disk slot: {}", kDiskSlot) } };
    }
    else if (verb == "EJECT" || verb == "INSERT")
    {
        InsertOrEject (session, command, verb == "INSERT", reply);
    }
    else if (verb == "PROTECT")
    {
        reply.SetError (CommandStatus::NotAvailable, "command not available",
                        std::format ("DISK {} is not available in this session.", verb));
    }
    else
    {
        reply.SetError (CommandStatus::Error, "invalid arguments", "DISK takes INFO, SLOT, EJECT, INSERT, or PROTECT.");
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  ConfigHandlers::InsertOrEject
//
//  DISK INSERT [D1-D4] file and DISK EJECT [D1-D4], through the session's
//  machine control, as the Disk menu's commands do. Drive 1 is the default,
//  and only an Apple /// has drives 3 and 4.
//
////////////////////////////////////////////////////////////////////////////////

void ConfigHandlers::InsertOrEject (DebugSession & session, const DebugCommand & command, bool isInsert, Reply & reply)
{
    std::istringstream   stream (command.text);
    std::string          verb;
    std::string          name;
    int                  index   = 0;
    size_t               digit   = 0;
    IMachineControl    * control = session.GetMachineControl();
    std::wstring         path;
    DebugDiskState       disk;
    char                 last    = (char) ('0' + DebugDiskState::kDriveCount);



    stream >> verb >> std::ws;
    std::getline (stream, name);

    //  D1 to D4, or 1 to 4, first; else drive 1.
    digit = (!name.empty() && (name[0] == 'D' || name[0] == 'd')) ? 1 : 0;

    if (name.size() > digit && name[digit] >= '1' && name[digit] <= last &&
        (name.size() == digit + 1 || iswspace ((wint_t) (unsigned char) name[digit + 1])))
    {
        index = name[digit] - '1';
        name  = (name.size() > digit + 1) ? name.substr (digit + 2) : std::string();
    }

    while (!name.empty() && iswspace ((wint_t) (unsigned char) name.back()))
    {
        name.pop_back();
    }

    if (name.size() >= 2 && name.front() == '"' && name.back() == '"')
    {
        name = name.substr (1, name.size() - 2);
    }

    if (isInsert && name.empty())
    {
        reply.SetError (CommandStatus::Error, "invalid arguments", "DISK INSERT requires a disk image file.");
        return;
    }

    if (!isInsert && !name.empty())
    {
        reply.SetError (CommandStatus::Error, "invalid arguments", "DISK EJECT requires a drive only, such as D1.");
        return;
    }

    //  A target with no disk state returns false and leaves the two drives of
    //  an Apple II.
    (void) session.GetTarget().TryGetDiskState (IDebugTarget::kMainDiskBay, disk);

    if (index >= disk.driveCount)
    {
        reply.SetError (CommandStatus::Error, "invalid arguments", std::format ("This machine has no drive {}.", index + 1));
        return;
    }

    if (control == nullptr)
    {
        reply.SetError (CommandStatus::NotAvailable, "command not available",
                        std::format ("DISK {} requires the emulator's machine.", isInsert ? "INSERT" : "EJECT"));
        return;
    }

    if (!isInsert)
    {
        if (MachineHandlers::TryMakeChangeReply (*control, IDM_DISK_EJECT1, std::format ("Ejecting the disk in drive {}.", index + 1), reply))
        {
            control->EjectDisk (index);
        }

        return;
    }

    path = session.GetHostFiles().ResolvePath (name);

    if (!session.GetHostFiles().CheckHostAccess (path, HostAccess::Read, reply))
    {
        return;
    }

    if (GetFileAttributesW (path.c_str()) == INVALID_FILE_ATTRIBUTES)
    {
        reply.SetError (CommandStatus::Error, "file not found", std::format ("{} doesn't exist.", TextEncoding::WideToNarrow (path)));
        return;
    }

    if (MachineHandlers::TryMakeChangeReply (*control, IDM_DISK_INSERT1, std::format ("Inserting {} in drive {}.", TextEncoding::WideToNarrow (path), index + 1), reply))
    {
        control->InsertDisk (index, path);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  ConfigHandlers::Tape
//
//  TAPE and TAPE INFO report the deck; INSERT file loads a tape from a host
//  file (a WAV, AIFF or FLAC recording, or in the emulator an MP3 too); PLAY,
//  STOP, REWIND and EJECT press the deck's keys. In the emulator the keys and
//  the insert go through the session's tape control, as the recorder's own
//  buttons do.
//
////////////////////////////////////////////////////////////////////////////////

void ConfigHandlers::Tape (DebugSession & session, const DebugCommand & command, Reply & reply)
{
    TapeDeck            * deck   = session.GetTarget().GetTapeDeck();
    ITapeControl        * keys   = session.GetTapeControl();
    uint64_t              now    = session.GetTarget().GetBusCycle();
    std::istringstream    stream (command.text);
    std::string           verb;
    std::string           rest;



    stream >> verb;
    std::getline (stream >> std::ws, rest);
    verb = ToUpper (verb);

    if (deck == nullptr)
    {
        reply.SetError (CommandStatus::NotAvailable, "command not available", "This machine has no cassette jacks.");
        return;
    }

    if (verb.empty() || verb == "INFO")
    {
        reply.data = MessageData { { DescribeTape (*deck, now) } };
    }
    else if (verb == "INSERT")
    {
        InsertTape (session, *deck, rest, reply);
    }
    else if (verb == "PLAY" || verb == "STOP" || verb == "REWIND" || verb == "EJECT")
    {
        if (keys != nullptr)
        {
            if      (verb == "PLAY")   { keys->PlayTape();   }
            else if (verb == "STOP")   { keys->StopTape();   }
            else if (verb == "REWIND") { keys->RewindTape(); }
            else                       { keys->EjectTape();  }
        }
        else
        {
            if      (verb == "PLAY")   { deck->Play   (now); }
            else if (verb == "STOP")   { deck->Stop   (now); }
            else if (verb == "REWIND") { deck->Rewind (now); }
            else                       { deck->Eject  (now); }
        }

        reply.data = MessageData { { DescribeTape (*deck, now) } };
    }
    else
    {
        reply.SetError (CommandStatus::Error, "invalid arguments", "TAPE takes INFO, INSERT file, PLAY, STOP, REWIND, or EJECT.");
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  ConfigHandlers::InsertTape
//
//  In the emulator the tape manager reads and decodes the file in the
//  background, so the reply comes before the tape is in.
//
////////////////////////////////////////////////////////////////////////////////

void ConfigHandlers::InsertTape (DebugSession & session, TapeDeck & deck, const std::string & name, Reply & reply)
{
    IFileSystem           * files = session.GetHostFiles().GetFileSystem();
    ITapeControl          * keys  = session.GetTapeControl();
    NullTapeAudioDecoder    mp3;
    TapeImage               image;
    std::string             content;
    std::string             error;
    HRESULT                 hr    = S_OK;



    if (name.empty())
    {
        reply.SetError (CommandStatus::Error, "invalid arguments", "TAPE INSERT takes a file name.");
        return;
    }

    if (keys != nullptr)
    {
        if (!session.GetHostFiles().CheckHostAccess (session.GetHostFiles().ResolvePath (name), HostAccess::Read, reply))
        {
            return;
        }

        keys->InsertTapeFile (session.GetHostFiles().ResolvePath (name));
        reply.data = MessageData { { std::format ("Loading the tape{}.", session.GetHostFiles().GetPathEcho (name, "from", reply)) } };
        return;
    }

    if (files == nullptr)
    {
        reply.SetError (CommandStatus::Error, "no file access", "This session cannot read or write host files.");
        return;
    }

    hr = files->ReadAllText (session.GetHostFiles().ResolvePath (name), content);

    if (FAILED (hr))
    {
        reply.SetError (CommandStatus::Error, "file not found", std::format ("{} could not be read.", session.GetHostFiles().GetFullPath (name)));
        return;
    }

    hr = TapeImageLoader::Load (std::span<const Byte> ((const Byte *) content.data(), content.size()), name, true, mp3, image, error);

    if (FAILED (hr))
    {
        reply.SetError (CommandStatus::Error, "not a tape", error);
        return;
    }

    deck.Insert (std::move (image));

    reply.data = MessageData { { std::format ("Inserted the tape{}.", session.GetHostFiles().GetPathEcho (name, "from", reply)) } };
}





////////////////////////////////////////////////////////////////////////////////
//
//  ConfigHandlers::DescribeTape
//
//  "Tape: Playing, 0:12.4 of 2:05.3", or "Tape: none".
//
////////////////////////////////////////////////////////////////////////////////

std::string ConfigHandlers::DescribeTape (const TapeDeck & deck, uint64_t now)
{
    TapeDeck::Snapshot  state = deck.GetSnapshot();
    double              rate  = (state.sampleRate != 0) ? (double) state.sampleRate : 1.0;



    if (state.transport == TapeTransport::Empty)
    {
        return "Tape: none";
    }

    return std::format ("Tape: {}, {} of {}", CassetteDiagnostics::GetTransportText (state.transport),
                        CassetteDiagnostics::FormatSeconds (deck.GetPositionSamples (now) / rate),
                        CassetteDiagnostics::FormatSeconds ((double) state.lengthSamples / rate));
}





////////////////////////////////////////////////////////////////////////////////
//
//  ConfigHandlers::Log
//
//  AppleWin's levels map onto three: NONE, OFF and ERROR print stops only;
//  WARN, INFO, DEFAULT and ON add the other notifications; ALL adds every
//  reply's text.
//
////////////////////////////////////////////////////////////////////////////////

void ConfigHandlers::Log (DebugSession & session, const DebugCommand & command, Reply & reply)
{
    static constexpr const char * kNames[] = { "ERROR", "INFO", "ALL" };
    std::istringstream            stream   (ToUpper (command.text));
    std::string                   level;



    stream >> level;

    if      (level == "NONE" || level == "OFF" || level == "ERROR")                       { session.SetLogLevel (LogLevel::Error); }
    else if (level == "WARN" || level == "INFO" || level == "DEFAULT" || level == "ON")   { session.SetLogLevel (LogLevel::Info); }
    else if (level == "ALL")                                                              { session.SetLogLevel (LogLevel::All); }
    else if (!level.empty())
    {
        reply.SetError (CommandStatus::Error, "invalid arguments", "LOG takes NONE, ERROR, WARN, INFO, DEFAULT, ALL, OFF, or ON.");
        return;
    }

    reply.data = MessageData { { std::string ("Log: ") + kNames[(int) session.GetLogLevel()] } };
}





////////////////////////////////////////////////////////////////////////////////
//
//  ConfigHandlers::Echo
//
////////////////////////////////////////////////////////////////////////////////

void ConfigHandlers::Echo (const DebugCommand & command, Reply & reply)
{
    std::string  text;



    if (!TryUnquote (command.text, text))
    {
        text = command.text;
    }

    reply.data = MessageData { { text } };
}





////////////////////////////////////////////////////////////////////////////////
//
//  ConfigHandlers::Print
//
//  PRINT item[,item]: a quoted string as itself, an expression as four hex
//  digits, on one line.
//
////////////////////////////////////////////////////////////////////////////////

void ConfigHandlers::Print (DebugSession & session, const DebugCommand & command, Reply & reply)
{
    std::vector<std::string>  items;
    std::string               line;
    std::string               text;
    std::string               error;
    Word                      value = 0;



    SplitItems (command.text, items);

    for (const std::string & item : items)
    {
        if (TryUnquote (item, text))
        {
            line += text;
        }
        else if (TryEvaluate (session, item, value, error))
        {
            line += std::format ("{:04X}", value);
        }
        else
        {
            reply.SetError (CommandStatus::Error, "invalid arguments", error);
            return;
        }
    }

    reply.data = MessageData { { line } };
}





////////////////////////////////////////////////////////////////////////////////
//
//  ConfigHandlers::PrintFormatted
//
//  PRINTF "format"[,expr]: %x and %X give four hex digits, %d decimal, %z
//  eight binary digits, %c the character with the high bit dropped, %% a
//  percent sign, and \n ends a line.
//
////////////////////////////////////////////////////////////////////////////////

void ConfigHandlers::PrintFormatted (DebugSession & session, const DebugCommand & command, Reply & reply)
{
    static constexpr Word     kLowBits = 0x7F;
    std::vector<std::string>  items;
    std::string               format;
    std::string               line;
    std::string               error;
    MessageData               message;
    size_t                    next     = 1;
    Word                      value    = 0;



    SplitItems (command.text, items);

    if (items.empty() || !TryUnquote (items[0], format))
    {
        reply.SetError (CommandStatus::Error, "invalid arguments", "PRINTF takes a quoted format, then expressions.");
        return;
    }

    for (size_t i = 0; i < format.size(); ++i)
    {
        char  ch   = format[i];
        char  spec = (i + 1 < format.size()) ? format[i + 1] : '\0';



        if (ch == '\\' && spec == 'n')
        {
            message.lines.push_back (line);
            line.clear();
            ++i;
            continue;
        }

        if (ch != '%')
        {
            line += ch;
            continue;
        }

        ++i;

        if (spec == '%')
        {
            line += '%';
            continue;
        }

        spec = (char) toupper ((unsigned char) spec);

        if (spec != 'X' && spec != 'D' && spec != 'Z' && spec != 'C')
        {
            reply.SetError (CommandStatus::Error, "invalid arguments", "PRINTF conversions are %x, %d, %z, %c and %%.");
            return;
        }

        if (next >= items.size() || !TryEvaluate (session, items[next], value, error))
        {
            reply.SetError (CommandStatus::Error, "invalid arguments",
                            error.empty() ? "PRINTF has more conversions than expressions." : error);
            return;
        }

        ++next;

        switch (spec)
        {
        case 'X': line += std::format ("{:04X}", value);        break;
        case 'D': line += std::format ("{}", value);            break;
        case 'Z': line += std::format ("{:08b}", (Byte) value); break;
        default:  line += (char) (value & kLowBits);            break;
        }
    }

    message.lines.push_back (line);
    reply.data = message;
}





////////////////////////////////////////////////////////////////////////////////
//
//  ConfigHandlers::Help
//
//  HELP alone lists the help sections of the mode the line was run in; HELP
//  ALL lists every command; HELP section lists one section; HELP name
//  describes one command, or says which modes run a Casso command this one
//  cannot; any other text is searched for.
//
////////////////////////////////////////////////////////////////////////////////

void ConfigHandlers::Help (DebugSession & session, const DebugCommand & command, Reply & reply)
{
    CommandMode               mode = session.GetLineMode();
    std::istringstream        stream (command.text);
    std::string               word;
    std::string               text;
    std::string               error;
    std::vector<std::string>  lines;
    WinDbgParseResult         parsed;



    stream >> word;

    if (word.empty())
    {
        reply.data = MessageData { CommandModeHelp::BuildSectionIndex (mode) };
        return;
    }

    //  A WinDbg word the parser knows but does not run is described by the
    //  reason typing it gives.
    if (mode == CommandMode::WinDbg && !CommandModeHelp::TryDescribe (mode, word, text))
    {
        parsed = WinDbgParser::Parse (word, session);

        if (parsed.status == ParseStatus::NotAvailable)
        {
            reply.data = MessageData { { parsed.error } };
            return;
        }
    }

    if (!CommandModeHelp::TryBuildWordHelp (mode, word, lines, error))
    {
        reply.SetError (CommandStatus::Error, "invalid expression", error);
        return;
    }

    reply.data = MessageData { lines };
}





////////////////////////////////////////////////////////////////////////////////
//
//  ConfigHandlers::MessageOfTheDay
//
//  The HELP and MODE commands as the session's mode types them, pointing
//  AppleWin syntax at the Monitor and every other syntax back at AppleWin.
//
////////////////////////////////////////////////////////////////////////////////

void ConfigHandlers::MessageOfTheDay (DebugSession & session, Reply & reply)
{
    CommandMode  mode     = session.GetMode();
    bool         isNative = mode == CommandMode::AppleWin || mode == CommandMode::Casso;
    std::string  help     = CommandModeHelp::GetTypedName (mode, "HELP");
    std::string  change   = CommandModeHelp::GetTypedName (mode, "MODE");



    reply.data = MessageData { { std::format ("Casso debugger. Use {} to list the commands, or {} {} to switch to {} syntax.",
                                              help,
                                              change,
                                              isNative ? "MONITOR" : "APPLEWIN",
                                              isNative ? "Apple II Monitor" : "AppleWin") } };
}





////////////////////////////////////////////////////////////////////////////////
//
//  ConfigHandlers::SplitItems
//
//  Comma-separated, with commas inside quotes kept; each item trimmed.
//
////////////////////////////////////////////////////////////////////////////////

void ConfigHandlers::SplitItems (const std::string & text, std::vector<std::string> & items)
{
    std::string  item;
    char         quote = '\0';



    for (char ch : text)
    {
        if (quote == '\0' && (ch == '"' || ch == '\''))
        {
            quote = ch;
        }
        else if (ch == quote)
        {
            quote = '\0';
        }

        if (ch == ',' && quote == '\0')
        {
            items.push_back (item);
            item.clear();
            continue;
        }

        item += ch;
    }

    items.push_back (item);

    for (std::string & each : items)
    {
        size_t  first = each.find_first_not_of (" \t");
        size_t  last  = each.find_last_not_of  (" \t");



        each = (first == std::string::npos) ? std::string() : each.substr (first, last - first + 1);
    }

    std::erase_if (items, [] (const std::string & each) { return each.empty(); });
}





////////////////////////////////////////////////////////////////////////////////
//
//  ConfigHandlers::TryUnquote
//
////////////////////////////////////////////////////////////////////////////////

bool ConfigHandlers::TryUnquote (const std::string & item, std::string & text)
{
    bool  isQuoted = item.size() >= 2 && (item.front() == '"' || item.front() == '\'') && item.back() == item.front();



    if (!isQuoted)
    {
        return false;
    }

    text = item.substr (1, item.size() - 2);
    return true;
}





////////////////////////////////////////////////////////////////////////////////
//
//  ConfigHandlers::TryEvaluate
//
////////////////////////////////////////////////////////////////////////////////

bool ConfigHandlers::TryEvaluate (DebugSession & session, const std::string & text, Word & value, std::string & error)
{
    return AppleWinArgumentForms::TryEvaluate (text, session, value, error);
}





////////////////////////////////////////////////////////////////////////////////
//
//  ConfigHandlers::ToUpper
//
////////////////////////////////////////////////////////////////////////////////

std::string ConfigHandlers::ToUpper (const std::string & text)
{
    std::string  upper (text);



    for (char & ch : upper)
    {
        ch = (char) toupper ((unsigned char) ch);
    }

    return upper;
}





////////////////////////////////////////////////////////////////////////////////
//
//  ConfigHandlers::Output
//
//  OUTPUT reports the format replies are written in; OUTPUT name sets it and
//  leaves the mode lines are read in as it was. MODE sets both.
//
////////////////////////////////////////////////////////////////////////////////

void ConfigHandlers::Output (DebugSession & session, const DebugCommand & command, Reply & reply)
{
    if (command.verb == DebugVerb::SetOutputFormat)
    {
        session.SetOutputFormat (command.output);
    }

    reply.data = MessageData { { "Output: " + CommandModeNames::GetUpperName (session.GetOutputFormat()) } };
}





////////////////////////////////////////////////////////////////////////////////
//
//  ConfigHandlers::ListPanels
//
//  Each panel's id, then its title.
//
////////////////////////////////////////////////////////////////////////////////

void ConfigHandlers::ListPanels (DebugSession & session, Reply & reply)
{
    std::vector<const IDiagnosticsProvider *>  providers = session.GetTarget().GetDiagnosticsProviders();
    size_t                                     idWidth   = IDiagnosticsProvider::GetIdColumnWidth (providers);
    MessageData                                message;



    for (const IDiagnosticsProvider * provider : providers)
    {
        message.lines.push_back (std::format ("{:<{}}{}", provider->GetDiagnosticsId(), idWidth, provider->GetDiagnosticsTitle()));
    }

    if (providers.empty())
    {
        message.lines.push_back ("This machine has no device panels.");
    }

    reply.data = std::move (message);
}





////////////////////////////////////////////////////////////////////////////////
//
//  ConfigHandlers::ShowPanel
//
//  The panel's rows as they are now, whether or not it is open in the
//  window. The set bits of a row of bits follow its value, in parentheses. A
//  part's title is after its device's: "Slot 2: Sider host adapter > Drive 1".
//
////////////////////////////////////////////////////////////////////////////////

void ConfigHandlers::ShowPanel (DebugSession & session, const DebugCommand & command, Reply & reply)
{
    std::vector<const IDiagnosticsProvider *>  providers = session.GetTarget().GetDiagnosticsProviders();
    const IDiagnosticsProvider               * provider  = IDiagnosticsProvider::Find (providers, command.text);
    DiagnosticsSnapshot                        snapshot;
    PanelData                                  panel;
    std::string                                device;



    if (provider == nullptr)
    {
        reply.SetError (CommandStatus::Error, "no such panel",
                        std::format ("This machine has no {} panel. Use PANEL LIST to list the ones it has.", command.text));
        return;
    }

    snapshot.id     = provider->GetDiagnosticsId();
    snapshot.device = provider->GetDiagnosticsTitle();
    provider->GetDiagnostics (snapshot);

    panel.id    = snapshot.id;
    panel.title = snapshot.device;

    for (const DiagnosticsGroup & group : snapshot.groups)
    {
        PanelGroup  out { (group.level == 0) ? group.title : device + " > " + group.title, {} };



        device = (group.level == 0) ? group.title : device;

        for (const DiagnosticsRow & row : group.rows)
        {
            std::string   value     = row.value;
            const char  * separator = row.HasPhraseBits() ? ", " : " ";
            std::string   set;



            for (const DiagnosticsBit & bit : row.bits)
            {
                if (bit.set)
                {
                    set += (set.empty() ? "" : separator) + bit.name;
                }
            }

            if (!set.empty())
            {
                value += (value.empty() ? "(" : " (") + set + ")";
            }

            out.rows.push_back ({ row.label, value, row.tip });
        }

        panel.groups.push_back (std::move (out));
    }

    reply.data = std::move (panel);
}
