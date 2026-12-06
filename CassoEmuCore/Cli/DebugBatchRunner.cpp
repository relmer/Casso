#include "Pch.h"

#include "Cli/DebugBatchRunner.h"

#include "Config/IFileSystem.h"
#include "Core/TextEncoding.h"
#include "Debugger/CommandModeNames.h"
#include "Debugger/DebugSession.h"
#include "Debugger/ReplyJson.h"
#include "Devices/Disk/DiskImageStore.h"
#include "Machines/Apple2/Common/Disk2Controller.h"
#include "Shell/DebugEventLogs.h"
#include "Shell/HeadlessMachineFactory.h"
#include "Shell/IRomSource.h"
#include "Devices/Disk/MountDiagnosis.h"
#include "Devices/Tape/ITapeAudioDecoder.h"
#include "Devices/Tape/TapeDeck.h"
#include "Devices/Tape/TapeImageLoader.h"
#include "Debugger/MachineDebugTarget.h"
#include "Debugger/SynchronousRunDriver.h"





////////////////////////////////////////////////////////////////////////////////
//
//  DebugBatchRunner::DebugBatchRunner
//
////////////////////////////////////////////////////////////////////////////////

DebugBatchRunner::DebugBatchRunner (const IRomSource & roms, IFileSystem & files, IDiskFileIo & diskIo) :
    m_roms   (roms),
    m_files  (files),
    m_diskIo (diskIo)
{
}





////////////////////////////////////////////////////////////////////////////////
//
//  DebugBatchRunner::~DebugBatchRunner
//
//  Here, where the run driver it owns is complete; the header only declares it.
//
////////////////////////////////////////////////////////////////////////////////

DebugBatchRunner::~DebugBatchRunner() = default;





////////////////////////////////////////////////////////////////////////////////
//
//  DebugBatchRunner::Run
//
////////////////////////////////////////////////////////////////////////////////

