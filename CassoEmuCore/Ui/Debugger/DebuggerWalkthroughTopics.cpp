#include "Pch.h"

#include "Core/UnicodeSymbols.h"
#include "Ui/Debugger/DebuggerWalkthroughTopics.h"
#include "Ui/Debugger/BranchArrowPicture.h"
#include "Ui/Debugger/DebuggerLayout.h"





//  The feature steps' text, each shared by the general walkthrough and its
//  topic.
static constexpr LPCWSTR  s_kpszWaybackTitle   = L"The Casso Wayback Machine";
static constexpr LPCWSTR  s_kpszWaybackBody    =
    L"The timeline shows thumbnails of the machine's screen over time. Hover over one to enlarge it, and click it to jump back to "
    L"that moment. The whole machine goes back: memory, registers, disks, and screen.\n\n"
    L"Click Live to return to the live state.";

static constexpr LPCWSTR  s_kpszStepBackTitle  = L"Step backward";
static constexpr LPCWSTR  s_kpszStepBackBody   =
    L"The buttons in the violet circles are the step and run buttons in reverse. Stepped too far? Step back into, over, or out.\n\n"
    L"The keys are easy to remember: add Alt to the key that goes forward.";

static constexpr LPCWSTR  s_kpszRunBackTitle   = L"Run backward";
static constexpr LPCWSTR  s_kpszRunBackBody    =
    L"Forgot to set a breakpoint? Set it now and run backward to it. The machine stops at the breakpoint's most recent hit.\n\n"
    L"To find the code that corrupted a byte, set a breakpoint on writes to it and run backward from the crash.";

static constexpr LPCWSTR  s_kpszParadoxTitle   = L"Change the past";
static constexpr LPCWSTR  s_kpszParadoxBody    =
    L"Sending new inputs or changing memory or registers while exploring history creates a paradox in the space-time "
    L"continuum. Fear not, as this paradox is resolved when you choose to continue forward with this new timeline or "
    L"discard the changes and preserve the existing timeline.";

static constexpr LPCWSTR  s_kpszFarBackTitle   = L"How far back you can go";
static constexpr LPCWSTR  s_kpszFarBackBody    =
    L"The status bar shows when the history starts and how much of its memory is free. When the memory is full, the oldest history "
    L"is dropped to make room for the newest. Click that part of the status bar to change how much memory is used.";

static constexpr LPCWSTR  s_kpszSourceTitle    = L"Source debugging";
static constexpr LPCWSTR  s_kpszSourceBody     =
    L"File > \"Open symbol or debug file\" loads symbols and labels. Loading a debug file automatically opens the associated source "
    L"files. The debugger supports C programs with ELF/DWARF debug info. For programs built with llvm-mos, it can show their "
    L"locals, imaginary registers, and soft stack.";

static constexpr LPCWSTR  s_kpszHeatMapTitle   = L"The heat map";
static constexpr LPCWSTR  s_kpszHeatMapBody    =
    L"Visualize the computer's entire 64 KB address space, with bytes colored by read/write/execute frequency.\n\n"
    L"The map moves through history with the machine, so step back and it steps back too.";

static constexpr LPCWSTR  s_kpszSectionsTitle  = L"Memory regions";
static constexpr LPCWSTR  s_kpszSectionsBody   =
    L"Each memory region is labeled, like the one outlined here: zero page, the stack, the text and hi-res pages, the I/O soft "
    L"switches, each slot's ROM, and the computer's ROM.";

static constexpr LPCWSTR  s_kpszBanksTitle     = L"Banks of memory";
static constexpr LPCWSTR  s_kpszBanksBody      =
    L"This lets you switch between banked memory sections.\n\n"
    L"CPU, the default, is the 64 KB the CPU addresses, with whichever banks were switched in at each access. The other choices "
    L"each show one bank by itself, even when it isn't switched in.";

static constexpr LPCWSTR  s_kpszRangesTitle    = L"Ranges";
static constexpr LPCWSTR  s_kpszRangesBody     =
    L"Create custom views of the memory ranges that matter most to your program. Choose a set of ranges here and the map "
    L"shows only those, in the set's order, like this. \"All memory\" shows everything again.\n\n"
    L"\"Edit ranges\", on the same drop-down, opens the heat map ranges pane. Make new sets there from addresses or "
    L"symbols, and put their ranges in any order.";

