#pragma once

#include "Ui/Debugger/DebuggerActions.h"
#include "Ui/Debugger/FieldDialogPanel.h"





////////////////////////////////////////////////////////////////////////////////
//
//  TraceSaveDialog
//
//  File > "Save trace..." and the Trace pane's save: for a file already
//  picked, which entries to save, the cycle column, whether a repeating loop
//  is written once, and a condition true for each instruction saved. OK
//  runs the matching HISTORY SAVE (FR-440), and takes the choices only once
//  they make one that can run; until then the reason is under the fields.
//
////////////////////////////////////////////////////////////////////////////////

class TraceSaveDialog : public DxuiDialogWindow
{
public:
    //  The choices in the drop-down's order.
    enum class Range  { Newest, SinceStop, Hits, Frames, Marks };
    enum class Cycles { Absolute, FromFirstLine, Off };

    struct Fields
    {
        std::wstring  path;
        Range         range       = Range::Newest;
        std::wstring  number;
        Cycles        cycles      = Cycles::Absolute;
        bool          isCollapsed = false;
        std::wstring  condition;
    };

    //  What the dialog offers to pick from: the trace marks, for the text
    //  displayed in place of the number while "Between the trace marks" is
    //  chosen, and the address breakpoints, each its id and its line in the
    //  breakpoints list.
    struct Marks
    {
        std::optional<uint64_t>                      start;
        std::optional<uint64_t>                      end;
        std::vector<std::pair<int, std::wstring>>    breakpoints;
    };

    //  The breakpoint drop-down's items: the one that stopped, then each of
    //  the breakpoints.
    static std::vector<std::wstring>  GetBreakpointItems (const Marks & marks);

    //  The HISTORY SAVE of `path` these fields run; false, with the reason,
    //  for fields that cannot make one.
    static bool  TryMakeSave (const std::string & path, const Fields & fields, CommandMode mode, DebuggerAction & action, std::wstring & error);

    //  The fields the dialog opens with: the entries since the last stop
    //  while the machine is stopped, the newest entries while it runs.
    static Fields  GetInitialFields (bool isStopped);

    //  The number field's label and hint for a choice; no label for a choice
    //  without a number, or with the breakpoint drop-down in its place.
    static std::wstring  GetNumberLabel       (Range range);
    static std::wstring  GetNumberPlaceholder (Range range);

    //  Each mark's cycle and time since power-on, or that it isn't set.
    static std::wstring  GetMarksText (const Marks & marks, LPCWSTR locale);

    //  A file in a folder whose name is the time, as "trace 2026-12-18 221503.txt".
    static std::wstring  GetDefaultPath (const std::filesystem::path & folder, const SYSTEMTIME & time);

    //  The reason a filter can't be used, or empty for one that can, or for
    //  no filter.
    static std::wstring  GetFilterError (const std::wstring & condition);

    //  A file picker seeded with a path; the path picked, or none.
    using BrowseFn = std::function<std::optional<std::wstring> (const std::wstring & path)>;

    //  Runs the dialog modally over `owner`; the fields when OK. OK prompts
    //  before replacing a file that exists.
    static std::optional<Fields>  RunModal (HWND owner, const IDxuiTheme * theme, const Fields & initial, const Marks & marks, BrowseFn browse);

protected:
    void  OnCreate() override;

private:
    void  ShowRangeFields();

    static constexpr int  kMarksDip  = 44;
    static constexpr int  kNoteDip   = 44;
    static constexpr int  kBrowseDip = 96;

    const IDxuiTheme       * m_theme  = nullptr;
    BrowseFn                 m_browse;
    Fields                   m_fields;
    Marks                    m_marks;
    std::optional<Fields>    m_result;
    DxuiLabel                m_fileLabel;
    DxuiTextInput            m_file;
    DxuiButton               m_browseButton;
    DxuiLabel                m_rangeLabel;
    DxuiComboBox             m_range;
    DxuiLabel                m_numberLabel;
    DxuiTextInput            m_number;
    DxuiLabel                m_breakpointLabel;
    DxuiComboBox             m_breakpoint;
    DxuiLabel                m_marksLabel;
    DxuiLabel                m_marksText;
    DxuiLabel                m_cyclesLabel;
    DxuiComboBox             m_cycles;
    DxuiLabel                m_loopsLabel;
    DxuiCheckbox             m_collapse;
    DxuiLabel                m_conditionLabel;
    DxuiTextInput            m_condition;
    DxuiLabel                m_conditionNoteLabel;
    DxuiLabel                m_conditionNote;
    DxuiLabel                m_error;
    FieldDialogPanel       * m_body   = nullptr;
};
