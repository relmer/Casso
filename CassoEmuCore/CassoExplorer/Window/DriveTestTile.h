#pragma once

#include "Pch.h"

#include "CassoExplorer/Model/DriveTestTreeModel.h"





////////////////////////////////////////////////////////////////////////////////
//
//  DriveTestTile
//
//
//  A card for one check of a drive: a health dot and the check's label at the
//  left of the first line, and the result with its date at the right. The page
//  places the rest of the check's text and its button on the card, under that
//  line. With an open handler, a click, Enter, or Space calls it, and the card
//  is highlighted under the pointer. The tip is for the pointer and the
//  keyboard.
//
////////////////////////////////////////////////////////////////////////////////

class DriveTestTile : public IDxuiControl
{
public:
    static constexpr float  kFontDip     = 13.0f;
    static constexpr float  kStatusDip   = 12.0f;
    static constexpr int    kPadDip      = 14;
    static constexpr int    kLineDip     = 20;
    static constexpr int    kDotGapDip   = 10;
    static constexpr int    kTipDwellMs  = 400;

    using OpenFn = std::function<void()>;

    ~DriveTestTile() override;

    void  Set         (const std::wstring & title, const std::wstring & status, DriveHealth health);
    void  SetTip      (const std::wstring & tip, DxuiHwndSource * popupHost);
    //  What is on the card under its first line, for the accessible name.
    void  SetDetail   (const std::wstring & detail)   { m_detail = detail; }
    void  SetOnOpen   (OpenFn fn)                     { m_onOpen = std::move (fn); }

    //  The title's font size, for a card whose title is a heading.
    void  SetTitleFontDip (float sizeDip)             { m_titleDip = sizeDip; }

    //  The left edge of the text, from the card's.
    static int  GetTextInsetPx (const DxuiDpiScaler & scaler);

    void     Layout            (const RECT & boundsDip, const DxuiDpiScaler & scaler) override;
    void     Paint             (IDxuiPainter & painter, IDxuiTextRenderer & text, const IDxuiTheme & theme) override;
    bool     OnMouse           (const DxuiMouseEvent & ev) override;
    bool     OnKey             (const DxuiKeyEvent & ev) override;
    void     OnFocusChanged    (bool isFocused) override;
    void     Tick              (int64_t nowMs) override { m_tooltip.Tick (nowMs); }
    LPCWSTR  GetCursorForPoint (POINT clientPx) const override;

    std::wstring        GetAccessibleName () const override { return m_title + L", " + m_status + (m_detail.empty() ? L"" : L", ") + m_detail; }
    DxuiAccessibleRole  GetAccessibleRole () const override { return m_onOpen ? DxuiAccessibleRole::Button : DxuiAccessibleRole::Label; }

private:
    void  ShowTip (bool isShown);

    std::wstring   m_title;
    std::wstring   m_status;
    std::wstring   m_detail;
    std::wstring   m_tip;
    DriveHealth    m_health    = DriveHealth::Untested;
    float          m_titleDip  = kFontDip;
    OpenFn         m_onOpen;
    DxuiTooltip    m_tooltip;
    DxuiDpiScaler  m_scaler;
    bool           m_isHovered = false;
    bool           m_isFocused = false;
    bool           m_isPressed = false;
};
