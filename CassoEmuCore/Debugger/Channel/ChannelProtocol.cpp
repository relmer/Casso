#include "Pch.h"

#include "Debugger/Channel/ChannelProtocol.h"

#include "Core/JsonParser.h"
#include "Core/JsonWriter.h"
#include "Core/TextEncoding.h"
#include "Debugger/CommandModeNames.h"
#include "Debugger/ReplyJson.h"
#include "Core/JsonValue.h"





////////////////////////////////////////////////////////////////////////////////
//
//  ChannelProtocol::TryParseRequest
//
//  One line to one request, or an error record's worth of reasons.
//
//  UNKNOWN FIELDS ARE IGNORED, which is the whole of the versioning promise:
//  a client built against a later contract may send fields this server has
//  never heard of, and the server runs the command rather than refusing it.
//
////////////////////////////////////////////////////////////////////////////////

bool ChannelProtocol::TryParseRequest (const std::string & line, ChannelRequest & request, ReplyError & error)
{
    JsonValue       root;
    JsonParseError  parseError;
    std::string     type;
    std::string     mode;
    int64_t         budget = 0;
    int64_t         id     = 0;
    int64_t         number = 0;
    HRESULT         hr     = S_OK;



    request = ChannelRequest();

    if (line.size() > kMaxLineBytes)
    {
        SetError (error, "line too long", std::format ("A request line may be at most {} bytes.", kMaxLineBytes));
        return false;
    }

    //  A TRAILING CR IS NOT STRIPPED HERE. The contract tolerates CR before
    //  LF on input, and the parser already treats it as the trailing
    //  whitespace it is. A stripping loop passed every test with or without
    //  it, which is the definition of a line that looks load-bearing and
    //  never changes an outcome.
    hr = JsonParser::Parse (line, root, parseError);

    if (FAILED (hr) || root.GetType() != JsonType::Object)
    {
        SetError (error, "malformed request", "The line is not a JSON object.");
        return false;
    }

    if (!root.HasString ("type", type))
    {
        SetError (error, "malformed request", "The record has no type.");
        return false;
    }

    //  Every request carries an id, because every reply echoes one. A record
    //  without one could be answered but never matched to what asked.
    switch (GetWholeNumber (root, "id", 0, kMaxWholeNumber, id))
    {
    case Member::Absent:  SetError (error, "malformed request", "The record has no id.");                               return false;
    case Member::Invalid: SetError (error, "malformed request", "The id must be a whole number from 0 to 2^53.");       return false;
    default:                                                                                                            break;
    }

    request.id = id;

    if (type == "hello")
    {
        request.type = ChannelRequestType::Hello;
        root.HasString ("client", request.client);

        if (GetWholeNumber (root, "protocol", 0, INT_MAX, number) == Member::Invalid)
        {
            SetError (error, "malformed request", "The protocol must be a whole number.");
            return false;
        }

        request.protocol = (int) number;

        if (GetFolders (root, request.allowPaths) == Member::Invalid)
        {
            SetError (error, "malformed request", "allowPaths must be an array of folder paths.");
            return false;
        }

        if (GetFlag (root, "logs", request.logs) == Member::Invalid)
        {
            SetError (error, "malformed request", "logs must be true or false.");
            return false;
        }

        return true;
    }

    if (type == "pause")
    {
        request.type = ChannelRequestType::Pause;
        return true;
    }

    if (type == "mcpCall")
    {
        return TryParseMcpCall (root, request, error);
    }

    if (type != "command")
    {
        SetError (error, "unknown request", std::format ("{} is not a request type.", type));
        return false;
    }

    request.type = ChannelRequestType::Command;

    if (!root.HasString ("line", request.line))
    {
        SetError (error, "malformed request", "A command request has no command line.");
        return false;
    }

    if (root.HasString ("mode", mode))
    {
        CommandMode  chosen = CommandMode::AppleWin;

        if (!TryGetMode (mode, chosen))
        {
            SetError (error, "unknown mode", std::format ("{} is not a mode. The modes are {}.", mode, CommandModeNames::GetList()));
            return false;
        }

        request.mode = chosen;
    }

    switch (GetWholeNumber (root, "budget", 1, kMaxWholeNumber, budget))
    {
    case Member::Valid:   request.budget = (uint64_t) budget;                                                               break;
    case Member::Invalid: SetError (error, "malformed request", "A budget must be a whole number of cycles from 1 to 2^53."); return false;
    default:                                                                                                                break;
    }

    if (GetFlag (root, "overwrite", request.overwrite) == Member::Invalid)
    {
        SetError (error, "malformed request", "overwrite must be true or false.");
        return false;
    }

    if (GetFlag (root, "log", request.isLogged) == Member::Invalid)
    {
        SetError (error, "malformed request", "log must be true or false.");
        return false;
    }

    return true;
}





