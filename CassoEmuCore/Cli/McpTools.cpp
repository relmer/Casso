#include "Pch.h"

#include "Cli/McpTools.h"

#include "Cli/CommandLineQuoting.h"
#include "Cli/ICassoLauncher.h"
#include "Cli/McpChannel.h"
#include "Config/TemporaryLaunchCheck.h"
#include "Core/JsonParser.h"
#include "Core/TextEncoding.h"
#include "Debugger/Channel/HostAccessPolicy.h"
#include "Debugger/Channel/IInstanceDirectory.h"
#include "Debugger/Channel/InstanceLister.h"
#include "Debugger/DiskBreakSpecText.h"
#include "Debugger/IDebugTarget.h"





////////////////////////////////////////////////////////////////////////////////
//
//  s_kTools
//
//  Each tool's name, description, input schema and handler. A schema is the
//  JSON Schema text tools/list sends.
//
////////////////////////////////////////////////////////////////////////////////

const McpTools::Tool McpTools::s_kTools[] =
{
    { "list_instances", "List the running Casso instances whose debugger is open: process id, title, machine, and each disk drive's slot, drive number and image path.",
      R"({"type":"object","properties":{}})", &McpTools::ListInstances },

    { "launch", "Start Casso with its debugger open and attach to it. The other tools then act on it, and close can close it. To debug or test something, pass saved_state \"keep\", or close waits on a \"Replace the saved machine state?\" prompt. By default the saved machine starts: a drive with no image given has the disk the machine last had in it, and the disks in the drives are saved for its next launch. For a launch that should not change the saved machine, such as a test or one of several Cassos running at a time, pass temporary true.",
      R"({"type":"object","properties":{"machine":{"type":"string","description":"Machine name, such as Apple2eEnhanced or Apple2c"},"disk1":{"type":"string","description":"Disk image for drive 1"},"disk2":{"type":"string","description":"Disk image for drive 2"},"title":{"type":"string","description":"Window title prefix"},"saved_state":{"type":"string","enum":["keep","replace","ask"],"description":"When Casso starts with a disk, whether closing it replaces the machine state saved by an earlier session: keep, replace, or ask in a prompt. The default is ask."},"temporary":{"type":"boolean","description":"Boot disk1 in a temporary copy of the saved machine, and don't save its disks, settings or state. Requires disk1. A drive with no image given is empty, and saved_state is ignored. The default is false."}}})", &McpTools::Launch },

    { "attach", "Choose the Casso the other tools act on, by process id.",
      R"({"type":"object","properties":{"pid":{"type":"integer"}},"required":["pid"]})", &McpTools::Attach },

    { "close", "Close a Casso this server launched. Pass saved_state \"keep\" unless the launch did, or close waits on a \"Replace the saved machine state?\" prompt.",
      R"({"type":"object","properties":{"saved_state":{"type":"string","enum":["keep","replace","ask"],"description":"Whether to replace the machine state saved by an earlier session, for this close: keep, replace, or ask in a prompt. The default is the launch's choice. Pass keep or replace. Ask is not recommended, because its dialog blocks the call until a person answers."},"unsaved_disks":{"type":"string","enum":["copy","discard","fail"],"description":"For a disk whose changes can't be saved to its file: copy saves the disk to a new file and lists it, discard closes and lists each disk that lost changes, and fail returns an error, makes no copy and leaves Casso open. When the copy fails too, close returns an error and Casso stays open. The default is copy."}}})", &McpTools::Close },

    { "command", "Run one debugger command line, as typed in the debugger's console, and return its reply. A command that writes a host file fails when the file exists, unless overwrite is true.",
      R"({"type":"object","properties":{"line":{"type":"string"},"overwrite":{"type":"boolean","description":"Let a write replace a file that exists; false by default"},"mode":{"type":"string","enum":["applewin","monitor","gssquared","windbg","casso"],"description":"Command mode; applewin by default"}},"required":["line"]})", &McpTools::Command },

    { "run", "Run the machine under the debugger until a breakpoint, the address given, the cycle budget or the timeout. A run past the timeout is paused.",
      R"({"type":"object","properties":{"until":{"type":"string","description":"Address or symbol to run to"},"timeout_seconds":{"type":"integer","description":"30 by default, at most 600"},"max_cycles":{"type":"integer","description":"100,000,000 by default"}}})", &McpTools::Run },

    { "resume", "Let a paused machine run on, as the debugger's Go does, and return at once. It runs until a breakpoint or pause.",
      R"({"type":"object","properties":{}})", &McpTools::Resume },

    { "pause", "Pause the machine.",
      R"({"type":"object","properties":{}})", &McpTools::Pause },

    { "step", "Step into, over, or out of instructions. In an Apple Pascal program, step by p-code instruction or by line too.",
      R"({"type":"object","properties":{"kind":{"type":"string","enum":["into","over","out"]},"count":{"type":"integer"},"unit":{"type":"string","enum":["6502","pcode","line"],"description":"What a step is in an Apple Pascal program: a 6502 instruction, a p-code instruction, or a line of Pascal. It stays set for later steps, in the debugger's window too. The default is the unit that is set."},"cpu":{"type":"string","enum":["6502","z80"],"description":"On a machine with a Z80 card, the processor; the debugger's current one by default"}}})", &McpTools::Step },

    { "registers", "Show the CPU registers and flags, and on the Apple /// the environment (E), bank (B) and zero page (Z) registers.",
      R"({"type":"object","properties":{"cpu":{"type":"string","enum":["6502","z80"],"description":"On a machine with a Z80 card, the processor; the debugger's current one by default"}}})", &McpTools::Registers },

    { "set_registers", "Set CPU registers: any of A, X, Y, S and P as a byte and PC as a word, each as hex text. On the Apple ///, e, b and z (the environment, bank and zero page registers) as a byte too. For the Z80, any of af, bc, de, hl, ix, iy, sp and pc as a word and a, f, b, c, d, e, h, l, i and r as a byte. Returns the registers as they then are.",
      R"({"type":"object","properties":{"a":{"type":"string","description":"Hex, such as 41"},"x":{"type":"string","description":"Hex"},"y":{"type":"string","description":"Hex"},"s":{"type":"string","description":"Hex"},"p":{"type":"string","description":"Hex"},"pc":{"type":"string","description":"Hex, such as 0803"},"af":{"type":"string","description":"Hex; this and the ones below are the Z80's"},"bc":{"type":"string"},"de":{"type":"string"},"hl":{"type":"string"},"ix":{"type":"string"},"iy":{"type":"string"},"sp":{"type":"string"},"f":{"type":"string"},"b":{"type":"string","description":"The Z80's, or the Apple ///'s bank register"},"c":{"type":"string"},"d":{"type":"string"},"e":{"type":"string","description":"The Z80's, or the Apple ///'s environment register"},"h":{"type":"string"},"l":{"type":"string"},"i":{"type":"string"},"r":{"type":"string"},"z":{"type":"string","description":"The Apple ///'s zero page register"},"cpu":{"type":"string","enum":["6502","z80"],"description":"On a machine with a Z80 card, the processor; the debugger's current one by default"}}})", &McpTools::SetRegisters },

    { "read_memory", "Read bytes of memory.",
      R"({"type":"object","properties":{"address":{"type":"string","description":"Hex address or symbol, such as 0300 or $C000"},"bank":{"type":"string","description":"MAIN or AUX for $0000-$BFFF, or LC1, LC2, AUXLC1 or AUXLC2 for a language card bank at $D000-$FFFF, or on the Apple /// BANK0-BANKE for a bank at $2000-$9FFF, SYSTEM or ROM. With a Z80 card, Z80 for a Z80 address or M6502 for a 6502 address. The default is the memory the current CPU has switched in"},"length":{"type":"integer","description":"Bytes; 16 by default, at most 4096"}},"required":["address"]})", &McpTools::ReadMemory },

    { "write_memory", "Write bytes to memory.",
      R"({"type":"object","properties":{"address":{"type":"string"},"bank":{"type":"string","description":"MAIN or AUX for $0000-$BFFF, or LC1, LC2, AUXLC1 or AUXLC2 for a language card bank at $D000-$FFFF, or on the Apple /// BANK0-BANKE for a bank at $2000-$9FFF, SYSTEM or ROM. With a Z80 card, Z80 for a Z80 address or M6502 for a 6502 address. The default is the memory the current CPU has switched in"},"bytes":{"type":"array","items":{"type":"integer","minimum":0,"maximum":255}}},"required":["address","bytes"]})", &McpTools::WriteMemory },

    { "disassemble", "Disassemble memory, at the PC by default.",
      R"({"type":"object","properties":{"address":{"type":"string"},"length":{"type":"integer","description":"Bytes to disassemble"},"cpu":{"type":"string","enum":["6502","z80"],"description":"On a machine with a Z80 card, the processor; the debugger's current one by default"}}})", &McpTools::Disassemble },

    { "trace", "Read entries of the instruction trace as fields: each instruction's cycle count, address, bytes, text, registers before it, memory access and interrupt. With neither first nor from_cycle, the newest entries. The structured result has them as data.entries, oldest first, with data.first, data.total and data.next, the index to pass as first for the entries after them, or null at the newest. The command tool turns the trace on with HISTORY ON.",
      R"({"type":"object","properties":{"first":{"type":"integer","minimum":0,"description":"Index of the first entry, 0 for the oldest. Indexes shift when the oldest entries are discarded as the machine runs."},"from_cycle":{"type":"integer","minimum":0,"description":"Start at the first entry at or after this cycle count, in place of first"},"count":{"type":"integer","description":"Entries; 50 by default, at most 500"}}})", &McpTools::Trace },

    { "pascal", "Show the Apple Pascal program the machine is stopped in. where: the interpreter's version and the current segment, procedure, offset, and line. segments: the segments in memory. registers and stack: the Pascal interpreter's. variables: those of a procedure on the call stack. pcode and decompile: a procedure's p-code, or the Pascal decompiled from it. labels: the identifiers given to decompiled procedures and variables. The command tool runs the other PASCAL commands; HELP PASCAL lists them.",
      R"({"type":"object","properties":{"show":{"type":"string","enum":["where","segments","registers","stack","variables","pcode","decompile","labels"],"description":"where by default"},"frame":{"type":"integer","minimum":0,"description":"For variables: which procedure on the call stack, 0 for the innermost, which is the default"},"segment":{"type":"integer","minimum":0,"description":"For pcode and decompile, with procedure; the running procedure by default"},"procedure":{"type":"integer","minimum":1}}})", &McpTools::Pascal },

    { "set_breakpoint", "Set an execution breakpoint at an address, a symbol or a source line (file:line), with an optional condition.",
      R"({"type":"object","properties":{"location":{"type":"string","description":"An address, a symbol or file:line; on the Apple ///, BANK2:3000, SYSTEM:A000 or ROM:F000 stops in that bank only; in an Apple Pascal program, PASCAL file:line or PASCAL segment.procedure+offset"},"condition":{"type":"string","description":"An expression, such as A == 41"},"cpu":{"type":"string","enum":["6502","z80"],"description":"On a machine with a Z80 card, the processor; the debugger's current one by default"}},"required":["location"]})", &McpTools::SetBreakpoint },

    { "breakpoint_messages", "List the last messages logging breakpoints (BPLOG) wrote at their hits, oldest first. The structured result has them as data.messages.",
      R"({"type":"object","properties":{"count":{"type":"integer","description":"Messages; 20 by default, at most 1000"}}})", &McpTools::BreakpointMessages },

    { "clear_breakpoint", "Clear a breakpoint by its id, or every breakpoint.",
      R"({"type":"object","properties":{"id":{"type":"integer"},"all":{"type":"boolean"}}})", &McpTools::ClearBreakpoint },

    { "list_breakpoints", "List the breakpoints.",
      R"({"type":"object","properties":{}})", &McpTools::ListBreakpoints },

    { "reset", "Reset the machine, as Ctrl+Reset does, or power cycle it.",
      R"({"type":"object","properties":{"kind":{"type":"string","enum":["soft","power"]}}})", &McpTools::Reset },

    { "type_text", "Type text into the machine as Edit > Paste does. A newline is Return. Returns once the guest has read all of the text, unless wait is false.",
      R"({"type":"object","properties":{"text":{"type":"string"},"wait":{"type":"boolean","description":"Wait until the guest has read the text; true by default"},"timeout_seconds":{"type":"integer","description":"How long to wait; 30 by default, at most 600"}},"required":["text"]})", &McpTools::TypeText },

    { "press_keys", "Press keys in order: a character, Return, Escape, Tab, Space, Delete, Left, Right, Up, Down, Ctrl+letter or Ctrl+Reset.",
      R"({"type":"object","properties":{"keys":{"type":"array","items":{"type":"string"}}},"required":["keys"]})", &McpTools::PressKeys },

    { "insert_disk", "Insert a disk image in a drive.",
      R"({"type":"object","properties":{"path":{"type":"string"},"drive":{"type":"integer","enum":[1,2,3,4],"description":"1 by default; only an Apple /// has drives 3 and 4"}},"required":["path"]})", &McpTools::InsertDisk },

    { "eject_disk", "Eject the disk in a drive.",
      R"({"type":"object","properties":{"drive":{"type":"integer","enum":[1,2,3,4],"description":"1 by default; only an Apple /// has drives 3 and 4"}}})", &McpTools::EjectDisk },

    { "read_screen", "Read the text screen as displayed.",
      R"({"type":"object","properties":{}})", &McpTools::ReadScreen },

    { "read_panel", "Read a device panel's rows, such as the Mockingboard's or the Disk II's, as they are now. With no panel, list the machine's panels.",
      R"({"type":"object","properties":{"panel":{"type":"string","description":"A panel's id or title, from the list"}}})", &McpTools::ReadPanel },

    { "screenshot", "Take a screenshot of the machine's picture, as a PNG image.",
      R"({"type":"object","properties":{}})", &McpTools::Screenshot },

    { "wait", "Wait a number of seconds while the machine runs.",
      R"({"type":"object","properties":{"seconds":{"type":"number","description":"At most 120"}},"required":["seconds"]})", &McpTools::Wait },
};





////////////////////////////////////////////////////////////////////////////////
//
//  McpToolResult::AddText
//
////////////////////////////////////////////////////////////////////////////////

void McpToolResult::AddText (const std::string & text)
{
    content.push_back (JsonValue (std::vector<std::pair<std::string, JsonValue>> { { "type", JsonValue (std::string ("text")) }, { "text", JsonValue (text) } }));
}





////////////////////////////////////////////////////////////////////////////////
//
//  McpToolResult::AddImage
//
////////////////////////////////////////////////////////////////////////////////

void McpToolResult::AddImage (const std::string & base64, const std::string & mimeType)
{
    content.push_back (JsonValue (std::vector<std::pair<std::string, JsonValue>> { { "type",     JsonValue (std::string ("image")) },
                                                                                   { "data",     JsonValue (base64) },
                                                                                   { "mimeType", JsonValue (mimeType) } }));
}





////////////////////////////////////////////////////////////////////////////////
//
//  McpToolResult::Fail
//
////////////////////////////////////////////////////////////////////////////////

void McpToolResult::Fail (const std::string & text)
{
    AddText (text);
    isError = true;
}





////////////////////////////////////////////////////////////////////////////////
//
//  McpTools::McpTools
//
////////////////////////////////////////////////////////////////////////////////

McpTools::McpTools (IInstanceDirectory & directory, ICassoLauncher & launcher, ChannelClient client, std::wstring scratchFolder) :
    m_directory     (directory),
    m_launcher      (launcher),
    m_client        (std::move (client)),
    m_scratchFolder (std::move (scratchFolder))
{
    if (m_client.name.empty())
    {
        m_client.name = kClientName;
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  McpTools::~McpTools
//
////////////////////////////////////////////////////////////////////////////////

McpTools::~McpTools() = default;





////////////////////////////////////////////////////////////////////////////////
//
//  McpTools::GetToolList
//
////////////////////////////////////////////////////////////////////////////////

JsonValue McpTools::GetToolList()
{
    std::vector<JsonValue>  tools;



    for (const Tool & tool : s_kTools)
    {
        JsonValue       schema;
        JsonParseError  error;
        HRESULT         hr     = JsonParser::Parse (tool.schema, schema, error);



        IGNORE_RETURN_VALUE (hr, S_OK);

        tools.push_back (JsonValue (std::vector<std::pair<std::string, JsonValue>> { { "name",        JsonValue (std::string (tool.name)) },
                                                                                     { "description", JsonValue (std::string (tool.description)) },
                                                                                     { "inputSchema", std::move (schema) } }));
    }

    return JsonValue (std::move (tools));
}





////////////////////////////////////////////////////////////////////////////////
//
//  McpTools::TryCall
//
////////////////////////////////////////////////////////////////////////////////

bool McpTools::TryCall (const std::string & name, const JsonValue & arguments, McpToolResult & result)
{
    result = McpToolResult();

    for (const Tool & tool : s_kTools)
    {
        if (name == tool.name)
        {
            m_call       = { name, arguments };
            m_isCallSent = false;

            if (m_channel != nullptr && !m_channel->IsClosed())
            {
                LogCall();
            }

            (this->*tool.handler) (arguments, result);
            return true;
        }
    }

    return false;
}





////////////////////////////////////////////////////////////////////////////////
//
//  McpTools::LogCall
//
//  The call in progress, once, to Casso's console: when it starts if a
//  channel is open, or else once one opens during it.
//
////////////////////////////////////////////////////////////////////////////////

void McpTools::LogCall()
{
    if (m_isCallSent || m_call.tool.empty() || m_channel == nullptr)
    {
        return;
    }

    m_isCallSent = m_channel->LogCall (m_call.tool, m_call.arguments);
}





////////////////////////////////////////////////////////////////////////////////
//
//  McpTools::EnsureAttached
//
//  The instance attached to while its channel is open; else the one this
//  server launched last, or the only one running.
//
////////////////////////////////////////////////////////////////////////////////

bool McpTools::EnsureAttached (McpToolResult & result)
{
    std::vector<uint32_t>  running;
    std::string            error;



    if (m_channel != nullptr && !m_channel->IsClosed())
    {
        return true;
    }

    m_channel.reset();
    running = m_directory.ListProcessIds();

    if (running.size() != 1)
    {
        result.Fail (running.empty() ? "No Casso with its debugger open is running. Call launch, or ask the user to open Casso's debugger."
                                     : "More than one Casso is running. Call list_instances, then attach to one.");
        return false;
    }

    if (!Connect (running.front(), error))
    {
        result.Fail (error);
        return false;
    }

    return true;
}





////////////////////////////////////////////////////////////////////////////////
//
//  McpTools::Connect
//
////////////////////////////////////////////////////////////////////////////////

bool McpTools::Connect (uint32_t processId, std::string & error)
{
    std::unique_ptr<IChannelClient>  client = m_directory.Connect (processId);
    std::unique_ptr<McpChannel>      channel;
    std::string                      hello;



    if (client == nullptr)
    {
        error = std::format ("Casso {} has no debug channel open to this user.", processId);
        return false;
    }

    channel = std::make_unique<McpChannel> (std::move (client));

    if (!channel->Hello (kHelloTimeoutMs, m_client, hello))
    {
        error = std::format ("Casso {} didn't answer on its debug channel.", processId);
        return false;
    }

    m_channel   = std::move (channel);
    m_processId = processId;

    LogCall();
    return true;
}





////////////////////////////////////////////////////////////////////////////////
//
//  McpTools::RunLine
//
////////////////////////////////////////////////////////////////////////////////

void McpTools::RunLine (const std::string & line, const std::string & mode, DWORD timeoutMs, uint64_t budget, bool overwrite, McpToolResult & result)
{
    McpChannelResult  channel;



    if (!EnsureAttached (result))
    {
        return;
    }

    m_channel->Execute (line, mode, budget, overwrite, timeoutMs, channel);
    ToResult (channel, result);
}





////////////////////////////////////////////////////////////////////////////////
//
//  McpTools::RunLine
//
////////////////////////////////////////////////////////////////////////////////

void McpTools::RunLine (const std::string & line, McpToolResult & result)
{
    RunLine (line, "applewin", kCommandTimeoutMs, kDefaultBudget, false, result);
}





////////////////////////////////////////////////////////////////////////////////
//
//  McpTools::ToResult
//
//  The reply's text as text content, and its data and stop as structured
//  content. A command that failed makes the result an error.
//
////////////////////////////////////////////////////////////////////////////////

void McpTools::ToResult (const McpChannelResult & channel, McpToolResult & result)
{
    std::string                                      text;
    std::vector<std::pair<std::string, JsonValue>>   members;
    std::string                                      reason;
    int                                              pc      = 0;



    for (const std::string & line : channel.text)
    {
        text += (text.empty() ? "" : "\n") + line;
    }

    if (channel.isClosed)
    {
        text += (text.empty() ? "" : "\n") + std::string ("The debug channel closed.");
        m_channel.reset();
    }
    else if (channel.isTimedOut)
    {
        text += (text.empty() ? "" : "\n") + std::string (channel.wasPaused ? "The run outlasted its timeout and was paused." : "No reply arrived before the timeout.");
    }
    else if (channel.status != "ok" && !channel.errorDetail.empty())
    {
        text += (text.empty() ? "" : "\n") + channel.errorLabel + ": " + AddAllowPathHint (channel.errorDetail);
    }

    if (channel.stop.has_value() && channel.stop->HasString ("reason", reason))
    {
        (void) channel.stop->HasInt ("pc", pc);
        text += (text.empty() ? "" : "\n") + std::format ("Stopped: {} at ${:04X}", reason, pc);
    }

    members.emplace_back ("status", JsonValue (channel.status.empty() ? std::string ("none") : channel.status));

    //  Claude Code displays the structured content in place of the text, so
    //  without this list a message's reply appears empty there.
    if (!channel.text.empty())
    {
        std::vector<JsonValue>  lines;



        for (const std::string & line : channel.text)
        {
            lines.push_back (JsonValue (line));
        }

        members.emplace_back ("text", JsonValue (std::move (lines)));
    }

    if (channel.data.has_value())
    {
        members.emplace_back ("data", *channel.data);
    }

    if (channel.stop.has_value())
    {
        members.emplace_back ("stop", *channel.stop);
    }

    result.AddText (text.empty() ? std::string ("Done.") : text);
    result.structured = JsonValue (std::move (members));
    result.isError    = !channel.IsOk();
}





////////////////////////////////////////////////////////////////////////////////
//
//  McpTools::AddMachineState
//
//  A paused machine doesn't read what is typed, so the tools that type or
//  wait add a line when it is paused.
//
////////////////////////////////////////////////////////////////////////////////

void McpTools::AddMachineState (McpToolResult & result)
{
    if (m_channel == nullptr)
    {
        return;
    }

    m_channel->Drain();

    if (m_channel->IsPaused())
    {
        result.AddText (std::format ("The machine is paused at ${:04X}. Call resume to let it run.", m_channel->GetPc()));
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  McpTools::GetString
//
////////////////////////////////////////////////////////////////////////////////

std::string McpTools::GetString (const JsonValue & arguments, const char * key, const std::string & fallback)
{
    std::string  value;



    return arguments.HasString (key, value) ? value : fallback;
}





////////////////////////////////////////////////////////////////////////////////
//
//  McpTools::GetInt
//
////////////////////////////////////////////////////////////////////////////////

int McpTools::GetInt (const JsonValue & arguments, const char * key, int fallback)
{
    int  value = 0;



    return arguments.HasInt (key, value) ? value : fallback;
}





////////////////////////////////////////////////////////////////////////////////
//
//  McpTools::TryGetCount
//
////////////////////////////////////////////////////////////////////////////////

bool McpTools::TryGetCount (const JsonValue & arguments, const char * key, uint64_t & count)
{
    static constexpr double  kMaxWhole = 9007199254740991.0;     // the largest a JSON number has exactly
    double                   value     = 0;



    if (!arguments.HasNumber (key, value) || value < 0 || value > kMaxWhole || value != std::floor (value))
    {
        return false;
    }

    count = (uint64_t) value;
    return true;
}





////////////////////////////////////////////////////////////////////////////////
//
//  McpTools::ListInstances
//
////////////////////////////////////////////////////////////////////////////////

void McpTools::ListInstances (const JsonValue &, McpToolResult & result)
{
    std::vector<ListedInstance>  instances = InstanceLister::List (m_directory);
    std::vector<JsonValue>       rows;



    for (const ListedInstance & each : instances)
    {
        rows.push_back (JsonValue (std::vector<std::pair<std::string, JsonValue>> { { "pid",      JsonValue ((double) each.processId) },
                                                                                    { "title",    JsonValue (each.title) },
                                                                                    { "machine",  JsonValue (each.machine) },
                                                                                    { "disks",    ChannelProtocol::MakeDisks (each.disks) },
                                                                                    { "attached", JsonValue (each.processId == m_processId && m_channel != nullptr) } }));
    }

    result.AddText (instances.empty() ? std::string ("No Casso with its debugger open is running.") : InstanceLister::Format (instances));
    result.structured = JsonValue (std::vector<std::pair<std::string, JsonValue>> { { "instances", JsonValue (std::move (rows)) } });
}





////////////////////////////////////////////////////////////////////////////////
//
//  McpTools::AddAllowPathHint
//
//  An extra folder fixes only a path outside the allowed folders, not one
//  that is relative, on the network or a device.
//
////////////////////////////////////////////////////////////////////////////////

std::string McpTools::AddAllowPathHint (const std::string & reason)
{
    static constexpr const char *  kHint = "\nStart this server with --allow-path <folder>, as in CassoCli mcp --allow-path C:\\Work, to allow another folder.";



    return reason.find (kOutsideAllowedFolders) != std::string::npos ? reason + kHint : reason;
}





////////////////////////////////////////////////////////////////////////////////
//
//  McpTools::Launch
//
//  Casso's channel opens with its debugger window, a moment after the
//  process starts, so the directory is looked at until it lists the process.
//  A dialog open at startup, such as the ROM downloads, delays the channel
//  until it closes.
//
//  A disk image is checked against the client's allowed folders here: the
//  command line mounts it without the channel, and a mounted disk's folder
//  is then one of the allowed folders.
//
//  A temporary launch doesn't open a dialog, so what Casso would report in one is
//  checked before it starts.
//
////////////////////////////////////////////////////////////////////////////////

void McpTools::Launch (const JsonValue & arguments, McpToolResult & result)
{
    std::wstring            commandLine = L"--debugger";
    std::string             error;
    std::string             savedState;
    TemporaryLaunchRequest  request;
    std::string             problem;
    bool                    isTemporary = false;
    uint32_t                processId   = 0;
    ULONGLONG               waited      = 0;
    ULONGLONG               total       = 0;
    std::string             dialog;
    std::vector<uint32_t>   running;



    (void) arguments.HasBool ("temporary", isTemporary);

    if (isTemporary && GetString (arguments, "disk1").empty())
    {
        result.Fail ("A temporary launch requires disk1, the image the machine boots.");
        return;
    }

    for (const auto & [key, flag] : { std::pair { "title", L"--title" }, std::pair { "machine", L"--machine" },
                                      std::pair { "disk1", isTemporary ? L"--launch" : L"--disk1" }, std::pair { "disk2", L"--disk2" } })
    {
        std::string        value  = GetString (arguments, key);
        bool               isDisk = std::string_view (key).starts_with ("disk");
        HostAccessVerdict  verdict;



        if (!value.empty() && isDisk && m_resolver != nullptr)
        {
            verdict = HostAccessPolicy (*m_resolver, m_client.allowPaths).Check (TextEncoding::NarrowToWide (value), HostAccess::Read, false);

            if (!verdict.isAllowed)
            {
                result.Fail (AddAllowPathHint (verdict.reason));
                return;
            }
        }

        if (!value.empty())
        {
            commandLine += std::format (L" {} {}", flag, CommandLineQuoting::QuoteArgument (TextEncoding::NarrowToWide (value)));
        }
    }

    if (isTemporary)
    {
        request = { GetString (arguments, "machine"), GetString (arguments, "disk1"), GetString (arguments, "disk2") };
        problem = m_launcher.FindTemporaryProblem (request);

        if (!problem.empty())
        {
            result.Fail (problem);
            return;
        }

        savedState   = "keep";
        commandLine += L" --no-downloads";
    }
    else if (!TryGetSavedState (arguments, "ask", savedState, error))
    {
        result.Fail (error);
        return;
    }
    else
    {
        commandLine += std::format (L" --saved-state {}", TextEncoding::NarrowToWide (savedState));
    }

    processId = m_launcher.Launch (commandLine, error);

    if (processId == 0)
    {
        result.Fail (error);
        return;
    }

    m_launched[processId] = savedState;

    //  The time a dialog is open, such as the ROM downloads, doesn't count
    //  toward the timeout, up to kLaunchDialogTimeoutMs in all.
    for (waited = 0, total = 0; waited < kLaunchTimeoutMs && total < kLaunchDialogTimeoutMs; total += kPollMs)
    {
        running = m_directory.ListProcessIds();

        if (std::ranges::find (running, processId) != running.end() && Connect (processId, error))
        {
            result.AddText (std::format ("Casso {} started with its debugger open.", processId));
            result.structured = JsonValue (std::vector<std::pair<std::string, JsonValue>> { { "pid", JsonValue ((double) processId) } });
            return;
        }

        if (!m_launcher.IsRunning (processId))
        {
            result.Fail (std::format ("Casso {} exited before its debug channel opened.", processId));
            return;
        }

        dialog = m_launcher.GetOpenDialog (processId);

        if (dialog.empty())
        {
            waited += kPollMs;
        }

        m_launcher.Wait (kPollMs);
    }

    if (!dialog.empty())
    {
        result.Fail (std::format ("Casso {} started, but its \"{}\" dialog has been open for {} seconds. Its debug channel opens after the dialog closes.",
                                  processId, dialog, kLaunchDialogTimeoutMs / 1000));
        return;
    }

    result.Fail (std::format ("Casso {} started, but its debug channel didn't open within {} seconds.", processId, kLaunchTimeoutMs / 1000));
}





////////////////////////////////////////////////////////////////////////////////
//
//  McpTools::TryGetSavedState
//
////////////////////////////////////////////////////////////////////////////////

bool McpTools::TryGetSavedState (
    const JsonValue    & arguments,
    const std::string  & fallback,
    std::string        & savedState,
    std::string        & error)
{
    bool  isValid = true;



    savedState = GetString (arguments, "saved_state", fallback);

    if (savedState != "keep" && savedState != "replace" && savedState != "ask")
    {
        error   = std::format ("saved_state is keep, replace or ask, not \"{}\".", savedState);
        isValid = false;
    }

    return isValid;
}





////////////////////////////////////////////////////////////////////////////////
//
//  McpTools::Attach
//
////////////////////////////////////////////////////////////////////////////////

void McpTools::Attach (const JsonValue & arguments, McpToolResult & result)
{
    int          processId = GetInt (arguments, "pid", 0);
    std::string  error;



    if (processId <= 0)
    {
        result.Fail ("attach requires a pid.");
        return;
    }

    m_channel.reset();

    if (!Connect ((uint32_t) processId, error))
    {
        result.Fail (error);
        return;
    }

    result.AddText (std::format ("Attached to Casso {}.", processId));
}





////////////////////////////////////////////////////////////////////////////////
//
//  McpTools::Close
//
//  EXIT with the two choices, then the process waited for. A Casso
//  the user started stays open.
//
////////////////////////////////////////////////////////////////////////////////

void McpTools::Close (const JsonValue & arguments, McpToolResult & result)
{
    uint32_t           processId  = m_processId;
    McpChannelResult   channel;
    ULONGLONG          waited     = 0;
    std::string        savedState;
    std::string        disks      = GetString (arguments, "unsaved_disks", "copy");
    std::string        error;
    std::string        text;



    if (m_channel == nullptr || !m_launched.contains (processId))
    {
        result.Fail ("close only closes a Casso this server launched.");
        return;
    }

    if (!TryGetSavedState (arguments, m_launched[processId], savedState, error))
    {
        result.Fail (error);
        return;
    }

    if (disks != "copy" && disks != "discard" && disks != "fail")
    {
        result.Fail (std::format ("unsaved_disks is copy, discard or fail, not \"{}\".", disks));
        return;
    }

    text = std::format ("EXIT {} {}", savedState, disks);
    std::ranges::transform (text, text.begin(), [] (char c) { return (char) std::toupper ((unsigned char) c); });

    m_channel->Execute (text, "applewin", kDefaultBudget, false, kCommandTimeoutMs, channel);

    //  Casso is open and attached after a disk that couldn't be saved.
    if (channel.status == "error")
    {
        ToResult (channel, result);
        return;
    }

    m_channel.reset();

    for (waited = 0; waited < kCloseTimeoutMs && m_launcher.IsRunning (processId); waited += kPollMs)
    {
        m_launcher.Wait (kPollMs);
    }

    if (m_launcher.IsRunning (processId))
    {
        result.Fail (std::format ("Casso {} is open, possibly behind a dialog box that opened on closing.", processId));
        return;
    }

    m_launched.erase (processId);
    m_processId = 0;

    //  The reply's first line is about the close, and the rest are the disks
    //  that weren't saved to their files.
    text = std::format ("Casso {} closed.", processId);

    for (size_t i = 1; i < channel.text.size(); i++)
    {
        text += "\n" + channel.text[i];
    }

    result.AddText (text);
}





////////////////////////////////////////////////////////////////////////////////
//
//  McpTools::Command
//
////////////////////////////////////////////////////////////////////////////////

void McpTools::Command (const JsonValue & arguments, McpToolResult & result)
{
    std::string  line      = GetString (arguments, "line");
    bool         overwrite = false;



    if (line.empty())
    {
        result.Fail ("command requires a line.");
        return;
    }

    (void) arguments.HasBool ("overwrite", overwrite);

    RunLine (line, GetString (arguments, "mode", "applewin"), (DWORD) kDefaultRunSeconds * 1000, kDefaultBudget, overwrite, result);
}





////////////////////////////////////////////////////////////////////////////////
//
//  McpTools::Run
//
////////////////////////////////////////////////////////////////////////////////

void McpTools::Run (const JsonValue & arguments, McpToolResult & result)
{
    std::string  until   = GetString (arguments, "until");
    int          seconds = std::clamp (GetInt (arguments, "timeout_seconds", kDefaultRunSeconds), 1, kMaxRunSeconds);
    int          budget  = GetInt (arguments, "max_cycles", 0);



    RunLine (until.empty() ? std::string ("G") : "G " + until, "applewin", (DWORD) seconds * 1000,
             (budget > 0) ? (uint64_t) budget : kDefaultBudget, false, result);
}





////////////////////////////////////////////////////////////////////////////////
//
//  McpTools::Resume
//
////////////////////////////////////////////////////////////////////////////////

void McpTools::Resume (const JsonValue &, McpToolResult & result)
{
    McpChannelResult  channel;



    if (!EnsureAttached (result))
    {
        return;
    }

    m_channel->Start ("G", "applewin", kCommandTimeoutMs, channel);
    ToResult (channel, result);
}





////////////////////////////////////////////////////////////////////////////////
//
//  McpTools::Pause
//
////////////////////////////////////////////////////////////////////////////////

void McpTools::Pause (const JsonValue &, McpToolResult & result)
{
    RunLine ("PAUSE", result);
}





////////////////////////////////////////////////////////////////////////////////
//
//  McpTools::Step
//
////////////////////////////////////////////////////////////////////////////////

void McpTools::Step (const JsonValue & arguments, McpToolResult & result)
{
    std::string  kind  = GetString (arguments, "kind", "into");
    int          count = std::max (1, GetInt (arguments, "count", 1));
    std::string  unit  = GetString (arguments, "unit");
    std::string  verb  = (kind == "over") ? "P" : (kind == "out") ? "RTS" : (kind == "into") ? "T" : "";



    if (verb.empty())
    {
        result.Fail ("step's kind is into, over or out.");
        return;
    }

    if (!unit.empty() && unit != "6502" && unit != "pcode" && unit != "line")
    {
        result.Fail ("step's unit is 6502, pcode, or line.");
        return;
    }

    if (!unit.empty())
    {
        RunLine ("PASCAL STEP " + unit, result);

        if (result.isError)
        {
            return;
        }

        result = McpToolResult();
    }

    RunLine (std::format ("{}{} {}", GetCpuPrefix (arguments), verb, DiskBreakSpecText::FormatHex ((uint32_t) count)), "applewin", (DWORD) kDefaultRunSeconds * 1000, kDefaultBudget, false, result);
}





////////////////////////////////////////////////////////////////////////////////
//
//  McpTools::Registers
//
////////////////////////////////////////////////////////////////////////////////

void McpTools::Registers (const JsonValue & arguments, McpToolResult & result)
{
    RunLine (GetCpuPrefix (arguments) + "R", result);
}





////////////////////////////////////////////////////////////////////////////////
//
//  McpTools::SetRegisters
//
//  One R command for each register given, in the order of kNames. The first
//  that fails is the result; otherwise the last, which lists the
//  registers as they then are.
//
////////////////////////////////////////////////////////////////////////////////

void McpTools::SetRegisters (const JsonValue & arguments, McpToolResult & result)
{
    static constexpr const char  * kNames[] = { "a",  "x",  "y",  "s",  "p", "pc", "af", "bc", "de", "hl", "ix", "iy",
                                                "sp", "f",  "b",  "c",  "d", "e",  "h",  "l",  "i",  "r",  "z" };
    std::vector<std::string>       lines;
    std::string                    text;
    std::string                    prefix   = GetCpuPrefix (arguments);
    int                            number   = 0;



    for (const char * name : kNames)
    {
        std::string  upper = name;



        std::ranges::transform (upper, upper.begin(), [] (char c) { return (char) std::toupper ((unsigned char) c); });

        if (arguments.HasString (name, text) && !text.empty())
        {
            lines.push_back (std::format ("{}R {} {}", prefix, upper, text));
        }
        else if (arguments.HasInt (name, number))
        {
            //  A bare 803 could be decimal or hex, so only hex text is taken.
            result.Fail (std::format ("Give {} as hex text, such as \"0803\", not as a number.", name));
            return;
        }
    }

    if (lines.empty())
    {
        result.Fail ("set_registers requires at least one register.");
        return;
    }

    for (const std::string & line : lines)
    {
        result = McpToolResult();
        RunLine (line, result);

        if (result.isError)
        {
            return;
        }
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  McpTools::BreakpointMessages
//
//  This server reads the channel only during a call, so it doesn't take the
//  log notifications a logging breakpoint sends; BPLOGS lists the session's
//  recent messages.
//
////////////////////////////////////////////////////////////////////////////////

void McpTools::BreakpointMessages (const JsonValue & arguments, McpToolResult & result)
{
    int  count = std::clamp (GetInt (arguments, "count", 20), 1, 1000);



    RunLine (std::format ("BPLOGS {}", count), result);
}





////////////////////////////////////////////////////////////////////////////////
//
//  McpTools::GetBankPrefix
//
//  The bank argument as an address prefix ("AUX:"), or empty when the
//  argument is absent.
//
////////////////////////////////////////////////////////////////////////////////

std::string McpTools::GetBankPrefix (const JsonValue & arguments)
{
    std::string  bank = GetString (arguments, "bank");



    return bank.empty() ? std::string() : bank + ":";
}





////////////////////////////////////////////////////////////////////////////////
//
//  McpTools::GetCpuPrefix
//
//  The cpu argument as a prefix for the whole line, or empty when the argument
//  is absent.
//
////////////////////////////////////////////////////////////////////////////////

std::string McpTools::GetCpuPrefix (const JsonValue & arguments)
{
    std::string  cpu = GetString (arguments, "cpu");



    if (cpu.empty())
    {
        return std::string();
    }

    return (_stricmp (cpu.c_str(), "z80") == 0) ? "Z80:" : "M6502:";
}





////////////////////////////////////////////////////////////////////////////////
//
//  McpTools::ReadMemory
//
////////////////////////////////////////////////////////////////////////////////

void McpTools::ReadMemory (const JsonValue & arguments, McpToolResult & result)
{
    std::string  address = GetString (arguments, "address");
    int          length  = std::clamp (GetInt (arguments, "length", 16), 1, kMaxReadLength);



    if (address.empty())
    {
        result.Fail ("read_memory requires an address.");
        return;
    }

    RunLine (std::format ("D {}{},{}", GetBankPrefix (arguments), address, DiskBreakSpecText::FormatHex ((uint32_t) length)), result);
}





////////////////////////////////////////////////////////////////////////////////
//
//  McpTools::WriteMemory
//
////////////////////////////////////////////////////////////////////////////////

void McpTools::WriteMemory (const JsonValue & arguments, McpToolResult & result)
{
    std::string        address = GetString (arguments, "address");
    const JsonValue  * bytes   = nullptr;
    std::string        line;



    if (address.empty() || !arguments.HasArray ("bytes", bytes) || bytes->GetArraySize() == 0)
    {
        result.Fail ("write_memory requires an address and bytes.");
        return;
    }

    line = "MEB " + GetBankPrefix (arguments) + address;

    for (size_t i = 0; i < bytes->GetArraySize(); i++)
    {
        const JsonValue  & each = bytes->GetArrayElement (i);

        if (each.GetType() != JsonType::Number || each.GetNumber() != std::floor (each.GetNumber()) || each.GetNumber() < 0 || each.GetNumber() > 0xFF)
        {
            result.Fail ("write_memory's bytes are integers from 0 to 255.");
            return;
        }

        line += std::format (" {:02X}", each.GetInt());
    }

    RunLine (line, result);
}





////////////////////////////////////////////////////////////////////////////////
//
//  McpTools::Disassemble
//
////////////////////////////////////////////////////////////////////////////////

void McpTools::Disassemble (const JsonValue & arguments, McpToolResult & result)
{
    std::string  address = GetString (arguments, "address");
    int          length  = GetInt (arguments, "length", 0);
    std::string  line;



    //  A bare U continues from the last listing, so no address is the PC.
    if (address.empty())
    {
        address = "PC";
    }

    line = GetCpuPrefix (arguments) + "U " + address + ((length > 0) ? "," + DiskBreakSpecText::FormatHex ((uint32_t) std::min (length, kMaxReadLength)) : std::string());

    RunLine (line, result);
}





////////////////////////////////////////////////////////////////////////////////
//
//  McpTools::Trace
//
//  The entries are in the structured content as fields, so the text is one
//  line about the window and not the entries again.
//
////////////////////////////////////////////////////////////////////////////////

void McpTools::Trace (const JsonValue & arguments, McpToolResult & result)
{
    int               count     = std::clamp (GetInt (arguments, "count", kDefaultTraceEntries), 1, kMaxTraceEntries);
    uint64_t          first     = 0;
    uint64_t          cycle     = 0;
    double            number    = 0;
    bool              hasFirst  = arguments.HasNumber ("first",      number);
    bool              hasCycle  = arguments.HasNumber ("from_cycle", number);
    std::string       line      = std::format ("HISTORY LAST {}", count);
    std::string       summary;
    McpChannelResult  channel;



    if (hasFirst && hasCycle)
    {
        result.Fail ("trace takes first or from_cycle, not both.");
        return;
    }

    if ((hasFirst && !TryGetCount (arguments, "first", first)) || (hasCycle && !TryGetCount (arguments, "from_cycle", cycle)))
    {
        result.Fail ("first and from_cycle are whole numbers, 0 or more.");
        return;
    }

    if (hasFirst)
    {
        line = std::format ("HISTORY AT {} {}", first, count);
    }
    else if (hasCycle)
    {
        line = std::format ("HISTORY {} {}", cycle, count);
    }

    if (!EnsureAttached (result))
    {
        return;
    }

    m_channel->Execute (line, "applewin", kDefaultBudget, false, (DWORD) kDefaultRunSeconds * 1000, channel);
    summary = channel.IsOk() ? GetTraceSummary (channel.data) : std::string();

    if (!summary.empty())
    {
        channel.text = { summary };
    }

    ToResult (channel, result);
}





////////////////////////////////////////////////////////////////////////////////
//
//  McpTools::GetTraceSummary
//
////////////////////////////////////////////////////////////////////////////////

std::string McpTools::GetTraceSummary (const std::optional<JsonValue> & data)
{
    const JsonValue  * entries = nullptr;
    uint64_t           first   = 0;
    uint64_t           total   = 0;
    uint64_t           next    = 0;



    if (!data.has_value() || !data->HasArray ("entries", entries) || !TryGetCount (*data, "first", first) || !TryGetCount (*data, "total", total))
    {
        return std::string();
    }

    if (total == 0)
    {
        return "The trace is empty. Call command with the line HISTORY ON to start one.";
    }

    if (entries->GetArraySize() == 0)
    {
        return std::format ("No entries there. The trace has {}, the newest at index {}.", total, total - 1);
    }

    return std::format ("Entries {} to {} of {}. {}", first, first + entries->GetArraySize() - 1, total,
                        TryGetCount (*data, "next", next) ? std::format ("For the ones after them, pass first {}.", next) : std::string ("The last one is the newest."));
}





////////////////////////////////////////////////////////////////////////////////
//
//  McpTools::Pascal
//
//  The PASCAL command for a part of a stopped Pascal program.
//
////////////////////////////////////////////////////////////////////////////////

void McpTools::Pascal (const JsonValue & arguments, McpToolResult & result)
{
    static constexpr std::pair<const char *, const char *>  kCommands[] =
    {
        { "where",     "PASCAL"           }, { "segments",  "PASCAL SEGMENTS"  }, { "registers", "PASCAL REGISTERS" }, { "stack",  "PASCAL STACK" },
        { "variables", "PASCAL VARIABLES" }, { "pcode",     "PASCAL PCODE"     }, { "decompile", "PASCAL DECOMPILE" }, { "labels", "PASCAL LABEL" },
    };
    std::string  show      = GetString (arguments, "show", "where");
    int          frame     = GetInt    (arguments, "frame",     0);
    int          segment   = GetInt    (arguments, "segment",   -1);
    int          procedure = GetInt    (arguments, "procedure", 0);
    auto         found     = std::ranges::find_if (kCommands, [&show] (const auto & each) { return show == each.first; });
    std::string  line;



    if (found == std::end (kCommands))
    {
        result.Fail ("pascal shows where, segments, registers, stack, variables, pcode, decompile, or labels.");
        return;
    }

    if ((segment >= 0) != (procedure > 0))
    {
        result.Fail ("pascal takes a segment and a procedure together.");
        return;
    }

    line = found->second;

    if (show == "variables" && frame > 0)
    {
        line += std::format (" {}", frame);
    }
    else if ((show == "pcode" || show == "decompile") && procedure > 0)
    {
        line += std::format (" {} {}", segment, procedure);
    }

    RunLine (line, result);
}





////////////////////////////////////////////////////////////////////////////////
//
//  McpTools::SetBreakpoint
//
////////////////////////////////////////////////////////////////////////////////

void McpTools::SetBreakpoint (const JsonValue & arguments, McpToolResult & result)
{
    std::string  location  = GetString (arguments, "location");
    std::string  condition = GetString (arguments, "condition");



    if (location.empty())
    {
        result.Fail ("set_breakpoint requires a location.");
        return;
    }

    RunLine (GetCpuPrefix (arguments) + "BP " + location + (condition.empty() ? std::string() : " IF " + condition), result);
}





////////////////////////////////////////////////////////////////////////////////
//
//  McpTools::ClearBreakpoint
//
////////////////////////////////////////////////////////////////////////////////

void McpTools::ClearBreakpoint (const JsonValue & arguments, McpToolResult & result)
{
    bool  all = false;
    int   id  = GetInt (arguments, "id", -1);



    (void) arguments.HasBool ("all", all);

    if (!all && id < 0)
    {
        result.Fail ("clear_breakpoint requires an id, or all.");
        return;
    }

    RunLine (all ? std::string ("BPC *") : std::format ("BPC {}", id), result);
}





////////////////////////////////////////////////////////////////////////////////
//
//  McpTools::ListBreakpoints
//
////////////////////////////////////////////////////////////////////////////////

void McpTools::ListBreakpoints (const JsonValue &, McpToolResult & result)
{
    RunLine ("BPL", result);
}





////////////////////////////////////////////////////////////////////////////////
//
//  McpTools::Reset
//
////////////////////////////////////////////////////////////////////////////////

void McpTools::Reset (const JsonValue & arguments, McpToolResult & result)
{
    RunLine ((GetString (arguments, "kind", "soft") == "power") ? "RESET POWER" : "RESET SOFT", result);
    AddMachineState (result);
}





////////////////////////////////////////////////////////////////////////////////
//
//  McpTools::TypeText
//
////////////////////////////////////////////////////////////////////////////////

void McpTools::TypeText (const JsonValue & arguments, McpToolResult & result)
{
    std::string  text    = GetString (arguments, "text");
    int          seconds = std::clamp (GetInt (arguments, "timeout_seconds", kDefaultRunSeconds), 1, kMaxRunSeconds);
    bool         wait    = true;



    if (text.empty())
    {
        result.Fail ("type_text requires text.");
        return;
    }

    (void) arguments.HasBool ("wait", wait);

    RunLine ("PASTE " + EscapePaste (text), result);

    if (result.isError || m_channel == nullptr)
    {
        return;
    }

    m_channel->Drain();

    if (!wait || m_channel->IsPaused())
    {
        AddMachineState (result);
        return;
    }

    WaitForPaste (seconds, result);
}





////////////////////////////////////////////////////////////////////////////////
//
//  McpTools::WaitForPaste
//
//  PASTE with no text returns the characters the guest hasn't read. Send it
//  until none are left or the time is up.
//
////////////////////////////////////////////////////////////////////////////////

void McpTools::WaitForPaste (int seconds, McpToolResult & result)
{
    McpChannelResult  channel;
    ULONGLONG         waited = 0;
    unsigned long     left   = 0;



    for (;;)
    {
        m_channel->Query ("PASTE", kCommandTimeoutMs, channel);

        if (!channel.IsOk() || channel.text.empty())
        {
            result = McpToolResult();
            ToResult (channel, result);
            return;
        }

        left = std::strtoul (channel.text[0].c_str(), nullptr, 10);

        if (left == 0)
        {
            result.AddText ("The guest has read all of the text.");
            return;
        }

        if (waited >= (ULONGLONG) seconds * 1000)
        {
            result.Fail (std::format ("{} characters left to type after {} seconds.", left, seconds));
            return;
        }

        m_launcher.Wait (kPollMs);
        waited += kPollMs;
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  McpTools::EscapePaste
//
////////////////////////////////////////////////////////////////////////////////

std::string McpTools::EscapePaste (const std::string & text)
{
    std::string  escaped = "\"";



    for (size_t i = 0; i < text.size(); i++)
    {
        char  ch = text[i];



        if (ch == '\r' && i + 1 < text.size() && text[i + 1] == '\n')
        {
            continue;
        }

        switch (ch)
        {
        case '\r':
        case '\n': escaped += "\\n";  break;
        case '\t': escaped += "\\t";  break;
        case '"':  escaped += "\\\""; break;
        case '\\': escaped += "\\\\"; break;
        default:   escaped += ch;     break;
        }
    }

    return escaped + "\"";
}





////////////////////////////////////////////////////////////////////////////////
//
//  McpTools::PressKeys
//
//  Codes run together go as one KEY line; Ctrl+Reset sends what came before
//  it, then the reset.
//
////////////////////////////////////////////////////////////////////////////////

void McpTools::PressKeys (const JsonValue & arguments, McpToolResult & result)
{
    const JsonValue           * keys   = nullptr;
    std::vector<Byte>           codes;
    std::vector<std::string>    lines;
    std::string                 error;
    std::string                 text;
    std::string                 line;



    if (!arguments.HasArray ("keys", keys) || keys->GetArraySize() == 0)
    {
        result.Fail ("press_keys requires keys.");
        return;
    }

    for (size_t i = 0; i < keys->GetArraySize(); i++)
    {
        if (!TryAddKey (keys->GetArrayElement (i).GetString(), codes, lines, error))
        {
            result.Fail (error);
            return;
        }
    }

    if (!codes.empty())
    {
        line = "KEY";

        for (Byte code : codes)
        {
            line += std::format (" {:02X}", code);
        }

        lines.push_back (line);
    }

    for (const std::string & each : lines)
    {
        McpToolResult  step;



        RunLine (each, step);

        if (step.isError)
        {
            result = std::move (step);
            return;
        }
    }

    result.AddText (std::format ("Pressed {} key{}.", keys->GetArraySize(), (keys->GetArraySize() == 1) ? "" : "s"));
    AddMachineState (result);
}





////////////////////////////////////////////////////////////////////////////////
//
//  McpTools::TryAddKey
//
//  The codes are what the keyboard latch reads, the high bit set.
//
////////////////////////////////////////////////////////////////////////////////

bool McpTools::TryAddKey (const std::string & key, std::vector<Byte> & codes, std::vector<std::string> & lines, std::string & error)
{
    static constexpr std::pair<const char *, Byte>  kNamed[] =
    {
        { "RETURN", 0x8D }, { "ENTER", 0x8D }, { "ESCAPE", 0x9B }, { "ESC", 0x9B }, { "TAB", 0x89 }, { "SPACE", 0xA0 },
        { "DELETE", 0xFF }, { "LEFT", 0x88 }, { "BACKSPACE", 0x88 }, { "RIGHT", 0x95 }, { "UP", 0x8B }, { "DOWN", 0x8A },
    };
    std::string  upper = key;
    std::string  line;



    std::ranges::transform (upper, upper.begin(), [] (char c) { return (char) std::toupper ((unsigned char) c); });

    if (upper == "CTRL+RESET" || upper == "CONTROL+RESET")
    {
        if (!codes.empty())
        {
            line = "KEY";

            for (Byte code : codes)
            {
                line += std::format (" {:02X}", code);
            }

            lines.push_back (line);
            codes.clear();
        }

        lines.push_back ("RESET SOFT");
        return true;
    }

    for (const auto & [name, code] : kNamed)
    {
        if (upper == name)
        {
            codes.push_back (code);
            return true;
        }
    }

    if ((upper.starts_with ("CTRL+") && upper.size() == 6) || (upper.starts_with ("CONTROL+") && upper.size() == 9))
    {
        char  letter = upper.back();



        if (letter >= '@' && letter <= '_')
        {
            codes.push_back ((Byte) ((letter & 0x1F) | 0x80));
            return true;
        }
    }

    if (key.size() == 1 && key[0] >= ' ' && key[0] <= '~')
    {
        codes.push_back ((Byte) (key[0] | 0x80));
        return true;
    }

    error = std::format ("press_keys has no key \"{}\".", key);
    return false;
}





////////////////////////////////////////////////////////////////////////////////
//
//  McpTools::InsertDisk
//
////////////////////////////////////////////////////////////////////////////////

void McpTools::InsertDisk (const JsonValue & arguments, McpToolResult & result)
{
    std::string  path  = GetString (arguments, "path");
    int          drive = GetInt (arguments, "drive", 1);



    if (path.empty() || drive < 1 || drive > DebugDiskState::kDriveCount)
    {
        result.Fail ("insert_disk requires a path, and a drive from 1 to 4.");
        return;
    }

    RunLine (std::format ("DISK INSERT D{} \"{}\"", drive, path), result);
}





////////////////////////////////////////////////////////////////////////////////
//
//  McpTools::EjectDisk
//
////////////////////////////////////////////////////////////////////////////////

void McpTools::EjectDisk (const JsonValue & arguments, McpToolResult & result)
{
    int  drive = GetInt (arguments, "drive", 1);



    if (drive < 1 || drive > DebugDiskState::kDriveCount)
    {
        result.Fail ("eject_disk requires a drive from 1 to 4.");
        return;
    }

    RunLine (std::format ("DISK EJECT D{}", drive), result);
}





////////////////////////////////////////////////////////////////////////////////
//
//  McpTools::ReadScreen
//
////////////////////////////////////////////////////////////////////////////////

void McpTools::ReadScreen (const JsonValue &, McpToolResult & result)
{
    RunLine ("SCREEN", result);
}





////////////////////////////////////////////////////////////////////////////////
//
//  McpTools::ReadPanel
//
////////////////////////////////////////////////////////////////////////////////

void McpTools::ReadPanel (const JsonValue & arguments, McpToolResult & result)
{
    std::string  panel = GetString (arguments, "panel");



    RunLine (panel.empty() ? std::string ("PANEL LIST") : "PANEL SHOW " + panel, result);
}





////////////////////////////////////////////////////////////////////////////////
//
//  McpTools::Screenshot
//
//  SCREENSHOT writes a file in the scratch folder, or with none the temporary
//  folder, which this process shares with Casso; its bytes come back as the
//  image, and the file is deleted. The scratch folder is one of the client's
//  allowed folders, so Casso's file access policy lets the write through.
//
////////////////////////////////////////////////////////////////////////////////

void McpTools::Screenshot (const JsonValue &, McpToolResult & result)
{
    wchar_t              folder[MAX_PATH] = {};
    std::wstring         base;
    std::wstring         path;
    std::ifstream        file;
    std::vector<Byte>    png;
    McpToolResult        shot;



    GetTempPathW (MAX_PATH, folder);

    base = m_scratchFolder.empty() ? std::wstring (folder) : m_scratchFolder + L"\\";
    path = std::format (L"{}casso-mcp-{}-{}.png", base, GetCurrentProcessId(), GetTickCount64());

    RunLine ("SCREENSHOT \"" + TextEncoding::WideToNarrow (path) + "\"", shot);

    if (shot.isError)
    {
        result = std::move (shot);
        return;
    }

    file.open (path, std::ios::binary);
    png.assign (std::istreambuf_iterator<char> (file), std::istreambuf_iterator<char>());
    file.close();
    DeleteFileW (path.c_str());

    if (png.empty())
    {
        result.Fail ("The screenshot file could not be read.");
        return;
    }

    result.AddImage (EncodeBase64 (png), "image/png");
    result.structured = shot.structured;
}





////////////////////////////////////////////////////////////////////////////////
//
//  McpTools::Wait
//
////////////////////////////////////////////////////////////////////////////////

void McpTools::Wait (const JsonValue & arguments, McpToolResult & result)
{
    double  seconds = 0.0;



    if (!arguments.HasNumber ("seconds", seconds) || seconds < 0.0)
    {
        result.Fail ("wait requires a number of seconds.");
        return;
    }

    seconds = std::min (seconds, (double) kMaxWaitSeconds);
    m_launcher.Wait ((DWORD) (seconds * 1000.0));
    result.AddText (std::format ("Waited {} seconds.", seconds));
    AddMachineState (result);
}





////////////////////////////////////////////////////////////////////////////////
//
//  McpTools::EncodeBase64
//
////////////////////////////////////////////////////////////////////////////////

std::string McpTools::EncodeBase64 (const std::vector<Byte> & bytes)
{
    static constexpr char  kAlphabet[] = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
    std::string            text;
    size_t                 i           = 0;



    text.reserve ((bytes.size() + 2) / 3 * 4);

    for (i = 0; i + 2 < bytes.size(); i += 3)
    {
        uint32_t  group = ((uint32_t) bytes[i] << 16) | ((uint32_t) bytes[i + 1] << 8) | bytes[i + 2];



        text += kAlphabet[(group >> 18) & 0x3F];
        text += kAlphabet[(group >> 12) & 0x3F];
        text += kAlphabet[(group >>  6) & 0x3F];
        text += kAlphabet[group & 0x3F];
    }

    if (i < bytes.size())
    {
        uint32_t  group = (uint32_t) bytes[i] << 16;



        group |= (i + 1 < bytes.size()) ? ((uint32_t) bytes[i + 1] << 8) : 0;

        text += kAlphabet[(group >> 18) & 0x3F];
        text += kAlphabet[(group >> 12) & 0x3F];
        text += (i + 1 < bytes.size()) ? kAlphabet[(group >> 6) & 0x3F] : '=';
        text += '=';
    }

    return text;
}
