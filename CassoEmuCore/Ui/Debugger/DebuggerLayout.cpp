#include "Pch.h"

#include "Ui/Debugger/DebuggerLayout.h"
#include "Ui/Debugger/DebuggerViewState.h"
#include "Ui/Debugger/Panes/SourceDocuments.h"
#include "Core/TextEncoding.h"





static constexpr DebuggerLayout::DiagnosticsPanel  s_kDiagnosticsPanels[] =
{
    { "clock",        L"Clock"        },
    { "keyboard",     L"Keyboard"     },
    { "video",        L"Video"        },
    { "mmu",          L"MMU"          },
    { "disk",         L"Disk II"      },
    { "mockingboard", L"Mockingboard" },
    { "printer",      L"Printer"      },
    { "cassette",     L"Cassette"     },
};

static constexpr const wchar_t * s_kpszDiagnosticsPrefix = L"diag-";





////////////////////////////////////////////////////////////////////////////////
//
//  DebuggerLayout::GetMemoryPaneId
//
////////////////////////////////////////////////////////////////////////////////

std::wstring DebuggerLayout::GetMemoryPaneId (int window)
{
    return std::format (L"memory{}", window);
}





////////////////////////////////////////////////////////////////////////////////
//
//  DebuggerLayout::GetCodePaneId
//
////////////////////////////////////////////////////////////////////////////////

std::wstring DebuggerLayout::GetCodePaneId (int view)
{
    return (view <= 0) ? std::wstring (kCode) : std::format (L"code{}", view + 1);
}





////////////////////////////////////////////////////////////////////////////////
//
//  DebuggerLayout::GetSourcePaneId
//
////////////////////////////////////////////////////////////////////////////////

std::wstring DebuggerLayout::GetSourcePaneId (int slot)
{
    return (slot <= 0) ? std::wstring (kSource) : std::format (L"source{}", slot + 1);
}





////////////////////////////////////////////////////////////////////////////////
//
//  DebuggerLayout::GetDiagnosticsPanels
//
////////////////////////////////////////////////////////////////////////////////

