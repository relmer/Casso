#pragma once





////////////////////////////////////////////////////////////////////////////////
//
//  DebuggerKeyScheme
//
////////////////////////////////////////////////////////////////////////////////

enum class DebuggerKeyScheme
{
    VisualStudio,
    AppleWin,
    GSSquared,
};





////////////////////////////////////////////////////////////////////////////////
//
//  DebuggerKeySchemes
//
//  The debugger window's three keyboard schemes as DxuiKeyMaps, chosen in
//  preferences and independent of the command mode.
//
//  AppleWin's help names Space, Ctrl+Space, Shift+Space and Ctrl+Down;
//  GSSquared's names Space, Return, O and R. Neither names a key to pause or to
//  toggle a breakpoint, so both borrow Visual Studio's Shift+F5 and F9 rather
//  than leave those actions without a key.
//
//  Neither has a find of its own either, so all three schemes find with the
//  Windows keys: Ctrl+F to open the find bar, F3 and Shift+F3 for the next
//  and previous match. No scheme binds any of them to anything else.
//
//  None of the three has a key to run one video frame; all take F6, which
//  none of them binds.
//
//  In every scheme a reverse command's key is its forward command's key with
//  Alt added: step back into, over and out are Alt with the step's key, and
//  reverse run is Alt with the run key, Alt+F5 in Visual Studio's scheme,
//  Alt+Enter in the other two. The Visual Studio scheme also takes Visual
//  Studio's own chords, Ctrl+R then the forward step's key, and pauses on
//  Ctrl+Break as well as Shift+F5. A command with two keys shows both.
//
////////////////////////////////////////////////////////////////////////////////

class DebuggerKeySchemes
{
public:
    enum class Action
    {
        Run = 1,
        Pause,
        StepInto,
        StepOver,
        StepOut,
        ToggleBreakpoint,
        RunToCursor,
        Find,
        FindNext,
        FindPrevious,
        RunFrame,
        StepBackInto,
        StepBackOver,
        StepBackOut,
        ReverseRun,

        //  The bookmark at the selected line toggled, and the disassembly
        //  moved to the next or the previous bookmark.
        ToggleBookmark,
        NextBookmark,
        PreviousBookmark,

        //  The emulator window's Reset, Reset key without Control, and Reboot.
        //  Alt with Reset is the Open Apple key down through the reset, a
        //  reboot. Each runs a paused machine. Power cycle is on the Machine
        //  menu only, since its key in the emulator window is the first key of
        //  the BASIC pane's chord here.
        Reset,
        ResetKey,
        Reboot,

        //  Each opens its pane, or brings it forward, and focuses it.
        ShowDisassembly,
        ShowBreakpoints,
        ShowCallStack,
        ShowWatches,
        ShowMemory1,
        ShowMemory2,
        ShowMemory3,
        ShowMemory4,
        ShowRegisters,
        ShowConsole,
        ShowStack,
        ShowTrace,
        ShowHeatMap,
        ShowHeatRanges,
        ShowDiskLog,
        ShowInputLog,
        ShowBasicProgram,

        //  Run while the machine is stopped, Pause while it runs or replays
        //  history: the one button on the command bar, and Pause/Break.
        RunOrPause,

        //  The code panes brought to the PC: the disassembly, and the source
        //  line when the PC has one.
        ShowNextStatement,

        //  From a line of Pascal to its p-code, and from an instruction in the
        //  P-code pane to its line.
        SwitchPascalView,

        //  The user's label for something in decompiled Pascal.
        LabelPascal,

        //  The panes and commands switched to the other processor, on a
        //  machine with a Z80.
        SwitchProcessor,

        First = Run,
        Last  = SwitchProcessor,
    };

    static constexpr DebuggerKeyScheme  kDefault = DebuggerKeyScheme::VisualStudio;

    static const DxuiKeyMap &  GetMap   (DebuggerKeyScheme scheme);
    static std::string         GetName  (DebuggerKeyScheme scheme);
    static bool                TryParse (const std::string & name, DebuggerKeyScheme & scheme);

    //  The pane a pane action opens, empty for any other action; and the
    //  pane action of a pane, none for a pane without one.
    static std::wstring           GetPaneOfAction (Action action);
    static std::optional<Action>  GetActionOfPane (const std::wstring & pane);

    //  Whether a focused text box keeps a key rather than the scheme getting it.
    //  Function keys and Ctrl or Alt chords always reach the scheme; Space and
    //  Enter reach it only from an empty box, and not even then when an empty
    //  line is itself input, as it is at a Monitor prompt; every other key stays
    //  with the box.
    static bool  DoesBoxKeepKey (WPARAM vk, bool ctrl, bool alt, bool boxFocused, bool boxEmpty, bool isEmptyLineInput);

private:
    static std::vector<DxuiKeyChord>  AddPaneKeys (std::span<const DxuiKeyChord> keys);
};
