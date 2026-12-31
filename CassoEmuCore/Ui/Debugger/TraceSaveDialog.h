#pragma once

#include "Ui/Debugger/DebuggerActions.h"
#include "Ui/Debugger/FieldDialogPanel.h"
#include "Ui/Debugger/TraceRangePanel.h"
#include "Debugger/TraceColumns.h"





////////////////////////////////////////////////////////////////////////////////
//
//  TraceSaveDialog
//
//  File > "Save trace..." and the Trace pane's save: for a file already
//  picked, which entries to save, the columns, whether a repeating loop
//  is written once, and a condition true for each instruction saved. OK
//  runs the matching HISTORY SAVE (FR-440), and takes the choices only once
//  they make one that can run; until then the reason is under the fields.
//
////////////////////////////////////////////////////////////////////////////////

class TraceSaveDialog : public DxuiDialogWindow
{
public:
    //  The choices in the radio buttons' order.
    enum class Range  { Newest, SinceStop, Hits, Frames, Marks };
    enum class Cycles { Absolute, FromFirstLine, Off };

    //  Which calls the save skips, in the drop-down's order; the last is
    //  there only while the Trace pane skips some.
    enum class Calls  { Save, Skip, AsPane };

    struct Fields
    {
        std::wstring  path;
        Range         range       = Range::Newest;
        std::wstring  number;
        Cycles        cycles      = Cycles::Absolute;
        TraceColumns  columns;
        bool          hasZ80      = false;   // the machine's, whose default columns have the processor's
        TraceSkip     skip;
        bool          isCollapsed = false;
        std::wstring  condition;
    };

    //  What the dialog offers to pick from: the trace marks, for the text
    //  displayed under their choice, and the address breakpoints, each its id and its line in the
    //  breakpoints list.
    struct Marks
    {
        std::optional<uint64_t>                    start;
        std::optional<uint64_t>                    end;
        uint64_t                                   startWallTime = 0;   // the marks' host times, UTC FILETIME; 0 when unknown
        uint64_t                                   endWallTime   = 0;
        std::vector<std::pair<int, std::wstring>>  breakpoints;
        uint64_t                                   entryCount    = 0;
        TraceSkip                                  paneSkip;            // what the Trace pane skips
        std::string                                name6502      = "6502";
        uint64_t                                   frameCount    = 0;
        std::optional<uint64_t>                    runStart;
        SYSTEMTIME                                 runStartTime  = {};   // the local time the run began at
        uint64_t                                   historyBegin  = 0;   // the oldest cycle history keeps
        uint64_t                                   stopCycle     = 0;   // the cycle the machine stopped at, on history's clock

        //  The reason a filter can't be used beyond its syntax, such as a
        //  name that is no register or symbol; empty text for none.
        std::function<std::string (const std::string &)>  checkFilter;
    };

    //  The largest number a field takes.
    static constexpr uint64_t  kMaxNumber = 999999999;

    //  Whether both marks are set, the end after the start.
    static bool  HasMarkedSpan (const Marks & marks) { return marks.start.has_value() && marks.end.has_value() && *marks.end > *marks.start; }

    //  The reason a choice's number can't be used, or empty. Blank is every
    //  entry for the newest, and an error for frames.
    static std::wstring  GetNumberError (Range range, const std::wstring & number, uint64_t most);

    //  The breakpoint drop-down's items: the one that stopped, then each of
    //  the breakpoints.
    static std::vector<std::wstring>  GetBreakpointItems (const Marks & marks);

    //  The HISTORY SAVE of `path` these fields run; false, with the reason,
    //  for fields that cannot make one.
    static bool  TryMakeSave (const std::string & path, const Fields & fields, CommandMode mode, DebuggerAction & action, std::wstring & error);

    //  The fields the dialog opens with: between the marks when both are
    //  set; else the entries since the last run while the machine is stopped
    //  and the newest entries while it runs. The columns and the calls to skip
    //  are the Trace pane's.
    static Fields  GetInitialFields (bool isStopped, bool hasMarks, const TraceColumns & columns, const TraceSkip & paneSkip);

