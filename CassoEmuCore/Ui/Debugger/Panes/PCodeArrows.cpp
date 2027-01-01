#include "Pch.h"

#include "Ui/Debugger/Panes/PCodeArrows.h"

#include "Debugger/Pascal/PascalView.h"
#include "Ui/Debugger/ColorLegend.h"
#include "Ui/Debugger/DebuggerLayout.h"
#include "Ui/Debugger/DebuggerPaneLook.h"
#include "Ui/Debugger/DisassemblyCells.h"
#include "Ui/Debugger/LatestSnapshot.h"
#include "Ui/Debugger/Panes/PCodeGroup.h"
#include "Ui/Debugger/Panes/PCodePane.h"





//  The 6502 mnemonic that the tips of ColorLegend have the word "jump" for.
static constexpr const char *  s_kpszJump = "JMP";





////////////////////////////////////////////////////////////////////////////////
//
//  PCodeArrows::PCodeArrows
//
////////////////////////////////////////////////////////////////////////////////

PCodeArrows::PCodeArrows (const DebuggerPaneParts & parts, PCodeGroup & group) :
    m_paneRouting (parts.routing),
    m_latest      (parts.latest),
    m_look        (parts.look),
    m_group       (group)
{
}





////////////////////////////////////////////////////////////////////////////////
//
//  PCodeArrows::HasArrow
//
////////////////////////////////////////////////////////////////////////////////

bool PCodeArrows::HasArrow() const
{
    const DebuggerViewSnapshot  * snapshot = m_latest.Get();



    return snapshot != nullptr && snapshot->isPaused && snapshot->pascalFrame == 0 && snapshot->pascalView != nullptr && !snapshot->pascalView->frames.empty() &&
           snapshot->pcodeValues != nullptr && (snapshot->pcodeValues->target.has_value() || snapshot->pcodeValues->jumpedFrom.has_value());
}





////////////////////////////////////////////////////////////////////////////////
//
//  PCodeArrows::GetArrow
//
//  Where both are drawn, they are set apart at the next instruction's row.
//
////////////////////////////////////////////////////////////////////////////////

bool PCodeArrows::GetArrow (int view, bool isJumpedFrom, BranchArrow::Input & input, int & goesTo, bool & isTaken) const
{
    BranchArrow::Input  other;
    int                 otherGoesTo  = 0;
    bool                isOtherTaken = true;



    if (!GetOneArrow (view, isJumpedFrom, input, goesTo, isTaken))
    {
        return false;
    }

    if (GetOneArrow (view, !isJumpedFrom, other, otherGoesTo, isOtherTaken))
    {
        DisassemblyCells::SeparateArrows (isJumpedFrom ? input : other, isJumpedFrom ? other : input);
    }

    return true;
}





////////////////////////////////////////////////////////////////////////////////
//
//  PCodeArrows::GetOneArrow
//
////////////////////////////////////////////////////////////////////////////////

bool PCodeArrows::GetOneArrow (int view, bool isJumpedFrom, BranchArrow::Input & input, int & goesTo, bool & isTaken) const
{
    const DebuggerViewSnapshot  * snapshot = m_latest.Get();
    const PCodePane             & pane     = m_group.GetView (view);
    const DxuiListView          * list     = pane.GetList();
    std::optional<int>            other;
    int                           here     = 0;
    int                           from     = -1;
    int                           to       = -1;



    if (!HasArrow() || list == nullptr || !list->IsVisible() || !m_paneRouting.IsRoutable (list) || !pane.IsAtRunningProcedure (*snapshot))
    {
        return false;
    }

    other = isJumpedFrom ? snapshot->pcodeValues->jumpedFrom : snapshot->pcodeValues->target;

    if (!other.has_value())
    {
        return false;
    }

    here    = snapshot->pascalView->frames.front().position.offset;
    goesTo  = *other;
    isTaken = isJumpedFrom || snapshot->pcodeValues->isTaken;
    from    = pane.FindRow (isJumpedFrom ? *other : here);
    to      = pane.FindRow (isJumpedFrom ? here : *other);

    return from >= 0 && to >= 0 && DisassemblyCells::TryGetRowArrow (*list, PCodePane::kPCodeColumn, from, to, to > from, input);
}





////////////////////////////////////////////////////////////////////////////////
//
//  PCodeArrows::Paint
//
////////////////////////////////////////////////////////////////////////////////

