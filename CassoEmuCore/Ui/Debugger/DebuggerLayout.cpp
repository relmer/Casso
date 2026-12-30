#include "Pch.h"

#include "Ui/Debugger/DebuggerLayout.h"
#include "Ui/Debugger/DebuggerViewState.h"
#include "Ui/Debugger/Panes/SourceDocuments.h"
#include "Core/TextEncoding.h"





static constexpr DebuggerLayout::DiagnosticsPanel  s_kDiagnosticsPanels[] =
{
    { "clock",             L"CPU timing"        },
    { "keyboard",          L"Keyboard"          },
    { "game",              L"Game port"         },
    { "mouse",             L"Mouse"             },
    { "joyport",           L"Sirius Joyport"    },
    { "video",             L"Video"             },
    { "mmu",               L"MMU"               },
    { "language-card",     L"Language Card"     },
    { "memory-expansion",  L"Memory expansion"  },
    { "accelerator",       L"Accelerator"       },
    { "no-slot-clock",     L"No-Slot Clock"     },
    { "thunderclock",      L"ThunderClock"      },
    { "speaker",           L"Speaker"           },
    { "disk",              L"Disk II"           },
    { "hard-disks",        L"Hard disks"        },
    { "floppy35",          L"3.5-inch drives"   },
    { "drive-controllers", L"Drive controllers" },
    { "mockingboard",      L"Mockingboard"      },
    { "serial-port-1",     L"Serial port 1"     },
    { "serial-port-2",     L"Serial port 2"     },
    { "serial-card",       L"Super Serial Card" },
    { "uthernet",          L"Uthernet II"       },
    { "printer",           L"Printer"           },
    { "cassette",          L"Cassette"          },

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
    { "disk-1",         L"Disk II, slot 1" },
    { "disk-2",         L"Disk II, slot 2" },
    { "disk-3",         L"Disk II, slot 3" },
    { "disk-4",         L"Disk II, slot 4" },
    { "disk-5",         L"Disk II, slot 5" },
    { "disk-6",         L"Disk II, slot 6" },
    { "disk-7",         L"Disk II, slot 7" },
    { "mockingboard-1", L"Mockingboard, slot 1" },
    { "mockingboard-2", L"Mockingboard, slot 2" },
    { "mockingboard-3", L"Mockingboard, slot 3" },
    { "mockingboard-4", L"Mockingboard, slot 4" },
    { "mockingboard-5", L"Mockingboard, slot 5" },
    { "mockingboard-6", L"Mockingboard, slot 6" },
    { "mockingboard-7", L"Mockingboard, slot 7" },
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
                                       kVideoLog, kSoundLog, kSerialLog, kNetworkLog, kDosLog, kMemoryLog, kInterruptLog, kDeviceLog,
                                       kBasicProgram, kSymbols, kMachineSymbols, kBookmarks, kStepFilters, kProfiler, kDataBlocks, kAutos, kLocals, kBasicVariables,
                                       kSoftRegisters, kSoftStack, kPCode, kPascalRegisters, kPascalStack };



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

    AddMissing (layout);
    return layout;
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
    //  window, and the trace and a
    //  device panel the console, as they open by default; the call stack
    //  joins the stack, and anything else lacks a better place than the
    //  right edge.
    for (const std::wstring & pane : ids)
    {
        std::wstring  successor;
        std::wstring  front;



        if (layout.Contains (pane))
        {
            continue;
        }

        successor = GetDefaultTabSuccessor (layout, pane);
        front     = IsOpenedBehind (pane) ? layout.GetActive (GetDefaultTabHost (layout, pane)) : std::wstring();

        if (successor.empty() || !layout.AddBefore (pane, successor))
        {
            layout.Add (pane, GetDefaultTabHost (layout, pane));
        }

        //  The BASIC variables and the Pascal panes open at a stop, behind the
        //  tab in front.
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





////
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

    if ((pane == kTrace || IsLog (pane)) && layout.Contains (kConsole))
    {
        return kConsole;
    }

    if ((pane == kBasicProgram || pane == kPCode) && layout.Contains (kCode))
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
        { kPCode,            88 },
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
        { "accelerator",       0 },
        { "no-slot-clock",     0 },
        { "thunderclock",      0 },
        { "disk",              1 },
        { "hard-disks",        1 },
        { "floppy35",          1 },
        { "drive-controllers", 1 },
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
//  DebuggerLayout::IsLog
//
////////////////////////////////////////////////////////////////////////////////

bool DebuggerLayout::IsLog (const std::wstring & pane)
{
    static constexpr const wchar_t *  s_kLogs[] = { kDiskLog, kInputLog, kVideoLog, kSoundLog, kSerialLog, kNetworkLog, kDosLog, kMemoryLog, kInterruptLog, kDeviceLog };



    return std::ranges::any_of (s_kLogs, [&pane] (const wchar_t * log) { return pane == log; });
}





////////////////////////////////////////////////////////////////////////////////
//
//  DebuggerLayout::MakeDefault
//
//  The owner's arrangement of 2026-12-15, in the text a layout saves as,
//  with the source documents between the trace and the disassembly and the
//  heat map's ranges behind the heat map (FR-264):
//  each split a fraction of its parent, so it fits a monitor of any size or
//  shape. A pane it lacks joins the place Restore gives a pane missing from
//  a saved layout.
//
////////////////////////////////////////////////////////////////////////////////

DxuiPaneLayout DebuggerLayout::MakeDefault()
{
    static constexpr const wchar_t  * s_kpszTree =
        L"(split h 0.7479 (split h 0.6150 (split v 0.8001 "
        L"(tabs 0 \"console\" \"trace\" \"source\" \"source2\" \"source3\" \"source4\" \"source5\" \"source6\" \"source7\" \"source8\" \"code\" \"code2\" \"code3\" \"code4\" \"basicprogram\") "
        L"(split v 0.5000 (tabs 0 \"disklog\" \"inputlog\" \"videolog\" \"soundlog\" \"seriallog\" \"networklog\" \"doslog\" \"memorylog\" \"interruptlog\" \"devicelog\" \"profiler\" \"diag-clock\" \"diag-keyboard\" \"diag-video\" \"diag-mmu\" \"diag-disk\" \"diag-printer\" \"diag-cassette\") "
        L"(split h 0.5000 (tabs 0 \"autos\" \"locals\" \"watches\") "
        L"(tabs 0 \"breakpoints\" \"softregisters\" \"softstack\" \"callstack\" \"registers\" \"stack\")))) "
        L"(split v 0.1979 (tabs 0 \"symbols\" \"machinesymbols\" \"bookmarks\" \"stepfilters\" \"datablocks\") "
        L"(tabs 0 \"memory2\" \"memory3\" \"memory4\"))) "
        L"(split v 0.2909 (tabs 0 \"memory1\") "
        L"(tabs 0 \"heatmap\" \"heatranges\")))";



    DxuiPaneLayout  layout;



    if (!DxuiPaneLayout::TryParse (std::wstring (L"dxui-layout 1\ntree ") + s_kpszTree + L"\n", layout))
    {
        return DxuiPaneLayout::MakeSingle (kCode);
    }

    //  A device panel the text lacks joins the console's tabs in front, so
    //  the console is brought forward again.
    AddMissing (layout);
    layout.Activate (kConsole);

    //  The profiler floats over the middle of the window, where it has room
    //  for its columns; FloatingPanes::GetDefaultRect places it.
    (void) layout.Float (kProfiler, std::wstring(), RECT {});

    return layout;
}





////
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
