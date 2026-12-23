#include "Pch.h"

#include "Ui/Debugger/DebuggerWalkthroughTopics.h"
#include "Ui/Debugger/BranchArrowPicture.h"
#include "Ui/Debugger/DebuggerLayout.h"





//  The feature steps' text, each shared by the general walkthrough and its
//  topic.
static constexpr LPCWSTR  s_kpszGoingBackTitle = L"Going back in time";
static constexpr LPCWSTR  s_kpszGoingBackBody  =
    L"Step back, run backward to the last breakpoint, or click a point in the Wayback Machine, and the whole machine goes back: "
    L"memory, registers, disks, and screen. Change anything in the past and, after you confirm, the machine goes live from there.\n\n"
    L"Tools > Options sets how much memory history uses.";

static constexpr LPCWSTR  s_kpszSourceTitle    = L"Source debugging";
static constexpr LPCWSTR  s_kpszSourceBody     =
    L"File > \"Open symbol or debug file\" loads symbols and labels. Loading a debug file automatically opens the associated source "
    L"files. The debugger supports C programs with ELF/DWARF debug info. For programs built with llvm-mos, it can show their "
    L"locals, imaginary registers, and soft stack.";

static constexpr LPCWSTR  s_kpszHeatMapTitle   = L"The heat map";
static constexpr LPCWSTR  s_kpszHeatMapBody    =
    L"Visualize the Apple's entire 64 KB address space, with bytes colored by read/write/execute frequency.\n\n"
    L"The map moves through history with the machine, so step back and it steps back too.";

static constexpr LPCWSTR  s_kpszSectionsTitle  = L"Memory regions";
static constexpr LPCWSTR  s_kpszSectionsBody   =
    L"Each memory region is labeled, like the one outlined here: zero page, the stack, the text and hi-res pages, the I/O soft "
    L"switches, each slot's ROM, and the Apple's ROM.";

static constexpr LPCWSTR  s_kpszBanksTitle     = L"Banks of memory";
static constexpr LPCWSTR  s_kpszBanksBody      =
    L"With a Language Card, Bank selects the memory that the map shows. CPU, the default, is the 64 KB the CPU "
    L"addresses, with whatever is switched in at the time.\n\n"
    L"Main RAM, Aux RAM, the language cards, and ROM each show where the accesses really went, such as a write to aux memory with "
    L"RAMWRT on.";

static constexpr LPCWSTR  s_kpszRangesTitle    = L"Ranges";
static constexpr LPCWSTR  s_kpszRangesBody     =
    L"Choose a set of ranges here and the map shows only those, in the set's order, like this. All memory shows everything "
    L"again.\n\n"
    L"Edit ranges, on the same drop-down, opens the heat map ranges pane. Make new sets there from addresses or symbols, and put "
    L"their ranges in any order.";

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
    L"View > Logs shows the log for each kind of event: disk, input, video, sound, serial, and network.";

static constexpr LPCWSTR  s_kpszProfilerTitle  = L"The profiler";
static constexpr LPCWSTR  s_kpszProfilerBody   =
    L"The profiler shows where your code is spending its time. Visualize performance by flame graph, call tree, routine, address, "
    L"or opcode.\n\n"
    L"The profiler works with the Wayback Machine, so you can analyze performance live or at any point in the past.";



