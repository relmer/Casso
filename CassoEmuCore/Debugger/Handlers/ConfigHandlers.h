#pragma once

#include "Debugger/IDebugCommandHandler.h"

class DebugSession;
class TapeDeck;





////////////////////////////////////////////////////////////////////////////////
//
//  ConfigHandlers
//
//  PWD, CD, RUN, LOAD, SAVE, STARTUP, DISASM, DISK, TAPE, LOG, ECHO, PRINT,
//  PRINTF, CALC, ?, HELP, VERSION and MOTD, and PANEL outside the window,
//  which reports that it needs one.
//
//  RUN, LOAD and STARTUP execute a script's lines through the session and
//  collect every reply's text. SAVE writes the breakpoint, watch, zero-page
//  and bookmark scripts as one file, which LOAD replays.
//
////////////////////////////////////////////////////////////////////////////////

class ConfigHandlers : public IDebugCommandHandler
{
public:
    bool  TryExecute (DebugSession & session, const DebugCommand & command, Reply & reply) override;

    // Each line executed in turn, in the given mode or the session's; a line
    // beginning with ; is a comment, and a blank line is skipped unless the
    // line assembler is running.
    static void  RunScript (DebugSession & session, const std::string & content, std::optional<CommandMode> mode, Reply & result);

private:
    static constexpr const char * kStartupScript = "DebuggerAutoRun.txt";
    static constexpr int  kDiskSlot       = 6;
    static constexpr int  kHexDigits      = 4;
    static constexpr int  kBinaryDigits   = 8;
    static constexpr int  kMaxScriptDepth = 16;

    // Scripts running now, nested through RUN, LOAD and STARTUP.
    static inline int             s_scriptDepth  = 0;

    static void  PrintDirectory  (DebugSession & session, Reply & reply);
    static void  ChangeDirectory (DebugSession & session, const DebugCommand & command, Reply & reply);
    static void  RunFile         (DebugSession & session, const std::string & name, std::optional<CommandMode> mode, Reply & reply);
    static void  RunScriptLine   (DebugSession & session, const std::string & line, std::optional<CommandMode> mode, Reply & result);
    static void  SaveAll         (DebugSession & session, const DebugCommand & command, Reply & reply);
    static void  Disk            (DebugSession & session, const DebugCommand & command, Reply & reply);
    static void  InsertOrEject   (DebugSession & session, const DebugCommand & command, bool isInsert, Reply & reply);
    static void  Tape            (DebugSession & session, const DebugCommand & command, Reply & reply);
    static void  InsertTape      (DebugSession & session, TapeDeck & deck, const std::string & name, Reply & reply);
    static void  Log             (DebugSession & session, const DebugCommand & command, Reply & reply);
    static void  Echo            (const DebugCommand & command, Reply & reply);
    static void  ListPanels      (DebugSession & session, Reply & reply);
    static void  ShowPanel       (DebugSession & session, const DebugCommand & command, Reply & reply);
    static void  Print           (DebugSession & session, const DebugCommand & command, Reply & reply);
    static void  PrintFormatted  (DebugSession & session, const DebugCommand & command, Reply & reply);
    static void  Help            (DebugSession & session, const DebugCommand & command, Reply & reply);
    static void  Output          (DebugSession & session, const DebugCommand & command, Reply & reply);
    static void  MessageOfTheDay (DebugSession & session, Reply & reply);

    static void         SplitItems             (const std::string & text, std::vector<std::string> & items);
    static bool         TryUnquote             (const std::string & item, std::string & text);
    static bool         HasTextAfterQuotedName (const std::string & name);
    static std::string  RemoveUnavailable      (const DebugSession & session, const std::string & content);
    static bool         TryEvaluate            (DebugSession & session, const std::string & text, Word & value, std::string & error);
    static std::string  ToUpper                (const std::string & text);
    static std::string  DescribeTape           (const TapeDeck & deck, uint64_t now);
};