HRESULT DebugBatchRunner::Run (const CommandLineOptions::DebugOptions & options, const std::string & scriptText, DebugBatchResult & result)
{
    HRESULT  hr = S_OK;



    hr = Prepare (options, result);
    CHR (hr);

    Execute (options, scriptText, result);

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DebugBatchRunner::Prepare
//
////////////////////////////////////////////////////////////////////////////////

HRESULT DebugBatchRunner::Prepare (const CommandLineOptions::DebugOptions & options, DebugBatchResult & result)
{
    HRESULT  hr = S_OK;



    result = DebugBatchResult();

    hr = BuildMachine (options, result);
    CHR (hr);

    RouteDiskIo (options.writeDisks);
    FollowBays();

    if (!options.disk1.empty())
    {
        hr = MountDisk (options.disk1, 0, result);
        CHR (hr);
    }

    if (!options.disk2.empty())
    {
        hr = MountDisk (options.disk2, 1, result);
        CHR (hr);
    }

    if (!options.tape.empty())
    {
        hr = InsertTape (options.tape, result);
        CHR (hr);
    }

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DebugBatchRunner::Execute
//
//  One session over the machine with every command family, the option's
//  budget and its starting mode, and event logs started at the first
//  instruction for VIDEOLOG and SOUNDLOG, then the lines. A command that returns
//  error or unknown sets status 1; a last run that ended on its budget sets
//  3 unless 1 is already set.
//
////////////////////////////////////////////////////////////////////////////////

void DebugBatchRunner::Execute (const CommandLineOptions::DebugOptions & options, const std::string & scriptText, DebugBatchResult & result)
{
    HRESULT                          hr           = S_OK;
    std::vector<std::string>         lines;
    DebugCommand                     mode;
    OutputFormat                     output       = OutputFormat::AppleWin;
    std::unique_ptr<DebugSession>    sessionOwner = std::make_unique<DebugSession> (*m_target, m_sink, RunState::Paused);
    std::unique_ptr<DebugEventLogs>  logsOwner    = std::make_unique<DebugEventLogs> (*m_host);
    DebugSession                   & session      = *sessionOwner;
    DebugEventLogs                 & logs         = *logsOwner;



    m_sink.SetJson    (options.json);
    m_sink.SetSession (&session);
    m_handlers.Attach (session);
    session.GetHostFiles().SetFileSystem (&m_files);

    logs.Start (nullptr);
    session.SetIoEventSource (&logs);

    //  A batch run is the debugger attached from the first instruction.
    session.GetCallRecords().SetRecording (true);

    //  Set directly: a BUDGET command carries 32 bits, and --max-cycles 64.
    session.SetBudget ((options.maxCycles == 0) ? std::nullopt : std::optional<uint64_t> (options.maxCycles));

    if (CommandModeNames::TryParse (options.mode, mode.mode) && mode.mode != CommandMode::AppleWin)
    {
        mode.verb       = DebugVerb::SetMode;
        mode.sourceName = "MODE";
        session.Execute (mode);
        m_sink.TakePending();
    }

    if (CommandModeNames::TryParse (options.output, output))
    {
        session.SetOutputFormat (output);
    }

    SplitLines (scriptText, lines);
    lines.insert (lines.end(), options.commands.begin(), options.commands.end());

    RunLines (options, lines, session, result);

    //  The process exits next, so this is the last save.
    if (options.writeDisks)
    {
        hr = m_host->GetDiskStore().GetFlusher().FlushAllForShutdown();
        IGNORE_RETURN_VALUE (hr, S_OK);
    }

    logs.Stop();
    m_sink.SetSession (nullptr);
}





////////////////////////////////////////////////////////////////////////////////
//
//  DebugBatchRunner::BuildMachine
//
//  A machine with a disk card only when a disk is given; without one the
//  autostart ROM reaches BASIC instead of spinning an empty drive.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT DebugBatchRunner::BuildMachine (const CommandLineOptions::DebugOptions & options, DebugBatchResult & result)
{
    HRESULT                         hr       = S_OK;
    bool                            hasDisk  = !options.disk1.empty() || !options.disk2.empty();
    HeadlessMachineFactory::Slots   slots    = hasDisk ? HeadlessMachineFactory::Slots::DiskOnly : HeadlessMachineFactory::Slots::Empty;
    std::string                     error;



    m_host    = std::make_unique<MachineHost>();
    m_builder = std::make_unique<MachineBuilder> (*m_host, m_services);

    hr = HeadlessMachineFactory::Build (*m_host, *m_builder, m_roms, options.machine, slots, options.seed, error);

    if (FAILED (hr))
    {
        result.diagnostics += "Error: " + error + "\n";
        result.exitStatus   = kNothingStarted;
    }

    CHR (hr);

    m_host->PowerCycle();

    m_target = std::make_unique<MachineDebugTarget> (*m_host);
    m_driver = std::make_unique<SynchronousRunDriver> (*m_host, m_target->GetRunHook());
    m_target->SetRunDriver (m_driver.get());

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DebugBatchRunner::RouteDiskIo
//
//  The disk store reads images through the file system seam, and its
//  identity check is left unrecorded: a batch run has the file open for
//  seconds, and the seam has nothing to stat. Under --write-disks the store
//  commits through the disk seam, so a written disk is flushed to storage
//  before it replaces the image; otherwise every write is discarded.
//
////////////////////////////////////////////////////////////////////////////////

void DebugBatchRunner::RouteDiskIo (bool writeThrough)
{
    DiskImageStore & store = m_host->GetDiskStore();



    store.SetImageReader ([this] (const std::string & path, std::vector<Byte> & bytes)
    {
        std::string  content;
        HRESULT      hr = m_files.ReadAllText (TextEncoding::NarrowToWide (path), content);

        bytes.assign (content.begin(), content.end());
        return hr;
    });

    store.SetIdentityReader ([] (const std::string &) { return ImageIdentity(); });

    if (writeThrough)
    {
        store.SetFileIo (&m_diskIo);
    }
    else
    {
        store.SetFileBacked (false);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  DebugBatchRunner::FollowBays
//
//  The store holds the image, but the controller reads whatever it was last
//  pointed at, so each insert, swap or eject in slot 6 re-points the drive --
//  what the emulator's disk manager does for its own mounts. Without it the
//  drive keeps reading the controller's own empty disk.
//
////////////////////////////////////////////////////////////////////////////////

void DebugBatchRunner::FollowBays()
{
    m_host->GetDiskStore().SetBayChangeSink ([this] (int slot, int drive, BayChange change)
    {
        Disk2Controller * controller = m_host->GetRefs().diskController;



        if (slot == kDiskSlot && controller != nullptr && change != BayChange::Restored)
        {
            controller->SetExternalDisk (drive, m_host->GetDiskStore().GetImageInDrive (slot, drive));
        }
    });
}





////////////////////////////////////////////////////////////////////////////////
//
//  DebugBatchRunner::MountDisk
//
////////////////////////////////////////////////////////////////////////////////

HRESULT DebugBatchRunner::MountDisk (const std::string & path, int drive, DebugBatchResult & result)
{
    HRESULT         hr = S_OK;
    MountDiagnosis  diagnosis;



    hr = m_host->GetDiskStore().Mount (kDiskSlot, drive, path, diagnosis);

    if (FAILED (hr))
    {
        switch (diagnosis.failure)
        {
        case MountFailure::FileUnreadable:
            result.diagnostics += std::format ("Error: {} could not be read.\n", path);
            break;

        case MountFailure::UnknownExtension:
            result.diagnostics += std::format ("Error: {} is not a disk image Casso reads.\n", path);
            break;

        default:
            result.diagnostics += std::format ("Error: {} could not be mounted in drive {}.\n", path, drive + 1);
            break;
        }

        result.exitStatus = kNothingStarted;
    }

    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DebugBatchRunner::InsertTape
//
//  The tape is inserted stopped, at its start. An MP3 cannot be inserted
//  here: its decoder is the emulator's, and a batch run has none.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT DebugBatchRunner::InsertTape (const std::string & path, DebugBatchResult & result)
{
    HRESULT               hr       = S_OK;
    NullTapeAudioDecoder  mp3;
    TapeImage             image;
    std::string           content;
    std::string           error;
    bool                  hasJacks = m_host->GetRefs().cassettePort != nullptr;



    CBRFEx (hasJacks, HRESULT_FROM_WIN32 (ERROR_NOT_SUPPORTED), error = "This machine has no cassette jacks.");

    hr = m_files.ReadAllText (TextEncoding::NarrowToWide (path), content);
    CHRF (hr, error = std::format ("{} could not be read.", path));

    hr = TapeImageLoader::Load (std::span<const Byte> ((const Byte *) content.data(), content.size()), path, true, mp3, image, error);
    CHR (hr);

    m_host->GetTape().GetDeck().Insert (std::move (image));

Error:
    if (FAILED (hr))
    {
        result.diagnostics += std::format ("Error: {}\n", error);
        result.exitStatus   = kNothingStarted;
    }

    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DebugBatchRunner::RunLines
//
//  In text mode, each line is echoed behind the mode's prompt, then its
//  reply's text, the messages logging breakpoints wrote and any
//  notification the command caused. In JSON mode, the reply's object is
//  printed, then an object of type log for each message, then the
//  notifications' objects. A blank line goes to the session only while the
//  line assembler is active, where it ends the assembly; a ; line is a
//  comment in both modes.
//
////////////////////////////////////////////////////////////////////////////////

void DebugBatchRunner::RunLines (
    const CommandLineOptions::DebugOptions & options,
    const std::vector<std::string>         & lines,
    DebugSession                           & session,
    DebugBatchResult                       & result)
{
    bool  anyFailed = false;



    for (const std::string & raw : lines)
    {
        std::string  line = Trim (raw);
        Reply        reply;



        if (line.empty() && !session.GetInterpreter().IsAssembling())
        {
            continue;
        }

        if (line.starts_with (';'))
        {
            continue;
        }

        if (!options.json)
        {
            result.output += DebugSession::GetPrompt (session.GetMode()) + line + "\n";
        }

        reply = session.ExecuteLine (line);
        session.FormatReply (reply);

        if (options.json)
        {
            result.output += ReplyJson::WriteReply (reply, std::nullopt) + "\n";
        }
        else
        {
            for (const std::string & text : reply.text)
            {
                result.output += text + "\n";
            }
        }

        //  A logging breakpoint's messages, from a run the line made, print
        //  after its reply and before its stop.
        for (const std::string & log : session.TakeHitLogs())
        {
            result.output += (options.json ? ReplyJson::WriteHitLog (log) : log) + "\n";
        }

        result.output += m_sink.TakePending();
        anyFailed     |= reply.status == CommandStatus::Error || reply.status == CommandStatus::Unknown;
    }

    if (anyFailed)
    {
        result.exitStatus = kCommandFailed;
    }
    else if (m_sink.GetLastStopReason() == StopReason::Budget)
    {
        result.exitStatus = kBudgetStop;
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  DebugBatchRunner::SplitLines
//
////////////////////////////////////////////////////////////////////////////////

void DebugBatchRunner::SplitLines (const std::string & text, std::vector<std::string> & lines)
{
    size_t  start = 0;



    while (start < text.size())
    {
        size_t  end = text.find ('\n', start);



        lines.push_back (text.substr (start, end == std::string::npos ? std::string::npos : end - start));

        if (end == std::string::npos)
        {
            break;
        }

        start = end + 1;
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  DebugBatchRunner::Trim
//
////////////////////////////////////////////////////////////////////////////////

std::string DebugBatchRunner::Trim (const std::string & text)
{
    size_t  first = text.find_first_not_of (" \t\r");
    size_t  last  = text.find_last_not_of  (" \t\r");



    return (first == std::string::npos) ? std::string() : text.substr (first, last - first + 1);
}
