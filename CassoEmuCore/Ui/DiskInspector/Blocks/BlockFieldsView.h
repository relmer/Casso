#pragma once

#include "Pch.h"

#include "Devices/Disk/Inspector/Blocks/BlockFieldList.h"
#include "Devices/Disk/Inspector/DiskComparison.h"





////////////////////////////////////////////////////////////////////////////////
//
//  BlockFieldsView
//
//  Block mode's list of the current block's fields: a heading line, then a
//  list view with a row for each field and the columns Offset, Field and
//  Value. While comparing, the columns are Offset, Field, then each
//  image's file name over its value, and a field whose values differ has a
//  bar in the difference color at its left. A value that links to a block
//  is in the theme's link color, and a click on it follows the link.
//  Pointing at a row reports the field, so its bytes can be marked. The
//  columns resize, and the list scrolls, as Casso Explorer's lists do.
//
////////////////////////////////////////////////////////////////////////////////

class BlockFieldsView : public IDxuiControl
{
public:
    static constexpr float  kRowDip    = 20.0f;      // the heading line over the list
    static constexpr float  kFontDip   = 12.0f;
    static constexpr float  kPadDip    = 12.0f;
    static constexpr int    kLeastRows = 3;          // the fewest rows the list is drawn with under the hex view

    using FieldFn = std::function<void (const BlockField * field)>;

    BlockFieldsView ();

    //  A new block's fields, from the top; or the same block's again, as
    //  after an edit or a field marked under the pointer, with the rows
    //  scrolled and the pointer's row as they were.
    void  SetFields    (vector<BlockField> fields);
    void  UpdateFields (vector<BlockField> fields);
    void  SetOnFollow  (FieldFn fn) { m_onFollow = std::move (fn); }

    //  A row selected by a click or the keys, with its field.
    void  SetOnSelect  (FieldFn fn) { m_onSelect = std::move (fn); }
    void  SetOnHover   (FieldFn fn) { m_onHover  = std::move (fn); }
    void  SetHeading   (const std::wstring & heading) { m_heading = heading; }

    //  A click on a link in the other image's column, with that image's field.
    void  SetOnFollowOther (FieldFn fn) { m_onFollowOther = std::move (fn); }

    //  The line inside the list, under its header, when there are no fields.
    void  SetEmptyText (const std::wstring & text) { m_emptyText = text; }

    //  The other image's fields while comparing, for its column; none
    //  outside a comparison.
    void  SetOtherFields    (vector<BlockField> fields);
    void  SetDifferenceArgb (uint32_t argb)           { m_differenceArgb = argb; }
    void  SetColumnNames    (const SideNames & names);
    bool  IsComparing       () const                  { return !m_others.empty(); }

    //  A field's value with the block it links to, the other image's field
    //  at the same offset with the same label, or null, and whether the two
    //  values differ.
    static std::wstring        FormatValue (const BlockField & field);
    static const BlockField  * FindOther   (const vector<BlockField> & others, const BlockField & field);
    static bool                IsDifferent (const BlockField & field, const BlockField * other);

    const vector<BlockField> &  GetFields () const { return m_fields; }
    const DxuiListView       &  GetList   () const { return m_list; }

    //  The width at which the heading and every column fit whole, and the
    //  height at which the heading, the list's header and every row fit.
    int  MeasureWidthPx       (IDxuiTextRenderer & text) const;
    int  MeasureHeightPx      () const;

    //  The height at which the heading, the list's header and kLeastRows rows
    //  fit, the shortest the list is drawn under the hex view.
    int  MeasureLeastHeightPx () const;

    //  The row under a point, or -1.
    int  FindRowAt (POINT pointPx) const;

    //  While comparing, the value column under a point: 0 for this image's,
    //  1 for the other image's, or -1 for neither.
    int  FindValueColumnAt (POINT pointPx) const;

    //  The field a click on a row's column follows, or null.
    const BlockField *  FindLinkAt (POINT pointPx, bool & outIsOther) const;

    //  A cell its column cuts short, in full.
    bool  GetTooltip (POINT pointPx, std::wstring & outText, RECT & outAnchorPx) const;

    void  Layout  (const RECT & boundsPx, const DxuiDpiScaler & scaler) override;
    void  Paint   (IDxuiPainter & painter, IDxuiTextRenderer & text, const IDxuiTheme & theme) override;
    bool  OnMouse (const DxuiMouseEvent & ev) override;
    bool  OnKey   (const DxuiKeyEvent & ev) override { return m_list.OnKey (ev); }

    LPCWSTR             GetCursorForPoint (POINT clientPx) const override;
    std::wstring        GetAccessibleName () const override { return L"Block fields"; }
    DxuiAccessibleRole  GetAccessibleRole () const override { return DxuiAccessibleRole::ListView; }

private:
    static constexpr float  kBarDip = 3.0f;     // the bar beside a field that differs

    //  The list's columns: Offset, Field, then Value, or each image's value
    //  while comparing.
    static constexpr int  kOffsetColumn = 0;
    static constexpr int  kLabelColumn  = 1;
    static constexpr int  kValueColumn  = 2;
    static constexpr int  kOtherColumn  = 3;

    void  ShowColumns  ();
    void  ShowRows     ();
    int   FindColumnAt (int row, POINT pointPx) const;

    DxuiListView        m_list;
    vector<BlockField>  m_fields;
    vector<BlockField>  m_others;
    uint32_t            m_differenceArgb = 0xFFC030A0;
    uint32_t            m_linkArgb       = 0;
    std::wstring        m_heading;
    std::wstring        m_emptyText;
    DxuiDpiScaler       m_scaler;
    FieldFn             m_onFollow;
    FieldFn             m_onFollowOther;
    SideNames           m_names;
    FieldFn             m_onHover;
    FieldFn             m_onSelect;
    int                 m_hoverRow       = -1;
    bool                m_isCompareShown = false;   // the columns are the comparison's
};
