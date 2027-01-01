#pragma once

#include "Pch.h"





////////////////////////////////////////////////////////////////////////////////
//
//  DebuggerLayout
//
//  The debugger's pane ids and the arrangement it opens with before the user
//  has moved anything. The ids are what a saved layout stores, so they never
//  change once shipped.
//
//  There are two defaults, one for a landscape window and one for a portrait
//  one. MakeDefault has the places in each.
//
////////////////////////////////////////////////////////////////////////////////

class DebuggerLayout
{
public:
    static constexpr const wchar_t * kCode        = L"code";
    static constexpr const wchar_t * kSource      = L"source";
    static constexpr const wchar_t * kConsole     = L"console";
    static constexpr const wchar_t * kRegisters   = L"registers";
    static constexpr const wchar_t * kBreakpoints = L"breakpoints";
    static constexpr const wchar_t * kWatches     = L"watches";
    static constexpr const wchar_t * kStack       = L"stack";
    static constexpr const wchar_t * kCallStack   = L"callstack";
    static constexpr const wchar_t * kTrace       = L"trace";
    static constexpr const wchar_t * kHeatMap     = L"heatmap";
    static constexpr const wchar_t * kHeatRanges  = L"heatranges";
    static constexpr const wchar_t * kDiskLog     = L"disklog";
    static constexpr const wchar_t * kInputLog    = L"inputlog";
    static constexpr const wchar_t * kVideoLog    = L"videolog";
    static constexpr const wchar_t * kSoundLog    = L"soundlog";
    static constexpr const wchar_t * kSerialLog   = L"seriallog";
    static constexpr const wchar_t * kNetworkLog  = L"networklog";
    static constexpr const wchar_t * kDosLog      = L"doslog";
    static constexpr const wchar_t * kMemoryLog   = L"memorylog";
    static constexpr const wchar_t * kInterruptLog = L"interruptlog";
    static constexpr const wchar_t * kDeviceLog   = L"devicelog";
    static constexpr const wchar_t * kBasicProgram   = L"basicprogram";
    static constexpr const wchar_t * kSymbols        = L"symbols";
    static constexpr const wchar_t * kMachineSymbols = L"machinesymbols";
    static constexpr const wchar_t * kBookmarks      = L"bookmarks";
    static constexpr const wchar_t * kStepFilters    = L"stepfilters";
    static constexpr const wchar_t * kProfiler       = L"profiler";
    static constexpr const wchar_t * kDataBlocks     = L"datablocks";
    static constexpr const wchar_t * kAutos          = L"autos";
    static constexpr const wchar_t * kLocals         = L"locals";
    static constexpr const wchar_t * kBasicVariables = L"basicvariables";
    static constexpr const wchar_t * kSoftRegisters  = L"softregisters";
    static constexpr const wchar_t * kSoftStack      = L"softstack";
    static constexpr const wchar_t * kPCode           = L"pcode";
    static constexpr int             kMaxPCodeViews   = 4;
    static constexpr const wchar_t * kPascalRegisters = L"pascalregisters";
    static constexpr const wchar_t * kPascalStack     = L"pascalstack";

    //  The Symbols, Bookmarks, Profiler and data ranges panes.
    static std::vector<std::wstring>  GetToolPaneIds ();

    //  Where a pane's row is on the View menu, lower first, none for a pane
    //  the menu has no row for: the Disassembly views and the source
    //  documents, then the tool windows, then the device panels. And the
    //  cascade a row goes in: the views, the source files with the BASIC
    //  program, the memory windows, the logs and the device panels each have
    //  one; empty for a row of View itself.
    static std::optional<int>         GetViewMenuRank  (const std::wstring & pane);
    static std::wstring               GetViewMenuGroup (const std::wstring & pane);

    //  Which P-code view a pane is, -1 for another pane.
    static int                        GetPCodeView     (const std::wstring & pane);
    static constexpr int              kDevicePanelRank = 310;

    //  The section of its submenu a device panel or a log is in, the same
    //  numbers for both: the machine and its memory, disks, input, video,
    //  sound, serial and network, then the rest. None for any other pane.
    static int                        GetDevicePanelOrder (const std::string & id);
    static std::optional<int>         GetLogSection       (const std::wstring & pane);