void PCodeArrows::Paint (IDxuiPainter & painter) const
{
    const DxuiTheme  * theme    = m_look.GetTheme();
    uint32_t           notTaken = (theme != nullptr) ? DisassemblyCells::GetNotTakenArgb (*theme) : 0xFF606060;
    int                goesTo   = 0;
    bool               isTaken  = true;



    for (int view = 0; view < DebuggerLayout::kMaxPCodeViews; view++)
    {
        for (bool isJumpedFrom : { true, false })
        {
            BranchArrow::Input  input;

            if (GetArrow (view, isJumpedFrom, input, goesTo, isTaken))
            {
                DisassemblyCells::PaintBranchArrow (painter, input, isTaken, m_look.GetPcMarkerArgb(), notTaken, isJumpedFrom);
            }
        }
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  PCodeArrows::Click
//
//  The view scrolls to the instruction at the arrow's other end, and the next click
//  on either arrow scrolls back to the next instruction.
//
////////////////////////////////////////////////////////////////////////////////

bool PCodeArrows::Click (POINT pointPx)
{
    int   goesTo  = 0;
    bool  isTaken = true;



    for (bool isJumpedFrom : { true, false })
    {
        for (int view = 0; view < DebuggerLayout::kMaxPCodeViews; view++)
        {
            BranchArrow::Input  input;

            if (!GetArrow (view, isJumpedFrom, input, goesTo, isTaken) || !BranchArrow::HitTest (input, (float) pointPx.x, (float) pointPx.y))
            {
                continue;
            }

            m_group.SetActive (view);
            m_group.GetView (view).SelectRow (m_isAtTarget ? m_group.GetView (view).GetMarkedRow() : m_group.GetView (view).FindRow (goesTo));
            m_isAtTarget = !m_isAtTarget;
            return true;
        }
    }

    return false;
}





////////////////////////////////////////////////////////////////////////////////
//
//  PCodeArrows::TryGetTip
//
//  The arrow of the next instruction is drawn over the dotted one, so it is found
//  first.
//
////////////////////////////////////////////////////////////////////////////////

bool PCodeArrows::TryGetTip (POINT clientPx, DxuiTip & tip) const
{
    int   goesTo  = 0;
    bool  isTaken = true;



    for (bool isJumpedFrom : { false, true })
    {
        for (int view = 0; view < DebuggerLayout::kMaxPCodeViews; view++)
        {
            BranchArrow::Input  input;

            if (!GetArrow (view, isJumpedFrom, input, goesTo, isTaken) || !BranchArrow::HitTest (input, (float) clientPx.x, (float) clientPx.y))
            {
                continue;
            }

            tip        = DxuiTip();
            tip.anchor = RECT { clientPx.x, clientPx.y, clientPx.x + 1, clientPx.y + 1 };
            tip.text   = isJumpedFrom ? ColorLegend::GetTakenBranchTip (s_kpszJump) : ColorLegend::GetBranchTip (s_kpszJump, isTaken);
            return true;
        }
    }

    return false;
}





////////////////////////////////////////////////////////////////////////////////
//
//  PCodeArrows::IsOverArrowsOrGutter
//
////////////////////////////////////////////////////////////////////////////////

bool PCodeArrows::IsOverArrowsOrGutter (POINT clientPx) const
{
    const float  kLanesDip = BranchArrow::Input().marginPx + BranchArrow::Input().stubPx + DisassemblyCells::kArrowLaneDip;



    for (int view = 0; view < DebuggerLayout::kMaxPCodeViews; view++)
    {
        const PCodePane     & pane   = m_group.GetView (view);
        const DxuiListView  * list   = pane.GetList();
        RECT                  bounds = {};
        RECT                  cell   = {};
        int                   row    = -1;
        int                   x      = 0;
        float                 scale  = 1.0f;

        if (list == nullptr || !list->IsVisible() || !m_paneRouting.IsRoutable (list) || !DxuiDockSite::Contains (list->GetBounds(), clientPx))
        {
            continue;
        }

        if (pane.GetGutterRowAt (clientPx) >= 0)
        {
            return true;
        }

        bounds = list->GetBounds();
        x      = clientPx.x - bounds.left;
        row    = list->HitTestRow (x, clientPx.y - bounds.top);

        if (row < 0 || !list->GetCellTextRectPx (row, PCodePane::kPCodeColumn, cell))
        {
            return false;
        }

        scale = (float) (cell.bottom - cell.top) / (float) (std::max) (1, list->GetRowHeightDip());
        return (float) x >= (float) cell.left - kLanesDip * scale && x < cell.left;
    }

    return false;
}
