#include "Pch.h"

#include "Ui/Debugger/DebuggerLayout.h"
#include "Ui/Debugger/DebuggerViewState.h"
#include "Ui/Debugger/Panes/SourceDocuments.h"
#include "Core/TextEncoding.h"





static constexpr DebuggerLayout::DiagnosticsPanel  s_kDiagnosticsPanels[] =
{
    { "clock",             L"CPU timing",           true  },
    { "keyboard",          L"Keyboard",             true  },
    { "game",              L"Game port",            false },
    { "mouse",             L"Mouse",                true  },
    { "joyport",           L"Sirius Joyport",       false },
    { "video",             L"Video",                true  },
    { "mmu",               L"MMU",                  true  },
    { "language-card",     L"Language Card",        false },
    { "memory-expansion",  L"Memory expansion",     false },
    { "softcard",          L"Z-80 SoftCard",        false },
    { "premium-softcard",  L"Premium SoftCard IIe", true  },
    { "z-ram",             L"Z-RAM",                true  },
    { "accelerator",       L"Accelerator",          false },
    { "no-slot-clock",     L"No-slot clock",        false },
    { "thunderclock",      L"ThunderClock",         false },
    { "speaker",           L"Speaker",              false },
    { "disk",              L"Disk II",              true  },
    { "hard-disks",        L"Hard disks",           true  },
    { "floppy35",          L"3.5-inch drives",      true  },
    { "mockingboard",      L"Mockingboard",         true  },
    { "serial-port-1",     L"Serial port 1",        true  },
    { "serial-port-2",     L"Serial port 2",        true  },
    { "serial-card",       L"Super Serial Card",    true  },
    { "uthernet",          L"Uthernet II",          true  },
    { "printer",           L"Printer",              false },
    { "cassette",          L"Cassette",             false },

    { "apple3.memory",     L"Memory and banking" },
    { "apple3.slots",      L"Slots"              },
    { "apple3.via.d",      L"VIA D"              },
    { "apple3.via.e",      L"VIA E"              },
    { "apple3.clock",      L"Clock"              },
    { "apple3.disk",       L"Floppy drives"      },
    { "apple3.keyboard",   L"Keyboard"           },
    { "apple3.joystick",   L"Joystick ports"     },
    { "apple3.video",      L"Video"              },
    { "apple3.charset",    L"Character set"      },
    { "apple3.sound",      L"Sound"              },
    { "apple3.serial",     L"Serial port"        },

    //  A second card's, by its slot.
    { "disk-1",            L"Disk II, slot 1",      true  },
    { "disk-2",            L"Disk II, slot 2",      true  },
    { "disk-3",            L"Disk II, slot 3",      true  },
    { "disk-4",            L"Disk II, slot 4",      true  },
    { "disk-5",            L"Disk II, slot 5",      true  },
    { "disk-6",            L"Disk II, slot 6",      true  },
    { "disk-7",            L"Disk II, slot 7",      true  },
    { "mockingboard-1",    L"Mockingboard, slot 1", true  },
    { "mockingboard-2",    L"Mockingboard, slot 2", true  },
    { "mockingboard-3",    L"Mockingboard, slot 3", true  },
    { "mockingboard-4",    L"Mockingboard, slot 4", true  },
    { "mockingboard-5",    L"Mockingboard, slot 5", true  },
    { "mockingboard-6",    L"Mockingboard, slot 6", true  },
    { "mockingboard-7",    L"Mockingboard, slot 7", true  },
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
//  DebuggerLayout::GetPCodePaneId
//
////////////////////////////////////////////////////////////////////////////////

std::wstring DebuggerLayout::GetPCodePaneId (int view)
{
    return (view <= 0) ? std::wstring (kPCode) : std::format (L"{}{}", kPCode, view + 1);
}





////////////////////////////////////////////////////////////////////////////////
//
//  DebuggerLayout::GetPCodeView
//
////////////////////////////////////////////////////////////////////////////////

int DebuggerLayout::GetPCodeView (const std::wstring & pane)
{
    for (int view = 0; view < kMaxPCodeViews; view++)
    {
        if (pane == GetPCodePaneId (view))
        {
            return view;
        }
    }

    return -1;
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
                                       kVideoLog, kSoundLog, kSerialLog, kNetworkLog, kDosLog, kMemoryLog, kInterruptLog, kDeviceLog,
                                       kBasicProgram, kSymbols, kMachineSymbols, kBookmarks, kStepFilters, kProfiler, kDataBlocks, kAutos, kLocals, kBasicVariables,
                                       kSoftRegisters, kSoftStack, kPCode, kPascalRegisters, kPascalStack };



    for (int view = 1; view < DebuggerViewState::kMaxCodeViews; view++)
    {
        ids.push_back (GetCodePaneId (view));
    }

    for (int view = 1; view < kMaxPCodeViews; view++)
    {
        ids.push_back (GetPCodePaneId (view));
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
    DxuiPaneLayout  layout;



    return TryRestore (text, layout) ? layout : MakeDefault (Orientation::Landscape);
}





////////////////////////////////////////////////////////////////////////////////
//
//  DebuggerLayout::TryRestore
//
////////////////////////////////////////////////////////////////////////////////

bool DebuggerLayout::TryRestore (const std::wstring & text, DxuiPaneLayout & layout)
{
    std::vector<std::wstring>  ids = GetPaneIds();



    if (text.empty() || !DxuiPaneLayout::TryParse (text, layout))
    {
        return false;
    }

    layout.DropUnknown ([&ids] (const std::wstring & pane)
    {
        return std::find (ids.begin(), ids.end(), pane) != ids.end();
    });

    if (layout.GetRoot() == nullptr)
    {
        return false;
    }

    AddMissing (layout);
    return true;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DebuggerLayout::AddMissing
//
////////////////////////////////////////////////////////////////////////////////

void DebuggerLayout::AddMissing (DxuiPaneLayout & layout)
{
    std::vector<std::wstring>  ids        = GetPaneIds();
    bool                       addedAutos = false;



    //  A memory window or the heat map the text lacks joins the first memory
    //  window, the trace the console, and a log or a device panel the others
    //  of its kind; the call stack joins the stack, and anything else lacks a
    //  better place than the right edge.
    for (const std::wstring & pane : ids)
    {
        std::wstring  successor;
        std::wstring  host;
        std::wstring  front;



        if (layout.Contains (pane))
        {
            continue;
        }

        successor = GetDefaultTabSuccessor (layout, pane);
        host      = GetDefaultTabHost (layout, pane);
        front     = (IsOpenedBehind (pane) || StartsClosed (pane)) ? layout.GetActive (host) : std::wstring();

        if (successor.empty() || !layout.AddBefore (pane, successor))
        {
            layout.Add (pane, host);
        }

        //  The BASIC variables and the Pascal panes open at a stop, behind the
        //  tab in front, and the others are closed until the user opens them.
        if (!front.empty())
        {
            layout.Activate (front);
        }

        addedAutos = addedAutos || pane == kAutos;
    }

    //  The Autos tab reads first among its neighbors, and is the one in
    //  front when a saved layout gets it.
    if (addedAutos || FixVariableTabOrder (layout))
    {
        layout.Activate (kAutos);
    }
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

    if ((pane.starts_with (L"memory") && !IsLog (pane)) || pane == kHeatMap || pane == kHeatRanges)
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

    if (IsLog (pane) || pane == kProfiler || pane.starts_with (s_kpszDiagnosticsPrefix))
    {
        return GetToolGroupHost (layout, pane);
    }

    if (pane == kCallStack && layout.Contains (kStack))
    {
        return kStack;
    }

    //  A layout saved before the autos, the locals, the imaginary registers
    //  and the soft stack had panes gets them as tabs beside the watches, the
    //  registers and the stack, so the panes already placed keep their sizes.
    if ((pane == kAutos || pane == kLocals || pane == kBasicVariables) && layout.Contains (kWatches))
    {
        return kWatches;
    }

    if ((pane == kSoftRegisters || pane == kPascalRegisters) && layout.Contains (kRegisters))
    {
        return kRegisters;
    }

    if ((pane == kSoftStack || pane == kPascalStack) && layout.Contains (kStack))
    {
        return kStack;
    }

    if (pane == kTrace && layout.Contains (kConsole))
    {
        return kConsole;
    }

    if (GetPCodeView (pane) > 0 && layout.Contains (kPCode))
    {
        return kPCode;
    }

    if ((pane == kBasicProgram || pane == kPCode) && layout.Contains (kCode))
    {
        return kCode;
    }

    if ((pane == kSymbols || pane == kMachineSymbols || pane == kBookmarks || pane == kStepFilters || pane == kDataBlocks) && layout.Contains (kBreakpoints))
    {
        return kBreakpoints;
    }

    return L"";
}





////////////////////////////////////////////////////////////////////////////////
//
//  DebuggerLayout::GetToolGroupHost
//
//  A log, a device panel, or the profiler goes with the first pane of its kind
//  that has a place: a short panel with the short ones, and any other with the
//  logs and the tall panels. With none placed it is a tab of the console.
//
////////////////////////////////////////////////////////////////////////////////

std::wstring DebuggerLayout::GetToolGroupHost (const DxuiPaneLayout & layout, const std::wstring & pane)
{
    bool  isShort = !IsLog (pane) && !IsTallPanel (pane) && pane != kProfiler;



    for (const std::wstring & each : isShort ? GetShortPanelIds() : GetTallToolIds())
    {
        if (each != pane && layout.Contains (each))
        {
            return each;
        }
    }

    return layout.Contains (kConsole) ? std::wstring (kConsole) : std::wstring();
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
//  DebuggerLayout::IsOpenedBehind
//
//  A pane that the machine opens, with the tab in front of its group left there.
//
////////////////////////////////////////////////////////////////////////////////

bool DebuggerLayout::IsOpenedBehind (const std::wstring & pane)
{
    return pane == kBasicVariables || pane == kPCode || pane == kPascalRegisters || pane == kPascalStack;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DebuggerLayout::IsBasicPane
//
////////////////////////////////////////////////////////////////////////////////

bool DebuggerLayout::IsBasicPane (const std::wstring & pane)
{
    return pane == kBasicProgram || pane == kBasicVariables;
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
        { kBasicProgram,     89 },
        { kCallStack,        90 },
        { kBreakpoints,      91 },
        { kBookmarks,        92 },
        { kSymbols,          93 },
        { kMachineSymbols,   94 },
        { kStepFilters,      95 },
        { kRegisters,       100 },
        { kStack,           101 },
        { kAutos,           102 },
        { kLocals,          103 },
        { kWatches,         104 },
        { kBasicVariables,  105 },
        { kSoftRegisters,   106 },
        { kSoftStack,       107 },
        { kPascalRegisters, 108 },
        { kPascalStack,     109 },
        { kDataBlocks,      120 },
        { kHeatMap,         121 },
        { kHeatRanges,      122 },
        { kConsole,         200 },
        { kTrace,           201 },
        { kProfiler,        202 },
        { kMemoryLog,       300 },
        { kInterruptLog,    301 },
        { kDiskLog,         302 },
        { kDosLog,          303 },
        { kInputLog,        304 },
        { kVideoLog,        305 },
        { kSoundLog,        306 },
        { kSerialLog,       307 },
        { kNetworkLog,      308 },
        { kDeviceLog,       309 },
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

    if (GetPCodeView (pane) >= 0)
    {
        return 80 + GetPCodeView (pane);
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
        { "clock",             0 },
        { "mmu",               0 },
        { "language-card",     0 },
        { "memory-expansion",  0 },
        { "softcard",          0 },
        { "premium-softcard",  0 },
        { "z-ram",             0 },
        { "accelerator",       0 },
        { "no-slot-clock",     0 },
        { "thunderclock",      0 },
        { "disk",              1 },
        { "hard-disks",        1 },
        { "floppy35",          1 },
        { "cassette",          1 },
        { "keyboard",          2 },
        { "mouse",             2 },
        { "game",              2 },
        { "joyport",           2 },
        { "video",             3 },
        { "speaker",           4 },
        { "mockingboard",      4 },
        { "serial",            5 },
        { "printer",           5 },
        { "uthernet",          5 },
        { "apple3.memory",     0 },
        { "apple3.slots",      0 },
        { "apple3.via",        0 },
        { "apple3.clock",      0 },
        { "apple3.disk",       1 },
        { "apple3.keyboard",   2 },
        { "apple3.joystick",   2 },
        { "apple3.video",      3 },
        { "apple3.charset",    3 },
        { "apple3.sound",      4 },
        { "apple3.serial",     5 },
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
//  DebuggerLayout::GetLogSection
//
////////////////////////////////////////////////////////////////////////////////

std::optional<int> DebuggerLayout::GetLogSection (const std::wstring & pane)
{
    static const std::pair<const wchar_t *, int>  s_kSections[] =
    {
        { kMemoryLog,         0 },
        { kInterruptLog,      0 },
        { kDiskLog,           1 },
        { kDosLog,            1 },
        { kInputLog,          2 },
        { kVideoLog,          3 },
        { kSoundLog,          4 },
        { kSerialLog,         5 },
        { kNetworkLog,        5 },
        { kDeviceLog,         6 },
    };



    for (const auto & [id, section] : s_kSections)
    {
        if (pane == id)
        {
            return section;
        }
    }

    return std::nullopt;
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

    if (GetPCodeView (pane) >= 0)
    {
        return L"P-code";
    }

    if (pane == kBasicProgram)
    {
        return L"Source files";
    }

    if (IsLog (pane))
    {
        return L"Logs";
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



    return IsBasicPane (pane) || GetPCodeView (pane) > 0 || std::ranges::find (tools, pane) != tools.end();
}





////////////////////////////////////////////////////////////////////////////////
//
//  DebuggerLayout::StartsClosed
//
//  Whether a new layout has the pane closed until the user opens it. The panes
//  that open with a debug file, such as the source and the locals, are not
//  among these.
//
////////////////////////////////////////////////////////////////////////////////

bool DebuggerLayout::StartsClosed (const std::wstring & pane)
{
    bool  isExtraCode   = pane.starts_with (kCode) && pane != kCode;
    bool  isExtraMemory = pane.starts_with (L"memory") && !IsLog (pane) && pane != GetMemoryPaneId (1);



    return IsOpenedLater (pane) || IsLog (pane) || pane == kHeatRanges || isExtraCode || isExtraMemory || pane.starts_with (s_kpszDiagnosticsPrefix);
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
//  DebuggerLayout::IsLog
//
////////////////////////////////////////////////////////////////////////////////

bool DebuggerLayout::IsLog (const std::wstring & pane)
{
    return GetLogSection (pane).has_value();
}





////////////////////////////////////////////////////////////////////////////////
//
//  DebuggerLayout::IsTallPanel
//
////////////////////////////////////////////////////////////////////////////////

bool DebuggerLayout::IsTallPanel (const std::wstring & pane)
{
    return std::ranges::any_of (s_kDiagnosticsPanels, [&pane] (const DiagnosticsPanel & panel) { return panel.isTall && pane == GetDiagnosticsPaneId (panel.id); });
}





////////////////////////////////////////////////////////////////////////////////
//
//  DebuggerLayout::GetPanelIds
//
//  The tall device panels or the short ones, in the View menu's order.
//
////////////////////////////////////////////////////////////////////////////////

std::vector<std::wstring> DebuggerLayout::GetPanelIds (bool isTall)
{
    std::vector<DiagnosticsPanel>  panels;
    std::vector<std::wstring>      ids;



    std::ranges::copy_if     (s_kDiagnosticsPanels, std::back_inserter (panels), [isTall] (const DiagnosticsPanel & panel) { return panel.isTall == isTall; });
    std::ranges::stable_sort (panels, {}, [] (const DiagnosticsPanel & panel) { return GetDevicePanelOrder (panel.id); });

    for (const DiagnosticsPanel & panel : panels)
    {
        ids.push_back (GetDiagnosticsPaneId (panel.id));
    }

    return ids;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DebuggerLayout::GetTallToolIds
//
//  The panes that need height: the logs, each with its graph, its rows and
//  its bytes, then the tall device panels.
//
////////////////////////////////////////////////////////////////////////////////

std::vector<std::wstring> DebuggerLayout::GetTallToolIds()
{
    std::vector<std::wstring>  ids    = { kMemoryLog, kInterruptLog, kDiskLog, kDosLog, kInputLog, kVideoLog, kSoundLog, kSerialLog, kNetworkLog, kDeviceLog };
    std::vector<std::wstring>  panels = GetPanelIds (true);



    ids.insert (ids.end(), panels.begin(), panels.end());
    return ids;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DebuggerLayout::FormatTabs
//
//  One group of a layout's text, its first pane in front.
//
////////////////////////////////////////////////////////////////////////////////

std::wstring DebuggerLayout::FormatTabs (const std::vector<std::wstring> & panes)
{
    std::wstring  text = L"(tabs 0";



    for (const std::wstring & pane : panes)
    {
        text += std::format (L" \"{}\"", pane);
    }

    return text + L")";
}





////////////////////////////////////////////////////////////////////////////////
//
//  DebuggerLayout::GetOrientation
//
//  Portrait for a window taller than it is wide, and for any window on a
//  portrait monitor: the window first opens wider than tall on every monitor.
//
////////////////////////////////////////////////////////////////////////////////

DebuggerLayout::Orientation DebuggerLayout::GetOrientation (SIZE window, SIZE monitor)
{
    return (window.cy > window.cx || monitor.cy > monitor.cx) ? Orientation::Portrait : Orientation::Landscape;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DebuggerLayout::MakeDefault
//
//  Each split is a fraction of its parent, so it fits a monitor of any size.
//  A group with no pane open is hidden, and its neighbor fills the space.
//
//  Landscape has three columns, with the logs, the tall device panels, and the
//  profiler in the middle one, and the short device panels in a strip under the
//  code. Portrait has two, with the logs, every device panel, and the profiler
//  in a band across the bottom, which is wide and has little height.
//
////////////////////////////////////////////////////////////////////////////////

DxuiPaneLayout DebuggerLayout::MakeDefault (Orientation orientation)
{
    std::vector<std::wstring>  codePanes   = { kConsole, kTrace };
    std::vector<std::wstring>  memoryPanes;
    std::vector<std::wstring>  toolPanes   = GetTallToolIds();
    std::vector<std::wstring>  shortPanels = GetShortPanelIds();
    std::wstring               code;
    std::wstring               memory;
    std::wstring               tools;
    std::wstring               panels      = FormatTabs (shortPanels);
    std::wstring               variables   = FormatTabs ({ kAutos, kLocals, kWatches, kBasicVariables });
    std::wstring               state       = FormatTabs ({ kBreakpoints, kSoftRegisters, kSoftStack, kCallStack, kRegisters, kStack });
    std::wstring               symbols     = FormatTabs ({ kSymbols, kMachineSymbols, kBookmarks, kStepFilters, kDataBlocks });
    std::wstring               heatMap     = FormatTabs ({ kHeatMap, kHeatRanges });
    std::wstring               tree;
    DxuiPaneLayout             layout;



    for (int slot = 0; slot < SourceDocuments::kMaxDocuments; slot++)
    {
        codePanes.push_back (GetSourcePaneId (slot));
    }

    for (int view = 0; view < DebuggerViewState::kMaxCodeViews; view++)
    {
        codePanes.push_back (GetCodePaneId (view));
    }

    for (int window = 1; window <= DebuggerViewState::kMaxMemoryWindows; window++)
    {
        memoryPanes.push_back (GetMemoryPaneId (window));
    }

    codePanes.push_back (kBasicProgram);

    if (orientation == Orientation::Portrait)
    {
        toolPanes.insert (toolPanes.end(), shortPanels.begin(), shortPanels.end());
    }

    toolPanes.push_back (kProfiler);

    code   = FormatTabs (codePanes);
    memory = FormatTabs (memoryPanes);
    tools  = FormatTabs (toolPanes);

    if (orientation == Orientation::Portrait)
    {
        tree = std::format (L"(split v 0.6800 (split v 0.7350 (split h 0.6200 {} (split v 0.1900 {} (split v 0.4200 {} {}))) (split h 0.5000 {} {})) {})",
                            code, symbols, memory, heatMap, variables, state, tools);
    }
    else
    {
        tree = std::format (L"(split h 0.7500 (split h 0.5600 (split v 0.7600 {} (split v 0.5800 {} (split h 0.5000 {} {}))) (split v 0.2000 {} {})) (split v 0.2900 {} {}))",
                            code, panels, variables, state, symbols, tools, memory, heatMap);
    }

    if (!DxuiPaneLayout::TryParse (L"dxui-layout 1\ntree " + tree + L"\n", layout))
    {
        return DxuiPaneLayout::MakeSingle (kCode);
    }

    AddMissing (layout);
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
