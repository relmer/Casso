#pragma once

#include "Pch.h"





////////////////////////////////////////////////////////////////////////////////
//
//  BlockPanelSplitters
//
//  The three splitters of block mode's panel: between the left column and
//  the right column, between the tabs and the map, and between the hex
//  view and the fields. Each splitter's place is a share of the width or
//  height it divides. A drag moves the share, within its range. A click on
//  the hex view's splitter without a drag collapses the fields, or opens
//  them again.
//
////////////////////////////////////////////////////////////////////////////////

class BlockPanelSplitters
{
public:
    enum class Bar { None, Map, Tabs, Hex };

    static constexpr float     kMinMap        = 0.15f;   // the map column's width, a share of the panel's
    static constexpr float     kMaxMap        = 0.75f;
    static constexpr float     kWideMap       = 0.50f;   // at first, for a floppy disk
    static constexpr float     kNarrowMap     = 0.25f;   // at first, for a hard drive
    static constexpr uint32_t  kFloppyBlocks  = 1600;    // the most blocks a floppy disk has, an 800K disk's
    static constexpr float     kTabsShare     = 0.45f;   // the tabs' share of the right column's height at first
    static constexpr float     kMinTabs       = 0.15f;
    static constexpr float     kMaxTabs       = 0.85f;
    static constexpr float     kHexShare      = 0.60f;   // the hex view's share of the width beside the fields at first
    static constexpr float     kMinHex        = 0.30f;
    static constexpr float     kMaxHex        = 0.85f;

    float  GetMapShare  () const { return m_mapShare; }
    float  GetTabsShare () const { return m_tabsShare; }
    float  GetHexShare  () const { return m_hexShare; }

    //  The map column's width for a volume of `blocks`, wide for a floppy
    //  disk and narrow for a hard drive, until the splitter is dragged.
    void  SetDefaultMap (uint32_t blocks);

    void          SetBarRect  (Bar bar, const RECT & rect);
    const RECT  & GetBarRect  (Bar bar) const;
    Bar           GetDragged  () const { return m_dragged; }

    //  A mode's saved layout, as BlockPanes has it: each share, 0 for the
    //  default, and whether the fields are collapsed.
    void  SetPanes (float map, float tabs, float hex, bool isCollapsed);
    void  GetPanes (float & outMap, float & outTabs, float & outHex) const;

    //  True once the hex bar is dragged or restored, so the hex view isn't
    //  fitted to the fields.
    bool  IsHexMoved () const { return m_isHexMoved; }

    //  True once the map bar is dragged or restored, so the left column isn't
    //  fitted to the contents list.
    bool  IsMapMoved () const { return m_isMapMoved; }

    //  Sets the hex view's share of the height with the fields under it.
    void  FitHexAbove (float share);

    //  Sets the hex view's share, within `minShare` and kMaxHex.
    void  FitHex (float share, float minShare);

    //  What each bar divides: `bounds` is the width the map bar divides,
    //  `tabs` the height the tabs bar divides, and `block` the width or,
    //  with the fields under the hex view, the height the hex bar divides.
    struct Areas
    {
        RECT  bounds         = {};
        RECT  tabs           = {};
        RECT  block          = {};
        bool  isFieldsBeside = true;
        int   minFieldsPx    = 0;      // the shortest fields list under the hex view
    };

    //  A press on a bar starts its drag, a move drags it, and a release ends
    //  it. True when the event is taken; `outIsMoved` is set when a share
    //  changes or the fields collapse or open.
    bool  OnMouse (const DxuiMouseEvent & ev, const Areas & areas, bool & outIsMoved);

    bool  IsCollapsed  () const { return m_isCollapsed; }
    void  SetCollapsed (bool isCollapsed) { m_isCollapsed = isCollapsed; }

    //  The resize cursor over a bar or during a drag, or null.
    LPCWSTR  GetCursor (POINT pointPx, bool isFieldsBeside) const;

    void  Paint (IDxuiPainter & painter, const IDxuiTheme & theme) const;

private:
    static size_t  GetIndex (Bar bar) { return (size_t) bar - 1; }

    float                 m_mapShare    = kWideMap;
    float                 m_tabsShare   = kTabsShare;
    float                 m_hexShare    = kHexShare;
    bool                  m_isMapMoved  = false;    // the map bar was dragged, so the default width no longer applies
    bool                  m_isHexMoved  = false;    // the hex bar was dragged, so the hex view isn't fitted to the fields
    uint32_t              m_blocks      = 0;        // the volume's blocks, for the map's default width
    std::array<RECT, 3>   m_bars        = {};
    Bar                   m_dragged     = Bar::None;
    bool                  m_isDragMoved = false;    // the bar pressed was dragged, so its release doesn't collapse the fields
    bool                  m_isCollapsed = false;
};
