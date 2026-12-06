#pragma once

#include "Pch.h"





////////////////////////////////////////////////////////////////////////////////
//
//  SplitToggleButton
//
//  A small square button that switches two views between side by side and
//  one over the other, as the Sector data tab's button for B's view and the
//  block inspector's buttons for its fields and its second image do. Its
//  glyph is the arrangement a press switches to: a square split across for
//  one over the other, or split down the middle for side by side. The host
//  places it on each layout and draws it over its views.
//
////////////////////////////////////////////////////////////////////////////////

class SplitToggleButton
{
public:
    static constexpr float  kRadiusDip = 4.0f;
    static constexpr float  kInset     = 0.25f;    // the glyph's inset, a share of the button's size
    static constexpr float  kFillShare = 0.12f;    // the button's fill, from the background toward the ink

    void          Place   (const RECT & rect) { m_rect = rect; }
    void          Hide    ()                  { m_rect = {}; }
    const RECT  & GetRect () const            { return m_rect; }
    bool          IsShown () const            { return IsRectEmpty (&m_rect) == FALSE; }

    //  Whether a point is on the button, and whether an event is a left
    //  press on it.
    bool  IsHit   (POINT point) const;
    bool  IsPress (const DxuiMouseEvent & ev) const;

    //  The button on `background`, with its glyph in `ink`: split across
    //  when `isAcross`, else down the middle.
    void  Paint (IDxuiPainter & painter, bool isAcross, uint32_t background, uint32_t ink, const DxuiDpiScaler & scaler) const;

private:
    RECT  m_rect = {};
};