////////////////////////////////////////////////////////////////////////////////
//
//  ChannelProtocol::TryParseMcpCall
//
//  The tool an MCP client called and its arguments, which arrive as an
//  object and are stored as compact JSON text for the console.
//
////////////////////////////////////////////////////////////////////////////////

bool ChannelProtocol::TryParseMcpCall (const JsonValue & root, ChannelRequest & request, ReplyError & error)
{
    const JsonValue      * arguments = nullptr;
    JsonWriter::Options    options;
    HRESULT                hr        = S_OK;



    request.type = ChannelRequestType::McpCall;

    if (!root.HasString ("tool", request.tool) || request.tool.empty())
    {
        SetError (error, "malformed request", "An mcpCall request has no tool.");
        return false;
    }

    request.arguments = "{}";

    if (std::ranges::none_of (root.GetObjectEntries(), [] (const auto & entry) { return entry.first == "arguments"; }))
    {
        return true;
    }

    if (!root.HasObject ("arguments", arguments))
    {
        SetError (error, "malformed request", "arguments must be an object.");
        return false;
    }

    options.fPretty = false;
    hr              = JsonWriter::Write (*arguments, options, request.arguments);
    IGNORE_RETURN_VALUE (hr, S_OK);

    return true;
}





////////////////////////////////////////////////////////////////////////////////
//
//  ChannelProtocol::GetFlag
//
//  A field of another type is an error rather than false, so a flag sent as
//  "yes" gets an error reply rather than being ignored.
//
////////////////////////////////////////////////////////////////////////////////

ChannelProtocol::Member ChannelProtocol::GetFlag (const JsonValue & root, const std::string & key, bool & value)
{
    double             number      = 0.0;
    std::string        text;
    const JsonValue  * nested      = nullptr;
    bool               isOtherType = false;



    if (root.HasBool (key, value))
    {
        return Member::Valid;
    }

    isOtherType = root.HasString (key, text) || root.HasNumber (key, number) || root.HasObject (key, nested) || root.HasArray (key, nested);
    return isOtherType ? Member::Invalid : Member::Absent;
}





////////////////////////////////////////////////////////////////////////////////
//
//  ChannelProtocol::GetFolders
//
//  An array of strings, read as UTF-8 since JSON text is.
//
////////////////////////////////////////////////////////////////////////////////

ChannelProtocol::Member ChannelProtocol::GetFolders (const JsonValue & root, std::vector<std::wstring> & folders)
{
    const JsonValue  * array       = nullptr;
    bool               flag        = false;
    double             number      = 0.0;
    std::string        text;
    bool               isOtherType = false;



    folders.clear();

    if (!root.HasArray ("allowPaths", array))
    {
        isOtherType = root.HasString ("allowPaths", text) || root.HasNumber ("allowPaths", number) || root.HasBool ("allowPaths", flag) || root.HasObject ("allowPaths", array);
        return isOtherType ? Member::Invalid : Member::Absent;
    }

    for (size_t index = 0; index < array->GetArraySize(); index++)
    {
        const JsonValue  & entry = array->GetArrayElement (index);



        if (entry.GetType() != JsonType::String)
        {
            folders.clear();
            return Member::Invalid;
        }

        folders.push_back (TextEncoding::Utf8ToWide (entry.GetString()));
    }

    return Member::Valid;
}





////////////////////////////////////////////////////////////////////////////////
//
//  ChannelProtocol::GetWholeNumber
//
//  JSON numbers are doubles. A fraction, a value out of range or a member of
//  another type is an error rather than a value cast into something else.
//
////////////////////////////////////////////////////////////////////////////////

ChannelProtocol::Member ChannelProtocol::GetWholeNumber (const JsonValue & root, const std::string & key, double low, double high, int64_t & value)
{
    double             number = 0.0;
    std::string        text;
    bool               flag   = false;
    const JsonValue  * nested = nullptr;



    if (!root.HasNumber (key, number))
    {
        bool  isOtherType = root.HasString (key, text) || root.HasBool (key, flag) || root.HasObject (key, nested) || root.HasArray (key, nested);

        return isOtherType ? Member::Invalid : Member::Absent;
    }

    if (!(number >= low && number <= high) || std::floor (number) != number)
    {
        return Member::Invalid;
    }

    value = (int64_t) number;
    return Member::Valid;
}





////////////////////////////////////////////////////////////////////////////////
//
//  ChannelProtocol::WriteHello
//
//  THE SERVER ANSWERS WITH ITS OWN PROTOCOL VERSION, whatever the client
//  asked for. A client built against a later contract learns what it is
//  talking to and decides for itself whether to go on, which is more useful
//  than being refused at the door.
//
////////////////////////////////////////////////////////////////////////////////

