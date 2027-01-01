#include "Pch.h"

#include "Ui/Debugger/Panes/PCodePane.h"

#include "CassoExplorer/Model/LanguageSyntax.h"
#include "Core/TextEncoding.h"
#include "Debugger/Pascal/PascalReplyText.h"
#include "Debugger/Pascal/PascalTips.h"
#include "Debugger/Pascal/PCodeIdentifiers.h"
#include "Debugger/Pascal/PascalView.h"
#include "Ui/Debugger/BreakpointActions.h"
#include "Ui/Debugger/DebuggerLayout.h"
#include "Ui/Debugger/DebuggerPaneLook.h"
#include "Ui/Debugger/DensePaneList.h"
#include "Ui/Debugger/DisassemblyCells.h"
#include "Ui/Debugger/HeatMapReader.h"
#include "Ui/Debugger/HeatStrip.h"
#include "Ui/Debugger/LatestSnapshot.h"
#include "Ui/Debugger/CodeMargins.h"
#include "Ui/Debugger/Panes/DebuggerPaneFrame.h"
#include "Ui/Debugger/Panes/PaneMenuRows.h"
#include "Ui/Debugger/Panes/PCodeGroup.h"
#include "Ui/Debugger/Panes/PascalLabelMenu.h"
#include "Ui/Debugger/PascalSourcePlaces.h"
#include "Ui/Debugger/RunActions.h"
#include "Ui/Debugger/SessionActions.h"





////////////////////////////////////////////////////////////////////////////////
//
//  PCodePane::PCodePane
//
////////////////////////////////////////////////////////////////////////////////

PCodePane::PCodePane (const DebuggerPaneParts & parts, PCodeGroup & group, int view) :
    m_paneWindow   (parts.window),
    m_paneLayout   (parts.layout),
    m_paneRouting  (parts.routing),
    m_panePlaces   (parts.places),
    m_paneNavigator (parts.navigator),
    m_paneViews    (parts.views),
    m_paneCommands (parts.commands),
    m_paneDialogs  (parts.dialogs),
    m_latest       (parts.latest),
    m_look         (parts.look),
    m_group        (group),
    m_view         (view),
    m_id           (DebuggerLayout::GetPCodePaneId (view)),
    m_bar          (parts, DebuggerLayout::GetPCodePaneId (view), L"P-code options")
{
}





////////////////////////////////////////////////////////////////////////////////
//
//  PCodePane::~PCodePane
//
////////////////////////////////////////////////////////////////////////////////

PCodePane::~PCodePane() = default;





////////////////////////////////////////////////////////////////////////////////
//
//  PCodePane::GetViewMenuRank
//
////////////////////////////////////////////////////////////////////////////////

std::optional<int> PCodePane::GetViewMenuRank (const DebuggerViewSnapshot * snapshot) const
{
    bool  hasProgram = (snapshot != nullptr) ? snapshot->hasPascal : m_visibility.HasProgram();



    return hasProgram ? DebuggerLayout::GetViewMenuRank (m_id) : std::nullopt;
}





////////////////////////////////////////////////////////////////////////////////
//
//  PCodePane::CreateControls
//
////////////////////////////////////////////////////////////////////////////////

void PCodePane::CreateControls()
{
    m_heading = m_paneWindow.CreateChild<DxuiLabel>();
    m_list    = m_paneWindow.CreateChild<DxuiListView>();
    m_bar.Create();
}





////////////////////////////////////////////////////////////////////////////////
//
//  PCodePane::GetTitle
//
////////////////////////////////////////////////////////////////////////////////

std::wstring PCodePane::GetTitle() const
{
    return std::format (L"P-code {}", m_view + 1);
}





////////////////////////////////////////////////////////////////////////////////
//
//  PCodePane::GetTabTitle
//
//  The first view's tab has no number, since it is the only view until another is
//  opened.
//
////////////////////////////////////////////////////////////////////////////////

std::wstring PCodePane::GetTabTitle() const
{
    return (m_view == 0) ? std::wstring (L"P-code") : GetTitle();
}





////////////////////////////////////////////////////////////////////////////////
//
//  PCodePane::Configure
//
////////////////////////////////////////////////////////////////////////////////

void PCodePane::Configure()
{
    std::vector<DxuiListView::Column>  columns = { { L"",                  CodeMargins::kGlyphDip, false, DxuiTextHAlign::Left },
                                                   { L"Heat",              CodeMargins::kHeatDip,  false, DxuiTextHAlign::Left },
                                                   { L"Offset",            0,                      false, DxuiTextHAlign::Left },
                                                   { L"Bytes",             0,                      false, DxuiTextHAlign::Left },
                                                   { L"P-code",            0,                      false, DxuiTextHAlign::Left },
                                                   { L"Operand",           0,                      false, DxuiTextHAlign::Left },
                                                   { L"Comment",           0,                      false, DxuiTextHAlign::Left },
                                                   { L"Inputs and result", 0,                      true,  DxuiTextHAlign::Left } };



    columns[kHeatColumn].tip           = HeatStrip::GetPCodeHeadingTip().text;
    columns[kHeatColumn].tipLineScales = HeatStrip::GetPCodeHeadingTip().lineScales;
    columns[kHeatColumn].isText        = false;
    columns[kHeatColumn].isBlended     = true;

    m_group.ReadOptions();
    m_heading->SetTextAlign (DxuiTextHAlign::Left, DxuiTextVAlign::Center);
    m_list->SetColumns (std::move (columns));
    m_list->SetTipFn   ([this] (POINT clientPx, DxuiTip & tip) { return TryGetTip (clientPx, tip); });
    ShowColumns();

    m_bar.Configure();
    m_bar.GetBar()->SetEntries (m_group.BuildBarEntries());
}





