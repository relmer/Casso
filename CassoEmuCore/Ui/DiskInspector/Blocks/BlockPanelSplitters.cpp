#include "Pch.h"

#include "BlockPanelSplitters.h"





////////////////////////////////////////////////////////////////////////////////
//
//  BlockPanelSplitters::SetDefaultMap
//
////////////////////////////////////////////////////////////////////////////////

void BlockPanelSplitters::SetDefaultMap (uint32_t blocks)
{
    if (!m_isMapMoved)
    {
        m_mapShare = blocks <= kFloppyBlocks ? kWideMap : kNarrowMap;
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  BlockPanelSplitters::SetBarRect
//
////////////////////////////////////////////////////////////////////////////////

void BlockPanelSplitters::SetBarRect (Bar bar, const RECT & rect)
{
    m_bars[GetIndex (bar)] = rect;
}





////////////////////////////////////////////////////////////////////////////////
//
//  BlockPanelSplitters::GetBarRect
//
////////////////////////////////////////////////////////////////////////////////

const RECT & BlockPanelSplitters::GetBarRect (Bar bar) const
{
    return m_bars[GetIndex (bar)];
}





////////////////////////////////////////////////////////////////////////////////
//
//  BlockPanelSplitters::FitHex
//
////////////////////////////////////////////////////////////////////////////////

void BlockPanelSplitters::FitHex (float share, float minShare)
{
    m_hexShare = std::clamp (share, std::max (kMinHex, minShare), kMaxHex);
}





////////////////////////////////////////////////////////////////////////////////
//
//  BlockPanelSplitters::OnMouse
//
//  A press is checked against the hex view's bar, the tabs' and the map's,
//  in that order.
//
////////////////////////////////////////////////////////////////////////////////

bool BlockPanelSplitters::OnMouse (const DxuiMouseEvent & ev, const RECT & bounds, const RECT & right, int footPx, bool & outIsMoved)
{
    POINT  p = ev.positionDip;



    outIsMoved = false;

    if (ev.kind == DxuiMouseEventKind::Down && ev.button == DxuiMouseButton::Left)
    {
        for (Bar bar : { Bar::Hex, Bar::Tabs, Bar::Map })
        {
            if (PtInRect (&GetBarRect (bar), p))
            {
                m_dragged = bar;
                return true;
            }
        }

        return false;
    }

    if (m_dragged == Bar::None)
    {
        return false;
    }

    if (ev.kind == DxuiMouseEventKind::Up)
    {
        m_dragged = Bar::None;
        return true;
    }

    if (ev.kind != DxuiMouseEventKind::Move)
    {
        return false;
    }

    if (m_dragged == Bar::Map && bounds.right > bounds.left)
    {
        m_mapShare   = std::clamp ((float) (p.x - bounds.left) / (float) (bounds.right - bounds.left), kMinMap, kMaxMap);
        m_isMapMoved = true;
        outIsMoved   = true;
    }
    else if (m_dragged == Bar::Hex && right.right > right.left)
    {
        m_hexShare = std::clamp ((float) (p.x - right.left) / (float) (right.right - right.left), kMinHex, kMaxHex);
        outIsMoved = true;
    }
    else if (m_dragged == Bar::Tabs && footPx > right.top)
    {
        m_tabsShare = std::clamp ((float) (p.y - right.top) / (float) (footPx - right.top), kMinTabs, kMaxTabs);
        outIsMoved  = true;
    }

    return true;
}





////////////////////////////////////////////////////////////////////////////////
//
//  BlockPanelSplitters::GetCursor
//
////////////////////////////////////////////////////////////////////////////////

LPCWSTR BlockPanelSplitters::GetCursor (POINT pointPx) const
{
    bool  isTabs   = m_dragged == Bar::Tabs || PtInRect (&GetBarRect (Bar::Tabs), pointPx);
    bool  isColumn = (m_dragged != Bar::None && m_dragged != Bar::Tabs)
                  || PtInRect (&GetBarRect (Bar::Map), pointPx) || PtInRect (&GetBarRect (Bar::Hex), pointPx);



    return isTabs ? IDC_SIZENS : isColumn ? IDC_SIZEWE : nullptr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  BlockPanelSplitters::Paint
//
//  The map's bar is filled. The tabs' and the hex view's are a line
//  through their middle. The bar being dragged is drawn in the accent
//  color.
//
////////////////////////////////////////////////////////////////////////////////

void BlockPanelSplitters::Paint (IDxuiPainter & painter, const IDxuiTheme & theme) const
{
    const RECT  & map  = GetBarRect (Bar::Map);
    const RECT  & tabs = GetBarRect (Bar::Tabs);
    const RECT  & hex  = GetBarRect (Bar::Hex);
    auto          tint = [&] (Bar bar) { return m_dragged == bar ? theme.Accent() : theme.Divider(); };



    painter.FillRect ((float) map.left, (float) map.top, (float) (map.right - map.left), (float) (map.bottom - map.top), tint (Bar::Map));
    painter.FillRect ((float) tabs.left, (float) (tabs.top + tabs.bottom) / 2.0f, (float) (tabs.right - tabs.left), 1.0f, tint (Bar::Tabs));
    painter.FillRect ((float) (hex.left + hex.right) / 2.0f, (float) hex.top, 1.0f, (float) (hex.bottom - hex.top), tint (Bar::Hex));
}
