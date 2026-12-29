#pragma once

#include "Pch.h"

#include "Debugger/DebugCommand.h"
#include "Debugger/Events/DebugLogDelta.h"
#include "Debugger/HeatAccessJump.h"
#include "Debugger/Reverse/ReverseCommand.h"
#include "Debugger/TraceFinder.h"
#include "Shell/CpuCommandTargets.h"

struct EmulatorCommand;
class CpuManager;
class MachineStorage;
struct InputRecord;
class InputJournal;





////////////////////////////////////////////////////////////////////////////////
//
//  IDebugCommandTarget
//
//  What a command from the UI thread can ask of the debugger on the CPU
//  thread. The debugger implements it, and the dispatcher reaches it through
//  CpuCommandTargets with the other command targets.
//
////////////////////////////////////////////////////////////////////////////////

class IDebugCommandTarget
{
public:

    virtual ~IDebugCommandTarget () = default;

    //  A debugger command line and the client its reply goes to, run on the
    //  thread that owns the machine, in `mode` when given and otherwise in the
    //  session's own.
    virtual void     RunDebugCommand          (uint32_t clientId, const std::string & line, std::optional<CommandMode> mode) = 0;

    //  The user paused or resumed the machine, told to an attached debugger.
    virtual void     NotifyDebugPauseChanged  (bool paused)                                     = 0;

    //  The debugger window's requests: open and close the channel, and pause
    //  a run.
    virtual void     OpenDebugChannel         ()                                                = 0;
    virtual void     CloseDebugChannel        (bool isDetach)                                   = 0;
    virtual void     PauseDebugRun            ()                                                = 0;

    //  Runs the debugger window's queued actions, each directly.
    virtual void     RunDebugActions          ()                                                = 0;

    //  The code views, 0 to 3: which one follows the PC; one closed; one
    //  opened with an address on its top line; the lines one fits and has;
    //  and one brought to an address, or to the PC with none. A view that
    //  isn't open is opened there.
    virtual void     SetDebugFollowView       (int view)                                        = 0;
    virtual void     CloseDebugCodeView       (int view)                                        = 0;
    virtual void     OpenDebugCodeViewAt      (int view, Word top)                              = 0;
    virtual void     SetDebugCodeLines        (int lines, int view)                             = 0;
    virtual void     SetDebugCodeShown        (int lines, int view)                             = 0;
    virtual void     ShowDebugCode            (int view, std::optional<Word> address)           = 0;

    //  A memory window, 1 to 4, at an address; with none, windows 2 to 4 close.
    virtual void     SetDebugMemoryWindow     (int id, std::optional<Word> address)             = 0;

    //  Where the trace pane reads from: an entry, or the newest when empty.
    virtual void     SetDebugTraceView        (std::optional<uint64_t> first)                   = 0;

    //  A find in the trace pane started, or the one under way stopped.
    virtual void     StartDebugTraceFind      (const TraceFindRequest & request)                { (void) request; }
    virtual void     CancelDebugTraceFind     ()                                                {}
    virtual void     SetDebugTraceSkip        (const TraceSkip & skip)                          { (void) skip; }

    //  An event log pane's request.
    virtual void     SetDebugEventLog         (DebugLogKind kind, const DebugLogRequest & request) { (void) kind; (void) request; }

    //  Whether the heat map pane is shown, which is whether the machine
    //  records its accesses.
    virtual void     SetDebugHeatMapShown     (bool shown)                                      { (void) shown; }
    virtual void     SetDebugSoundMuted       (int slot, int channel, bool isMuted)             { (void) slot; (void) channel; (void) isMuted; }
    virtual void     SetDebugHeatColumnsShown (bool shown)                                      { (void) shown; }
    virtual void     SetDebugTraceShown       (bool shown)                                      { (void) shown; }

    //  Whether a BASIC pane is open and visible, which is when each
    //  snapshot includes the Applesoft program.
    virtual void     SetDebugBasicShown       (bool isVisible)                                  { (void) isVisible; }

    //  The C frame whose locals each snapshot's Watches has, by its index
    //  among the C frames; 0, the innermost, again once the machine moves.
    virtual void     SetDebugCFrame           (size_t frame)                                    { (void) frame; }

    //  The heat map pane's options, and its Reset, which zeroes what the
    //  map has counted.
    virtual void     SetDebugHeatMapOptions   (const HeatMapOptions & options)                  { (void) options; }
    virtual void     ResetDebugHeatMap        ()                                                { }

    //  The heat map cell the mouse is over, none when it is over none; and a
    //  request about a cell's last write or read.
    virtual void     SetDebugHeatMapHover     (std::optional<Word> address)                     { (void) address; }
    virtual void     RunDebugHeatMapAccess    (const HeatAccessRequest & request)               { (void) request; }

    //  The CPU addresses whose reads before written the heat map leaves out,
    //  as first and last of each span.
    virtual void     SetDebugHeatMapIgnore    (const std::vector<std::pair<Word, Word>> & spans) { (void) spans; }

    //  Draws the picture again if what is marked on it has changed while
    //  the machine is stopped, when no frame runs to draw it.
    virtual void     RedrawDebugFrame         ()                                                { }

    //  A memory window's Go to, as typed, to resolve against the machine.
    virtual void     GoToDebugMemory          (int window, const std::string & text)           = 0;
    virtual void     SelectDebugCode          (int view, Word address)                         = 0;
    virtual void     SetDebugCodeSpace        (int view, const std::string & space, Word address, bool isTop) = 0;