static constexpr LPCWSTR  s_kpszZoomTitle      = L"Zoom in";
static constexpr LPCWSTR  s_kpszZoomBody       =
    L"Use standard zoom controls (Ctrl+scroll wheel, Ctrl+0/Plus/Minus, or the Zoom widget at the bottom right corner) to zoom into "
    L"interesting locations.";

static constexpr LPCWSTR  s_kpszZoomFullTitle  = L"Turn it up to 11";
static constexpr LPCWSTR  s_kpszZoomFullBody   =
    L"Zoom in closer to see bytes that were executed disassembled into instructions, and data bytes shown in binary.\n\n"
    L"This is the busiest code in memory right now, with its heat changing as it runs.";

static constexpr LPCWSTR  s_kpszByteTitle      = L"A byte's history";
static constexpr LPCWSTR  s_kpszByteBody       =
    L"Hover over a byte to show its details. The details accurately reflect point-in-time reality as you use the Wayback Machine "
    L"to travel through history.\n\n"
    L"Right-click it to go to its last reader or writer in the disassembly, or to rewind the whole machine to the moment of its "
    L"last read or write with the Wayback Machine.";

static constexpr LPCWSTR  s_kpszDevicesTitle   = L"Device panels";
static constexpr LPCWSTR  s_kpszDevicesBody    =
    L"Get detailed debug information about specific hardware components you're working with. The Mockingboard, serial ports, "
    L"disk I/O, and more.";

static constexpr LPCWSTR  s_kpszLogsTitle      = L"Logs";
static constexpr LPCWSTR  s_kpszLogsBody       =
    L"View > Logs lists a log for each kind of event: memory switches, interrupts, disks, DOS calls, input, video, sound, "
    L"serial, network, and other devices.";

static constexpr LPCWSTR  s_kpszProfilerTitle  = L"The profiler";
static constexpr LPCWSTR  s_kpszProfilerBody   =
    L"The profiler shows where your code is spending its time. Visualize performance by flame graph, call tree, routine, "
    L"address, or opcode.\n\n"
    L"No need to remember to enable the profiler ahead of time to investigate a performance problem. The profiler works "
    L"with the Wayback Machine, so you can analyze performance live or at any point in the past.\n\n"
    L"This is a sample profile of a small game.";



