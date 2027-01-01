#pragma once

#include "Pch.h"

#include "CassoExplorer/Model/DriveTestPageModel.h"

class DriveTestAreaPane;





////////////////////////////////////////////////////////////////////////////////
//
//  LeaveFormatView
//
//  The setting "Leave the disk formatted as" of a test that erases the disk: the
//  format, the volume name or number on the row under it, and a message for a
//  value a run can't use.
//
////////////////////////////////////////////////////////////////////////////////

class LeaveFormatView
{
public:
    static constexpr int    kComboWidthDip = 160;
    static constexpr float  kFieldFontDip  = 12.0f;

    LeaveFormatView (DriveTestAreaPane & pane, DriveTestKind kind) : m_pane (pane), m_kind (kind) {}

    //  `getModel` returns the model the choices go to, and `onChanged` is
    //  called after each.
    void  Create (std::function<DriveTestPageModel & ()> getModel, std::function<void()> onChanged);
    int   Place  (int left, int right, int top);

    //  Returns whether the rows changed, so the page places them again.
    bool  Apply  (const DriveTestPageModel & model, bool canChange);

private:
    DriveTestAreaPane  & m_pane;
    DriveTestKind        m_kind       = DriveTestKind::Verify;
    DxuiLabel          * m_label      = nullptr;
    DxuiComboBox       * m_format     = nullptr;
    DxuiLabel          * m_fieldLabel = nullptr;
    DxuiTextInput      * m_field      = nullptr;
    DxuiLabel          * m_error      = nullptr;
};