static const DebuggerWalkthroughTopics::Step  s_kGeneralSteps[] =
{
    { DebuggerArea::CommandBar, L"Run and step",
      L"Run, pause, and step into, over, or out of the code. Each button's tip has its key in the scheme chosen in Tools > \"Keyboard scheme\".\n\n"
      L"The buttons in the violet circles step back in time: back into, over, or out, or run backward. Forgot to set a breakpoint? "
      L"Set it now and run backward to it." },

    { DebuggerArea::Timeline, L"The Casso Wayback Machine",
      L"The timeline shows thumbnails of the Apple's screen over time. Click anywhere to jump back in time to the exact state the "
      L"machine was in at that point. Run or step forward or backward from any point, or click Live to return to the live state.\n\n"
      L"Sending new inputs or changing memory or registers while exploring history creates a paradox in the space-time "
      L"continuum. This paradox is resolved when you choose to continue forward with this new timeline or discard the changes and "
      L"preserve the existing timeline.",
      DebuggerDemo::None, DebuggerTopic::GoingBack },

    { DebuggerArea::Disassembly, L"Disassembly",
      L"Shows disassembled instructions centered around the current PC, identified with a yellow arrow. Addresses are resolved "
      L"against symbols and labels from ROMs as well as symbol files you've loaded. Double-click a line, or press F9, to set or clear a breakpoint there.\n\n"
      L"Right-click a line to run to it, set the next statement, add a symbol or a bookmark, or mark bytes as data so they aren't "
      L"disassembled as code." },

    { DebuggerArea::DisassemblyTips, L"Before and after",
      L"Beside the instruction at the PC, the green text lists its inputs and their values: the registers it reads, the address it "
      L"accesses and the byte there, and the flags it tests.\n\n"
      L"The cyan text after it previews the effects of running the instruction, including the cycle count, so you can see the result "
      L"before you step." },

    { DebuggerArea::DisassemblyArrows, L"Branch arrows",
      L"The instruction at the PC shows an arrow to where it branches, jumps, or calls, grayed if the branch won't be taken. The "
      L"instruction a step just jumped to shows a dotted arrow from where it came.\n\n"
      L"Click an arrow to go to its other end, and click again to come back to the PC." },

    { DebuggerArea::FileMenu, s_kpszSourceTitle, s_kpszSourceBody, DebuggerDemo::OpenMenu },

    { DebuggerArea::Console, L"The console",
      L"Type any debugger command here. Used to another debugger? Choose its dialect here and use the commands you already know: "
      L"AppleWin's (the default), the Apple II Monitor's, GSSquared's, WinDbg's, or Casso's.\n\n"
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
      L"Add an expression to Watches to follow its value as you step. Autos has what the instruction at the PC and the one just run "
      L"touch, and Locals has a C function's variables." },

    { DebuggerArea::Memory, L"Memory",
      L"Up to four memory windows. Type an address or a symbol in the Address box to go there, or type over the bytes to change them. "
      L"Made a mistake? Ctrl+Z undoes an edit, and Ctrl+Y redoes it.\n\n"
      L"Bytes that changed in the last step are red. Turn on Heat to shade each byte by how often it's read and written." },

    { DebuggerArea::CallStack, L"The call stack",
      L"Each subroutine the PC is in, innermost first.\n\n"
      L"With history on, the call stack is rebuilt for any point you move back to." },

    { DebuggerArea::None, L"Customize the window layout",
      L"Drag a tab onto a drop zone to dock it beside another pane or against an edge, or out of the window to float it. The View menu "
      L"opens any pane you close.\n\n"
      L"View > \"Reset window layout\" puts this arrangement back." },

    { DebuggerArea::FileMenu, L"Debug projects",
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
      L"Help > Walkthroughs has a walkthrough for each big feature: going back in time, debugging assembly, C, and BASIC, the heat "
      L"map, logs and device panels, and the profiler.\n\n"
      L"Each also opens by itself the first time you use its feature.",
      DebuggerDemo::OpenMenu },
};


static const DebuggerWalkthroughTopics::Step  s_kGoingBackSteps[] = { { DebuggerArea::Timeline,  s_kpszGoingBackTitle,  s_kpszGoingBackBody } };

static const DebuggerWalkthroughTopics::Step  s_kLogsSteps[] =
{
    { DebuggerArea::DevicePanelsMenu, s_kpszDevicesTitle, s_kpszDevicesBody, DebuggerDemo::OpenMenu },
    { DebuggerArea::LogsMenu,         s_kpszLogsTitle,    s_kpszLogsBody,    DebuggerDemo::OpenMenu },
};

static const DebuggerWalkthroughTopics::Step  s_kSourceSteps[] =
{
    { DebuggerArea::FileMenu, L"Symbols and debug files",
      L"File > \"Open symbol or debug file\" loads your program's symbols, and labels replace addresses everywhere. A debug file from "
      L"ca65 or Casso's as65, an ELF file with DWARF debug info, or a Merlin listing, also links each address to its line of "
      L"source.\n\n"
      L"Dropping the file on the debugger loads it too.",
      DebuggerDemo::OpenMenu },

    { DebuggerArea::Source, L"Your source",
      L"Your program's source opens in a tab, colored for its assembler, and the line at the PC is highlighted. When a source file "
      L"isn't found, drop it on the debugger." },

    { DebuggerArea::Source, L"Step by line",
      L"With the source in front, the step buttons step a line of source at a time. With the disassembly in front, they step an "
      L"instruction at a time.\n\n"
      L"Click Step by instruction on the status bar to switch between the two." },

    { DebuggerArea::Source, L"Breakpoints and heat",
      L"Press F9 on a line, or double-click it, to set a breakpoint there. Show heat, the flame on the toolbar, shades each line by "
      L"how often its code ran." },

    { DebuggerArea::Disassembly, L"Source in the disassembly",
      L"Check Show source code on the disassembly's toolbar to put each line of source above the code it assembled to." },
};