    //  A code view's find requested every line's text, which the next build
    //  of a paused machine's views makes.
    virtual void     RequestDebugFindText     ()                                                { }

    //  Scrolls a code view by instructions: down when positive.
    virtual void     ScrollDebugCode          (int lines, int view)                             = 0;

    //  While a code view's menu is open, the view isn't moved.
    virtual void     HoldDebugCode            (bool isHeld, int view)                           { (void) isHeld; (void) view; }

    //  A reverse execution command; argument is Seek's position or SeekCycle's cycle.
    virtual void     RunReverseCommand        (ReverseCommand command, uint64_t argument)       = 0;
    //  Tools > Options' recording switch and memory budget, applied at once.
    virtual void     ApplyReverseOptions      (bool isRecording, int budgetMb)                  { (void) isRecording; (void) budgetMb; }

    //  Behind live, the user agreed to discard the history recorded after where
    //  the machine stands, ahead of the change that asked. The change isn't made
    //  when this fails.
    virtual HRESULT  DivergeHistory           ()                                                { return S_OK; }

    //  The update installer's return to the live end, for the request with
    //  this serial; nothing once the request has stopped waiting.
    virtual void     GoLiveForDeploy          (uint64_t serial)                                 = 0;
};





////////////////////////////////////////////////////////////////////////////////
//
//  CpuCommandDispatcher
//
//  Turns a queued command into calls on its targets, on the CPU thread.
//
//  A debugger request is queued as the call to make, so it has no payload.
//  For the rest, this is the whole of the payload grammar: which id means which drive,
//  what "50,60,70" is a triple of, where the path starts in a change
//  resolution. A payload that does not parse asks for nothing, which is what
//  it did when this was a switch statement inside the shell -- the difference
//  is that now a test can say so.
//
////////////////////////////////////////////////////////////////////////////////

class CpuCommandDispatcher
{
public:

    static void  Dispatch (const EmulatorCommand & cmd, const CpuCommandTargets & targets);

    //  Whether the command is a host input the input journal records, and
    //  the kind, drive or flags, and path to record for it. The insert and
    //  eject commands for a slot are inputs where `storage` has a second Disk
    //  II card or a 3.5-inch drive there.
    static bool  TryGetJournalInput (const EmulatorCommand & cmd, InputRecord & input, const MachineStorage * storage = nullptr, bool resetNeedsControl = false);

    //  Whether the command runs when Casso closes with it in the queue: the
    //  user's answer about a disk, or a save to a file the user picked.
    static bool  IsRunAtStop (WORD id);

    //  The reverse commands with an argument.
    static bool  IsSeek (ReverseCommand command);

    //  A file path as a command payload, in UTF-8, and back.
    static std::string            PathToPayload    (const std::filesystem::path & path);
    static std::string            MakeBasicPayload (const std::filesystem::path & path, const std::vector<Byte> & tokenized);
    static std::filesystem::path  PayloadToPath    (const std::string & payload);

    static constexpr uint16_t  kResetHoldsOpenApple   = 1;
    static constexpr uint16_t  kResetHoldsClosedApple = 2;
    static constexpr uint16_t  kResetReboots          = 4;     // the Reboot button's reset, which cold-starts the ROM
    static constexpr uint16_t  kResetHoldsEscape      = 8;     // for a reset or a power cycle

private:

    static void  DispatchDiskDrive          (const EmulatorCommand & cmd, ICpuDiskCommands & disks);
    static bool  TryGetDiskDriveInput       (const EmulatorCommand & cmd, InputRecord & input);
    static bool  TryGetSlotDisk             (const EmulatorCommand & cmd, const MachineStorage * storage, InputRecord & input);
    static void  DispatchResolveChange      (const std::string & payload, ICpuDiskCommands & disks);
    static void  DispatchSalvageWrite       (const std::string & payload, ICpuDiskCommands & disks);
    static void  DispatchBasicLoad          (const std::string & payload, ICpuMachineCommands & machine);
    static void  DispatchResolveSaved       (const std::string & payload, const CpuCommandTargets & targets);
    static void  DispatchFloppy35           (const EmulatorCommand & cmd, ICpuDiskCommands & disks);
    static void  DispatchSaveLostDisk       (const std::string & payload, ICpuDiskCommands & disks);
    static void  DispatchRealSpeed          (const std::string & payload, ICpuDiskCommands & disks);
    static void  DispatchHardDiskAttach     (const EmulatorCommand & cmd, const CpuCommandTargets & targets);
    static void  DispatchImageSaveAs        (const std::string & payload, ICpuDiskCommands & disks);
    static void  DispatchStartFromSlotOnce  (const std::string & payload, ICpuMachineCommands & machine);
    static void  DispatchSerialCardSwitches (const std::string & payload, ICpuMachineCommands & machine);
    static void  DispatchDriveVolumes       (const std::string & payload, ICpuDriveAudioCommands & driveAudio);
    static void  DispatchDrivePan           (const std::string & payload, ICpuDriveAudioCommands & driveAudio);
    static void  DispatchDriveTest          (const std::string & payload, ICpuDriveAudioCommands & driveAudio);
    static void  DispatchSerialConnect      (const std::string & payload, ICpuMachineCommands & machine);
    static void  DispatchParallelPrinter    (const std::string & payload, ICpuMachineCommands & machine);
    static void  DispatchNetworkConfigure   (const std::string & payload, ICpuMachineCommands & machine);
};
