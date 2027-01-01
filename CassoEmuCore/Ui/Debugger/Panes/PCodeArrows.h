#pragma once

#include "Ui/Debugger/BranchArrow.h"
#include "Ui/Debugger/Panes/DebuggerPaneParts.h"

class IDxuiPainter;
class PCodeGroup;





////////////////////////////////////////////////////////////////////////////////
//
//  PCodeArrows
//
//  The arrow of the next p-code instruction's jump, and the dotted arrow of the jump
//  that the last step took, over the P-code views: where each is drawn, its
//  painting, a click on it to go where it points and back, and its tip.
//
////////////////////////////////////////////////////////////////////////////////

class PCodeArrows
{
public:
    PCodeArrows (const DebuggerPaneParts & parts, PCodeGroup & group);

    //  An arrow in a view, and the offset of the instruction at its other end.
    bool  GetArrow (int view, bool isJumpedFrom, BranchArrow::Input & input, int & goesTo, bool & isTaken) const;

    void  Paint     (IDxuiPainter & painter) const;
    bool  Click     (POINT pointPx);
    bool  TryGetTip (POINT clientPx, DxuiTip & tip) const;

    //  Whether the snapshot has an arrow to draw.
    bool  HasArrow () const;

    //  Whether a point is on a view's margin or the lanes its arrows are in, left
    //  of the instructions, where the pointer is an arrow and not the I-beam.
    bool  IsOverArrowsOrGutter (POINT clientPx) const;

private:
    bool  GetOneArrow (int view, bool isJumpedFrom, BranchArrow::Input & input, int & goesTo, bool & isTaken) const;

    IPaneRouting            & m_paneRouting;
    const LatestSnapshot    & m_latest;
    const DebuggerPaneLook  & m_look;
    PCodeGroup              & m_group;
    bool                      m_isAtTarget = false;
};