static const DebuggerWalkthroughTopics::Step  s_kGeneralSteps[] =
{
    { DebuggerArea::CommandBar, L"Run and step",
      L"Run, pause, and step into, over, or out of the code. Each button's tip shows its key in the scheme chosen in Tools > \"Keyboard scheme\"." },

    { DebuggerArea::Timeline,         s_kpszWaybackTitle,  s_kpszWaybackBody,  DebuggerDemo::None, DebuggerTopic::GoingBack },
    { DebuggerArea::ReverseCommands,  s_kpszStepBackTitle, s_kpszStepBackBody, DebuggerDemo::None, DebuggerTopic::GoingBack },
    { DebuggerArea::ReverseRun,       s_kpszRunBackTitle,  s_kpszRunBackBody,  DebuggerDemo::None, DebuggerTopic::GoingBack },
    { DebuggerArea::Timeline,         s_kpszParadoxTitle,  s_kpszParadoxBody,  DebuggerDemo::None, DebuggerTopic::GoingBack },
    { DebuggerArea::HistoryStatus,    s_kpszFarBackTitle,  s_kpszFarBackBody,  DebuggerDemo::None, DebuggerTopic::GoingBack },

    { DebuggerArea::Disassembly, L"Disassembly",
      L"Shows disassembled instructions centered around the current PC, identified with a yellow arrow. Addresses are resolved "
      L"against symbols and labels from ROMs as well as symbol files you've loaded. Double-click a line, or press F9, to set or clear a breakpoint there.\n\n"
      L"Right-click a line to run to it, set the next statement, add a symbol or a bookmark, or mark bytes as data so they aren't "
      L"disassembled as code." },

    { DebuggerArea::DisassemblyTips, L"Before and after",
      L"Beside the instruction at the PC, the green text lists its inputs and their values: the registers it reads, the address it "
      L"accesses and the byte there, and the flags it tests.\n\n"
      L"Next to the inputs, the blue text is a preview of what the instruction will do, including its cycle count, so you can see "
      L"the result before you step." },

    { DebuggerArea::DisassemblyArrows, L"Branch arrows",
      L"The instruction at the PC shows an arrow to where it branches, jumps, or calls, grayed if the branch won't be taken. The "
      L"instruction a step just jumped to shows a dotted arrow from where it came.\n\n"
      L"Click an arrow to go to its other end, and click again to come back to the PC." },

    { DebuggerArea::FileMenu, s_kpszSourceTitle, s_kpszSourceBody, DebuggerDemo::OpenMenu },

    { DebuggerArea::Console, L"The console",
      L"Type any debugger command here. Used to another debugger? Casso is fluent in AppleWin (the default), the Apple II "
      L"Monitor, GSSquared, WinDbg, and of course Casso's native dialect. Choose your preferred dialect here and use the "
      L"commands you already know.\n\n"
      L"Tab completes a command, and HELP lists them all." },

    { DebuggerArea::Trace, L"Trace",
      L"Lists every instruction the machine ran, with the registers before it and the memory it accessed. With history on, it "
      L"goes back as far as history does.\n\n"
      L"File > \"Save trace...\" writes it to a text file." },

    { DebuggerArea::Registers, L"Registers",
      L"The CPU's registers and flags, the cycle count since power-on, and the last branch taken. While the machine is stopped, click a "
      L"value to change it." },

    { DebuggerArea::Breakpoints, L"Breakpoints",
      L"Set breakpoints on all the usual things: addresses, source lines, opcodes, and memory reads and writes. Then the unusual ones: "
      L"a sector read from a disk, the video beam at a spot on the screen, a read of memory never written, and a BASIC line or error.\n\n"
      L"Add a condition to stop only when it's true, or log a message in place of stopping. Clear a box to turn a breakpoint off." },

    { DebuggerArea::Watches, L"Watches, Autos, and Locals",
      L"Add an expression to Watches to follow its value as you step. Autos shows what the instruction at the PC and the one just run "
      L"touch, and Locals shows a C function's variables." },

    { DebuggerArea::Memory, L"Memory",
      L"Up to four memory windows. Type an address or a symbol in the Address box to go there, or type over the bytes to "
      L"change them. Made a mistake? Ctrl+Z undoes an edit, and Ctrl+Y redoes it.\n\n"
      L"Bytes that changed since the last stop are red. Turn on Heat to shade each byte by how often it's read and written; "
      L"a changed byte then has a red outline too." },

    { DebuggerArea::CallStack, L"The call stack",
      L"Shows how the program got to the current instruction: the subroutine it's in, then the one that called it, and so on. It's "
      L"accurate even in the Wayback Machine." },

    { DebuggerArea::None, L"Customize the window layout",
      L"Drag a tab onto a drop zone to dock it beside another pane or against an edge, or out of the window to float it. The View menu "
      L"opens any pane you close.\n\n"
      L"View > \"Reset window layout\" puts this arrangement back." },

    { DebuggerArea::ProjectMenu, L"Debug projects",
      L"Each program gets a debug project, created automatically the first time you debug it and saved as you work. It stores your "
      L"breakpoints, watches, bookmarks, symbol files, step filters, data markings, and the heat map's ranges, so they come back "
      L"the next time you load the program.\n\n"
      L"File > \"Save project as...\" saves it to a file of your choosing, and File > \"Project settings...\" sets commands to "
      L"run each time it opens.",
      DebuggerDemo::OpenMenu },

    { DebuggerArea::HeatMap,          s_kpszHeatMapTitle,  s_kpszHeatMapBody,  DebuggerDemo::None,        DebuggerTopic::HeatMap },
    { DebuggerArea::HeatMapSection,   s_kpszSectionsTitle, s_kpszSectionsBody, DebuggerDemo::None,        DebuggerTopic::HeatMap },
    { DebuggerArea::HeatMapBank,      s_kpszBanksTitle,    s_kpszBanksBody,    DebuggerDemo::None,        DebuggerTopic::HeatMap },
    { DebuggerArea::HeatMapRangeSet,  s_kpszRangesTitle,   s_kpszRangesBody,   DebuggerDemo::RangeSet,    DebuggerTopic::HeatMap },
    { DebuggerArea::HeatMap,          s_kpszZoomTitle,     s_kpszZoomBody,     DebuggerDemo::ZoomHalf,    DebuggerTopic::HeatMap },
    { DebuggerArea::HeatMap,          s_kpszZoomFullTitle, s_kpszZoomFullBody, DebuggerDemo::ZoomFull,    DebuggerTopic::HeatMap },
    { DebuggerArea::HeatMapByte,      s_kpszByteTitle,     s_kpszByteBody,     DebuggerDemo::ByteMenu,    DebuggerTopic::HeatMap },
    { DebuggerArea::Profiler,         s_kpszProfilerTitle, s_kpszProfilerBody, DebuggerDemo::OpenProfiler },
    { DebuggerArea::DevicePanelsMenu, s_kpszDevicesTitle,  s_kpszDevicesBody,  DebuggerDemo::OpenMenu,    DebuggerTopic::Logs },
    { DebuggerArea::LogsMenu,         s_kpszLogsTitle,     s_kpszLogsBody,     DebuggerDemo::OpenMenu,    DebuggerTopic::Logs },

    { DebuggerArea::HelpMenu, L"More walkthroughs",
      L"Help > Walkthroughs lists a walkthrough for each big feature: going back in time, debugging assembly, C, Pascal, and BASIC, the heat "
      L"map, logs and device panels, and the profiler.\n\n"
      L"Each also opens by itself the first time you use its feature.",
      DebuggerDemo::OpenMenu },
};


