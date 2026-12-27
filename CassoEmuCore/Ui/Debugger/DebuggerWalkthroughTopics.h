#pragma once

#include "Pch.h"





////////////////////////////////////////////////////////////////////////////////
//
//  DebuggerTopic / DebuggerDemo / DebuggerArea
//
//  The debugger's walkthrough topics (FR-433), and the parts of the window a
//  step can outline (FR-429). None is a step about a feature, with the whole
//  window dimmed and the card centered.
//
////////////////////////////////////////////////////////////////////////////////

enum class DebuggerTopic
{
    General,
    GoingBack,
    SourceDebugging,
    CDebugging,
    BasicProgram,
    HeatMap,
    Logs,
    Profiler,
    Count,
};


//  What a step does as it opens, beyond bringing its pane to the front: the
//  heat map showing a set of ranges with the range set drop-down open, or
//  zoomed in partway, then all the way, on the busiest code, and then with
//  that byte's tip and its menu open; the step's menu open, and its submenu
//  where the area is one; the profiler opened, closed again after the step if it was
//  closed; or the profiler's flame graph.
enum class DebuggerDemo
{
    None,
    RangeSet,
    ZoomHalf,
    ZoomFull,
    ByteMenu,
    OpenMenu,
    OpenProfiler,
    FlameGraph,
};


//  The sample a step's cards are about where the machine has no program of
//  its kind: a profile, or a stopped program in BASIC, C, or assembly.
enum class DebuggerSample
{
    None,
    Profile,
    Basic,
    C,
    Assembly,
};


enum class DebuggerArea
{
    CommandBar,
    Timeline,
    Disassembly,
    DisassemblyTips,    // the inputs and results beside the instruction at the PC
    DisassemblyArrows,  // the branch arrows to and from the instruction at the PC
    Source,
    Console,
    Trace,
    Registers,
    Breakpoints,
    Watches,
    Autos,
    Locals,
    SoftRegisters,      // the Imaginary registers pane
    SoftStack,
    Memory,
    Stack,
    CallStack,
    HeatMap,
    HeatMapSection,     // a labeled section of the heat map
    HeatMapBank,        // the heat map's Bank drop-down
    HeatMapRangeSet,    // the heat map's range set drop-down
    HeatMapByte,        // a byte of the heat map, with its tip and its menu
    BasicProgram,
    Profiler,
    ProfilerPeriod,     // the profiler's Show drop-down
    ProfilerTimeline,   // the profiler's timeline of frames
    ProfilerView,       // the profiler's view drop-down
    FileMenu,           // File, with the row that opens a symbol or debug file
    ProjectMenu,        // File, with its project rows
    LogsMenu,           // View > Logs
    DevicePanelsMenu,   // View > Device panels
    HelpMenu,           // Help > Walkthroughs
    None,
};





////////////////////////////////////////////////////////////////////////////////
//
//  DebuggerWalkthroughTopics
//
//  Each topic's key in the prefs, its Help > Walkthroughs label and its
//  steps; the welcome card; and the pane each area is.
//
////////////////////////////////////////////////////////////////////////////////

class DebuggerWalkthroughTopics
{
public:
    //  A step of the general walkthrough that a topic has too indicates
    //  that topic, so showing it marks the topic seen as well.
    struct Step
    {
        DebuggerArea   area  = DebuggerArea::None;
        LPCWSTR        title = L"";
        LPCWSTR        body  = L"";
        DebuggerDemo   demo  = DebuggerDemo::None;
        DebuggerTopic  topic = DebuggerTopic::General;
    };

    struct Topic
    {
        DebuggerTopic          id        = DebuggerTopic::General;
        const char           * key       = "";
        LPCWSTR                menuLabel = L"";
        std::span<const Step>  steps;
    };

    static std::span<const Topic>            GetTopics  ();
    static const Topic                     & GetTopic   (DebuggerTopic id);
    //  The cards, with the name of the machine being debugged.
    static std::vector<DxuiWalkthroughStep>  BuildSteps (DebuggerTopic id, const std::wstring & machine);
    static DxuiWalkthroughStep               BuildIntro (const std::wstring & machine);

    //  The layout id of the pane an area is, empty for the bars and None.
    static std::wstring                      GetPaneId  (DebuggerArea area);

    //  The sample for a step of a topic.
    static DebuggerSample                    GetSample  (DebuggerTopic topic, DebuggerArea area);

private:
    static std::wstring                      FormatBody (std::wstring body, const std::wstring & machine);
};
