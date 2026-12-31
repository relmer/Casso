#pragma once

#include "Pch.h"

#include "CassoExplorer/Model/DriveHistoryRows.h"





////////////////////////////////////////////////////////////////////////////////
//
//  DriveHistoryList
//
//
//  The runs of a check, two lines each: the result, the date, what ran, and the
//  disk, then the reason. A click opens a run. Up, Down, Home, and End select
//  one, and Enter or Space opens it. OnReveal gets the bounds of the run that a
//  key selected.
//
////////////////////////////////////////////////////////////////////////////////

class DriveHistoryList : public IDxuiControl
{
public:
    static constexpr int    kRowDip      = 52;
    static constexpr int    kLineDip     = 20;
    static constexpr int    kPadDip      = 12;
    static constexpr int    kResultDip   = 84;
    static constexpr int    kDateDip     = 136;
    static constexpr int    kKindDip     = 96;
    static constexpr float  kFontDip     = 13.0f;
    static constexpr float  kReasonDip   = 12.0f;
    static constexpr float  kRadiusDip   = 4.0f;

    using OpenFn   = std::function<void (const std::string & runId)>;
    using RevealFn = std::function<void (const RECT & bounds)>;

    void  SetRows     (std::vector<DriveHistoryRow> rows);
    void  SetOnOpen   (OpenFn fn)   { m_onOpen   = std::move (fn); }
    void  SetOnReveal (RevealFn fn) { m_onReveal = std::move (fn); }

    const std::vector<DriveHistoryRow>  & GetRows      () const { return m_rows; }
    int                                   GetSelected  () const { return m_selected; }
    int                                   GetHeightDip () const { return (int) m_rows.size() * kRowDip; }
    RECT                                  GetRowRect   (int row) const;

    void     Layout            (const RECT & boundsPx, const DxuiDpiScaler & scaler) override;
    void     Paint             (IDxuiPainter & painter, IDxuiTextRenderer & text, const IDxuiTheme & theme) override;
    bool     OnMouse           (const DxuiMouseEvent & ev) override;
    bool     OnKey             (const DxuiKeyEvent & ev) override;
    void     OnFocusChanged    (bool isFocused) override { m_isFocused = isFocused; }
    LPCWSTR  GetCursorForPoint (POINT clientPx) const override;

    std::wstring  GetAccessibleName () const override;

private:
    //  A column of a row's first line. The last column has the rest of the row.
    struct Column
    {
        const std::wstring  * text     = nullptr;
        int                   widthDip = 0;
        DxuiFontWeight        weight   = DxuiFontWeight::Normal;
    };

    void  PaintRow (IDxuiPainter & painter, IDxuiTextRenderer & text, const IDxuiTheme & theme, int row) const;
    void  OpenRow  (int row);
    int   FindRow  (POINT point) const;

    DxuiDpiScaler                 m_scaler;
    std::vector<DriveHistoryRow>  m_rows;
    OpenFn                        m_onOpen;
    RevealFn                      m_onReveal;
    int                           m_selected  = 0;
    int                           m_hovered   = -1;
    int                           m_pressed   = -1;
    bool                          m_isFocused = false;
};
