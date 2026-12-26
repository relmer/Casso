#pragma once

#include "Debugger/IDebugCommandHandler.h"

class DebugSession;
class IMachineControl;





////////////////////////////////////////////////////////////////////////////////
//
//  MachineHandlers
//
//  RESET, PASTE, SCREEN, SCREENSHOT and EXIT, through the session's machine
//  control (IMachineControl). Without one, as in a batch run, each is not
//  available.
//
////////////////////////////////////////////////////////////////////////////////

class MachineHandlers : public IDebugCommandHandler
{
public:
    bool  TryExecute (DebugSession & session, const DebugCommand & command, Reply & reply) override;

    //  PASTE's text: the quotes around it removed, and \n or \r a return, \t
    //  a tab, \" a quote and \\ a backslash. False for an escape it doesn't
    //  take.
    static bool         TryUnescape (const std::string & text, std::wstring & outText);

    //  SCREENSHOT's file when none is given: casso-screenshot- and the local
    //  date and time, in the session's directory.
    static std::string  GetDefaultScreenshotName (const SYSTEMTIME & when);

    //  Added to the reply of a reset, an insert or an eject behind live.
    static constexpr const char *  kpszHistoryDiscarded = "The Wayback Machine discarded its history after this point.";

    //  Discards the history behind live, and makes the reply for a reset, an
    //  insert or an eject: `text`, and kpszHistoryDiscarded once the history is
    //  discarded. False, with an error in the reply, when that fails, and then
    //  the caller doesn't make the change. `id` is the change's command id.
    static bool         TryMakeChangeReply (IMachineControl & control, WORD id, const std::string & text, Reply & reply);

private:
    static bool               TryParseExit (const std::string & text, struct ExitRequest & request);
    static IMachineControl *  GetControl   (DebugSession & session, const DebugCommand & command, Reply & reply);

    static void  Reset      (DebugSession & session, const DebugCommand & command, Reply & reply);
    static void  Paste      (DebugSession & session, const DebugCommand & command, Reply & reply);
    static void  Screen     (DebugSession & session, const DebugCommand & command, Reply & reply);
    static void  Screenshot (DebugSession & session, const DebugCommand & command, Reply & reply);
    static void  Exit       (DebugSession & session, const DebugCommand & command, Reply & reply);
};
