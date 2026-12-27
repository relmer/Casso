#pragma once

#include "Pch.h"

#include "Ui/Debugger/DebuggerLayout.h"
#include "Ui/Debugger/Panes/SourceDocuments.h"
#include "Ui/Debugger/DebuggerViewState.h"
#include "Core/TextEncoding.h"





////////////////////////////////////////////////////////////////////////////////
//
//  ClassicDebuggerLayout
//
//  The debugger's default layout before 2026-12-15, built by the same
//  operations: the disassembly in front over the console, the registers
//  beside the stack, and the memory windows with the heat map as tabs. A
//  test that needs a pane in front has its host return this layout, so the
//  test doesn't depend on the default. Header-only; the test binary only.
//
////////////////////////////////////////////////////////////////////////////////

namespace ClassicDebuggerLayout
{
    inline DxuiPaneLayout Make()
    {
        DxuiPaneLayout  layout  = DxuiPaneLayout::MakeSingle (DebuggerLayout::kCode);
        std::wstring    memory1 = DebuggerLayout::GetMemoryPaneId (1);



        layout.Add        (DebuggerLayout::kConsole,     L"");
        layout.DockToSide (DebuggerLayout::kConsole,     DebuggerLayout::kCode,        DxuiDockSide::Bottom);
        layout.Add        (DebuggerLayout::kRegisters,   L"");
        layout.Add        (DebuggerLayout::kAutos,       L"");
        layout.DockToSide (DebuggerLayout::kAutos,       DebuggerLayout::kRegisters,   DxuiDockSide::Bottom);
        layout.Add        (DebuggerLayout::kLocals,      DebuggerLayout::kAutos);
        layout.Add        (DebuggerLayout::kWatches,     DebuggerLayout::kAutos);
        layout.Add        (DebuggerLayout::kCallStack,   L"");
        layout.DockToSide (DebuggerLayout::kCallStack,   DebuggerLayout::kAutos,       DxuiDockSide::Bottom);
        layout.Add        (DebuggerLayout::kBreakpoints, L"");
        layout.DockToSide (DebuggerLayout::kBreakpoints, DebuggerLayout::kCallStack,   DxuiDockSide::Bottom);
        layout.Add        (memory1,      L"");
        layout.DockToSide (memory1,      DebuggerLayout::kBreakpoints, DxuiDockSide::Bottom);
        layout.Add        (DebuggerLayout::kStack,       L"");
        layout.DockToSide (DebuggerLayout::kStack,       DebuggerLayout::kRegisters,   DxuiDockSide::Right);

        //  The imaginary registers and the soft stack sit below the stack, and
        //  show only while llvm-mos debug info is loaded.
        layout.Add        (DebuggerLayout::kSoftRegisters, L"");
        layout.DockToSide (DebuggerLayout::kSoftRegisters, DebuggerLayout::kStack,     DxuiDockSide::Bottom);
        layout.Add        (DebuggerLayout::kSoftStack,     L"");
        layout.DockToSide (DebuggerLayout::kSoftStack,     DebuggerLayout::kSoftRegisters, DxuiDockSide::Bottom);

        for (int window = 2; window <= DebuggerViewState::kMaxMemoryWindows; window++)
        {
            layout.Add (DebuggerLayout::GetMemoryPaneId (window), memory1);
        }

        //  The heat map is a tab beside the memory windows, since a cell clicked
        //  on it is shown in one, and the ranges it can be focused on beside it.
        layout.Add (DebuggerLayout::kHeatMap,    memory1);
        layout.Add (DebuggerLayout::kHeatRanges, memory1);

        for (int view = 1; view < DebuggerViewState::kMaxCodeViews; view++)
        {
            layout.Add (DebuggerLayout::GetCodePaneId (view), DebuggerLayout::kCode);
        }

        layout.Add (DebuggerLayout::kTrace,    DebuggerLayout::kConsole);
        layout.Add (DebuggerLayout::kDiskLog,  DebuggerLayout::kConsole);
        layout.Add (DebuggerLayout::kInputLog, DebuggerLayout::kConsole);
        layout.Add (DebuggerLayout::kVideoLog, DebuggerLayout::kConsole);
        layout.Add (DebuggerLayout::kSoundLog, DebuggerLayout::kConsole);
        layout.Add (DebuggerLayout::kSerialLog, DebuggerLayout::kConsole);
        layout.Add (DebuggerLayout::kNetworkLog, DebuggerLayout::kConsole);
        layout.Add (DebuggerLayout::kDriveLog, DebuggerLayout::kConsole);
        layout.Add (DebuggerLayout::kDosLog, DebuggerLayout::kConsole);
        layout.Add (DebuggerLayout::kMemoryLog, DebuggerLayout::kConsole);
        layout.Add (DebuggerLayout::kInterruptLog, DebuggerLayout::kConsole);
        layout.Add (DebuggerLayout::kDeviceLog, DebuggerLayout::kConsole);

        //  The BASIC program is a tab of the disassembly, the profiler of the
        //  console, and both symbols panes, the bookmarks, the step filters and
        //  the data ranges of the breakpoints.
        layout.Add (DebuggerLayout::kBasicProgram,   DebuggerLayout::kCode);
        layout.Add (DebuggerLayout::kProfiler,       DebuggerLayout::kConsole);
        layout.Add (DebuggerLayout::kSymbols,        DebuggerLayout::kBreakpoints);
        layout.Add (DebuggerLayout::kMachineSymbols, DebuggerLayout::kBreakpoints);
        layout.Add (DebuggerLayout::kBookmarks,      DebuggerLayout::kBreakpoints);
        layout.Add (DebuggerLayout::kStepFilters,    DebuggerLayout::kBreakpoints);
        layout.Add (DebuggerLayout::kDataBlocks,     DebuggerLayout::kBreakpoints);

        for (const std::wstring & pane : DebuggerLayout::GetPaneIds())
        {
            if (pane.starts_with (L"diag-"))
            {
                layout.Add (pane, DebuggerLayout::kConsole);
            }
        }

        //  The source documents sit left of the disassembly, and show only
        //  while a debug file is loaded.
        layout.Add        (DebuggerLayout::kSource,      L"");
        layout.DockToSide (DebuggerLayout::kSource,      DebuggerLayout::kCode,        DxuiDockSide::Left);

        for (int slot = 1; slot < SourceDocuments::kMaxDocuments; slot++)
        {
            layout.Add (DebuggerLayout::GetSourcePaneId (slot), DebuggerLayout::kSource);
        }

        layout.Activate (DebuggerLayout::kSource);
        layout.Activate (DebuggerLayout::kCode);
        layout.Activate (DebuggerLayout::kConsole);
        layout.Activate (DebuggerLayout::kAutos);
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



    inline std::string MakeText()
    {
        return TextEncoding::WideToUtf8 (Make().ToText());
    }
}
