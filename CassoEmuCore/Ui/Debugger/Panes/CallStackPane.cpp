#include "Pch.h"

#include "Ui/Debugger/Panes/CallStackPane.h"
#include "Ui/Debugger/SessionActions.h"
#include "Ui/Debugger/ColorLegend.h"
#include "Ui/Debugger/DensePaneList.h"

#include "Debugger/CallStack.h"
#include "Core/TextEncoding.h"





////////////////////////////////////////////////////////////////////////////////
//
//  CallStackPane::CallStackPane
//
////////////////////////////////////////////////////////////////////////////////

CallStackPane::CallStackPane (DxuiListView * list, DxuiButton * modeButton, RunFn run, ShowCodeFn showCode, ShowFn showBasicLine) :
    m_list          (list),
    m_modeButton    (modeButton),
    m_run           (std::move (run)),
    m_showCode      (std::move (showCode)),
    m_showBasicLine (std::move (showBasicLine))
{
}





////////////////////////////////////////////////////////////////////////////////
//
//  CallStackPane::Configure
//
////////////////////////////////////////////////////////////////////////////////

void CallStackPane::Configure()
{
    m_list->SetColumns ({ { L"Call site", 0, false, DxuiTextHAlign::Left },
                          { L"Routine",   0, false, DxuiTextHAlign::Left },
                          { L"Origin",    0, false, DxuiTextHAlign::Left } });

    m_list->SetActivateOnDoubleClick (true);

    m_list->SetOnActivateRow ([this] (int row) { ActivateRow (row); });

    m_modeButton->SetLabel   (GetModeLabel (m_mechanism));
    m_modeButton->SetOnClick ([this]
    {
        std::string  mechanism = GetNextMechanism (m_mechanism);

        m_run ([mechanism] (CommandMode mode) { return SessionActions::GetCallStackMode (mechanism, mode); });
    });
}





////////////////////////////////////////////////////////////////////////////////
//
//  CallStackPane::SetCFrameActions
//
////////////////////////////////////////////////////////////////////////////////

void CallStackPane::SetCFrameActions (SelectFrameFn selectFrame, ShowSourceFn showSource)
{
    m_selectCFrame = std::move (selectFrame);
    m_showSource   = std::move (showSource);
}





////////////////////////////////////////////////////////////////////////////////
//
//  CallStackPane::ActivateRow
//
//  A C frame in code with no line shows its address in the disassembly.
//
////////////////////////////////////////////////////////////////////////////////