static const DebuggerWalkthroughTopics::Step  s_kGoingBackSteps[] =
{
    { DebuggerArea::Timeline,         s_kpszWaybackTitle,  s_kpszWaybackBody },
    { DebuggerArea::ReverseCommands,  s_kpszStepBackTitle, s_kpszStepBackBody },
    { DebuggerArea::ReverseRun,       s_kpszRunBackTitle,  s_kpszRunBackBody },
    { DebuggerArea::Timeline,         s_kpszParadoxTitle,  s_kpszParadoxBody },
    { DebuggerArea::HistoryStatus,    s_kpszFarBackTitle,  s_kpszFarBackBody },
};

static const DebuggerWalkthroughTopics::Step  s_kLogsSteps[] =
{
    { DebuggerArea::DevicePanelsMenu, s_kpszDevicesTitle, s_kpszDevicesBody, DebuggerDemo::OpenMenu },
    { DebuggerArea::LogsMenu,         s_kpszLogsTitle,    s_kpszLogsBody,    DebuggerDemo::OpenMenu },
};

static const DebuggerWalkthroughTopics::Step  s_kSourceSteps[] =
{
    { DebuggerArea::FileMenu, L"Symbols and debug files",
      L"File > \"Open symbol or debug file\" loads your program's symbols, and addresses everywhere are resolved against "
      L"them. A debug file (.dbg) from Casso's assemblers or the ca65 tools, an ELF file with DWARF debug info, or a Merlin listing "
      L"also links each address to its line of source.\n\n"
      L"Dropping the file on the debugger loads it too.",
      DebuggerDemo::OpenMenu },

    { DebuggerArea::Source, L"Your source",
      L"Your program's source opens in a tab, syntax-highlighted for its particular assembler, and the line at the PC is "
      L"highlighted. If a source file isn't found automatically, simply drag-and-drop it on the debugger to open it." },

    { DebuggerArea::StepBy, L"Step by line",
      L"When a source tab is active, the stepping operates in source mode, one line at a time. When disassembly is active, "
      L"the debugger single-steps one instruction at a time.\n\n"
      L"You can also click \"Step by\" on the status bar to switch between the two." },

    { DebuggerArea::SourceLine, L"Breakpoints on source lines",
      L"Press F9 on a line, or double-click it, to set a breakpoint there." },

    { DebuggerArea::SourceHeat, L"Heat",
      L"\"Show heat\", the flame button on the toolbar, shades each line by how often its code ran." },

    { DebuggerArea::Disassembly, L"Source in the disassembly",
      L"Check \"Show source code\" on the disassembly's toolbar to put each line of source above the code it assembled to.",
      DebuggerDemo::SourceRows },
};