std::string ChannelProtocol::WriteHello (const ChannelHello & hello)
{
    Members  members;



    members.emplace_back ("type",     JsonValue (std::string ("hello")));
    members.emplace_back ("id",       JsonValue ((double) hello.id));
    members.emplace_back ("protocol", JsonValue ((double) kProtocolVersion));
    members.emplace_back ("pid",      JsonValue ((double) hello.pid));
    members.emplace_back ("title",    JsonValue (hello.title));
    members.emplace_back ("machine",  JsonValue (hello.machine));
    members.emplace_back ("disks",    MakeDisks (hello.disks));
    members.emplace_back ("mode",     JsonValue (std::string (ReplyJson::GetModeName (hello.mode))));
    members.emplace_back ("state",    JsonValue (std::string (hello.isPaused ? "paused" : "running")));

    return WriteLine (std::move (members));
}





////////////////////////////////////////////////////////////////////////////////
//
//  ChannelProtocol::WriteHelloRequest
//
////////////////////////////////////////////////////////////////////////////////

std::string ChannelProtocol::WriteHelloRequest (int64_t id, const ChannelClient & client)
{
    Members                 members;
    std::vector<JsonValue>  folders;



    members.emplace_back ("type",     JsonValue (std::string ("hello")));
    members.emplace_back ("id",       JsonValue ((double) id));
    members.emplace_back ("client",   JsonValue (client.name));
    members.emplace_back ("protocol", JsonValue ((double) kProtocolVersion));

    for (const std::wstring & folder : client.allowPaths)
    {
        folders.push_back (JsonValue (TextEncoding::WideToUtf8 (folder)));
    }

    if (!folders.empty())
    {
        members.emplace_back ("allowPaths", JsonValue (std::move (folders)));
    }

    if (client.wantsLogs)
    {
        members.emplace_back ("logs", JsonValue (true));
    }

    return WriteLine (std::move (members));
}





////////////////////////////////////////////////////////////////////////////////
//
//  ChannelProtocol::WriteError
//
//  For a line that never became a request. It carries no id, because the
//  reason it is being sent is usually that there was none to echo.
//
////////////////////////////////////////////////////////////////////////////////

std::string ChannelProtocol::WriteError (const std::string & label, const std::string & detail)
{
    Members  members;
    Members  inner;



    inner.emplace_back ("label",  JsonValue (label));
    inner.emplace_back ("detail", JsonValue (detail));

    members.emplace_back ("type",  JsonValue (std::string ("error")));
    members.emplace_back ("error", JsonValue (std::move (inner)));

    return WriteLine (std::move (members));
}





////////////////////////////////////////////////////////////////////////////////
//
//  ChannelProtocol::GetRequestTypeName
//
////////////////////////////////////////////////////////////////////////////////

const char * ChannelProtocol::GetRequestTypeName (ChannelRequestType type)
{
    switch (type)
    {
    case ChannelRequestType::Hello:   return "hello";
    case ChannelRequestType::Pause:   return "pause";
    case ChannelRequestType::McpCall: return "mcpCall";
    default:                          return "command";
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  ChannelProtocol::WriteLine
//
//  Compact, because the framing is one object per line: the writer's default
//  is pretty-printed, which would put a raw newline inside every record and
//  break every reader of the stream.
//
////////////////////////////////////////////////////////////////////////////////

std::string ChannelProtocol::WriteLine (Members && members)
{
    JsonWriter::Options  options;
    JsonValue            value (std::move (members));
    std::string          text;
    HRESULT              hr = S_OK;



    options.fPretty = false;

    hr = JsonWriter::Write (value, options, text);
    IGNORE_RETURN_VALUE (hr, S_OK);

    return text;
}





////////////////////////////////////////////////////////////////////////////////
//
//  ChannelProtocol::MakeDisks
//
//  Each drive with its card's slot. An empty drive's path is null rather than
//  an empty string.
//
////////////////////////////////////////////////////////////////////////////////

JsonValue ChannelProtocol::MakeDisks (const std::vector<ChannelDisk> & disks)
{
    std::vector<JsonValue>  entries;



    for (const ChannelDisk & disk : disks)
    {
        entries.push_back (JsonValue (Members { { "slot",  JsonValue ((double) disk.slot) },
                                                { "drive", JsonValue ((double) disk.drive) },
                                                { "path",  disk.path.has_value() ? JsonValue (*disk.path) : JsonValue (nullptr) } }));
    }

    return JsonValue (std::move (entries));
}





////////////////////////////////////////////////////////////////////////////////
//
//  ChannelProtocol::TryGetMode
//
////////////////////////////////////////////////////////////////////////////////

bool ChannelProtocol::TryGetMode (const std::string & name, CommandMode & mode)
{
    return CommandModeNames::TryParse (name, mode);
}





////////////////////////////////////////////////////////////////////////////////
//
//  ChannelProtocol::SetError
//
////////////////////////////////////////////////////////////////////////////////

void ChannelProtocol::SetError (ReplyError & error, const std::string & label, const std::string & detail)
{
    error.label  = label;
    error.detail = detail;
}
