#include "Pch.h"

#include "DxuiImageStrip.h"
#include "Core/DxuiEvents.h"





////////////////////////////////////////////////////////////////////////////////
//
//  DxuiImageStrip::GetKeyStops
//
//  In Tab order. A label that is not a button now and a mark with only a tip
//  have nothing to activate, so Tab passes over them.
//
////////////////////////////////////////////////////////////////////////////////

std::vector<DxuiImageStrip::KeyStop> DxuiImageStrip::GetKeyStops() const
{
    std::vector<KeyStop>  stops;



    if (!IsRectEmpty (&m_lead) && IsPartClickable (Part::Leading))
    {
        stops.push_back ({ StopKind::Leading, 0 });
    }

    if (m_count > 0)
    {
        stops.push_back ({ StopKind::Pictures, 0 });
    }

    for (const DxuiStripMarks::Badge & badge : m_marks.GetBadges())
    {
        if (badge.hasRows)
        {
            stops.push_back ({ StopKind::Mark, badge.id });
        }
    }

    if (!IsRectEmpty (&m_trail) && IsPartClickable (Part::Trailing))
    {
        stops.push_back ({ StopKind::Trailing, 0 });
    }

    return stops;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DxuiImageStrip::FindKeyStop
//
//  The focused stop. The pictures take the place of one that is gone, as a
//  mark is once its branches are, or Live once the machine is live.
//
////////////////////////////////////////////////////////////////////////////////

DxuiImageStrip::KeyStop DxuiImageStrip::FindKeyStop() const
{
    std::vector<KeyStop>  stops = GetKeyStops();



    if (m_keyStop.kind == StopKind::None || stops.empty())
    {
        return KeyStop();
    }

    return (std::ranges::find (stops, m_keyStop) != stops.end()) ? m_keyStop : KeyStop { StopKind::Pictures, 0 };
}





////////////////////////////////////////////////////////////////////////////////
//
//  DxuiImageStrip::SetKeyStop
//
//  The point on the pictures starts at the playhead, or at the live end with
//  none.
//
////////////////////////////////////////////////////////////////////////////////

void DxuiImageStrip::SetKeyStop (const KeyStop & stop)
{
    std::wstring  top;
    std::wstring  bottom;



    m_keyStop = stop;

    if (stop.kind != StopKind::Pictures)
    {
        HideKeyPoint();
        return;
    }

    if (m_source == nullptr || !m_source->TryGetPlayhead (m_keyOffset, top, bottom))
    {
        m_keyOffset = (float) m_count;
    }

    //  A click on the strip focuses it too, with the pointer over it.
    if (m_hovered < 0)
    {
        ShowKeyPoint();
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  DxuiImageStrip::StepKeyStop
//
//  False past either end, for the toolbar to move on.
//
////////////////////////////////////////////////////////////////////////////////

bool DxuiImageStrip::StepKeyStop (int dir)
{
    std::vector<KeyStop>  stops = GetKeyStops();
    int                   next  = (int) (std::ranges::find (stops, m_keyStop) - stops.begin()) + dir;



    if (next < 0 || next >= (int) stops.size())
    {
        return false;
    }

    SetKeyStop (stops[(size_t) next]);
    return true;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DxuiImageStrip::OnFocusEntered
//
////////////////////////////////////////////////////////////////////////////////

void DxuiImageStrip::OnFocusEntered (bool forward)
{
    std::vector<KeyStop>  stops;



    if (m_source != nullptr && !m_vertical && m_count > 0)
    {
        m_marks.Place (*m_source, *this, m_scaler);
    }

    stops = GetKeyStops();

    if (!stops.empty())
    {
        SetKeyStop (forward ? stops.front() : stops.back());
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  DxuiImageStrip::OnFocusLeft
//
////////////////////////////////////////////////////////////////////////////////

void DxuiImageStrip::OnFocusLeft()
{
    m_keyStop = KeyStop();

    if (m_marks.GetFlyout().IsByKeyboard())
    {
        m_marks.GetFlyout().Close();
    }

    HideKeyPoint();
}





////////////////////////////////////////////////////////////////////////////////
//
//  DxuiImageStrip::OnFocusKey
//
//  Open rows get each key first. Tab closes them and goes on to the next
//  stop. A repeat of Enter or Space is ignored, so the press that opens a mark's
//  rows doesn't also choose one.
//
////////////////////////////////////////////////////////////////////////////////

bool DxuiImageStrip::OnFocusKey (const DxuiKeyEvent & ev)
{
    DxuiStripFlyout  & flyout     = m_marks.GetFlyout();
    bool               isActivate = ev.vk == VK_RETURN || ev.vk == VK_SPACE;
    KeyStop            stop;



    if (isActivate && ev.repeat)
    {
        return true;
    }

    if (flyout.IsOpen() && flyout.OnKey (ev.vk))
    {
        return true;
    }

    stop = FindKeyStop();

    if (!(stop == m_keyStop))
    {
        SetKeyStop (stop);
    }

    if (stop.kind == StopKind::None)
    {
        return false;
    }

    if (ev.vk == VK_TAB)
    {
        flyout.Close();
        return StepKeyStop (ev.shift ? -1 : 1);
    }

    if (isActivate || (ev.vk == VK_DOWN && stop.kind == StopKind::Mark))
    {
        ActivateKeyStop();
        return true;
    }

    if (stop.kind == StopKind::Pictures)
    {
        return MoveKeyPoint (ev.vk);
    }

    return (ev.vk == VK_LEFT || ev.vk == VK_RIGHT) && StepKeyStop ((ev.vk == VK_LEFT) ? -1 : 1);
}





////////////////////////////////////////////////////////////////////////////////
//
//  DxuiImageStrip::ActivateKeyStop
//
//  What a click on the focused part does. A mark opens its rows.
//
////////////////////////////////////////////////////////////////////////////////

void DxuiImageStrip::ActivateKeyStop()
{
    if (m_source == nullptr)
    {
        return;
    }

    switch (m_keyStop.kind)
    {
    case StopKind::Leading:
        m_source->OnLeadingLabelClicked();
        break;

    case StopKind::Pictures:
        m_source->OnStripClicked (GetCellAtOffset (m_keyOffset), m_keyOffset);
        break;

    case StopKind::Mark:
        m_marks.OpenRows (m_source, m_popupHost, m_keyStop.markId);
        break;

    case StopKind::Trailing:
        m_source->OnTrailingLabelClicked();
        break;

    case StopKind::None:
        break;
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  DxuiImageStrip::MoveKeyPoint
//
//  Left and Right a cell along the pictures, and on a strip standing up, Up
//  and Down too; Home and End to the ends.
//
////////////////////////////////////////////////////////////////////////////////

bool DxuiImageStrip::MoveKeyPoint (WPARAM vk)
{
    float  last   = (float) m_count;
    float  offset = m_keyOffset;



    if (vk == VK_LEFT || (m_vertical && vk == VK_UP))
    {
        offset -= 1.0f;
    }
    else if (vk == VK_RIGHT || (m_vertical && vk == VK_DOWN))
    {
        offset += 1.0f;
    }
    else if (vk == VK_HOME)
    {
        offset = 0.0f;
    }
    else if (vk == VK_END)
    {
        offset = last;
    }
    else
    {
        return false;
    }

    m_keyOffset = std::clamp (offset, 0.0f, last);

    ShowKeyPoint();
    return true;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DxuiImageStrip::ShowKeyPoint
//
//  The hover line, the labels and the preview at the point the arrows moved
//  to, as if the pointer were there.
//
////////////////////////////////////////////////////////////////////////////////

void DxuiImageStrip::ShowKeyPoint()
{
    LONG  along = (LONG) std::lround (GetLineAlong (m_keyOffset));



    m_pointer = POINT { (m_rc.left + m_rc.right) / 2, (m_rc.top + m_rc.bottom) / 2 };

    if (m_vertical)
    {
        m_pointer.y = std::clamp (along, m_rc.top, (std::max) (m_rc.top, m_rc.bottom - 1));
    }
    else
    {
        m_pointer.x = std::clamp (along, m_rc.left, (std::max) (m_rc.left, m_rc.right - 1));
    }

    m_isKeyPoint = true;

    SetHovered (GetCellAtOffset (m_keyOffset));
    Sync();
}





////////////////////////////////////////////////////////////////////////////////
//
//  DxuiImageStrip::HideKeyPoint
//
////////////////////////////////////////////////////////////////////////////////

void DxuiImageStrip::HideKeyPoint()
{
    if (!m_isKeyPoint)
    {
        return;
    }

    m_isKeyPoint = false;

    SetHovered (-1);
    HidePreview();
}





////////////////////////////////////////////////////////////////////////////////
//
//  DxuiImageStrip::TryGetFocusRect
//
////////////////////////////////////////////////////////////////////////////////

bool DxuiImageStrip::TryGetFocusRect (RECT & outRect) const
{
    KeyStop  stop = FindKeyStop();



    switch (stop.kind)
    {
    case StopKind::Leading:
        outRect = m_lead;
        return true;

    case StopKind::Pictures:
        outRect = m_rc;
        return true;

    case StopKind::Trailing:
        outRect = m_trail;
        return true;

    case StopKind::Mark:
        for (const DxuiStripMarks::Badge & badge : m_marks.GetBadges())
        {
            if (badge.hasRows && badge.id == stop.markId)
            {
                outRect = badge.rect;
                return true;
            }
        }

        return false;

    case StopKind::None:
        break;
    }

    return false;
}