void CallStackPane::ActivateRow (int row)
{
    const Row  * chosen = nullptr;



    if (row < 0 || row >= (int) m_rows.size())
    {
        return;
    }

    chosen = &m_rows[(size_t) row];

    if (chosen->cFrame.has_value())
    {
        if (m_selectCFrame)
        {
            m_selectCFrame (*chosen->cFrame);
        }

        if (chosen->sourceFile >= 0 && m_showSource)
        {
            m_showSource (chosen->sourceFile, chosen->sourceLine);
            return;
        }
    }

    if (chosen->pascalFrame.has_value())
    {
        if (m_selectPascalFrame)
        {
            m_selectPascalFrame (*chosen->pascalFrame);
        }

        return;
    }

    if (chosen->basicLine.has_value())
    {
        m_showBasicLine (*chosen->basicLine);
    }
    else
    {
        m_showCode (DebugAddress::MakeInSpace (chosen->space, chosen->address), chosen->processor);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  CallStackPane::Apply
//
//  The columns fit the frames shown whenever they change, as the machine
//  pauses or steps. The C, Pascal, and BASIC frames come before the machine's.
//
////////////////////////////////////////////////////////////////////////////////

void CallStackPane::Apply (
    const CallStackData             & data,
    const std::vector<BasicFrame>   & basicFrames,
    const std::vector<CFrame>       & cFrames,
    bool                              isPaused,
    const std::vector<PascalFrameView> & pascalFrames)
{
    std::vector<std::vector<DxuiListView::Cell>>  cells;
    std::vector<Row>                              rows       = GetCRows (cFrames);
    std::vector<Row>                              basic      = GetBasicRows (basicFrames);
    std::vector<Row>                              machine    = GetRows (data);
    std::vector<Row>                              procedures = GetPascalRows (pascalFrames);
    bool                                          changed    = false;



    rows.insert (rows.end(), procedures.begin(), procedures.end());
    rows.insert (rows.end(), basic.begin(), basic.end());
    rows.insert (rows.end(), machine.begin(), machine.end());
    changed = !IsSameText (rows, m_rows);



    m_rows = std::move (rows);

    for (const Row & row : m_rows)
    {
        cells.push_back (GetCells (row, m_colors));
    }

    m_list->SetRows (std::move (cells));

    //  New frames size the columns to themselves again, narrower as well as
    //  wider, rather than staying at the widest text the pane has ever had or
    //  a width the user dragged.
    if (changed)
    {
        for (size_t column = 0; column < m_list->GetColumnCount(); column++)
        {
            m_list->SetColumnOverrideWidthPx (column, -1);
        }

        m_list->ResetAutoFit();
    }

    DensePaneList::FitColumnsWhilePaused (m_list, isPaused, m_fittedText);

    if (data.mechanism != m_mechanism)
    {
        m_mechanism = data.mechanism;
        m_modeButton->SetLabel (GetModeLabel (m_mechanism));
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  CallStackPane::GetCells
//
//  The call site in the address color and the routine as an instruction is
//  colored: its kind, its target and its symbol. A dimmed row and a break
//  are left plain, so the dimming still reads as dimming.
//
//  A note is one muted cell spanning the row, which the columns are not
//  fitted to: a sentence that long would otherwise set the width of the
//  routine column and push the one after it off to the right.
//
////////////////////////////////////////////////////////////////////////////////

std::vector<DxuiListView::Cell> CallStackPane::GetCells (const Row & row, const DebuggerTextColors::Set & colors)
{
    std::vector<DxuiListView::Cell>  cells = { { row.site, row.isDim }, { row.routine, row.isDim }, { row.foundBy, row.isDim } };



    if (row.isNote)
    {
        cells.assign (1, DxuiListView::Cell { row.routine, true });
        cells[0].spansRow = true;
        return cells;
    }

    //  A dimmed frame is unverified, its call is no longer in memory, or it
    //  is the last return, which has left the stack; the tip over it is which,
    //  and for an unverified frame or one no longer in memory, why.
    for (DxuiListView::Cell & cell : cells)
    {
        cell.tip = !row.isDim   ? L""
                 : row.isReturn ? ColorLegend::GetText (ColorLegend::Meaning::LastReturn)
                 :                row.tip;
    }

    //  A break says what broke the chain across the rest of its row, which
    //  sets no column's width: power-on's long note would otherwise widen
    //  the routine column for every frame.
    if (row.isBreak)
    {
        cells[1].spansRow = true;
        cells.pop_back();
    }

    if (row.isDim || row.isBreak || row.basicLine.has_value() || row.pascalFrame.has_value() || colors.syntax.address == 0)
    {
        return cells;
    }

    cells[0].colorRanges.emplace_back (0, (int) row.site.size(), colors.operandAddress);
    cells[1].colorRanges = DebuggerTextColors::GetInstructionRanges (row.routine, colors);

    return cells;
}





////////////////////////////////////////////////////////////////////////////////
//
//  CallStackPane::GetBasicRows
//
//  A GOSUB or a FOR loop with its limit and step, on the line it was made
//  on, as the stack has them, newest first.
//
////////////////////////////////////////////////////////////////////////////////

std::vector<CallStackPane::Row> CallStackPane::GetBasicRows (const std::vector<BasicFrame> & frames)
{
    std::vector<Row>  rows;



    for (const BasicFrame & frame : frames)
    {
        Row  row;



        row.site      = std::format (L"Line {}", frame.line);
        row.routine   = (frame.kind == BasicFrameKind::Gosub)
                      ? std::wstring (L"GOSUB")
                      : TextEncoding::NarrowToWide (std::format ("FOR {} TO {} STEP {}", frame.variable, frame.limit, frame.step));
        row.foundBy   = L"BASIC stack";
        row.basicLine = frame.line;
        rows.push_back (row);
    }

    return rows;
}





////////////////////////////////////////////////////////////////////////////////
//
//  CallStackPane::GetCRows
//
//  A C frame's file and line, its function, and whether the compiler inlined
//  it. A frame in code with no C function has its address and no function.
//
////////////////////////////////////////////////////////////////////////////////

std::vector<CallStackPane::Row> CallStackPane::GetCRows (const std::vector<CFrame> & frames)
{
    std::vector<Row>  rows;



    for (size_t i = 0; i < frames.size(); i++)
    {
        const CFrame  & frame = frames[i];
        Row             row;



        row.site       = (frame.file >= 0)
                       ? std::format (L"{}, line {}", std::filesystem::path (TextEncoding::Utf8ToWide (frame.path)).filename().wstring(), frame.line)
                       : std::format (L"${:04X}", frame.pc);
        row.routine    = frame.name.empty() ? std::wstring (L"no C function") : TextEncoding::Utf8ToWide (frame.name);
        row.foundBy    = frame.isInlined ? L"C, inlined" : L"C";
        row.address    = (Word) frame.pc;
        row.cFrame     = i;
        row.sourceFile = frame.file;
        row.sourceLine = (int) frame.line;
        rows.push_back (row);
    }

    return rows;
}





////////////////////////////////////////////////////////////////////////////////
//
//  CallStackPane::GetPascalRows
//
//  The line a procedure is at when a listing has it, and otherwise its segment,
//  its number, and the offset of the instruction, as a listing has them.
//
////////////////////////////////////////////////////////////////////////////////

std::vector<CallStackPane::Row> CallStackPane::GetPascalRows (const std::vector<PascalFrameView> & frames)
{
    std::vector<Row>  rows;



    for (size_t i = 0; i < frames.size(); i++)
    {
        const PascalFrameView  & frame = frames[i];
        Row                      row;



        row.site        = (frame.line > 0) ? TextEncoding::NarrowToWide (std::format ("{}, line {}", frame.file, frame.line))
                                           : TextEncoding::NarrowToWide (PascalBreakSpec::FormatPosition (frame.position));
        row.routine     = TextEncoding::NarrowToWide (std::format ("{} in {}", frame.procedureName, frame.segmentName));
        row.foundBy     = L"Pascal";
        row.space       = PascalAddress::GetDebugAddress (frame.frame.ipc);
        row.address     = row.space.GetAddress();
        row.pascalFrame = i;
        rows.push_back (row);
    }

    return rows;
}





////////////////////////////////////////////////////////////////////////////////
//
//  CallStackPane::IsSameText
//
////////////////////////////////////////////////////////////////////////////////

bool CallStackPane::IsSameText (const std::vector<Row> & a, const std::vector<Row> & b)
{
    return std::equal (a.begin(), a.end(), b.begin(), b.end(), [] (const Row & x, const Row & y)
    {
        return x.site == y.site && x.routine == y.routine && x.foundBy == y.foundBy;
    });
}





////////////////////////////////////////////////////////////////////////////////
//
//  CallStackPane::GetFrameRow
//
//  Where the other processor passed control to the pane's, the call site has
//  the other one's word before it.
//
////////////////////////////////////////////////////////////////////////////////

CallStackPane::Row CallStackPane::GetFrameRow (const CallStackFrame & frame, DebugProcessor processor)
{
    Row           made;
    bool          isOther = frame.processor != processor;
    std::wstring  other   = isOther ? TextEncoding::NarrowToWide (DebugProcessorText::GetWord (frame.processor)) + L" " : std::wstring();
    std::wstring  site    = TextEncoding::NarrowToWide (DebugAddress::MakeInSpace (frame.siteSpace, frame.callSite).FormatListed());
    std::wstring  target  = TextEncoding::NarrowToWide (DebugAddress::MakeInSpace (frame.targetSpace, frame.target).FormatListed());



    made.site           = other + site;
    made.routine        = TextEncoding::NarrowToWide (CallStack::GetKindName (frame)) + L" " + target;
    made.foundBy        = (frame.provenance == CallProvenance::Recorded) ? L"found during execution" : L"found by stack walk";
    made.isDim          = !frame.isVerified || frame.site != CallSiteState::Present;
    made.address        = frame.callSite;
    made.space          = frame.siteSpace;
    made.processor      = frame.processor;
    made.returnMemory   = frame.returnMemory;
    made.routineSymbol  = frame.symbol;

    if (frame.processor == DebugProcessor::M6502 && frame.kind != CallFrameKind::Switch)
    {
        made.routineAddress = frame.target;
    }

    if (!frame.siteSymbol.empty())
    {
        made.site += L" " + TextEncoding::NarrowToWide (frame.siteSymbol);
    }

    if (!frame.symbol.empty())
    {
        made.routine += L" " + TextEncoding::NarrowToWide (frame.symbol);
    }

    if (!frame.isVerified)
    {
        made.foundBy += L", unverified";
    }

    if (frame.site == CallSiteState::SwitchedOut)
    {
        made.foundBy += L", switched out";
        made.tip      = L"The memory that made this call is switched out, as $C800 firmware is when another card's ROM is selected. "
                        L"The disassembly at the call site shows the bytes mapped there now. The frame returns here only if that "
                        L"memory is switched back in first.";
    }
    else if (frame.site == CallSiteState::Overwritten)
    {
        made.foundBy += L", call written over";
        made.tip      = std::format (L"The {} to ${:04X} at the call site has been written over since the call, so the frame is "
                                     L"probably stale. Its return address is on the stack.", TextEncoding::NarrowToWide (CallStack::GetKindName (frame)), frame.target);
    }

    return made;
}





////////////////////////////////////////////////////////////////////////////////
//
//  CallStackPane::GetRows
//
//  A break is a separator row: the instruction's address in the first column
//  and what broke the chain in the second. Where recording began or began
//  again, and where the history a rebuilt record replayed starts, is a note
//  across the row instead; while the record is being rebuilt, the note shows
//  that. An unverified frame is dimmed, as is a frame whose call is no longer
//  in memory, and the note on the last return, which is about a frame no
//  longer on the stack. A call site has its nearest symbol, as main_loop+6.
//
////////////////////////////////////////////////////////////////////////////////

std::vector<CallStackPane::Row> CallStackPane::GetRows (const CallStackData & data)
{
    std::vector<Row>                 rows;
    Row                              row;
    std::optional<CallStackBreak>    above;
    bool                             isMidRun = false;



    for (const CallStackRow & each : data.rows)
    {
        if (each.chainBreak.has_value())
        {
            //  The instruction's address goes in the call-site column, as a
            //  frame's does; the second column says what it did.
            row         = Row();
            row.site    = std::format (L"${:04X}", each.chainBreak->pc);
            row.routine = TextEncoding::NarrowToWide (CallStack::DescribeBreak (*each.chainBreak));

            //  It stands alone on its row, so it starts with a capital.
            row.routine[0] = (wchar_t) towupper (row.routine[0]);
            row.isBreak = true;
            row.address = each.chainBreak->pc;
            row.processor = each.chainBreak->processor;

            //  A record that began mid-run, where the debugger attached or a
            //  move through history landed, is the one a rebuild replaces.
            isMidRun = each.chainBreak->kind == CallBreakKind::TrackingBegan || each.chainBreak->kind == CallBreakKind::HistoryBegan;

            if (isMidRun && data.rebuildProgress.has_value())
            {
                row.site.clear();
                row.routine = GetRebuildingNote (*data.rebuildProgress);
                row.isNote  = true;
            }
            else if (each.chainBreak->kind == CallBreakKind::TrackingBegan)
            {
                row.site.clear();
                row.routine = GetUnrecordedNote (each.chainBreak->pc);
                row.isNote  = true;
            }
            else if (each.chainBreak->kind == CallBreakKind::HistoryBegan)
            {
                row.site.clear();
                row.routine = GetHistoryStartNote (each.chainBreak->pc);
                row.isNote  = true;
            }
            else if (each.chainBreak->kind == CallBreakKind::TrackingRestarted)
            {
                row.site.clear();
                row.routine = GetUnavailableNote (each.chainBreak->pc);
                row.isNote  = true;
            }

            rows.push_back (row);
            above = *each.chainBreak;
        }
        else if (each.frame.has_value())
        {
            row     = GetFrameRow (*each.frame, data.processor);
            row.tip = each.frame->isVerified ? row.tip
                    : row.tip.empty()        ? GetUnverifiedTip (above)
                    :                          GetUnverifiedTip (above) + L"\n\n" + row.tip;
            rows.push_back (row);
        }
    }

    if (data.lastReturn.has_value())
    {
        row          = GetFrameRow (*data.lastReturn, data.processor);
        row.foundBy  = TextEncoding::NarrowToWide (data.lastReturn->note);
        row.isDim    = true;
        row.isReturn = true;
        rows.push_back (row);
    }

    return rows;
}





////////////////////////////////////////////////////////////////////////////////
//
//  CallStackPane::GetUnrecordedNote
//
//  The pane's own sentence for where recording began, shorter than the
//  CALLS reply's and in sentence case, since it stands alone on its row.
//
////////////////////////////////////////////////////////////////////////////////

std::wstring CallStackPane::GetUnrecordedNote (Word pc)
{
    return std::format (L"Earlier calls weren't recorded (debugger opened at ${:04X})", pc);
}





////////////////////////////////////////////////////////////////////////////////
//
//  CallStackPane::GetRebuildingNote
//
//  In place of the note above while the calls made before recording began
//  are being rebuilt from history, with how much of it has been replayed.
//
////////////////////////////////////////////////////////////////////////////////

std::wstring CallStackPane::GetRebuildingNote (float progress)
{
    constexpr float  kPercent = 100.0f;
    int              percent  = (int) (std::clamp (progress, 0.0f, 1.0f) * kPercent);



    return std::format (L"Rebuilding earlier calls from history ({}%)", percent);
}





////////////////////////////////////////////////////////////////////////////////
//
//  CallStackPane::GetHistoryStartNote
//
//  A record rebuilt from history begins where history does, which is after
//  power-on once the oldest history has been let go, or after a stretch it
//  could not replay: the calls made before that point are not in it. The
//  same sentence as the CALLS reply's.
//
////////////////////////////////////////////////////////////////////////////////

std::wstring CallStackPane::GetHistoryStartNote (Word pc)
{
    return std::format (L"Calls before history starts at ${:04X} are not available.", pc);
}





////////////////////////////////////////////////////////////////////////////////
//
//  CallStackPane::GetUnavailableNote
//
//  A record begun again after a move through history that no rebuild from
//  history replaced -- history was turned off, could not reach there, or
//  the rebuild failed -- holds no call made before it. The same sentence as
//  the CALLS reply's.
//
////////////////////////////////////////////////////////////////////////////////

std::wstring CallStackPane::GetUnavailableNote (Word pc)
{
    return std::format (L"Calls before ${:04X} are not available.", pc);
}





////////////////////////////////////////////////////////////////////////////////
//
//  CallStackPane::GetUnverifiedTip
//
//  A frame below a break is one the program may already have left: its
//  return address is still on the stack, but after the break the recorder
//  cannot tell whether anything will ever return through it. The tip says
//  so, and what the break nearest above the frame did to cast that doubt.
//
////////////////////////////////////////////////////////////////////////////////

std::wstring CallStackPane::GetUnverifiedTip (const std::optional<CallStackBreak> & above)
{
    static constexpr const wchar_t * kpszLead = L"Unverified: this call may already be over. Its return address is still on the stack, "
                                                L"but the program may never return through it.";
    std::string                      text;
    std::wstring                     why;



    if (!above.has_value())
    {
        return kpszLead;
    }

    switch (above->kind)
    {
    case CallBreakKind::Txs:
        text = CallStack::DescribeBreak (*above);
        why  = std::format (L"The {} above set the stack pointer directly, so the stack may not be where these calls left it.", TextEncoding::NarrowToWide (text));
        break;

    case CallBreakKind::PulledReturn:
        why = std::format (L"The pull at ${:04X} above took a return address off the stack, so the routine it belonged to will not return to its caller.", above->pc);
        break;

    case CallBreakKind::EndedByJump:
        why = std::format (L"The jump at ${:04X} above ended a call without a return, so the calls below it may have been abandoned the same way.", above->pc);
        break;

    case CallBreakKind::ReturnMismatch:
        why = std::format (L"The return at ${:04X} above went somewhere its call did not push, so the stack no longer lines up with the calls below.", above->pc);
        break;

    case CallBreakKind::StackWrap:
        why = std::format (L"The stack pointer wrapped at ${:04X} above, which can overwrite the return addresses below.", above->pc);
        break;

    case CallBreakKind::Reset:
        why = std::format (L"A reset at ${:04X} above restarted the program without unwinding the calls below.", above->pc);
        break;

    default:
        why = L"These calls were found by stack walk rather than during execution, so they are read from the stack's contents.";
        break;
    }

    return std::format (L"{}\n{}", kpszLead, why);
}





////////////////////////////////////////////////////////////////////////////////
//
//  CallStackPane::GetNextModeLine
//
////////////////////////////////////////////////////////////////////////////////

std::string CallStackPane::GetNextModeLine (CallStackMechanism current)
{
    return "CALLS MODE " + GetNextMechanism (current);
}





////////////////////////////////////////////////////////////////////////////////
//
//  CallStackPane::GetNextMechanism
//
//  Hybrid, recorded, walk, and round again.
//
////////////////////////////////////////////////////////////////////////////////

std::string CallStackPane::GetNextMechanism (CallStackMechanism current)
{
    switch (current)
    {
    case CallStackMechanism::Hybrid:   return "RECORDED";
    case CallStackMechanism::Recorded: return "WALK";
    default:                           return "HYBRID";
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  CallStackPane::GetModeLabel
//
////////////////////////////////////////////////////////////////////////////////

std::wstring CallStackPane::GetModeLabel (CallStackMechanism mechanism)
{
    switch (mechanism)
    {
    case CallStackMechanism::Recorded: return L"Recorded";
    case CallStackMechanism::Walk:     return L"Stack walk";
    default:                           return L"Hybrid";
    }
}