static const DebuggerWalkthroughTopics::Step  s_kCSteps[] =
{
    { DebuggerArea::Source, L"Debugging C",
      L"Use llvm-mos and build with the \"-g\" switch to generate an ELF file with DWARF debug information. Load the .elf "
      L"file with File > \"Load file into memory\" to load and jump to the program's entry point.\n\n"
      L"Loading it turns on source-level debugging, which steps by source lines rather than individual instructions. Click "
      L"in the disassembly to step by instruction, and click in the source to step by line again. The \"Step by\" item on "
      L"the status bar switches between the two." },

    { DebuggerArea::Locals, L"Locals",
      L"Shows the function's parameters and local variables." },

    { DebuggerArea::Autos, L"Autos",
      L"Shows the variables read or written by the current line, as well as any variables written by the previous line." },

    { DebuggerArea::Watches, L"Watches",
      L"Add watches on specific variables or full C expressions of interest." },

    { DebuggerArea::SoftStack, L"Soft stack",
      L"Shows each C function's frame on the stack." },

    { DebuggerArea::SoftRegisters, L"Imaginary registers",
      L"Shows llvm-mos's \"imaginary registers\", which use the zero page as registers: RC0 to RC31, and RS0 to RS15 over "
      L"each pair of them. RS0 is the soft stack pointer." },
};

static const DebuggerWalkthroughTopics::Step  s_kPascalSteps[] =
{
    { DebuggerArea::Source, L"Debugging Apple Pascal",
      L"Shows your Pascal program. The next line to run is highlighted. If you have the compiler's listing, you see the original "
      L"source. Without one, Casso decompiles the program's p-code.\n\n"
      L"A listing on a disk in a drive is found automatically. Drop any other listing on the debugger to use it. Press F9 on a line, "
      L"or double-click it, to set a breakpoint there." },

    { DebuggerArea::StepBy, L"Stepping in Pascal",
      L"Click in the source to step by line, in the P-code pane to step by p-code instruction, or in the disassembly to step through "
      L"Apple's interpreter. You can also click \"Step by\" on the status bar to switch between them." },

    { DebuggerArea::CallStack, L"Procedures and functions",
      L"Shows the active procedures and functions, newest first, and the current line in each. Double-click one to go to its line and "
      L"see its variables in Locals." },

    { DebuggerArea::Locals, L"Locals",
      L"Shows the procedure's parameters and variables. Open a record, an array, a set, or a pointer to see what's in it, and "
      L"double-click a value to change it.\n\n"
      L"To follow a variable or a Pascal expression in any procedure, add it to Watches." },

    { DebuggerArea::PCode, L"P-code",
      L"Apple's compiler turns Pascal into p-code, which its interpreter runs. This pane shows the procedure's p-code. The "
      L"Comment column shows what each instruction does, so you don't need to know p-code.\n\n"
      L"The next instruction to run is highlighted. Press F9 on an instruction to set a breakpoint there.\n\n"
      L"View > \"P-code\" > \"P-code 1\" opens it." },

    { DebuggerArea::PascalRegisters, L"Pascal registers",
      L"Shows the Pascal interpreter's registers. IPC is the address of the next p-code instruction. MP points to the procedure's "
      L"variables, and BASE to the program's. Double-click a value to change it." },

    { DebuggerArea::PascalStack, L"Pascal stack",
      L"Shows the intermediate values p-code instructions work on, newest first. Most instructions take their operands from here and "
      L"put their result back." },
};

static const DebuggerWalkthroughTopics::Step  s_kHeatMapSteps[] =
{
    { DebuggerArea::HeatMap,         s_kpszHeatMapTitle,   s_kpszHeatMapBody },
    { DebuggerArea::HeatMapSection,  s_kpszSectionsTitle,  s_kpszSectionsBody },
    { DebuggerArea::HeatMapBank,     s_kpszBanksTitle,     s_kpszBanksBody },
    { DebuggerArea::HeatMapRangeSet, s_kpszRangesTitle,   s_kpszRangesBody,   DebuggerDemo::RangeSet },
    { DebuggerArea::HeatMap,         s_kpszZoomTitle,     s_kpszZoomBody,     DebuggerDemo::ZoomHalf },
    { DebuggerArea::HeatMap,         s_kpszZoomFullTitle, s_kpszZoomFullBody, DebuggerDemo::ZoomFull },
    { DebuggerArea::HeatMapByte,     s_kpszByteTitle,     s_kpszByteBody,     DebuggerDemo::ByteMenu },
};