    //  A choice's sentence, split where its field or its run time goes;
    //  `after` is empty for a sentence that ends there or has neither.
    static std::pair<std::wstring, std::wstring>  GetRangeText (Range range);

    //  A mark's line: its word, its time, and its cycle, or that it isn't
    //  set.
    static std::array<std::wstring, 3>  GetMarkLine (const Marks & marks, bool isStart, LPCWSTR locale);

    //  A file in a folder whose name is the time, as "trace 2026-12-18 221503.txt".
    static std::wstring  GetDefaultPath (const std::filesystem::path & folder, const SYSTEMTIME & time);

    //  The reason a filter can't be used, or empty for one that can, or for
    //  no filter.
    static std::wstring  GetFilterError (const std::wstring & condition, const Marks * marks = nullptr);

    //  The time and the cycle the last run began at; empty without a run, or
    //  for one that began before the oldest entry.
    static std::wstring  GetRunText (const Marks & marks, LPCWSTR locale);

    //  The Cycles choice that goes with the columns: left out when they lack
    //  the cycle column, and counted from power-on when it is added again.
    static Cycles  GetCyclesFor (const TraceColumns & columns, Cycles cycles);

    //  The Calls drop-down's items, and the routines a choice skips.
    static std::vector<std::wstring>  GetCallsItems (const TraceSkip & paneSkip);
    static TraceSkip                  GetSkipFor    (Calls calls, const TraceSkip & paneSkip);
    static Calls                      GetCallsFor   (const TraceSkip & skip);

    //  A file picker seeded with a path; the path picked, or none.
    using BrowseFn = std::function<std::optional<std::wstring> (const std::wstring & path)>;

    //  Runs the dialog modally over `owner`; the fields when OK. OK prompts
    //  before replacing a file that exists.
    static std::optional<Fields>  RunModal (HWND owner, const IDxuiTheme * theme, const Fields & initial, const Marks & marks, BrowseFn browse);

protected:
    void  OnCreate() override;

private:
    //  Puts the number's or the filter's error under the fields, and marks
    //  the field it is about.
    void  Validate();

    //  Runs the column chooser and takes its choice.
    void  ChooseColumns();

    static constexpr int  kRangeDip  = 196;
    static constexpr int  kNoteDip   = 60;
    static constexpr int  kNumberDip = 90;
    static constexpr int  kListDip   = 300;
    static constexpr int  kBrowseDip = 96;

    const IDxuiTheme                         * m_theme              = nullptr;
    BrowseFn                                   m_browse;
    Fields                                     m_fields;
    Marks                                      m_marks;
    std::optional<Fields>                      m_result;
    DxuiLabel                                  m_fileLabel;
    DxuiLabel                                  m_file;
    DxuiButton                                 m_browseButton;
    DxuiLabel                                  m_rangeLabel;
    DxuiTextInput                              m_newest;
    DxuiLabel                                  m_newestAfter;
    DxuiComboBox                               m_breakpoint;
    DxuiTextInput                              m_frames;
    DxuiLabel                                  m_framesAfter;
    TraceRangePanel                            m_ranges;
    DxuiLabel                                  m_runOpen;
    DxuiLabel                                  m_runValue;
    DxuiLabel                                  m_runClose;
    std::array<std::array<DxuiLabel, 3>, 2>    m_markCells;
    DxuiLabel                                  m_cyclesLabel;
    DxuiComboBox                               m_cycles;
    DxuiLabel                                  m_columnsLabel;
    DxuiLabel                                  m_columns;
    DxuiButton                                 m_columnsButton;
    DxuiLabel                                  m_processorsLabel;
    DxuiComboBox                               m_processors;
    DxuiLabel                                  m_callsLabel;
    DxuiComboBox                               m_calls;
    DxuiLabel                                  m_loopsLabel;
    DxuiCheckbox                               m_collapse;
    DxuiLabel                                  m_conditionLabel;
    DxuiTextInput                              m_condition;
    DxuiLabel                                  m_conditionNoteLabel;
    DxuiLabel                                  m_conditionNote;
    DxuiLabel                                  m_error;
    FieldDialogPanel                         * m_body               = nullptr;
};
