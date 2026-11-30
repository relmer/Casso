#pragma once

#include "Pch.h"





////////////////////////////////////////////////////////////////////////////////
//
//  BlockPanelSplitters
//
//  The three splitters of block mode's panel: between the map column and
//  the right column, between the tabs and the block area, and between the
//  hex view and the fields. Each splitter's place is a share of the width
//  or height it divides. A drag moves the share, within its range.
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

    //  Sets the hex view's share, within `minShare` and kMaxHex.
    void  FitHex (float share, float minShare);

    //  A press on a bar starts its drag, a move drags it, and a release ends
    //  it. `bounds` is the width the map bar divides; `right` is the right
    //  column, the width the hex bar divides and the top of the height the
    //  tabs bar divides; `footPx` is the bottom of that height. True when the
    //  event is taken; `outIsMoved` is set when a share changes.
    bool  OnMouse (const DxuiMouseEvent & ev, const RECT & bounds, const RECT & right, int footPx, bool & outIsMoved);

    //  The resize cursor over a bar or during a drag, or null.
    LPCWSTR  GetCursor (POINT pointPx) const;

    void  Paint (IDxuiPainter & painter, const IDxuiTheme & theme) const;

private:
    static size_t  GetIndex (Bar bar) { return (size_t) bar - 1; }

    float                 m_mapShare    = kWideMap;
    float                 m_tabsShare   = kTabsShare;
    float                 m_hexShare    = kHexShare;
    bool                  m_isMapMoved  = false;    // the map bar was dragged, so the default width no longer applies
    std::array<RECT, 3>   m_bars        = {};
    Bar                   m_dragged     = Bar::None;
};