static const DebuggerWalkthroughTopics::Step  s_kProfilerSteps[] =
{
    { DebuggerArea::Profiler, s_kpszProfilerTitle, s_kpszProfilerBody, DebuggerDemo::OpenProfiler },

    { DebuggerArea::ProfilerPeriod, L"Choose a period",
      L"Show chooses the history to profile: the last 5, 10, or 60 seconds, the last 5 minutes, or all of it since history "
      L"started.\n\n"
      L"To count as the machine runs, right-click the list and choose \"Start profiling\". Reset starts the counts over.",
      DebuggerDemo::OpenProfiler },

    { DebuggerArea::ProfilerTimeline, L"The profiler's timeline",
      L"The strip across the top covers the period you chose. Each bar is one frame of video, about 1/60 of a second, "
      L"divided into the colors of its busiest routines. For a long period, each bar shows several frames. Hover over a bar for its "
      L"routines.\n\n"
      L"Drag across bars to select a region, and double-click the region to zoom in to it. The wheel zooms in and out too. "
      L"Alt+Left and Alt+Right, or the mouse's back and forward buttons, step back and forward through the zoom levels.",
      DebuggerDemo::OpenProfiler },

    { DebuggerArea::ProfilerView, L"Views",
      L"Choose a view: routines, the call tree, a flame graph, addresses, or opcodes. Click a column heading to sort by it, and "
      L"right-click an address to add a symbol there.\n\n"
      L"Save writes the profile to a text file.",
      DebuggerDemo::OpenProfiler },

    { DebuggerArea::Profiler, L"The flame graph",
      L"Each routine is a bar as wide as its cycles, under the routine that called it. Click a bar to see its code in the "
      L"disassembly, and double-click it to zoom in. Double-click \"Top level\" to zoom out.",
      DebuggerDemo::FlameGraph },
};

static const DebuggerWalkthroughTopics::Step  s_kBasicSteps[] =
{
    { DebuggerArea::BasicProgram, L"Applesoft BASIC",
      L"Shows the Applesoft BASIC program in memory, highlighting the currently executing line. When that line has several "
      L"statements, the ones that aren't running are dimmed. Press F9 on a line, or "
      L"double-click it, to stop there. All of the standard breakpoint and watch things work here too.\n\n"
      L"View > \"Source files\" > \"BASIC program\" opens it." },

    { DebuggerArea::StepCommands, L"Stepping in BASIC",
      L"With the BASIC pane active, \"Step into\" runs to the next statement, into a GOSUB. \"Step over\" runs to the next "
      L"line, and \"Step out\" runs until the GOSUB returns." },

    { DebuggerArea::Breakpoints, L"BASIC breakpoints",
      L"Stop when a variable changes, or on an error, even one that ONERR handles. The New drop-down in the Breakpoints pane "
      L"lists them under BASIC: Line, \"Variable change\", and Errors." },

    { DebuggerArea::Autos, L"BASIC variables in Autos",
      L"Autos lists the variables and array elements that the current statement and the one before it use, so the list "
      L"changes as you step. S(I) shows the element for the current value of I." },

    { DebuggerArea::Watches, L"BASIC variables in Watches",
      L"Watches lists the variables you add, wherever the program is stopped. Type them the same way you do in BASIC, such as A$, "
      L"X(2,3), or S(I)." },

    { DebuggerArea::BasicVariables, L"All the BASIC variables",
      L"The \"BASIC variables\" tab lists every variable and array element in the program.\n\n"
      L"View > \"BASIC variables\" opens it." },

    { DebuggerArea::CallStack, L"GOSUBs and FOR loops",
      L"The GOSUB returns and FOR loops in progress, newest first. Double-click one to see its line." },
};



