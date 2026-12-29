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
//  CommGraphZoom::GetExtent
//
////////////////////////////////////////////////////////////////////////////////

CommGraphZoom::Extent CommGraphZoom::GetExtent (uint64_t oldest, uint64_t newest)
{
    uint64_t  margin = std::max (kMinSpan / 2, (newest - std::min (oldest, newest)) / kMarginPart);



    return { oldest - std::min (oldest, margin), newest + margin + 1 };
}





////////////////////////////////////////////////////////////////////////////////
//
//  CommGraphZoom::GetRange
//
////////////////////////////////////////////////////////////////////////////////

CommGraphZoom::Range CommGraphZoom::GetRange (const State & state, const Extent & extent, uint64_t row, bool isAtNewest)
{
    uint64_t  first = 0;
    uint64_t  last  = 0;



    if (state.IsWhole() || state.span >= extent.GetLength())
    {
        return { extent.first, extent.last };
    }

    last  = row + (isAtNewest ? state.span / kPastNewest : state.span / 2);
    first = state.first.value_or (last - std::min (last, state.span));
    first = std::clamp (first, extent.first, extent.last - state.span);

    return { first, first + state.span };
}





////////////////////////////////////////////////////////////////////////////////
//
//  CommGraphZoom::ZoomAround
//
////////////////////////////////////////////////////////////////////////////////

CommGraphZoom::State CommGraphZoom::ZoomAround (const Range & range, uint64_t cycle, double scale, const Extent & extent)
{
    double  first  = (double) range.first;
    double  length = (double) (range.second - range.first);
    double  span   = std::max (length * scale, (double) kMinSpan);
    double  place  = ((double) cycle - first) / length;



    return MakeState ((double) cycle - place * span, span, extent);
}





////////////////////////////////////////////////////////////////////////////////
//
//  CommGraphZoom::Pan
//
////////////////////////////////////////////////////////////////////////////////

CommGraphZoom::State CommGraphZoom::Pan (const Range & range, double cycles, const Extent & extent)
{
    return MakeState ((double) range.first + cycles, (double) (range.second - range.first), extent);
}





////////////////////////////////////////////////////////////////////////////////
//
//  CommGraphZoom::FitRange
//
//  A range shorter than the least span is widened evenly at both ends.
//
////////////////////////////////////////////////////////////////////////////////

CommGraphZoom::State CommGraphZoom::FitRange (uint64_t first, uint64_t last, const Extent & extent)
{
    double  length = (double) (last - first);
    double  span   = std::max (length, (double) kMinSpan);



    return MakeState ((double) first - (span - length) / 2.0, span, extent);
}





////////////////////////////////////////////////////////////////////////////////
//
//  CommGraphZoom::ScaleSpan
//
////////////////////////////////////////////////////////////////////////////////

CommGraphZoom::State CommGraphZoom::ScaleSpan (const Range & range, double scale, const Extent & extent)
{
    State  state = MakeState (0.0, std::max ((double) (range.second - range.first) * scale, (double) kMinSpan), extent);



    state.first.reset();
    return state;
}





////////////////////////////////////////////////////////////////////////////////
//
//  CommGraphZoom::MakeState
//
////////////////////////////////////////////////////////////////////////////////

CommGraphZoom::State CommGraphZoom::MakeState (double first, double span, const Extent & extent)
{
    State     state;
    uint64_t  length = (uint64_t) std::llround (span);
    uint64_t  last   = 0;



    if (length >= extent.GetLength())
    {
        return state;
    }

    last        = extent.last - length;
    state.span  = length;
    state.first = std::clamp ((uint64_t) std::llround (std::max (0.0, first)), extent.first, last);

    return state;
}
