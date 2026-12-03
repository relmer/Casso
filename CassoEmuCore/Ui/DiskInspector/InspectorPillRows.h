#pragma once

#include "Pch.h"





////////////////////////////////////////////////////////////////////////////////
//
//  InspectorPillRows
//
//  The two rows of toggles over a Differences list: a filter pill for each
//  group with its count, filled while the group is in the list, then the
//  options that drop differences from the list, filled while on. Each row
//  starts with its label, "Show" or "Ignore". With no filter pills, a line
//  is drawn in their place. Each pill has an id, which a click on it
//  returns. The rows can be one row instead, wrapping where they don't
//  fit.
//
////////////////////////////////////////////////////////////////////////////////

class InspectorPillRows
{
public:
    static constexpr int    kRowDip   = 28;
    static constexpr float  kTextDip  = 13.0f;
    static constexpr float  kSmallDip = 11.0f;

    struct Pill
    {
        int           id   = 0;
        std::wstring  caption;
        bool          isOn = false;
    };

    void  SetPills (vector<Pill> filters, vector<Pill> options);

    //  The filter row's label, "Show" by default.
    void  SetFilterLabel (std::wstring label) { m_filterLabel = std::move (label); }

    //  With isOneLine, "Ignore" and its pills follow the filter pills on
    //  their row, and go to the next row together when they don't fit.
    void  SetOneLine (bool isOneLine) { m_isOneLine = isOneLine; }

    //  Each pill as wide as its caption, left to right after its row's label,
    //  wrapping under the first pill when the next doesn't fit. Returns the
    //  rows' height.
    int  Flow (IDxuiTextRenderer & text, const RECT & bounds, const DxuiDpiScaler & scaler);

    void  Paint (IDxuiPainter & painter, IDxuiTextRenderer & text, const IDxuiTheme & theme, const DxuiDpiScaler & scaler, const RECT & top,
                 const std::wstring & emptyText) const;

    //  The id of the filter pill or the option under a point.
    bool  TryHitFilter (POINT point, int & outId) const;
    bool  TryHitOption (POINT point, int & outId) const;

private:
    static bool  TryHit (const vector<Pill> & pills, const vector<RECT> & rects, POINT point, int & outId);

    int  FlowOneLine (IDxuiTextRenderer & text, const RECT & bounds, const DxuiDpiScaler & scaler);

    vector<Pill>  m_filters;
    vector<Pill>  m_options;
    vector<RECT>  m_filterRects;
    vector<RECT>  m_optionRects;
    RECT          m_showLabel   = {};
    RECT          m_ignoreLabel = {};
    std::wstring  m_filterLabel = L"Show";
    bool          m_isOneLine   = false;
};