static const DebuggerWalkthroughTopics::Topic  s_kTopics[] =
{
    { DebuggerTopic::General,         "general",    L"Intro to the debugger",        s_kGeneralSteps   },
    { DebuggerTopic::GoingBack,       "goingBack",  L"Going back in time",           s_kGoingBackSteps },
    { DebuggerTopic::SourceDebugging, "source",     L"Debugging assembly",           s_kSourceSteps    },
    { DebuggerTopic::CDebugging,      "c",          L"Debugging C",                  s_kCSteps         },
    { DebuggerTopic::PascalDebugging, "pascal",     L"Debugging Pascal",             s_kPascalSteps    },
    { DebuggerTopic::BasicProgram,    "basic",      L"Debugging BASIC",              s_kBasicSteps     },
    { DebuggerTopic::HeatMap,         "heatMap",    L"The heat map",                 s_kHeatMapSteps   },
    { DebuggerTopic::Logs,            "logs",       L"Logs and device panels",       s_kLogsSteps      },
    { DebuggerTopic::Profiler,        "profiler",   L"The profiler",                 s_kProfilerSteps  },
};

static_assert (std::size (s_kTopics) == static_cast<size_t> (DebuggerTopic::Count));





////////////////////////////////////////////////////////////////////////////////
//
//  DebuggerWalkthroughTopics::GetTopics
//
////////////////////////////////////////////////////////////////////////////////

