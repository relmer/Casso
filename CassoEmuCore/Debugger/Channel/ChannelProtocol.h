#pragma once

#include "Debugger/Reply.h"

class JsonValue;





////////////////////////////////////////////////////////////////////////////////
//
//  ChannelRequestType
//
////////////////////////////////////////////////////////////////////////////////

enum class ChannelRequestType
{
    Hello,
    Command,
    Pause,
    McpCall,
};





////////////////////////////////////////////////////////////////////////////////
//
//  ChannelRequest
//
//  One record a client sent. `mode` and `budget` are absent unless the client
//  gave them, which is the difference between "use the session's" and "use
//  this one for this line".
//
////////////////////////////////////////////////////////////////////////////////

struct ChannelRequest
{
    ChannelRequestType          type     = ChannelRequestType::Command;
    int64_t                     id       = 0;
    std::string                 line;
    std::optional<CommandMode>  mode;
    std::optional<uint64_t>     budget;

    // command only: a write may replace a file that exists.
    bool                        overwrite = false;

    // command only: false omits an MCP client's status poll from the
    // console's log of its calls.
    bool                        isLogged  = true;

    // mcpCall only: the tool and its arguments as JSON text, for the
    // console's log of the client's calls.
    std::string                 tool;
    std::string                 arguments;

    // hello only, and all optional. A hello without the folders has the
    // default: no extra folders.
    std::string                client;
    int                        protocol = 0;
    std::vector<std::wstring>  allowPaths;
    bool                       logs     = false;
};





////////////////////////////////////////////////////////////////////////////////
//
//  ChannelClient
//
//  What a client's hello set for the client's commands: its name for the
//  console and the folders it may read and write besides the default ones.
//  A client that sent no hello has the defaults.
//
////////////////////////////////////////////////////////////////////////////////

struct ChannelClient
{
    std::string                 name;
    std::vector<std::wstring>   allowPaths;

    // Set by "logs":true in the client's hello: the messages logging
    // breakpoints write are sent to it as log notifications. Off for a
    // client that reads the pipe only during its requests.
    bool                        wantsLogs = false;

    // Set by the client's first mcpCall: its calls and the lines they run
    // are logged in the console.
    bool                        isMcp     = false;
};





////////////////////////////////////////////////////////////////////////////////
//
//  ChannelDisk
//
//  A drive of a Disk II card, from 1, with no path for an empty drive.
//
////////////////////////////////////////////////////////////////////////////////

struct ChannelDisk
{
    int                         slot  = 0;
    int                         drive = 0;
    std::optional<std::string>  path;
};





////////////////////////////////////////////////////////////////////////////////
//
//  ChannelHello
//
//  The server's reply to a hello, which `debug --list` parses for each
//  instance. The main Disk II card's drives come first, then the second
//  card's. A drive with no disk has an absent path rather than an empty
//  string, because "no disk" and "a disk whose path is empty" are not the
//  same thing.
//
////////////////////////////////////////////////////////////////////////////////

struct ChannelHello
{
    int64_t                   id       = 0;
    int                       protocol = 0;
    uint32_t                  pid      = 0;
    std::string               title;
    std::string               machine;
    std::vector<ChannelDisk>  disks;
    CommandMode               mode     = CommandMode::AppleWin;
    bool                      isPaused = true;
};





////////////////////////////////////////////////////////////////////////////////
//
//  ChannelProtocol
//
//  The debug channel's records, as data in and data out. It knows nothing of
//  pipes, threads or sessions, so the whole contract is testable without any
//  of them.
//
//  REPLIES AND NOTIFICATIONS ARE ReplyJson's, not written again here. Batch
//  mode's `--json` prints the same records, and the contract promises they are
//  the same records; two writers would be two chances to disagree. What this
//  adds is the half ReplyJson has no reason to know about: reading a client's
//  request, the handshake, and the error record for a line that never became
//  a request at all.
//
////////////////////////////////////////////////////////////////////////////////

class ChannelProtocol
{
public:
    //  Raised only when an existing field changes meaning or is removed.
    //  Added fields, data kinds, notification types and stop reasons do not
    //  change it, which is what lets the server answer a client that asked
    //  for a higher version rather than refusing it.
    static constexpr int     kProtocolVersion = 1;

    //  A longer line is refused and the connection stays open, so one
    //  oversized request cannot end a session.
    static constexpr size_t  kMaxLineBytes    = 1024 * 1024;
    static constexpr double  kMaxWholeNumber  = 9007199254740992.0;

    static bool         TryParseRequest (const std::string & line, ChannelRequest & request, ReplyError & error);
    static std::string  WriteHello      (const ChannelHello & hello);

    //  A client's hello request, with the folders and scripts setting for
    //  its commands. No allowPaths member is written for no folders.
    static std::string  WriteHelloRequest (int64_t id, const ChannelClient & client);
    static std::string  WriteError        (const std::string & label, const std::string & detail);

    static const char * GetRequestTypeName (ChannelRequestType type);
    static JsonValue    MakeDisks          (const std::vector<ChannelDisk> & disks);

private:
    using Members = std::vector<std::pair<std::string, JsonValue>>;

    static std::string  WriteLine       (Members && members);
    static bool         TryGetMode      (const std::string & name, CommandMode & mode);
    static bool         TryParseMcpCall (const JsonValue & root, ChannelRequest & request, ReplyError & error);

    //  A member that must be a whole number from low to high. Absent is
    //  reported as absent; present but anything else is an error.
    enum class Member { Absent, Valid, Invalid };
    static Member  GetWholeNumber (const JsonValue & root, const std::string & key, double low, double high, int64_t & value);
    static Member  GetFlag        (const JsonValue & root, const std::string & key, bool & value);
    static Member  GetFolders     (const JsonValue & root, std::vector<std::wstring> & folders);
    static void    SetError       (ReplyError & error, const std::string & label, const std::string & detail);
};