std::span<const DebuggerLayout::DiagnosticsPanel> DebuggerLayout::GetDiagnosticsPanels()
{
    return s_kDiagnosticsPanels;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DebuggerLayout::GetDiagnosticsPaneId
//
////////////////////////////////////////////////////////////////////////////////

std::wstring DebuggerLayout::GetDiagnosticsPaneId (const std::string & id)
{
    return s_kpszDiagnosticsPrefix + TextEncoding::NarrowToWide (id);
}





////////////////////////////////////////////////////////////////////////////////
//
//  DebuggerLayout::TryGetDiagnosticsId
//
//  Ids are ASCII, so a pane id narrows character by character.
//
////////////////////////////////////////////////////////////////////////////////

bool DebuggerLayout::TryGetDiagnosticsId (const std::wstring & pane, std::string & id)
{
    std::wstring_view  prefix = s_kpszDiagnosticsPrefix;



    if (!pane.starts_with (prefix))
    {
        return false;
    }

    id.clear();

    for (wchar_t ch : pane.substr (prefix.size()))
    {
        id += (char) ch;
    }

    return true;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DebuggerLayout::GetPaneIds
//
////////////////////////////////////////////////////////////////////////////////

std::vector<std::wstring> DebuggerLayout::GetPaneIds()
{
    std::vector<std::wstring>  ids = { kCode, kSource, kConsole, kRegisters, kBreakpoints, kWatches, kStack, kCallStack, kTrace, kHeatMap, kHeatRanges, kDiskLog, kInputLog,
                                       kVideoLog, kSoundLog, kSerialLog, kNetworkLog, kBasicProgram, kSymbols, kMachineSymbols, kBookmarks, kStepFilters, kProfiler, kDataBlocks, kAutos, kLocals, kSoftRegisters, kSoftStack };



    for (int view = 1; view < DebuggerViewState::kMaxCodeViews; view++)
    {
        ids.push_back (GetCodePaneId (view));
    }

    for (int slot = 1; slot < SourceDocuments::kMaxDocuments; slot++)
    {
        ids.push_back (GetSourcePaneId (slot));
    }

    for (int window = 1; window <= DebuggerViewState::kMaxMemoryWindows; window++)
    {
        ids.push_back (GetMemoryPaneId (window));
    }

    for (const DiagnosticsPanel & panel : s_kDiagnosticsPanels)
    {
        ids.push_back (GetDiagnosticsPaneId (panel.id));
    }

    return ids;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DebuggerLayout::Restore
//
////////////////////////////////////////////////////////////////////////////////

DxuiPaneLayout DebuggerLayout::Restore (const std::wstring & text)
{
    DxuiPaneLayout             layout;
    std::vector<std::wstring>  ids        = GetPaneIds();
    bool                       addedAutos = false;



    if (text.empty() || !DxuiPaneLayout::TryParse (text, layout))
    {
        return MakeDefault();
    }

    layout.DropUnknown ([&ids] (const std::wstring & pane)
    {
        return std::find (ids.begin(), ids.end(), pane) != ids.end();
    });

    if (layout.GetRoot() == nullptr)
    {
        return MakeDefault();
    }

    //  A memory window or the heat map the text lacks joins the first memory
    //  window, and the trace and a
    //  device panel the console, as they open by default; the call stack
    //  joins the stack, and anything else lacks a better place than the
    //  right edge.
    for (const std::wstring & pane : ids)
    {
        std::wstring  successor;



        if (layout.Contains (pane))
        {
            continue;
        }

        successor = GetDefaultTabSuccessor (layout, pane);

        if (successor.empty() || !layout.AddBefore (pane, successor))
        {
            layout.Add (pane, GetDefaultTabHost (layout, pane));
        }

        addedAutos = addedAutos || pane == kAutos;
    }

    //  The Autos tab reads first among its neighbors, and is the one in
    //  front when a saved layout gets it.
    if (addedAutos || FixVariableTabOrder (layout))
    {
        layout.Activate (kAutos);
    }

    return layout;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DebuggerLayout::FixVariableTabOrder
//
//  A layout saved before the Autos tab moved ahead of Locals and Watches
//  restores them as Watches, Locals, Autos. That exact order is put back to
//  Autos, Locals, Watches; any other order is a user's arrangement and is
//  left alone. Returns true when the tabs moved.
//
////////////////////////////////////////////////////////////////////////////////

bool DebuggerLayout::FixVariableTabOrder (DxuiPaneLayout & layout)
{
    std::vector<std::wstring>  group   = layout.GetGroup (kAutos);
    int                        autos   = 0;
    int                        locals  = 0;
    int                        watches = 0;



    autos   = (int) (std::find (group.begin(), group.end(), kAutos)   - group.begin());
    locals  = (int) (std::find (group.begin(), group.end(), kLocals)  - group.begin());
    watches = (int) (std::find (group.begin(), group.end(), kWatches) - group.begin());

    if (locals == (int) group.size() || watches == (int) group.size() || !(watches < locals && locals < autos))
    {
        return false;
    }

    layout.TabWithAt (kAutos,   kLocals, watches);
    layout.TabWithAt (kWatches, kLocals, autos + 1);

    return true;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DebuggerLayout::ClosedPanesToText
//
////////////////////////////////////////////////////////////////////////////////

std::wstring DebuggerLayout::ClosedPanesToText (const std::set<std::wstring> & closed)
{
    std::wstring  text;



    for (const std::wstring & pane : closed)
    {
        if (!text.empty())
        {
            text += L' ';
        }

        text += pane;
    }

    return text;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DebuggerLayout::ReadClosedPanes
//
////////////////////////////////////////////////////////////////////////////////

void DebuggerLayout::ReadClosedPanes (const std::wstring & text, std::set<std::wstring> & closed)
{
    std::wistringstream  panes (text);
    std::wstring         pane;



    closed.clear();

    while (panes >> pane)
    {
        closed.insert (pane);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  DebuggerLayout::TakeClosedPanes
//
//  Text without the closed line, as every build before it saved, has no
//  pane closed.
//
////////////////////////////////////////////////////////////////////////////////

std::wstring DebuggerLayout::TakeClosedPanes (const std::wstring & text, std::set<std::wstring> & closed)
{
    size_t  end = text.find (L'\n');



    closed.clear();

    if (!text.starts_with (kClosedPrefix) || end == std::wstring::npos)
    {
        return text;
    }

    ReadClosedPanes (text.substr (wcslen (kClosedPrefix), end - wcslen (kClosedPrefix)), closed);

    return text.substr (end + 1);
}





////////////////////////////////////////////////////////////////////////////////
//
//  DebuggerLayout::GetDefaultTabHost
//
////////////////////////////////////////////////////////////////////////////////

std::wstring DebuggerLayout::GetDefaultTabHost (const DxuiPaneLayout & layout, const std::wstring & pane)
{
    //  The heat map and its ranges go together, wherever the one already in
    //  the layout is.
    if (pane == kHeatRanges && layout.Contains (kHeatMap))
    {
        return kHeatMap;
    }

    if (pane == kHeatMap && layout.Contains (kHeatRanges))
    {
        return kHeatRanges;
    }

    if (pane.starts_with (L"memory") || pane == kHeatMap || pane == kHeatRanges)
    {
        return GetMemoryPaneId (1);
    }

    if (pane.starts_with (kCode) && pane != kCode)
    {
        return kCode;
    }

    //  A source document the text lacks joins the first, as it opens by
    //  default.
    if (pane.starts_with (kSource) && pane != kSource && layout.Contains (kSource))
    {
        return kSource;
    }

    if (pane.starts_with (s_kpszDiagnosticsPrefix) && layout.Contains (kConsole))
    {
        return kConsole;
    }

    if (pane == kCallStack && layout.Contains (kStack))
    {
        return kStack;
    }

    //  A layout saved before the autos, the locals, the imaginary registers
    //  and the soft stack had panes gets them as tabs beside the watches, the
    //  registers and the stack, so the panes already placed keep their sizes.
    if ((pane == kAutos || pane == kLocals) && layout.Contains (kWatches))
    {
        return kWatches;
    }

    if (pane == kSoftRegisters && layout.Contains (kRegisters))
    {
        return kRegisters;
    }

    if (pane == kSoftStack && layout.Contains (kStack))
    {
        return kStack;
    }

    if ((pane == kTrace || pane == kDiskLog || pane == kInputLog || pane == kVideoLog || pane == kSoundLog || pane == kSerialLog || pane == kNetworkLog) && layout.Contains (kConsole))
    {
        return kConsole;
    }

    if (pane == kBasicProgram && layout.Contains (kCode))
    {
        return kCode;
    }

    if (pane == kProfiler && layout.Contains (kConsole))
    {
        return kConsole;
    }

    if ((pane == kSymbols || pane == kMachineSymbols || pane == kBookmarks || pane == kStepFilters || pane == kDataBlocks) && layout.Contains (kBreakpoints))
    {
        return kBreakpoints;
    }

    return L"";
}





////////////////////////////////////////////////////////////////////////////////
//
//  DebuggerLayout::GetDefaultTabSuccessor
//
//  The pane a restored layout puts a missing pane ahead of in its tab group,
//  or none. The autos, the locals and the watches read in that order whichever
//  of them the saved layout already has.
//
////////////////////////////////////////////////////////////////////////////////

std::wstring DebuggerLayout::GetDefaultTabSuccessor (const DxuiPaneLayout & layout, const std::wstring & pane)
{
    if (pane == kAutos && layout.Contains (kLocals))
    {
        return kLocals;
    }

    if ((pane == kAutos || pane == kLocals) && layout.Contains (kWatches))
    {
        return kWatches;
    }

    return L"";
}





////////////////////////////////////////////////////////////////////////////////
//
//  DebuggerLayout::IsBasicPane
//
////////////////////////////////////////////////////////////////////////////////

bool DebuggerLayout::IsBasicPane (const std::wstring & pane)
{
    return pane == kBasicProgram;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DebuggerLayout::GetToolPaneIds
//
////////////////////////////////////////////////////////////////////////////////

std::vector<std::wstring> DebuggerLayout::GetToolPaneIds()
{
    return { kSymbols, kMachineSymbols, kBookmarks, kStepFilters, kProfiler, kDataBlocks };
}





////////////////////////////////////////////////////////////////////////////////
//
//  DebuggerLayout::GetViewMenuRank
//
//  Each hundred is a section of the menu, with a separator between
//  sections: the code, then the machine's state and memory, then the
//  window's output, then the logs and the device panels.
//
////////////////////////////////////////////////////////////////////////////////

std::optional<int> DebuggerLayout::GetViewMenuRank (const std::wstring & pane)
{
    static const std::pair<const wchar_t *, int>  kFixed[] =
    {
        { kBasicProgram,   89 },
        { kCallStack,      90 },
        { kBreakpoints,    91 },
        { kBookmarks,      92 },
        { kSymbols,        93 },
        { kMachineSymbols, 94 },
        { kStepFilters,    95 },
        { kRegisters,     100 },
        { kStack,         101 },
        { kAutos,         102 },
        { kLocals,        103 },
        { kWatches,       104 },
        { kSoftRegisters, 105 },
        { kSoftStack,     106 },
        { kDataBlocks,    120 },
        { kHeatMap,       121 },
        { kHeatRanges,    122 },
        { kConsole,       200 },
        { kTrace,         201 },
        { kProfiler,      202 },
        { kDiskLog,       300 },
        { kInputLog,      301 },
        { kVideoLog,      302 },
        { kSoundLog,      303 },
        { kSerialLog,     304 },
        { kNetworkLog,    305 },
    };
    std::string  diagnosticsId;



    for (int view = 0; view < DebuggerViewState::kMaxCodeViews; view++)
    {
        if (pane == GetCodePaneId (view))
        {
            return view;
        }
    }

    for (int slot = 0; slot < SourceDocuments::kMaxDocuments; slot++)
    {
        if (pane == GetSourcePaneId (slot))
        {
            return 10 + slot;
        }
    }

    for (int window = 1; window <= DebuggerViewState::kMaxMemoryWindows; window++)
    {
        if (pane == GetMemoryPaneId (window))
        {
            return 110 + window;
        }
    }

    for (const auto & [id, rank] : kFixed)
    {
        if (pane == id)
        {
            return rank;
        }
    }

    if (TryGetDiagnosticsId (pane, diagnosticsId))
    {
        return kDevicePanelRank;
    }

    return std::nullopt;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DebuggerLayout::GetDevicePanelOrder
//
////////////////////////////////////////////////////////////////////////////////

int DebuggerLayout::GetDevicePanelOrder (const std::string & id)
{
    static const std::pair<const char *, int>  kOrder[] =
    {
        { "disk",         0 },
        { "cassette",     0 },
        { "keyboard",     1 },
        { "mouse",        1 },
        { "game",         1 },
        { "video",        2 },
        { "mockingboard", 3 },
        { "serial",       4 },
        { "printer",      4 },
        { "uthernet",     5 },
    };
    int  order = 6;



    for (const auto & [prefix, each] : kOrder)
    {
        if (id.starts_with (prefix))
        {
            order = each;
            break;
        }
    }

    return order;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DebuggerLayout::GetViewMenuGroup
//
////////////////////////////////////////////////////////////////////////////////

std::wstring DebuggerLayout::GetViewMenuGroup (const std::wstring & pane)
{
    std::string  diagnosticsId;



    for (int view = 0; view < DebuggerViewState::kMaxCodeViews; view++)
    {
        if (pane == GetCodePaneId (view))
        {
            return L"Disassembly";
        }
    }

    for (int window = 1; window <= DebuggerViewState::kMaxMemoryWindows; window++)
    {
        if (pane == GetMemoryPaneId (window))
        {
            return L"Memory";
        }
    }

    for (int slot = 0; slot < SourceDocuments::kMaxDocuments; slot++)
    {
        if (pane == GetSourcePaneId (slot))
        {
            return L"Source files";
        }
    }

    if (pane == kBasicProgram)
    {
        return L"Source files";
    }

    for (const wchar_t * log : { kDiskLog, kInputLog, kVideoLog, kSoundLog, kSerialLog, kNetworkLog })
    {
        if (pane == log)
        {
            return L"Logs";
        }
    }

    if (TryGetDiagnosticsId (pane, diagnosticsId))
    {
        return L"Device panels";
    }

    return {};
}





////////////////////////////////////////////////////////////////////////////////
//
//  DebuggerLayout::IsOpenedLater
//
////////////////////////////////////////////////////////////////////////////////

bool DebuggerLayout::IsOpenedLater (const std::wstring & pane)
{
    std::vector<std::wstring>  tools = GetToolPaneIds();



    return IsBasicPane (pane) || std::ranges::find (tools, pane) != tools.end();
}





////////////////////////////////////////////////////////////////////////////////
//
//  DebuggerLayout::FormatBasicOpened
//
////////////////////////////////////////////////////////////////////////////////

std::string DebuggerLayout::FormatBasicOpened (const std::set<std::wstring> & opened)
{
    std::string  text;



    for (const std::wstring & pane : opened)
    {
        if (IsOpenedLater (pane))
        {
            text += " open=" + TextEncoding::WideToNarrow (pane);
        }
    }

    return text;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DebuggerLayout::ParseBasicOpened
//
//  Any other token is passed over, as ParseOpenViews passes over this one.
//
////////////////////////////////////////////////////////////////////////////////

std::set<std::wstring> DebuggerLayout::ParseBasicOpened (const std::string & text)
{
    std::set<std::wstring>  opened;
    std::istringstream      in (text);
    std::string             token;



    while (in >> token)
    {
        std::wstring  pane = token.starts_with ("open=") ? TextEncoding::NarrowToWide (token.substr (5)) : std::wstring();



        if (IsOpenedLater (pane))
        {
            opened.insert (pane);
        }
    }

    return opened;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DebuggerLayout::MakeDefault
//
//  Built by the same operations a user would perform, so the default is a
//  layout like any other and saves and restores the same way.
//
//  On the left the disassembly over the console, which has the trace, the
//  event logs and the device panels as tabs; on the right the registers
//  beside the stack, then watches, call stack, breakpoints and memory, top to
//  bottom, with the heat map a tab beside the memory windows.
//
////////////////////////////////////////////////////////////////////////////////

DxuiPaneLayout DebuggerLayout::MakeDefault()
{
    DxuiPaneLayout  layout  = DxuiPaneLayout::MakeSingle (kCode);
    std::wstring    memory1 = GetMemoryPaneId (1);



    layout.Add        (kConsole,     L"");
    layout.DockToSide (kConsole,     kCode,        DxuiDockSide::Bottom);
    layout.Add        (kRegisters,   L"");
    layout.Add        (kAutos,       L"");
    layout.DockToSide (kAutos,       kRegisters,   DxuiDockSide::Bottom);
    layout.Add        (kLocals,      kAutos);
    layout.Add        (kWatches,     kAutos);
    layout.Add        (kCallStack,   L"");
    layout.DockToSide (kCallStack,   kAutos,       DxuiDockSide::Bottom);
    layout.Add        (kBreakpoints, L"");
    layout.DockToSide (kBreakpoints, kCallStack,   DxuiDockSide::Bottom);
    layout.Add        (memory1,      L"");
    layout.DockToSide (memory1,      kBreakpoints, DxuiDockSide::Bottom);
    layout.Add        (kStack,       L"");
    layout.DockToSide (kStack,       kRegisters,   DxuiDockSide::Right);

    //  The imaginary registers and the soft stack sit below the stack, and
    //  show only while llvm-mos debug info is loaded.
    layout.Add        (kSoftRegisters, L"");
    layout.DockToSide (kSoftRegisters, kStack,     DxuiDockSide::Bottom);
    layout.Add        (kSoftStack,     L"");
    layout.DockToSide (kSoftStack,     kSoftRegisters, DxuiDockSide::Bottom);

    for (int window = 2; window <= DebuggerViewState::kMaxMemoryWindows; window++)
    {
        layout.Add (GetMemoryPaneId (window), memory1);
    }

    //  The heat map is a tab beside the memory windows, since a cell clicked
    //  on it is shown in one, and the ranges it can be focused on beside it.
    layout.Add (kHeatMap,    memory1);
    layout.Add (kHeatRanges, memory1);

    for (int view = 1; view < DebuggerViewState::kMaxCodeViews; view++)
    {
        layout.Add (GetCodePaneId (view), kCode);
    }

    layout.Add (kTrace,    kConsole);
    layout.Add (kDiskLog,  kConsole);
    layout.Add (kInputLog, kConsole);
    layout.Add (kVideoLog, kConsole);
    layout.Add (kSoundLog, kConsole);
    layout.Add (kSerialLog, kConsole);
    layout.Add (kNetworkLog, kConsole);

    //  The BASIC program is a tab of the disassembly, the profiler of the
    //  console, and both symbols panes, the bookmarks, the step filters and
    //  the data ranges of the breakpoints.
    layout.Add (kBasicProgram,   kCode);
    layout.Add (kProfiler,       kConsole);
    layout.Add (kSymbols,        kBreakpoints);
    layout.Add (kMachineSymbols, kBreakpoints);
    layout.Add (kBookmarks,      kBreakpoints);
    layout.Add (kStepFilters,    kBreakpoints);
    layout.Add (kDataBlocks,     kBreakpoints);

    for (const DiagnosticsPanel & panel : s_kDiagnosticsPanels)
    {
        layout.Add (GetDiagnosticsPaneId (panel.id), kConsole);
    }

    //  The source documents sit left of the disassembly, and show only
    //  while a debug file is loaded.
    layout.Add        (kSource,      L"");
    layout.DockToSide (kSource,      kCode,        DxuiDockSide::Left);

    for (int slot = 1; slot < SourceDocuments::kMaxDocuments; slot++)
    {
        layout.Add (GetSourcePaneId (slot), kSource);
    }

    layout.Activate (kSource);
    layout.Activate (kCode);
    layout.Activate (kConsole);
    layout.Activate (kAutos);
    layout.Activate (memory1);

    //  The left column about three fifths of the width, the disassembly two
    //  fifths of its height, and the right column's rows about equal, the
    //  registers and the stack sharing the first. A path is the split's
    //  place in the tree, one digit a level.
    layout.SetRatio (L"",     0.615f);
    layout.SetRatio (L"0",    0.41f);
    layout.SetRatio (L"00",   0.35f);
    layout.SetRatio (L"1",    0.20f);
    layout.SetRatio (L"10",   0.50f);
    layout.SetRatio (L"11",   0.25f);
    layout.SetRatio (L"111",  0.37f);
    layout.SetRatio (L"1111", 0.50f);

    return layout;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DebuggerLayout::GetCommandBarDock
//
////////////////////////////////////////////////////////////////////////////////

DxuiToolbarDock DebuggerLayout::GetCommandBarDock (const std::wstring & saved)
{
    DxuiToolbarDock  dock;



    if (!saved.empty())
    {
        return DxuiToolbarDock::FromText (saved);
    }

    dock.band = 0;
    return dock;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DebuggerLayout::GetTimelineDock
//
//  The band lays its bars out by their offsets, each pushed past the one
//  before it, so any offset past the bar's puts the timeline after it.
//
////////////////////////////////////////////////////////////////////////////////

DxuiToolbarDock DebuggerLayout::GetTimelineDock (const std::wstring & saved)
{
    DxuiToolbarDock  dock;



    if (!saved.empty())
    {
        return DxuiToolbarDock::FromText (saved);
    }

    dock.band      = 0;
    dock.offsetDip = 1;
    return dock;
}