////////////////////////////////////////////////////////////////////////////////
//
//  PCodePane::ShowColumns
//
////////////////////////////////////////////////////////////////////////////////

void PCodePane::ShowColumns()
{
    m_list->SetColumnVisible (kHeatColumn,    m_group.GetOptions().IsOn (PCodeOptions::Option::Heat));
    m_list->SetColumnVisible (kCommentColumn, m_group.GetOptions().IsOn (PCodeOptions::Option::Comments));
}





////////////////////////////////////////////////////////////////////////////////
//
//  PCodePane::ApplyOptions
//
//  The same instruction is selected after the source rows come or go.
//
////////////////////////////////////////////////////////////////////////////////

void PCodePane::ApplyOptions()
{
    int  line = GetLineAt (m_list->GetSelectedRow());



    ShowColumns();
    BuildRows();

    if (m_latest.Get() == nullptr)
    {
        return;
    }

    ShowRows (*m_latest.Get());

    if (line >= 0)
    {
        SelectRow (DisassemblyOptions::GetRowOfLine (m_rows, line));
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  PCodePane::SelectRow
//
////////////////////////////////////////////////////////////////////////////////

void PCodePane::SelectRow (int row)
{
    if (row >= 0)
    {
        m_list->SetSelectedRow (row);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  PCodePane::AddToDock
//
////////////////////////////////////////////////////////////////////////////////

void PCodePane::AddToDock (DxuiDockSite & dock)
{
    m_frame = std::make_unique<DebuggerPaneFrame> (GetTitle());
    m_frame->AddPart (m_bar.GetSlot(), PaneBarSlot::GetHeightPx);
    m_frame->AddPart (m_heading, [] (int, const DxuiDpiScaler & scaler) { return scaler.ToPx (kHeadingDip); },
                      [this] { return !m_heading->GetText().empty(); });
    m_frame->AddPart (m_list);
    m_frame->SetPartTextAligned (m_heading);

    dock.AddPane (m_id, GetTitle(), m_frame.get());
}





////////////////////////////////////////////////////////////////////////////////
//
//  PCodePane::GetContent
//
////////////////////////////////////////////////////////////////////////////////

IDxuiControl * PCodePane::GetContent() const
{
    return m_frame.get();
}





////////////////////////////////////////////////////////////////////////////////
//
//  PCodePane::TryGetOpened
//
//  The first view is open by itself while a Pascal program is in memory. The window
//  saves which of the others are open.
//
////////////////////////////////////////////////////////////////////////////////

bool PCodePane::TryGetOpened (bool & isOpened) const
{
    isOpened = m_visibility.IsShown();
    return m_view == 0 || !m_visibility.HasProgram();
}





////////////////////////////////////////////////////////////////////////////////
//
//  PCodePane::Open
//
//  Another view opens at the code of the one in use.
//
////////////////////////////////////////////////////////////////////////////////

void PCodePane::Open()
{
    m_visibility.Open();

    if (m_view > 0 && !m_panePlaces.IsPaneOpen (m_id) && !m_group.GetView (m_group.GetActive()).GetLines().empty())
    {
        m_shown = m_group.GetView (m_group.GetActive()).GetPosition();
        Reload();
    }

    m_group.SetActive (m_view);
}





////////////////////////////////////////////////////////////////////////////////
//
//  PCodePane::RequestClose
//
////////////////////////////////////////////////////////////////////////////////

bool PCodePane::RequestClose()
{
    if (m_view > 0)
    {
        return false;
    }

    m_visibility.Close();
    m_paneLayout.RelayoutDock();
    m_paneLayout.UpdateWindowMenus();
    return true;
}





////////////////////////////////////////////////////////////////////////////////
//
//  PCodePane::Apply
//
//  The marked instruction is scrolled into view at each stop, and when another
//  frame is selected. The views after the first have the procedure they were opened
//  at until another program starts.
//
////////////////////////////////////////////////////////////////////////////////

void PCodePane::Apply (const DebuggerViewSnapshot & snapshot)
{
    bool            hadProgram = m_visibility.HasProgram();
    bool            isChanged  = m_visibility.Apply (snapshot.hasPascal);
    bool            hadHeading = !m_heading->GetText().empty();
    bool            isNewStop  = snapshot.isPaused && (!m_wasPaused || snapshot.cycles != m_cycles);
    bool            isPinned   = m_view > 0 && hadProgram && snapshot.hasPascal;
    PascalPosition  before     = m_position;



    if (!isPinned && (isNewStop || m_frameIndex != snapshot.pascalFrame))
    {
        m_shown.reset();
    }

    if (snapshot.isPaused)
    {
        m_frameIndex = snapshot.pascalFrame;
        ReadLines (snapshot);
        m_cycles = snapshot.cycles;
    }

    if (m_view > 0 && !m_shown.has_value() && !m_lines.empty())
    {
        m_shown = m_position;
    }

    ShowRows (snapshot);
    m_wasPaused = snapshot.isPaused;

    if (snapshot.isPaused && m_markedLine >= 0 && m_view == 0 && (isNewStop || before != m_position))
    {
        SelectRow (GetMarkedRow());
    }

    if (isChanged || hadHeading != !m_heading->GetText().empty())
    {
        m_paneLayout.RelayoutDock();
        m_paneLayout.UpdateWindowMenus();
    }

    if (m_view == 0 && hadProgram != snapshot.hasPascal)
    {
        m_paneViews.SyncHeatRecording();
    }

    if (isNewStop && m_view == 0)
    {
        ComeForward (snapshot);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  PCodePane::ComeForward
//
//  While steps go by p-code instruction, the pane comes forward at the end of
//  one. The focus does not move.
//
////////////////////////////////////////////////////////////////////////////////

void PCodePane::ComeForward (const DebuggerViewSnapshot & snapshot)
{
    if (m_visibility.IsShown() && snapshot.stopReason == StopReason::PascalStep && snapshot.GetStepUnit() == StepUnit::PCode)
    {
        m_panePlaces.OpenPane (m_id, false);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  PCodePane::ReadLines
//
////////////////////////////////////////////////////////////////////////////////

void PCodePane::ReadLines (const DebuggerViewSnapshot & snapshot)
{
    const PascalView          * view    = snapshot.pascalView.get();
    const PascalFrameView     * frame   = (view != nullptr && snapshot.pascalFrame < view->frames.size()) ? &view->frames[snapshot.pascalFrame] : nullptr;
    const PascalSegmentView   * segment = nullptr;
    const PascalCodeProcedure * code    = nullptr;



    m_lines.clear();
    m_facts.clear();
    m_rows.clear();
    m_note.clear();
    m_markedLine = -1;
    m_position   = (frame != nullptr) ? frame->position : PascalPosition();

    if (frame == nullptr)
    {
        m_heading->SetText (L"");
        return;
    }

    m_position = m_shown.value_or (frame->position);
    segment    = view->FindSegment (m_position.segment);
    segment    = (segment != nullptr && segment->code->hash == m_position.segmentHash) ? segment : nullptr;
    code       = (segment != nullptr) ? segment->code->FindProcedure (m_position.procedure) : nullptr;

    SetHeading (frame, segment);

    if (code == nullptr || code->isDamaged)
    {
        m_note = L"The code of the procedure is not in memory.";
        return;
    }

    if (code->isAssembly)
    {
        m_note = L"This procedure is 6502 code. It is in the Disassembly pane.";
        return;
    }

    segment->code->GetCode (m_position.procedure, m_lines);

    if (!m_shown.has_value() || (m_shown->procedure == frame->position.procedure && m_shown->segment == frame->position.segment))
    {
        m_markedLine = FindLine (frame->position.offset);
    }

    ReadFacts (snapshot);
    BuildRows();
}





////////////////////////////////////////////////////////////////////////////////
//
//  PCodePane::SetHeading
//
//  A procedure that was gone to has its identifier in the text the source view
//  opens, when that has one.
//
////////////////////////////////////////////////////////////////////////////////

void PCodePane::SetHeading (const PascalFrameView * frame, const PascalSegmentView * segment)
{
    std::string  segmentName   = frame->segmentName;
    std::string  procedureName = frame->procedureName;



    if (m_shown.has_value())
    {
        segmentName   = (segment != nullptr) ? segment->name : std::format ("segment {}", m_position.segment);
        procedureName = std::format ("procedure {}", m_position.procedure);

        if (m_latest.Get() != nullptr)
        {
            procedureName = PascalSourcePlaces::FindProcedure (*m_latest.Get(), m_position).value_or (procedureName);
        }
    }

    m_heading->SetText (TextEncoding::NarrowToWide (std::format ("{}, {}", segmentName, procedureName)));
}





////////////////////////////////////////////////////////////////////////////////
//
//  PCodePane::ReadFacts
//
//  What is looked up for each instruction, once for each stop, since the snapshots of
//  a running machine have no Pascal view.
//
////////////////////////////////////////////////////////////////////////////////

void PCodePane::ReadFacts (const DebuggerViewSnapshot & snapshot)
{
    static const PascalSourceList    s_kNone;
    const PascalSourceList         * sources = (snapshot.source.has_value() && snapshot.source->pascalSources != nullptr) ? snapshot.source->pascalSources.get() : &s_kNone;
    PCodeComments::Identifiers       find;
    PCodeIdentifiers                 identifiers (*sources, *snapshot.pascalView, m_position);
    std::string                      variable;



    find.findVariable  = [&identifiers, &variable] (PCodeComments::Scope scope, int level, int number) { return variable = identifiers.FindVariable (scope, level, number); };
    find.findProcedure = [&identifiers] (int segment, int procedure)                                   { return identifiers.FindProcedure (segment, procedure); };

    for (size_t i = 0; i < m_lines.size(); i++)
    {
        LineFacts                                facts;
        std::optional<PascalSourcePlaces::Line>  line;

        variable.clear();
        facts.comment  = TextEncoding::NarrowToWide (PCodeComments::Describe (m_lines, i, m_position.segment, find));
        facts.variable = variable;

        if (!m_lines[i].isCase)
        {
            facts.address = PascalSourcePlaces::FindAddress (snapshot, GetPosition ((int) i));
            line          = PascalSourcePlaces::FindLine    (snapshot, GetPosition ((int) i));
        }

        if (facts.address.has_value())
        {
            facts.bank = HeatMapReader::GetPascalBank (snapshot.pascalView->interpreter, *facts.address);
        }

        if (line.has_value() && m_group.TryGetSourceLine (line->file, line->line, facts.sourceText))
        {
            facts.fileId     = line->file;
            facts.sourceLine = line->line;
        }

        m_facts.push_back (std::move (facts));
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  PCodePane::BuildRows
//
//  A row for each instruction, and above the first instruction of each source line a
//  row with that line.
//
////////////////////////////////////////////////////////////////////////////////

void PCodePane::BuildRows()
{
    bool               isSourceShown = m_group.GetOptions().IsOn (PCodeOptions::Option::Source);
    const LineFacts  * before        = nullptr;



    m_rows.clear();

    for (size_t i = 0; i < m_lines.size(); i++)
    {
        const LineFacts  & facts = m_facts[i];

        if (isSourceShown && facts.fileId >= 0 && (before == nullptr || before->fileId != facts.fileId || before->sourceLine != facts.sourceLine))
        {
            m_rows.push_back ({ -1, facts.fileId, facts.sourceLine });
        }

        before = m_lines[i].isCase ? before : &facts;
        m_rows.push_back ({ (int) i, -1, 0 });
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  PCodePane::FindLine
//
////////////////////////////////////////////////////////////////////////////////

int PCodePane::FindLine (int offset) const
{
    auto  found = std::ranges::find_if (m_lines, [offset] (const PCodeLine & line) { return !line.isCase && (int) line.offset == offset; });



    return (found != m_lines.end()) ? (int) (found - m_lines.begin()) : -1;
}





////////////////////////////////////////////////////////////////////////////////
//
//  PCodePane::FindRow
//
////////////////////////////////////////////////////////////////////////////////

int PCodePane::FindRow (int offset) const
{
    int  line = FindLine (offset);



    return (line >= 0) ? DisassemblyOptions::GetRowOfLine (m_rows, line) : -1;
}





////////////////////////////////////////////////////////////////////////////////
//
//  PCodePane::GetMarkedRow
//
////////////////////////////////////////////////////////////////////////////////

int PCodePane::GetMarkedRow() const
{
    return (m_markedLine >= 0) ? DisassemblyOptions::GetRowOfLine (m_rows, m_markedLine) : -1;
}





////////////////////////////////////////////////////////////////////////////////
//
//  PCodePane::GetLineAt
//
////////////////////////////////////////////////////////////////////////////////

int PCodePane::GetLineAt (int row) const
{
    int  line = (row >= 0 && row < (int) m_rows.size()) ? DisassemblyOptions::GetLineAtOrBelow (m_rows, row) : -1;



    return (line >= 0 && !m_lines[(size_t) line].isCase) ? line : -1;
}





////////////////////////////////////////////////////////////////////////////////
//
//  PCodePane::IsAtRunningProcedure
//
////////////////////////////////////////////////////////////////////////////////

bool PCodePane::IsAtRunningProcedure (const DebuggerViewSnapshot & snapshot) const
{
    return snapshot.pascalView != nullptr && !snapshot.pascalView->frames.empty() && snapshot.pascalFrame == 0 && m_markedLine >= 0;
}





////////////////////////////////////////////////////////////////////////////////
//
//  PCodePane::Reload
//
////////////////////////////////////////////////////////////////////////////////

void PCodePane::Reload()
{
    if (m_latest.Get() != nullptr && m_latest.Get()->pascalView != nullptr)
    {
        ReadLines (*m_latest.Get());
        ShowRows  (*m_latest.Get());
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  PCodePane::ShowPosition
//
////////////////////////////////////////////////////////////////////////////////

void PCodePane::ShowPosition (const PascalPosition & position)
{
    if (m_latest.Get() == nullptr || m_latest.Get()->pascalView == nullptr)
    {
        return;
    }

    m_shown = position;
    Reload();
    SelectRow (FindRow (position.offset));
    m_paneLayout.RelayoutDock();
}





////////////////////////////////////////////////////////////////////////////////
//
//  PCodePane::ShowNext
//
//  The instruction the selected frame is at, in this view.
//
////////////////////////////////////////////////////////////////////////////////

void PCodePane::ShowNext()
{
    const DebuggerViewSnapshot  * snapshot = m_latest.Get();



    if (snapshot != nullptr && snapshot->pascalView != nullptr && snapshot->pascalFrame < snapshot->pascalView->frames.size())
    {
        ShowPosition (snapshot->pascalView->frames[snapshot->pascalFrame].position);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  PCodePane::GoToSource
//
////////////////////////////////////////////////////////////////////////////////

void PCodePane::GoToSource (int row)
{
    int                                      line  = GetLineAt (row);
    std::optional<PascalSourcePlaces::Line>  found;



    if (m_latest.Get() == nullptr || line < 0)
    {
        return;
    }

    found = PascalSourcePlaces::FindLine (*m_latest.Get(), GetPosition (line));

    if (found.has_value())
    {
        m_paneNavigator.OpenSource (found->file, found->line);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  PCodePane::ShowRows
//
////////////////////////////////////////////////////////////////////////////////

void PCodePane::ShowRows (const DebuggerViewSnapshot & snapshot)
{
    std::vector<std::vector<DxuiListView::Cell>>  rows;
    int                                           target = -1;



    if (snapshot.isPaused && snapshot.pcodeValues != nullptr && snapshot.pcodeValues->target.has_value() && IsAtRunningProcedure (snapshot))
    {
        target = FindLine (*snapshot.pcodeValues->target);
    }

    for (const DisassemblyOptions::Row & row : m_rows)
    {
        std::vector<DxuiListView::Cell>  cells (kColumnCount);

        if (row.codeLine < 0)
        {
            FillSourceRow (row, (int) rows.size(), cells);
        }
        else
        {
            FillCodeRow (snapshot, row.codeLine, cells);
            MarkRow     (snapshot, row.codeLine, target, cells);
        }

        rows.push_back (std::move (cells));
    }

    if (!m_note.empty())
    {
        rows.push_back ({ DxuiListView::Cell { m_note, true } });
        rows.back()[0].spansRow = true;
    }

    m_list->SetRows (std::move (rows));
    DensePaneList::FitColumnsWhilePaused (m_list, snapshot.isPaused, m_fittedText);
}





////////////////////////////////////////////////////////////////////////////////
//
//  PCodePane::FillSourceRow
//
//  The line starts in the P-code column, so the arrows of jumps have the space left
//  of it.
//
////////////////////////////////////////////////////////////////////////////////

void PCodePane::FillSourceRow (const DisassemblyOptions::Row & row, int at, std::vector<DxuiListView::Cell> & cells) const
{
    const DebuggerTextColors::Set  & colors = m_look.GetTextColors();
    const LineFacts                & facts  = m_facts[(size_t) DisassemblyOptions::GetLineAtOrBelow (m_rows, at)];
    LanguageSyntax::State            state  = LanguageSyntax::State::Normal;



    cells[kOffsetColumn].text    = std::to_wstring (row.sourceLine);
    cells[kOffsetColumn].argb    = (m_look.GetTheme() != nullptr) ? m_look.GetTheme()->ForegroundMuted() : 0u;
    cells[kPCodeColumn].text     = facts.sourceText;
    cells[kPCodeColumn].spansRow = true;

    for (const SourceSyntax::Run & run : LanguageSyntax::GetPascalRuns (facts.sourceText, state))
    {
        cells[kPCodeColumn].colorRanges.emplace_back (run.start, run.start + run.length, colors.syntax.Get (run.token));
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  PCodePane::FillCodeRow
//
////////////////////////////////////////////////////////////////////////////////

void PCodePane::FillCodeRow (const DebuggerViewSnapshot & snapshot, int at, std::vector<DxuiListView::Cell> & cells) const
{
    const PCodeLine                & line   = m_lines[(size_t) at];
    const LineFacts                & facts  = m_facts[(size_t) at];
    const DebuggerTextColors::Set  & colors = m_look.GetTextColors();
    std::wstring                     bytes;



    for (Byte value : line.bytes)
    {
        bytes += std::format (L"{}{:02X}", bytes.empty() ? L"" : L" ", value);
    }

    cells[kOffsetColumn].text         = std::to_wstring (line.offset);
    cells[kOffsetColumn].argb         = colors.syntax.address;
    cells[kBytesColumn].text          = bytes;
    cells[kBytesColumn].argb          = colors.syntax.bytes;
    cells[kBytesColumn].trailDip      = DisassemblyCells::kLabelTrailDip;
    cells[kPCodeColumn].text          = TextEncoding::NarrowToWide (line.mnemonic);
    cells[kPCodeColumn].argb          = colors.syntax.mnemonic;
    cells[kOperandColumn].text        = TextEncoding::NarrowToWide (PascalReplyText::GetOperand (line));
    cells[kOperandColumn].colorRanges = DebuggerTextColors::GetOperandRanges (cells[kOperandColumn].text, colors);
    cells[kCommentColumn].text        = facts.comment;
    cells[kCommentColumn].argb        = colors.syntax.comment;

    if (m_group.GetOptions().IsOn (PCodeOptions::Option::Heat) && facts.address.has_value())
    {
        auto  levels = snapshot.heatColumnsPascal.find (facts.bank);

        if (levels != snapshot.heatColumnsPascal.end() && levels->second != nullptr)
        {
            cells[kHeatColumn] = HeatStrip::GetCell (*levels->second, facts.address->GetAddress(), line.bytes.size(), m_look.GetHeatPalette(), true);
        }
    }

    if (at == m_markedLine && snapshot.isPaused && snapshot.pascalFrame == 0 && snapshot.pcodeValues != nullptr)
    {
        cells[kValuesColumn]      = DisassemblyCells::GetOperandAndResultCell (snapshot.pcodeValues->inputs, snapshot.pcodeValues->result, colors.result);
        cells[kValuesColumn].argb = colors.annotation;
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  PCodePane::MarkRow
//
//  The margin's breakpoint and arrow, and the row's color, each with its meaning in a
//  tip. While the arrow is dragged, it is on the row under the pointer.
//
////////////////////////////////////////////////////////////////////////////////

void PCodePane::MarkRow (const DebuggerViewSnapshot & snapshot, int at, int target, std::vector<DxuiListView::Cell> & cells) const
{
    const DebuggerViewSnapshot::BreakpointLine  * breakpoint = FindBreakpoint (snapshot, at);
    DxuiListView::Cell                          & gutter     = cells[kGutterColumn];
    int                                           arrow      = (m_dragOver >= 0) ? m_dragOver : m_markedLine;
    uint32_t                                      fill       = 0;
    std::wstring                                  tip;



    if (breakpoint != nullptr)
    {
        gutter.icon = m_look.GetBreakpointIcon (breakpoint->enabled);
        gutter.tip  = ColorLegend::GetText (breakpoint->enabled ? ColorLegend::Meaning::BreakpointEnabled : ColorLegend::Meaning::BreakpointDisabled);
    }
    else if (at == m_hoverLine && !IsDragging())
    {
        gutter.icon = m_look.GetHoverBreakpointIcon();
        gutter.tip  = ColorLegend::GetText (ColorLegend::Meaning::BreakpointHover);
    }

    if (at == arrow)
    {
        gutter.icon = m_look.GetPcIcon (gutter.icon);
        gutter.tip  = ColorLegend::JoinLines ({ ColorLegend::GetText (CanSetNext() ? ColorLegend::Meaning::PcMarker : ColorLegend::Meaning::PcRow), gutter.tip });
        fill        = m_look.GetTextColors().pcRow;
        tip         = ColorLegend::GetText (ColorLegend::Meaning::PcRow);
    }
    else if (at == target)
    {
        fill = m_look.GetTextColors().targetRow;
        tip  = ColorLegend::GetText (ColorLegend::Meaning::JumpTarget);
    }

    if (fill == 0)
    {
        return;
    }

    for (size_t column = 0; column < cells.size(); column++)
    {
        if (column == kHeatColumn)
        {
            continue;
        }

        cells[column].background = fill;
        cells[column].tip        = cells[column].tip.empty() ? tip : cells[column].tip;
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  PCodePane::GetPosition
//
////////////////////////////////////////////////////////////////////////////////

PascalPosition PCodePane::GetPosition (int line) const
{
    PascalPosition  position = m_position;



    position.offset = (int) m_lines[(size_t) line].offset;
    return position;
}





////////////////////////////////////////////////////////////////////////////////
//
//  PCodePane::FindBreakpoint
//
//  A breakpoint on a variable has the position of its procedure, which isn't
//  where it stops.
//
////////////////////////////////////////////////////////////////////////////////

const DebuggerViewSnapshot::BreakpointLine * PCodePane::FindBreakpoint (const DebuggerViewSnapshot & snapshot, int line) const
{
    PascalPosition  position;



    if (line < 0 || line >= (int) m_lines.size() || m_lines[(size_t) line].isCase)
    {
        return nullptr;
    }

    position = GetPosition (line);

    for (const DebuggerViewSnapshot::BreakpointLine & bp : snapshot.breakpoints)
    {
        PascalPosition  other;



        if (!bp.info.pascalSpec.has_value() || !bp.info.pascalSpec->hasPosition || bp.info.kind == BreakpointKind::PascalChange)
        {
            continue;
        }

        other             = bp.info.pascalSpec->position;
        other.segmentHash = other.segmentHash.empty() ? position.segmentHash : other.segmentHash;

        if (other == position)
        {
            return &bp;
        }
    }

    return nullptr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  PCodePane::ToggleBreakpoint
//
//  One step that the Breakpoints pane can undo.
//
////////////////////////////////////////////////////////////////////////////////

void PCodePane::ToggleBreakpoint (int row)
{
    const DebuggerViewSnapshot                  * snapshot = m_latest.Get();
    const DebuggerViewSnapshot::BreakpointLine  * found    = nullptr;
    int                                           line     = GetLineAt (row);
    DebuggerAction                                action;
    BreakpointDefinition                          definition;
    PascalBreakSpec                               spec;



    if (snapshot == nullptr || line < 0)
    {
        return;
    }

    found              = FindBreakpoint (*snapshot, line);
    spec.hasPosition   = true;
    spec.position      = GetPosition (line);
    definition.type    = BreakpointDefinition::Type::PascalPlace;
    definition.address = spec.Format();
    action             = (found != nullptr) ? BreakpointActions::GetClearBreakpoint (found->id, m_latest.GetMode())
                                            : BreakpointActions::GetDefineBreakpoint (definition, m_latest.GetMode());

    m_paneCommands.RunAction (BreakpointActions::GetBreakpointStep ({ BreakpointStep::Kind::Actions, { action }, {} }));
}





////////////////////////////////////////////////////////////////////////////////
//
//  PCodePane::AddMenuItems
//
////////////////////////////////////////////////////////////////////////////////

bool PCodePane::AddMenuItems (DxuiListView * list, int row, PaneMenuItems & items)
{
    const DebuggerViewSnapshot                  * snapshot = m_latest.Get();
    const DebuggerViewSnapshot::BreakpointLine  * found    = nullptr;
    std::optional<DebugAddress>                   address;
    std::optional<bool>                           enabled;
    int                                           id       = 0;
    int                                           line     = GetLineAt (row);



    if (list != m_list)
    {
        return false;
    }

    items.push_back ({ L"Copy", [this] { DxuiClipboard::SetText (m_paneRouting.GetOwnerHwnd(), m_list->GetSelectionText()); } });

    if (snapshot == nullptr || line < 0)
    {
        return true;
    }

    address = PascalSourcePlaces::FindAddress (*snapshot, GetPosition (line));

    if (PascalSourcePlaces::FindLine (*snapshot, GetPosition (line)).has_value())
    {
        items.push_back ({ L"Go to Pascal source", [this, row] { GoToSource (row); } });
    }

    if (address.has_value())
    {
        PaneMenuRows::AddBookmark (m_latest, m_paneCommands, address->GetAddress(), items, address->GetWord());
    }

    PascalLabelMenu::AddItem (items, m_paneDialogs, m_paneCommands, m_latest, PascalLabelChoices::FindProcedure (*snapshot, m_position));

    if (CanSetNext() && line != m_markedLine)
    {
        items.push_back ({ L"Set next statement", [this, line] { SetNext (line); } });
    }

    items.push_back ({ L"Show next statement", [this] { ShowNext(); } });

    found = FindBreakpoint (*snapshot, line);

    if (found != nullptr)
    {
        enabled = found->enabled;
        id      = found->id;
    }

    items.push_back (PaneMenu::MakeSeparator());
    PaneMenu::AddBreakpointRows (items, enabled,
                                 [this, row] { ToggleBreakpoint (row); },
                                 [this, id] (bool on)
                                 {
                                     m_paneCommands.RunAction (BreakpointActions::GetBreakpointStep ({ BreakpointStep::Kind::Actions,
                                                                                             { BreakpointActions::GetEnableBreakpoint (id, on, m_latest.GetMode()) }, {} }));
                                 },
                                 [this, row] { ToggleBreakpoint (row); });

    return true;
}





////////////////////////////////////////////////////////////////////////////////
//
//  PCodePane::GetFocusAddress
//
////////////////////////////////////////////////////////////////////////////////

std::optional<DebugAddress> PCodePane::GetFocusAddress (const IDxuiControl * focused) const
{
    int  line = GetLineAt (m_list->GetSelectedRow());



    if (focused != m_list || m_latest.Get() == nullptr || line < 0)
    {
        return std::nullopt;
    }

    return PascalSourcePlaces::FindAddress (*m_latest.Get(), GetPosition (line));
}





////////////////////////////////////////////////////////////////////////////////
//
//  PCodePane::OnMappedAction
//
////////////////////////////////////////////////////////////////////////////////

bool PCodePane::OnMappedAction (DebuggerKeySchemes::Action action, IDxuiControl * focused)
{
    if (focused == m_list && action == DebuggerKeySchemes::Action::SwitchPascalView)
    {
        GoToSource (m_list->GetSelectedRow());
        return true;
    }

    if (focused == m_list && action == DebuggerKeySchemes::Action::LabelPascal && m_latest.Get() != nullptr)
    {
        PascalLabelMenu::Run (m_paneDialogs, m_paneCommands, m_latest, PascalLabelChoices::FindProcedure (*m_latest.Get(), m_position));
        return true;
    }

    if (focused != m_list || action != DebuggerKeySchemes::Action::ToggleBreakpoint)
    {
        return false;
    }

    ToggleBreakpoint (m_list->GetSelectedRow());
    return true;
}





////////////////////////////////////////////////////////////////////////////////
//
//  PCodePane::GetGutterRowAt
//
////////////////////////////////////////////////////////////////////////////////

int PCodePane::GetGutterRowAt (POINT clientPx) const
{
    RECT  bounds = m_list->GetBounds();
    int   x      = clientPx.x - bounds.left;
    int   row    = -1;



    if (clientPx.x < bounds.left || clientPx.x >= bounds.right || clientPx.y < bounds.top || clientPx.y >= bounds.bottom ||
        x + m_list->GetLeftPx() >= m_list->GetPaneLeadPx() + m_list->GetColumnEffectiveWidthPx (kGutterColumn))
    {
        return -1;
    }

    row = m_list->HitTestRow (x, clientPx.y - bounds.top);

    return (row >= 0 && row < (int) m_rows.size() && m_rows[(size_t) row].codeLine >= 0 && !m_lines[(size_t) m_rows[(size_t) row].codeLine].isCase) ? row : -1;
}





////////////////////////////////////////////////////////////////////////////////
//
//  PCodePane::SetHoverRow
//
//  The row under the pointer in the margin has the gray breakpoint that a click
//  would set.
//
////////////////////////////////////////////////////////////////////////////////

void PCodePane::SetHoverRow (int row)
{
    int  line = (row >= 0) ? m_rows[(size_t) row].codeLine : -1;



    if (line == m_hoverLine)
    {
        return;
    }

    m_hoverLine = line;

    if (m_latest.Get() != nullptr)
    {
        ShowRows (*m_latest.Get());
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  PCodePane::CanSetNext
//
//  IPC is the address of the next instruction only between two instructions.
//
////////////////////////////////////////////////////////////////////////////////

bool PCodePane::CanSetNext() const
{
    const DebuggerViewSnapshot  * snapshot = m_latest.Get();



    return snapshot != nullptr && snapshot->isPaused && IsAtRunningProcedure (*snapshot) && snapshot->pascalView->isAtFetch;
}





////////////////////////////////////////////////////////////////////////////////
//
//  PCodePane::SetNext
//
////////////////////////////////////////////////////////////////////////////////

void PCodePane::SetNext (int line)
{
    const PascalView  * view  = nullptr;
    int                 moved = 0;



    if (!CanSetNext() || line < 0 || m_lines[(size_t) line].isCase)
    {
        return;
    }

    view  = m_latest.Get()->pascalView.get();
    moved = (int) m_lines[(size_t) line].offset - view->frames.front().position.offset;

    m_paneCommands.RunAction (SessionActions::GetPascalWrite ("SET IPC", (Word) (view->registers.Get (PascalRegister::Ipc) + moved), m_latest.GetMode()));
}





////////////////////////////////////////////////////////////////////////////////
//
//  PCodePane::RouteDragMouse
//
//  A press on the arrow is a click or the start of a drag, which is settled when the
//  button comes up: on another instruction it sets the next one, and where it was
//  pressed it sets or clears a breakpoint.
//
////////////////////////////////////////////////////////////////////////////////

bool PCodePane::RouteDragMouse (const DxuiMouseEvent & ev)
{
    int  row  = GetGutterOrTextRowAt (ev.positionDip);
    int  line = (row >= 0) ? m_rows[(size_t) row].codeLine : -1;
    int  from = m_dragFrom;



    if (!IsDragging() || m_latest.Get() == nullptr)
    {
        return false;
    }

    if (ev.kind == DxuiMouseEventKind::Up)
    {
        m_dragFrom = -1;
        m_dragOver = -1;
        ShowRows (*m_latest.Get());

        if (line == from)
        {
            ToggleBreakpoint (row);
        }
        else if (line >= 0)
        {
            SetNext (line);
        }
    }
    else if (ev.kind == DxuiMouseEventKind::Move && line >= 0 && line != m_dragOver)
    {
        m_dragOver = line;
        ShowRows (*m_latest.Get());
        m_paneLayout.Repaint();
    }

    return true;
}





////////////////////////////////////////////////////////////////////////////////
//
//  PCodePane::GetGutterOrTextRowAt
//
//  A drag can move off the margin, so its row is the one at the pointer's height.
//
////////////////////////////////////////////////////////////////////////////////

int PCodePane::GetGutterOrTextRowAt (POINT clientPx) const
{
    RECT  bounds = m_list->GetBounds();



    return DxuiDockSite::Contains (bounds, clientPx) ? GetGutterRowAt (POINT { bounds.left, clientPx.y }) : -1;
}





////////////////////////////////////////////////////////////////////////////////
//
//  PCodePane::RouteEarlyMouse
//
//  A press in the pane sets the step unit to p-code instructions, as a press in
//  a source document sets it to lines. One in the margin also sets or clears a
//  breakpoint.
//
////////////////////////////////////////////////////////////////////////////////

bool PCodePane::RouteEarlyMouse (const DxuiMouseEvent & ev)
{
    std::optional<DebuggerAction>  follow;
    bool                           isPress = ev.kind == DxuiMouseEventKind::Down && ev.button == DxuiMouseButton::Left;
    int                            row     = -1;



    if (m_list == nullptr || !m_paneRouting.IsRoutable (m_list) || !m_list->IsVisible())
    {
        return false;
    }

    if (RouteDragMouse (ev))
    {
        return true;
    }

    row = (ev.kind == DxuiMouseEventKind::Leave) ? -1 : GetGutterRowAt (ev.positionDip);

    if (!isPress)
    {
        SetHoverRow (row);
        return false;
    }

    if (DxuiDockSite::Contains (m_list->GetBounds(), ev.positionDip))
    {
        m_group.SetActive (m_view);
        follow = RunActions::GetSteppingToFollow (m_latest.Get(), StepUnit::PCode);
    }

    if (follow.has_value())
    {
        m_paneCommands.RunAction (*follow);
    }

    if (row >= 0 && m_rows[(size_t) row].codeLine == m_markedLine && CanSetNext())
    {
        m_dragFrom = m_markedLine;
    }
    else if (row >= 0)
    {
        ToggleBreakpoint (row);
    }

    return row >= 0;
}





////////////////////////////////////////////////////////////////////////////////
//
//  PCodePane::GetColorKey
//
////////////////////////////////////////////////////////////////////////////////

std::optional<PaneColorKeySpec> PCodePane::GetColorKey() const
{
    return PaneColorKeySpec { m_bar.GetSlot(), ColorLegend::Pane::PCode, nullptr };
}





////////////////////////////////////////////////////////////////////////////////
//
//  PCodePane::TryGetTip
//
//  Over an arrow, whether its jump is taken. Over source text, the variable there.
//  Over an instruction, its variable or where it jumps to. Any other part of the
//  list has the tips of its cells.
//
////////////////////////////////////////////////////////////////////////////////

bool PCodePane::TryGetTip (POINT clientPx, DxuiTip & tip) const
{
    RECT          bounds = m_list->GetBounds();
    POINT         local  = { clientPx.x - bounds.left, clientPx.y - bounds.top };
    size_t        column = 0;
    int           row    = -1;
    int           ch     = 0;
    std::wstring  text;



    if (m_group.GetArrows().TryGetTip (clientPx, tip))
    {
        return true;
    }

    if (m_list->TryHitTestCellChar (local, row, column, ch) && row < (int) m_rows.size())
    {
        text = GetTipText (row, column, ch);
    }

    if (text.empty())
    {
        return false;
    }

    tip             = DxuiTip();
    tip.anchor      = RECT { clientPx.x, clientPx.y, clientPx.x + 1, clientPx.y + 1 };
    tip.text        = std::move (text);
    tip.isMonospace = true;
    tip.placement   = DxuiTip::Placement::AtPointer;
    return true;
}





////////////////////////////////////////////////////////////////////////////////
//
//  PCodePane::GetTipText
//
//  The comment is in the tip only while its column is hidden.
//
////////////////////////////////////////////////////////////////////////////////

std::wstring PCodePane::GetTipText (int row, size_t column, int ch) const
{
    const DebuggerViewSnapshot  * snapshot = m_latest.Get();
    int                           line     = DisassemblyOptions::GetLineAtOrBelow (m_rows, row);
    bool                          isSource = m_rows[(size_t) row].codeLine < 0;
    bool                          hasTips  = snapshot != nullptr && snapshot->pascalTips != nullptr;
    std::wstring                  found;
    std::string                   variable;



    if (line < 0 || (column != kPCodeColumn && (isSource || (column != kOperandColumn && column != kCommentColumn))))
    {
        return {};
    }

    const LineFacts  & facts = m_facts[(size_t) line];

    if (hasTips && facts.fileId >= 0 && (isSource || !facts.variable.empty()))
    {
        variable = isSource ? TextEncoding::WideToNarrow (facts.sourceText) : facts.variable;
        found    = TextEncoding::NarrowToWide (snapshot->pascalTips->Get (facts.fileId - DebuggerViewSnapshot::SourceState::kFirstPascalFileId, facts.sourceLine, variable,
                                                                          isSource ? (size_t) ch : 0));
    }

    if (!isSource && m_lines[(size_t) line].target.has_value())
    {
        found = GetTargetText ((int) *m_lines[(size_t) line].target);
    }

    return (isSource || m_group.GetOptions().IsOn (PCodeOptions::Option::Comments)) ? found : ColorLegend::JoinLines ({ facts.comment, found });
}





////////////////////////////////////////////////////////////////////////////////
//
//  PCodePane::GetTargetText
//
//  `Offset 42`, and the source line there when it has one.
//
////////////////////////////////////////////////////////////////////////////////

std::wstring PCodePane::GetTargetText (int offset) const
{
    int           line = FindLine (offset);
    std::wstring  text = std::format (L"Offset {}", offset);



    if (line >= 0 && m_facts[(size_t) line].fileId >= 0)
    {
        text += std::format (L"\nLine {}: {}", m_facts[(size_t) line].sourceLine, m_facts[(size_t) line].sourceText);
    }

    return text;
}
