#pragma once

#include "Pch.h"

#include "FileTypes/WizardryCharacter.h"





////////////////////////////////////////////////////////////////////////////////
//
//  WizardrySpellGrid
//
//  The spell points of a character: a heading row of spell levels, then a
//  Mage row and a Priest row of cells. The grid is one Tab stop; the arrow
//  keys move the focused cell. The cell under the pointer, or else the
//  focused cell, is the active cell, reported on each change.
//
////////////////////////////////////////////////////////////////////////////////

class WizardrySpellGrid : public IDxuiControl
{
public:
    struct Cell
    {
        bool  isValid = false;
        bool  isMage  = false;
        int   level   = 0;      // 0 for spell level 1

        bool operator== (const Cell &) const = default;
    };

    using CellFn = std::function<void (const Cell &)>;

    WizardrySpellGrid() { m_focusable = true; }

    //  The cells' text, and whether the row is visible. A hidden row has no height.
    void  SetRow          (bool isMage, bool isShown, const std::array<std::wstring, WizardryCharacter::kSpellLevels> & cells);
    void  SetOnCellChange (CellFn fn) { m_onCell = std::move (fn); }
    int   GetHeightDip    () const;

    void                Layout            (const RECT & boundsDip, const DxuiDpiScaler & scaler) override;
    void                Paint             (IDxuiPainter & painter, IDxuiTextRenderer & text, const IDxuiTheme & theme) override;
    bool                OnMouse           (const DxuiMouseEvent & ev) override;
    bool                OnKey             (const DxuiKeyEvent & ev) override;
    void                OnFocusChanged    (bool focused) override;
    std::wstring        GetAccessibleName () const override { return L"Spell points"; }
    DxuiAccessibleRole  GetAccessibleRole () const override { return DxuiAccessibleRole::Custom; }

    static constexpr int    kLabelWidthDip = 80;
    static constexpr int    kRowHeightDip  = 26;
    static constexpr int    kCellInsetDip  = 2;
    static constexpr float  kCellRadiusDip = 4.0f;

private:
    struct RowData
    {
        bool                                                         isShown = false;
        std::array<std::wstring, WizardryCharacter::kSpellLevels>    cells;
    };

    std::vector<bool>  GetShownKinds () const;
    RECT               GetCellRect   (int shownRow, int level) const;
    Cell               HitTest       (POINT pt) const;
    void               Report        ();

    RowData        m_rows[2];           // Mage, then Priest
    Cell           m_hover;
    Cell           m_focus;
    Cell           m_reported;
    bool           m_focused = false;
    CellFn         m_onCell;
    DxuiDpiScaler  m_scaler;
};
