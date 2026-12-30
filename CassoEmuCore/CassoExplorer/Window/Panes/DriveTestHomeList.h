#pragma once

#include "Pch.h"

#include "CassoExplorer/Model/DriveTestHomeModel.h"





////////////////////////////////////////////////////////////////////////////////
//
//  DriveTestHomeList
//
//  The drives with saved results on the Drive Test page: each computer, and
//  under it a row for each drive with its health dot, label, kind, and the date
//  of its last test. A click on a drive's row, or Enter or Space with the
//  keyboard on it, opens it. The arrow keys, Home, and End move between the
//  drives.
//
////////////////////////////////////////////////////////////////////////////////

class DriveTestHomeList : public IDxuiControl
{
public:
    static constexpr int    kRowDip     = 32;
    static constexpr int    kPadDip     = 12;
    static constexpr int    kDotGapDip  = 10;
    static constexpr int    kIndentDip  = 12;
    static constexpr int    kDateDip    = 130;
    static constexpr float  kFontDip    = 13.0f;
    static constexpr int    kNoRow      = -1;

    using OpenFn = std::function<void (const std::string & driveId)>;

    void  SetRows     (std::vector<DriveTestHomeRow> rows);
    void  SetOnOpen   (OpenFn fn) { m_onOpen = std::move (fn); }

    //  The keyboard goes to the drive it was last on, or the first one.
    void  SetFocused  (bool isFocused);

    const std::vector<DriveTestHomeRow>  & GetRows     () const { return m_rows; }
    int                                    GetFocusRow () const { return m_isFocused ? m_row : kNoRow; }
    int                                    GetHeightPx (const DxuiDpiScaler & scaler) const;
    RECT                                   GetRowRect  (int row) const;

    void     Layout            (const RECT & boundsPx, const DxuiDpiScaler & scaler) override;
    void     Paint             (IDxuiPainter & painter, IDxuiTextRenderer & text, const IDxuiTheme & theme) override;
    bool     OnMouse           (const DxuiMouseEvent & ev) override;
    bool     OnKey             (const DxuiKeyEvent & ev) override;
    void     OnFocusChanged    (bool isFocused) override { SetFocused (isFocused); }
    LPCWSTR  GetCursorForPoint (POINT clientPx) const override;

    std::wstring        GetAccessibleName () const override;
    DxuiAccessibleRole  GetAccessibleRole () const override { return DxuiAccessibleRole::ListView; }

private:
    void  PaintRow      (int row, IDxuiPainter & painter, IDxuiTextRenderer & text, const IDxuiTheme & theme);
    void  OpenRow       (int row);
    int   FindDriveRow  (int from, int step) const;
    int   HitTestDrive  (POINT point) const;

    std::vector<DriveTestHomeRow>  m_rows;
    OpenFn                         m_onOpen;
    DxuiDpiScaler                  m_scaler;
    int                            m_row       = kNoRow;
    int                            m_hover     = kNoRow;
    int                            m_pressed   = kNoRow;
    bool                           m_isFocused = false;
};





