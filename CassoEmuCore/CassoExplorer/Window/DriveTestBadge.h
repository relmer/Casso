#pragma once

#include "Pch.h"

#include "CassoExplorer/Model/DriveHeaderModel.h"





////////////////////////////////////////////////////////////////////////////////
//
//  DriveTestBadge
//
//  A pill with a short text in it, tinted by the theme's good color or its
//  warning color. It ignores input and has no focus stop.
//
////////////////////////////////////////////////////////////////////////////////

class DriveTestBadge : public IDxuiControl
{
public:
    static constexpr float  kFontDip      = 12.0f;
    static constexpr float  kFillAlpha    = 0.18f;
    static constexpr float  kEdgeAlpha    = 0.6f;

    void  Set (const std::wstring & text, DriveBadgeKind kind);

    void  Layout (const RECT & boundsDip, const DxuiDpiScaler & scaler) override;
    void  Paint  (IDxuiPainter & painter, IDxuiTextRenderer & text, const IDxuiTheme & theme) override;

    std::wstring        GetAccessibleName () const override { return m_text; }
    DxuiAccessibleRole  GetAccessibleRole () const override { return DxuiAccessibleRole::Label; }

    static uint32_t  GetTint (uint32_t argb, float alpha);

private:
    std::wstring    m_text;
    DriveBadgeKind  m_kind = DriveBadgeKind::None;
    DxuiDpiScaler   m_scaler;
};
