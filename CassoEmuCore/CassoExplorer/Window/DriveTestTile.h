#pragma once

#include "Pch.h"

#include "CassoExplorer/Model/DriveTestTreeModel.h"





////////////////////////////////////////////////////////////////////////////////
//
//  DriveTestTile
//
//  A card for one check of a drive: a health dot and the check's label on the
//  first line, and the result in secondary text on the second. It ignores
//  input and has no focus stop.
//
////////////////////////////////////////////////////////////////////////////////

class DriveTestTile : public IDxuiControl
{
public:
    static constexpr float  kFontDip     = 13.0f;
    static constexpr float  kDetailDip   = 12.0f;
    static constexpr int    kPadDip      = 14;
    static constexpr int    kLineDip     = 20;
    static constexpr int    kHeightDip   = 64;
    static constexpr int    kDotGapDip   = 10;

    void  Set (const std::wstring & title, const std::wstring & detail, DriveHealth health);

    void  Layout (const RECT & boundsDip, const DxuiDpiScaler & scaler) override;
    void  Paint  (IDxuiPainter & painter, IDxuiTextRenderer & text, const IDxuiTheme & theme) override;

    std::wstring        GetAccessibleName () const override { return m_title + L", " + m_detail; }
    DxuiAccessibleRole  GetAccessibleRole () const override { return DxuiAccessibleRole::Label; }

private:
    std::wstring   m_title;
    std::wstring   m_detail;
    DriveHealth    m_health = DriveHealth::Untested;
    DxuiDpiScaler  m_scaler;
};