static const DebuggerWalkthroughTopics::Step  s_kCSteps[] =
{
    { DebuggerArea::Source, L"Debugging C",
      L"Use llvm-mos and build with the \"-g\" switch to generate an ELF file with DWARF debug information. Load the .elf file with "
      L"File > \"Load file into memory\" to load and jump to the program's entry point.\n\n"
      L"Opening a source file enables source-level debugging which steps by source lines rather than individual instructions. Toggle back to instruction-level debugging by "
      L"clicking the \"Step by\" item in the status bar." },

    { DebuggerArea::Locals, L"Locals",
      L"Shows the function's parameters and local variables." },

    { DebuggerArea::Autos, L"Autos",
      L"Shows the variables read or written by the current line, as well as any variables written by the previous line." },

    { DebuggerArea::Watches, L"Watches",
      L"Add watches on specific variables or full C expressions of interest." },

    { DebuggerArea::SoftStack, L"Soft stack",
      L"Shows each C function's frame on the stack." },

    { DebuggerArea::SoftRegisters, L"Imaginary registers",
      L"llvm-mos uses zero page as registers: RC0 to RC31, and RS0 to RS15 over each pair of them. RS0 is the soft stack "
      L"pointer." },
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
      L"Show chooses the history to profile: the last 5, 10, or 60 seconds, the last 5 minutes, or all of it since history started.\n\n"
      L"To count as the machine runs, right-click the list and choose Start profiling. Reset starts the counts over.",
      DebuggerDemo::OpenProfiler },

    { DebuggerArea::ProfilerTimeline, L"The timeline",
      L"A bar for each frame, as tall as its share of the cycles, in the colors of the busiest routines. Rest the pointer on a frame for "
      L"its routines.\n\n"
      L"Drag across frames to profile only those, and turn the wheel to zoom. Alt+Left and Alt+Right, or the mouse's back and forward "
      L"buttons, go back and forward through zooms and selections.",
      DebuggerDemo::OpenProfiler },

    { DebuggerArea::ProfilerView, L"Views",
      L"Choose a view: routines, the call tree, a flame graph, addresses, or opcodes. Click a column heading to sort by it, and "
      L"right-click an address to add a symbol there.\n\n"
      L"Save writes the profile to a text file.",
      DebuggerDemo::OpenProfiler },

    { DebuggerArea::Profiler, L"The flame graph",
      L"Each routine is a bar as wide as its cycles, under the routine that called it. Click a bar to see its code in the disassembly, "
      L"and double-click it to zoom in. Double-click Top level to zoom out.",
      DebuggerDemo::FlameGraph },
};

static const DebuggerWalkthroughTopics::Step  s_kBasicSteps[] =
{
    { DebuggerArea::BasicProgram, L"The BASIC program",
      L"The Applesoft program in memory, a line to a row, and the line running is highlighted. Press F9 on a line, or double-click "
      L"it, to stop there.\n\n"
      L"View > \"Source files\" > \"BASIC program\" opens it." },

    { DebuggerArea::BasicProgram, L"Stepping in BASIC",
      L"With the program in front, Step into runs to the next statement, into a GOSUB. Step over runs to the next line, and Step "
      L"out runs until the GOSUB returns." },

    { DebuggerArea::Breakpoints, L"BASIC breakpoints",
      L"Stop when a variable changes, or on an error, even one ONERR handles. The New drop-down in the Breakpoints pane lists them "
      L"under BASIC: Line, Variable change, and Errors." },

    { DebuggerArea::Watches, L"BASIC variables",
      L"While the program is stopped, the variables the statement uses are listed here. Add any variable as Applesoft writes it, "
      L"such as A$ or X(2,3)." },

    { DebuggerArea::CallStack, L"GOSUBs and FOR loops",
      L"The GOSUB returns and FOR loops in progress, newest first. Double-click one to see its line." },
};



static const DebuggerWalkthroughTopics::Topic  s_kTopics[] =
{
    { DebuggerTopic::General,         "general",    L"Intro to the debugger",        s_kGeneralSteps   },
    { DebuggerTopic::GoingBack,       "goingBack",  L"Going back in time",           s_kGoingBackSteps },
    { DebuggerTopic::SourceDebugging, "source",     L"Debugging assembly",           s_kSourceSteps    },
    { DebuggerTopic::CDebugging,      "c",          L"Debugging C",                  s_kCSteps         },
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
    std::vector<DxuiWalkthroughStep>  steps;



    for (const Step & step : GetTopic (id).steps)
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

        steps.push_back (std::move (card));
    }

    return steps;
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
    intro.body       = L"Stop the Apple anywhere, step through its code an instruction at a time, and watch its memory, registers, and "
                       L"devices as it runs. Step backward through its history to find out how it got where it is.\n\n"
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
        case DebuggerArea::Source:          pane = DebuggerLayout::kSource;              break;
        case DebuggerArea::Console:         pane = DebuggerLayout::kConsole;             break;
        case DebuggerArea::Registers:       pane = DebuggerLayout::kRegisters;           break;
        case DebuggerArea::Breakpoints:     pane = DebuggerLayout::kBreakpoints;         break;
        case DebuggerArea::Watches:         pane = DebuggerLayout::kWatches;             break;
        case DebuggerArea::Autos:           pane = DebuggerLayout::kAutos;               break;
        case DebuggerArea::Locals:          pane = DebuggerLayout::kLocals;              break;
        case DebuggerArea::SoftRegisters:   pane = DebuggerLayout::kSoftRegisters;       break;
        case DebuggerArea::SoftStack:       pane = DebuggerLayout::kSoftStack;           break;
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
        case DebuggerArea::Timeline:
        case DebuggerArea::FileMenu:
        case DebuggerArea::LogsMenu:
        case DebuggerArea::DevicePanelsMenu:
        case DebuggerArea::HelpMenu:
        case DebuggerArea::None:                                                         break;
    }

    return pane;
}
