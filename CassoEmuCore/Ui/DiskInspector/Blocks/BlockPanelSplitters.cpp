#include "Pch.h"

#include "BlockPanelSplitters.h"





////////////////////////////////////////////////////////////////////////////////
//
//  BlockPanelSplitters::SetDefaultMap
//
////////////////////////////////////////////////////////////////////////////////

void BlockPanelSplitters::SetDefaultMap (uint32_t blocks)
{
    m_blocks = blocks;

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
//  BlockPanelSplitters::SetPanes
//
//  A share of 0 is the default: the map's width for the volume's size, the
//  tabs' kTabsShare, and the hex view fitted to the fields.
//
////////////////////////////////////////////////////////////////////////////////

void BlockPanelSplitters::SetPanes (float map, float tabs, float hex, bool isCollapsed)
{
    m_isMapMoved  = map > 0.0f;
    m_isHexMoved  = hex > 0.0f;
    m_tabsShare   = tabs > 0.0f ? std::clamp (tabs, kMinTabs, kMaxTabs) : kTabsShare;
    m_hexShare    = m_isHexMoved ? std::clamp (hex, kMinHex, 1.0f) : kHexShare;
    m_isCollapsed = isCollapsed;

    if (m_isMapMoved)
    {
        m_mapShare = std::clamp (map, kMinMap, kMaxMap);
    }
    else
    {
        SetDefaultMap (m_blocks);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  BlockPanelSplitters::GetPanes
//
//  A share that wasn't moved from its default is 0.
//
////////////////////////////////////////////////////////////////////////////////

void BlockPanelSplitters::GetPanes (float & outMap, float & outTabs, float & outHex) const
{
    outMap  = m_isMapMoved ? m_mapShare : 0.0f;
    outTabs = m_tabsShare != kTabsShare ? m_tabsShare : 0.0f;
    outHex  = m_isHexMoved ? m_hexShare : 0.0f;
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
//  BlockPanelSplitters::FitHexAbove
//
//  The hex view's share of the height with the fields under it. The
//  fields may take less than kMaxHex leaves, as few fields need little room.
//
////////////////////////////////////////////////////////////////////////////////

void BlockPanelSplitters::FitHexAbove (float share)
{
    m_hexShare = std::clamp (share, kMinHex, 1.0f);
}





////////////////////////////////////////////////////////////////////////////////
//
//  BlockPanelSplitters::OnMouse
//
//  A press is checked against the hex view's bar, the tabs' and the map's,
//  in that order. A release on the hex view's bar that wasn't dragged
//  collapses the fields or opens them.
//
////////////////////////////////////////////////////////////////////////////////

bool BlockPanelSplitters::OnMouse (const DxuiMouseEvent & ev, const Areas & areas, bool & outIsMoved)
{
    POINT         p        = ev.positionDip;
    const RECT  & block    = areas.block;
    const RECT  & tabs     = areas.tabs;
    const RECT  & all      = areas.bounds;
    float         height   = 0.0f;
    float         maxShare = kMaxHex;



    outIsMoved = false;

    if (ev.kind == DxuiMouseEventKind::Down && ev.button == DxuiMouseButton::Left)
    {
        for (Bar bar : { Bar::Hex, Bar::Tabs, Bar::Map })
        {
            if (PtInRect (&GetBarRect (bar), p))
            {
                m_dragged     = bar;
                m_isDragMoved = false;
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
        if (m_dragged == Bar::Hex && !m_isDragMoved)
        {
            m_isCollapsed = !m_isCollapsed;
            outIsMoved    = true;
        }

        m_dragged = Bar::None;
        return true;
    }

    if (ev.kind != DxuiMouseEventKind::Move)
    {
        return false;
    }

    if (m_dragged == Bar::Map && all.right > all.left)
    {
        m_mapShare   = std::clamp ((float) (p.x - all.left) / (float) (all.right - all.left), kMinMap, kMaxMap);
        m_isMapMoved = true;
        outIsMoved   = true;
    }
    else if (m_dragged == Bar::Hex && !m_isCollapsed && areas.isFieldsBeside && block.right > block.left)
    {
        m_hexShare   = std::clamp ((float) (p.x - block.left) / (float) (block.right - block.left), kMinHex, kMaxHex);
        m_isHexMoved = true;
        outIsMoved   = true;
    }
    else if (m_dragged == Bar::Hex && !m_isCollapsed && !areas.isFieldsBeside && block.bottom > block.top)
    {
        //  Under the hex view, the fields can shrink to a few rows, not to
        //  a share of the height.
        height     = (float) (block.bottom - block.top);
        maxShare   = areas.minFieldsPx > 0 ? std::max (kMinHex, 1.0f - (float) areas.minFieldsPx / height) : kMaxHex;
        m_hexShare   = std::clamp ((float) (p.y - block.top) / height, kMinHex, maxShare);
        m_isHexMoved = true;
        outIsMoved   = true;
    }
    else if (m_dragged == Bar::Tabs && tabs.bottom > tabs.top)
    {
        m_tabsShare = std::clamp ((float) (p.y - tabs.top) / (float) (tabs.bottom - tabs.top), kMinTabs, kMaxTabs);
        outIsMoved  = true;
    }

    m_isDragMoved = m_isDragMoved || outIsMoved;

    return true;
}





////////////////////////////////////////////////////////////////////////////////
//
//  BlockPanelSplitters::GetCursor
//
////////////////////////////////////////////////////////////////////////////////

LPCWSTR BlockPanelSplitters::GetCursor (POINT pointPx, bool isFieldsBeside) const
{
    bool  isOverHex = m_dragged == Bar::Hex || (m_dragged == Bar::None && PtInRect (&GetBarRect (Bar::Hex), pointPx));
    bool  isTabs    = m_dragged == Bar::Tabs || (m_dragged == Bar::None && PtInRect (&GetBarRect (Bar::Tabs), pointPx));
    bool  isMap     = m_dragged == Bar::Map || (m_dragged == Bar::None && PtInRect (&GetBarRect (Bar::Map), pointPx));



    if (isOverHex)
    {
        return isFieldsBeside ? IDC_SIZEWE : IDC_SIZENS;
    }

    return isTabs ? IDC_SIZENS : isMap ? IDC_SIZEWE : nullptr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  BlockPanelSplitters::Paint
//
//  The map's bar is filled. The tabs' and the hex view's are a line
//  through their middle, along the bar's longer side. The bar being dragged
//  is drawn in the accent color.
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
    if (hex.bottom - hex.top >= hex.right - hex.left)
    {
        painter.FillRect ((float) (hex.left + hex.right) / 2.0f, (float) hex.top, 1.0f, (float) (hex.bottom - hex.top), tint (Bar::Hex));
    }
    else
    {
        painter.FillRect ((float) hex.left, (float) (hex.top + hex.bottom) / 2.0f, (float) (hex.right - hex.left), 1.0f, tint (Bar::Hex));
    }
}