    //  The BASIC panes and the tool panes stay closed until each is first
    //  opened; the open-views text has " open=" and the pane once it
    //  is.
    static bool                    IsOpenedBehind    (const std::wstring & pane);
    static bool                    IsBasicPane       (const std::wstring & pane);
    static bool                    IsOpenedLater     (const std::wstring & pane);
    static bool                    StartsClosed      (const std::wstring & pane);
    static std::string             FormatBasicOpened (const std::set<std::wstring> & opened);
    static std::set<std::wstring>  ParseBasicOpened  (const std::string & text);

    //  Memory windows are "memory1" to "memory4".
    static std::wstring    GetMemoryPaneId (int window);

    //  "code" for the first disassembly view (index 0), "code2" to "code4"
    //  for the others.
    static std::wstring    GetCodePaneId   (int view);
    static std::wstring    GetPCodePaneId  (int view);

    //  "source" for the first source document (slot 0), "source2" onward for
    //  the others.
    static std::wstring    GetSourcePaneId (int slot);

    //  A device panel is "diag-" and its provider's id. The panels the window
    //  can place are these, each with the title its tab shows, and each hidden
    //  until its device is present and its panel open.
    struct DiagnosticsPanel
    {
        const char     * id;
        const wchar_t  * title;
        bool             isTall;    // more rows than the landscape layout's strip of short panels fits
    };

    static std::span<const DiagnosticsPanel>  GetDiagnosticsPanels ();
    static std::wstring                       GetDiagnosticsPaneId (const std::string & id);
    static bool                               TryGetDiagnosticsId  (const std::wstring & pane, std::string & id);
    //  Whether the pane is one of the event logs.
    static bool  IsLog (const std::wstring & pane);

    static bool  IsTallPanel (const std::wstring & pane);

    enum class Orientation
    {
        Landscape,
        Portrait,
    };

    static Orientation     GetOrientation (SIZE window, SIZE monitor);
    static DxuiPaneLayout  MakeDefault    (Orientation orientation = Orientation::Landscape);
    static void            AddMissing     (DxuiPaneLayout & layout);

    //  A saved arrangement: panes this version does not have are dropped and
    //  panes it has that the text lacks are added, so a layout saved by an
    //  older or newer build still holds every pane. Text that does not parse
    //  gives the default.
    static DxuiPaneLayout  Restore     (const std::wstring & text);
    static bool            TryRestore  (const std::wstring & text, DxuiPaneLayout & layout);

    //  The fixed panes the user closed, saved in a setting of their own so they
    //  stay closed in the next session: pane ids separated by spaces.
    static std::wstring    ClosedPanesToText   (const std::set<std::wstring> & closed);
    static void            ReadClosedPanes     (const std::wstring & text, std::set<std::wstring> & closed);

    //  Older builds saved the closed panes on a line ahead of the layout text.
    //  Take returns the layout text with that line removed.
    static std::wstring    TakeClosedPanes     (const std::wstring & text, std::set<std::wstring> & closed);

    static std::vector<std::wstring>  GetPaneIds ();

    //  Where the command bar and the history timeline dock: the place saved,
    //  or by default the top edge's first band, the timeline after the bar.
    static DxuiToolbarDock  GetCommandBarDock (const std::wstring & saved);
    static DxuiToolbarDock  GetTimelineDock   (const std::wstring & saved);

private:
    static constexpr const wchar_t * kClosedPrefix = L"closed";

    //  The pane a restored layout tabs a missing pane with, or none.
    static std::wstring  GetDefaultTabHost (const DxuiPaneLayout & layout, const std::wstring & pane);

    static std::wstring  GetToolGroupHost  (const DxuiPaneLayout & layout, const std::wstring & pane);

    static std::vector<std::wstring>  GetPanelIds      (bool isTall);
    static std::vector<std::wstring>  GetTallToolIds   ();
    static std::vector<std::wstring>  GetShortPanelIds () { return GetPanelIds (false); }
    static std::wstring               FormatTabs       (const std::vector<std::wstring> & panes);

    //  The pane a missing pane goes ahead of in its tab group, or none.
    static std::wstring  GetDefaultTabSuccessor (const DxuiPaneLayout & layout, const std::wstring & pane);

    //  Watches, Locals, Autos from an older saved layout, put back in order.
    static bool          FixVariableTabOrder    (DxuiPaneLayout & layout);
};