std::span<const DebuggerWalkthroughTopics::Topic> DebuggerWalkthroughTopics::GetTopics()
{
    return s_kTopics;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DebuggerWalkthroughTopics::GetTopic
//
////////////////////////////////////////////////////////////////////////////////

const DebuggerWalkthroughTopics::Topic & DebuggerWalkthroughTopics::GetTopic (DebuggerTopic id)
{
    size_t  last  = std::size (s_kTopics) - 1;
    size_t  index = static_cast<size_t> (id) < last ? static_cast<size_t> (id) : last;



    return GetTopics()[index];
}





////////////////////////////////////////////////////////////////////////////////
//
//  DebuggerWalkthroughTopics::BuildSteps
//
////////////////////////////////////////////////////////////////////////////////

std::vector<DxuiWalkthroughStep> DebuggerWalkthroughTopics::BuildSteps (DebuggerTopic id)
{
    return BuildSteps (GetTopic (id).steps);
}





////////////////////////////////////////////////////////////////////////////////
//
//  DebuggerWalkthroughTopics::BuildSteps
//
////////////////////////////////////////////////////////////////////////////////

std::vector<DxuiWalkthroughStep> DebuggerWalkthroughTopics::BuildSteps (std::span<const Step> steps)
{
    std::vector<DxuiWalkthroughStep>  cards;



    for (const Step & step : steps)
    {
        DxuiWalkthroughStep  card;

        card.area  = (step.area == DebuggerArea::None) ? DxuiWalkthroughStep::kNoArea : static_cast<int> (step.area);
        card.title = step.title;
        card.body  = step.body;

        //  The PC is seldom on a branch, so the arrows step has a picture
        //  of each kind of arrow.
        if (step.area == DebuggerArea::DisassemblyArrows)
        {
            card.paintPicture     = &BranchArrowPicture::Paint;
            card.pictureHeightDip = BranchArrowPicture::kHeightDip;
        }

        cards.push_back (std::move (card));
    }

    return cards;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DebuggerWalkthroughTopics::BuildIntro
//
//  The welcome card ahead of the general walkthrough when it opens by
//  itself (FR-437): take the tour now, later, or not at all, and where to
//  find it.
//
////////////////////////////////////////////////////////////////////////////////

DxuiWalkthroughStep DebuggerWalkthroughTopics::BuildIntro()
{
    DxuiWalkthroughStep  intro;



    intro.title      = L"Welcome to the Casso debugger";
    intro.body       = std::wstring (L"Stop the machine anywhere, single-step through its code, and watch its memory, registers, and "
                                     L"devices as it runs. Experiment with time travel using the Casso Wayback Machine") + s_kpszEmDash +
                       L"TARDIS not required.\n\n"
                       L"Would you like a quick tour of the window? To take it later, choose Help > Walkthroughs.";
    intro.isIntro    = true;
    intro.closeLabel = L"No thanks";
    intro.nextLabel  = L"Take the tour";

    return intro;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DebuggerWalkthroughTopics::GetPaneId
//
////////////////////////////////////////////////////////////////////////////////

std::wstring DebuggerWalkthroughTopics::GetPaneId (DebuggerArea area)
{
    std::wstring  pane;



    switch (area)
    {
        case DebuggerArea::Disassembly:
        case DebuggerArea::DisassemblyTips:
        case DebuggerArea::DisassemblyArrows: pane = DebuggerLayout::kCode;              break;
        case DebuggerArea::Source:
        case DebuggerArea::SourceLine:
        case DebuggerArea::SourceHeat:      pane = DebuggerLayout::kSource;              break;
        case DebuggerArea::Console:         pane = DebuggerLayout::kConsole;             break;
        case DebuggerArea::Registers:       pane = DebuggerLayout::kRegisters;           break;
        case DebuggerArea::Breakpoints:     pane = DebuggerLayout::kBreakpoints;         break;
        case DebuggerArea::Watches:         pane = DebuggerLayout::kWatches;             break;
        case DebuggerArea::Autos:           pane = DebuggerLayout::kAutos;               break;
        case DebuggerArea::Locals:          pane = DebuggerLayout::kLocals;              break;
        case DebuggerArea::BasicVariables:  pane = DebuggerLayout::kBasicVariables;      break;
        case DebuggerArea::SoftRegisters:   pane = DebuggerLayout::kSoftRegisters;       break;
        case DebuggerArea::SoftStack:       pane = DebuggerLayout::kSoftStack;           break;
        case DebuggerArea::PCode:           pane = DebuggerLayout::kPCode;               break;
        case DebuggerArea::PascalRegisters: pane = DebuggerLayout::kPascalRegisters;     break;
        case DebuggerArea::PascalStack:     pane = DebuggerLayout::kPascalStack;         break;
        case DebuggerArea::Trace:           pane = DebuggerLayout::kTrace;               break;
        case DebuggerArea::Memory:          pane = DebuggerLayout::GetMemoryPaneId (1);  break;
        case DebuggerArea::Stack:           pane = DebuggerLayout::kStack;               break;
        case DebuggerArea::CallStack:       pane = DebuggerLayout::kCallStack;           break;
        case DebuggerArea::HeatMap:
        case DebuggerArea::HeatMapSection:
        case DebuggerArea::HeatMapBank:
        case DebuggerArea::HeatMapByte:
        case DebuggerArea::HeatMapRangeSet: pane = DebuggerLayout::kHeatMap;             break;
        case DebuggerArea::BasicProgram:    pane = DebuggerLayout::kBasicProgram;        break;
        case DebuggerArea::Profiler:
        case DebuggerArea::ProfilerPeriod:
        case DebuggerArea::ProfilerTimeline:
        case DebuggerArea::ProfilerView:    pane = DebuggerLayout::kProfiler;            break;
        case DebuggerArea::CommandBar:
        case DebuggerArea::StepCommands:
        case DebuggerArea::ReverseCommands:
        case DebuggerArea::ReverseRun:
        case DebuggerArea::Timeline:
        case DebuggerArea::HistoryStatus:
        case DebuggerArea::StepBy:
        case DebuggerArea::FileMenu:
        case DebuggerArea::ProjectMenu:
        case DebuggerArea::LogsMenu:
        case DebuggerArea::DevicePanelsMenu:
        case DebuggerArea::HelpMenu:
        case DebuggerArea::None:                                                         break;
    }

    return pane;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DebuggerWalkthroughTopics::GetSample
//
//  The BASIC, C, and Pascal topics have one sample for all of their steps, so their
//  panes don't change between cards. The assembly topic's opens after its
//  first card, which is about loading a program.
//
////////////////////////////////////////////////////////////////////////////////

DebuggerSample DebuggerWalkthroughTopics::GetSample (DebuggerTopic topic, DebuggerArea area)
{
    switch (area)
    {
        case DebuggerArea::Profiler:
        case DebuggerArea::ProfilerPeriod:
        case DebuggerArea::ProfilerTimeline:
        case DebuggerArea::ProfilerView:     return DebuggerSample::Profile;
        default:                             break;
    }

    switch (topic)
    {
        case DebuggerTopic::BasicProgram:    return DebuggerSample::Basic;
        case DebuggerTopic::CDebugging:      return DebuggerSample::C;
        case DebuggerTopic::PascalDebugging: return DebuggerSample::Pascal;
        case DebuggerTopic::SourceDebugging: return (area == DebuggerArea::FileMenu) ? DebuggerSample::None : DebuggerSample::Assembly;
        default:                             break;
    }

    return DebuggerSample::None;
}
