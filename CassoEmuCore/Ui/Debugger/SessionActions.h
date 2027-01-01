#pragma once

#include "Ui/Debugger/DebuggerActions.h"





////////////////////////////////////////////////////////////////////////////////
//
//  SessionActions
//
//  The actions on the session and its views: the command mode, the trace,
//  the call stack's mechanism, history saves, device panels, the profiler,
//  the video and sound logs, debug projects and the BASIC program.
//
////////////////////////////////////////////////////////////////////////////////

class SessionActions
{
public:
    static DebuggerAction  GetPanel         (const std::string & id, bool open, CommandMode mode);
    static DebuggerAction  GetTraceToggle   (bool isOn, CommandMode mode);
    static DebuggerAction  GetSetMode       (CommandMode target, CommandMode mode);
    static DebuggerAction  GetSetProcessor  (DebugProcessor target, CommandMode mode);
    static DebuggerAction  GetCallStackMode (const std::string & mechanism, CommandMode mode);
    static DebuggerAction  GetPascalWrite   (const std::string & target, Word value, CommandMode mode);
    static DebuggerAction  GetPascalCommand (const std::string & text, CommandMode mode);
    static DebuggerAction  GetSaveHistory   (const std::string & path, CommandMode mode);
    static DebuggerAction  GetHistoryMark   (HistoryMark mark, uint64_t cycle, CommandMode mode);
    static DebuggerAction  GetFindWriter    (Word address, CommandMode mode, DebugProcessor processor = DebugProcessor::M6502);
    static DebuggerAction  GetProfile       (const std::string & words, CommandMode mode);

    //  VIDEOLOG or SOUNDLOG with its words: CLEAR, or SAVE and a path.
    static DebuggerAction  GetIoLog      (bool isVideo, const std::string & words, CommandMode mode);
    static DebuggerAction  GetLoadBasic  (const std::string & path, CommandMode mode);
    static DebuggerAction  GetSaveBasic  (const std::string & path, CommandMode mode);
    static DebuggerAction  GetClearBasic (CommandMode mode);
    static DebuggerAction  GetProject    (const std::string & subcommand, const std::string & path, CommandMode mode);

    //  PROJECT KEEP: items of one kind, by number, range or table, moved to a
    //  level of the debug project.
    static DebuggerAction  GetKeep       (ProjectLevel level, const std::string & kind, const std::vector<std::string> & items, CommandMode mode);
};
