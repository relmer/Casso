#pragma once

#include "Pch.h"

#include "Devices/Disk/Inspector/Blocks/BlockFieldList.h"
#include "Devices/Disk/Inspector/DiskComparison.h"





////////////////////////////////////////////////////////////////////////////////
//
//  BlockFieldsView
//
//  Block mode's list of the current block's fields, a row each: the field's
//  offset, its label and its value. A field that links to a block has the
//  block after its value, in the theme's link color, and a click on it follows the link.
//  Pointing at a row reports the field, so its bytes can be marked. The
//  wheel scrolls the list. While comparing, the columns are the field, A's
//  value and B's value, and a field whose values differ has a bar in the
//  difference color at its left.
//
////////////////////////////////////////////////////////////////////////////////

class BlockFieldsView : public IDxuiControl
{
public:
    static constexpr float  kRowDip     = 18.0f;
    static constexpr float  kFontDip    = 12.0f;
    static constexpr float  kOffsetDip  = 44.0f;
    static constexpr float  kPadDip     = 12.0f;
    static constexpr int    kWheelRows  = 3;

    using FieldFn = std::function<void (const BlockField * field)>;

    //  A new block's fields, from the top; or the same block's again, as
    //  after an edit or a field marked under the pointer, with the rows
    //  scrolled and the pointer's row as they were.
    void  SetFields    (vector<BlockField> fields);
    void  UpdateFields (vector<BlockField> fields);
    void  SetOnFollow  (FieldFn fn) { m_onFollow = std::move (fn); }
    void  SetOnHover   (FieldFn fn) { m_onHover  = std::move (fn); }
    void  SetHeading   (const std::wstring & heading) { m_heading = heading; }

    //  A click on a link in the other image's column, with that image's field.
    void  SetOnFollowOther (FieldFn fn) { m_onFollowOther = std::move (fn); }

    //  The line under the heading when there are no fields.
    void  SetEmptyText (const std::wstring & text) { m_emptyText = text; }

    //  The other image's fields while comparing, for the B column; none
    //  outside a comparison.
    void  SetOtherFields    (vector<BlockField> fields) { m_others = std::move (fields); }
    void  SetDifferenceArgb (uint32_t argb)             { m_differenceArgb = argb; }
    void  SetColumnNames    (const SideNames & names)   { m_names = names; }
    bool  IsComparing       () const                    { return !m_others.empty(); }

    //  A field's value with the block it links to, the other image's field
    //  at the same offset with the same label, or null, and whether the two
    //  values differ.
    static std::wstring        FormatValue (const BlockField & field);
    static const BlockField  * FindOther   (const vector<BlockField> & others, const BlockField & field);
    static bool                IsDifferent (const BlockField & field, const BlockField * other);

    const vector<BlockField> &  GetFields () const { return m_fields; }
    int                         GetTopRow () const { return m_top; }

    //  The text of a field's row after its offset.
    static std::wstring  FormatRow (const BlockField & field);

    //  The width at which the heading and every row fit whole.
    int  MeasureWidthPx (IDxuiTextRenderer & text) const;

    //  The row under a point, or -1.
    int  FindRowAt (POINT pointPx) const;

    //  While comparing, the value column under a point: 0 for this image's,
    //  1 for the other image's, or -1 for neither.
    int  FindValueColumnAt (POINT pointPx) const;

    //  The field a click on a row's column follows, or null.
    const BlockField *  FindLinkAt (POINT pointPx, bool & outIsOther) const;

    //  A row the view's width cuts off: the rect it takes whole, laid over
    //  the row and a pixel past it above and below, as Casso Explorer's
    //  tree lays a cut-off name. False for a row that fits. PaintRowTip
    //  draws the row whole into that rect, from its top left.
    bool  GetClippedRowRect (int row, IDxuiTextRenderer & text, RECT & outRect) const;
    void  PaintRowTip       (int row, IDxuiPainter & painter, IDxuiTextRenderer & text, const IDxuiTheme & theme) const;

    void  Layout  (const RECT & boundsPx, const DxuiDpiScaler & scaler) override;
    void  Paint   (IDxuiPainter & painter, IDxuiTextRenderer & text, const IDxuiTheme & theme) override;
    bool  OnMouse (const DxuiMouseEvent & ev) override;

    LPCWSTR             GetCursorForPoint (POINT clientPx) const override;
    std::wstring        GetAccessibleName () const override { return L"Block fields"; }
    DxuiAccessibleRole  GetAccessibleRole () const override { return DxuiAccessibleRole::ListView; }

private:
    static constexpr const wchar_t *  s_kpszFont = L"Segoe UI";

    int   GetRowsShown () const;
    void  PaintCompare (IDxuiPainter & painter, IDxuiTextRenderer & text, const IDxuiTheme & theme, int index, float y) const;

    static constexpr float  kLabelShare = 0.4f;     // the field column's share of the width after the offsets while comparing
    static constexpr float  kBarDip     = 3.0f;     // the bar beside a field that differs

    vector<BlockField>  m_fields;
    vector<BlockField>  m_others;
    uint32_t            m_differenceArgb = 0xFFC030A0;
    std::wstring        m_heading;
    std::wstring        m_emptyText;
    DxuiDpiScaler       m_scaler;
    FieldFn             m_onFollow;
    FieldFn             m_onFollowOther;
    SideNames           m_names;
    FieldFn             m_onHover;
    int                 m_top            = 0;
    int                 m_hoverRow       = -1;
};
