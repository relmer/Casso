#include "Pch.h"

#include "Ui/Debugger/Panes/CommGraphZoom.h"





////////////////////////////////////////////////////////////////////////////////
//
//  CommGraphZoom::Push
//
////////////////////////////////////////////////////////////////////////////////

void CommGraphZoom::Push (const State & state)
{
    if (state == m_state)
    {
        return;
    }

    if (m_back.size() >= kMaxStates)
    {
        m_back.erase (m_back.begin());
    }

    m_back.push_back (m_state);
    m_forward.clear();
    m_state = state;
}





////////////////////////////////////////////////////////////////////////////////
//
//  CommGraphZoom::GoBack
//
////////////////////////////////////////////////////////////////////////////////

bool CommGraphZoom::GoBack()
{
    if (m_back.empty())
    {
        return false;
    }

    m_forward.push_back (m_state);
    m_state = m_back.back();
    m_back.pop_back();
    return true;
}





////////////////////////////////////////////////////////////////////////////////
//
//  CommGraphZoom::GoForward
//
////////////////////////////////////////////////////////////////////////////////

bool CommGraphZoom::GoForward()
{
    if (m_forward.empty())
    {
        return false;
    }

    m_back.push_back (m_state);
    m_state = m_forward.back();
    m_forward.pop_back();
    return true;
}





////////////////////////////////////////////////////////////////////////////////
//
//  CommGraphZoom::ZoomAround
//
////////////////////////////////////////////////////////////////////////////////

CommGraphZoom::State CommGraphZoom::ZoomAround (const State & range, uint64_t cycle, double scale)
{
    double  first = (double) range.first.value_or (0);
    double  span  = std::clamp ((double) range.span * scale, (double) kMinSpan, (double) kMaxSpan);
    double  place = ((double) cycle - first) / (double) range.span;



    return MakeState ((double) cycle - place * span, span);
}





////////////////////////////////////////////////////////////////////////////////
//
//  CommGraphZoom::Pan
//
////////////////////////////////////////////////////////////////////////////////

CommGraphZoom::State CommGraphZoom::Pan (const State & range, double cycles)
{
    return MakeState ((double) range.first.value_or (0) + cycles, (double) range.span);
}





////////////////////////////////////////////////////////////////////////////////
//
//  CommGraphZoom::FitRange
//
//  A range shorter or longer than the limits is widened or cut evenly at
//  both ends.
//
////////////////////////////////////////////////////////////////////////////////

CommGraphZoom::State CommGraphZoom::FitRange (uint64_t first, uint64_t last)
{
    double  length = (double) (last - first);
    double  span   = std::clamp (length, (double) kMinSpan, (double) kMaxSpan);



    return MakeState ((double) first - (span - length) / 2.0, span);
}





////////////////////////////////////////////////////////////////////////////////
//
//  CommGraphZoom::MakeState
//
////////////////////////////////////////////////////////////////////////////////

CommGraphZoom::State CommGraphZoom::MakeState (double first, double span)
{
    State  state;



    state.span  = (uint64_t) std::llround (span);
    state.first = (uint64_t) std::llround (std::max (0.0, first));

    return state;
}
