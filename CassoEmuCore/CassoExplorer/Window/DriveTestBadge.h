#pragma once

#include "Pch.h"

#include "CassoExplorer/Model/DriveHeaderModel.h"





////////////////////////////////////////////////////////////////////////////////
//
//  DriveTestBadge
//
//  A pill with a short text in it, tinted by the theme's good color or its
//  warning color. With a tip, it is a focus stop, and the tip is for the pointer
//  and the keyboard.
//
////////////////////////////////////////////////////////////////////////////////

class DriveTestBadge : public IDxuiControl
{
public:
    static constexpr float  kFontDip      = 12.0f;
    static constexpr float  kFillAlpha    = 0.18f;
    static constexpr float  kEdgeAlpha    = 0.6f;
    static constexpr int    kTipDwellMs   = 400;

    ~DriveTestBadge() override;

    void  Set    (const std::wstring & text, DriveBadgeKind kind);
    void  SetTip (const std::wstring & tip, DxuiHwndSource * popupHost);
    bool  HasTip () const { return !m_tip.empty(); }

    void  Layout         (const RECT & boundsDip, const DxuiDpiScaler & scaler) override;
    void  Paint          (IDxuiPainter & painter, IDxuiTextRenderer & text, const IDxuiTheme & theme) override;
    bool  OnMouse        (const DxuiMouseEvent & ev) override;
    void  OnFocusChanged (bool isFocused) override;
    void  Tick           (int64_t nowMs) override { m_tooltip.Tick (nowMs); }

    std::wstring        GetAccessibleName () const override { return m_text + (m_tip.empty() ? L"" : L", ") + m_tip; }
    DxuiAccessibleRole  GetAccessibleRole () const override { return DxuiAccessibleRole::Label; }

    static uint32_t  GetTint (uint32_t argb, float alpha);

private:
    void  ShowTip (bool isShown);

    std::wstring    m_text;
    std::wstring    m_tip;
    DriveBadgeKind  m_kind      = DriveBadgeKind::None;
    DxuiTooltip     m_tooltip;
    DxuiDpiScaler   m_scaler;
    bool            m_isHovered = false;
    bool            m_isFocused = false;
};
