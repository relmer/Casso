#pragma once

#include "Pch.h"
#include "Core/IDxuiControl.h"
#include "Theme/IDxuiTheme.h"
#include "DxuiScrollbar.h"
#include "Widgets/TextView/DxuiTextLayout.h"
#include "Widgets/TextView/DxuiTextPainter.h"
#include "Widgets/TextView/DxuiTextPicture.h"
#include "Widgets/TextView/DxuiTextPictures.h"
#include "Widgets/TextView/DxuiTextScroll.h"
#include "Widgets/TextView/DxuiTextSelection.h"
#include "Widgets/TextView/DxuiTextViewInterfaces.h"





////////////////////////////////////////////////////////////////////////////////
//
//  DxuiTextView
//
//  Read-only text in the fixed-width face, laid out as rows of cells, with
//  selection by character.
//
//  CELLS LINE UP IN COLUMNS AND THE LAST ONE WRAPS. Every cell but a row's last
//  starts in a column as wide as that column's widest cell. The last cell takes
//  the rest of the width and wraps at a space, and a wrapped line continues
//  under the last cell's first character, not under the row's, or a row's
//  wrap indent past it, as source code wraps under its operand. A BASIC line is
//  a number and a statement, so a long statement wraps under itself; a detail
//  is a label and a value, so a long value wraps under the value.
//
//  A TABLE DOESN'T WRAP. With SetNoWrap, each row is one line, and a row wider
//  than the view scrolls sideways by whole characters under a horizontal
//  scrollbar. Proportional text always wraps.
//
//  A row can have a warning, which draws a warning mark before its first cell,
//  and spans, runs of a cell's characters drawn in colors other than the text's, as
//  source code's syntax is colored.
//
//  The host sets the character cell size, or the view measures it from the
//  theme's fixed-width face, so layout and selection can be tested without a
//  device.
//
//  PROPORTIONAL TEXT, such as an image's details, is drawn in the theme's
//  body face, with every cell but a row's last in the muted color. Each
//  character's place is measured once a paint has the renderer, and the
//  columns, wrapping and selection are laid out by those places instead of
//  by cells.
//
////////////////////////////////////////////////////////////////////////////////

class DxuiTextView : public IDxuiControl, private IDxuiTextGeometry
{
public:
    using Span     = DxuiTextLayout::Span;
    using Picture  = DxuiTextLayout::Picture;
    using Row      = DxuiTextLayout::Row;
    using Position = DxuiTextLayout::Position;

    //  Returns the rows of the context menu.
    using ContextMenuFn = std::function<std::vector<DxuiPopupMenuItem> ()>;

    //  Called for a click on a link row, by its index.
    using RowClickFn    = std::function<void (int row)>;

    DxuiTextView() { m_focusable = true; }
    ~DxuiTextView() override = default;

    //  Replaces the text, clearing the selection and scrolling to the top.
    void                       SetRows      (std::vector<Row> rows);

    //  Replaces a row's picture. With one of the same size, the lines, the
    //  selection and the scroll position stay as they are.
    void                       SetPicture   (int row, std::shared_ptr<const Picture> picture);
    const DxuiTextLayout     & GetLayout    () const { return m_layout; }
    DxuiTextScroll           & GetScroll    ()       { return m_scroll; }
    const DxuiTextScroll     & GetScroll    () const { return m_scroll; }
    DxuiTextSelection        & GetSelection ()       { return m_selection; }
    const DxuiTextSelection  & GetSelection () const { return m_selection; }

    //  One character cell, in the same coordinates as the bounds.
    void  SetCellSize      (int widthPx, int heightPx);
    void  SetProportional  (bool proportional);
    void  SetNoWrap        (bool noWrap);
    void  SetIconFace      (const wchar_t * face) { m_iconFace = face; }
    void  SetOwnerWindow   (HWND hwnd)            { m_hwnd = hwnd; }
    void  SetOnRowClick    (RowClickFn fn)        { m_onRowClick = std::move (fn); }

    //  With it set, a right-click on the text opens the menu at the pointer,
    //  and the Menu key and Shift+F10 open it at the text's top left.
    void  SetOnContextMenu (ContextMenuFn fn)     { m_contextMenu = std::move (fn); }

    //  The face's size as a multiple of the theme's, and how far the text
    //  color goes from the background toward the theme's foreground (1 is
    //  the full foreground). After a zoom at `anchor`, a point in the view,
    //  the line under that point is at the same height; without one, the top
    //  line is at the top.
    void   SetZoom         (float zoom, std::optional<POINT> anchor = std::nullopt);
    float  GetZoom         () const          { return m_zoom; }
    void   SetTextStrength (float strength)  { m_textStrength = strength; }

    //  The text measured and laid out at its bounds' width before it is drawn,
    //  and the height its lines take there, for a view sized to its text.
    void  Measure            (IDxuiTextRenderer & text, const IDxuiTheme & theme);
    int   GetContentHeightPx () const;

    //  The rows' pictures: painting, hit testing, the outline, and the zoom,
    //  pan and ping of a picture shown as a map.
    DxuiTextPictures        & GetPictures ()       { return m_pictures; }
    const DxuiTextPictures  & GetPictures () const { return m_pictures; }

    //  Whether every row of more than one cell fits the text's width with each
    //  cell at its natural width, so no cell wraps: false for a table that
    //  doesn't fit. A row with canWrap isn't checked. True before the text is
    //  measured.
    bool  DoColumnsFit () const;

    //  Whether every row with a shorter form fits the view on one line.
    bool  DoLongRowsFit () const;

    //  The tip of the span drawn at a point, and where the span is on that
    //  line. Empty when no span with a tip is there.
    std::wstring  GetTipAt (POINT point, RECT & outSpan) const;

    bool  IsInteracting   () const { return m_selection.IsDragging() || m_scroll.IsDragging(); }
    bool  IsOverScrollbar (POINT pt) const override { return m_scroll.IsOverScrollbar (pt); }

    void                Layout            (const RECT & boundsDip, const DxuiDpiScaler & scaler) override;
    void                Paint             (IDxuiPainter & painter, IDxuiTextRenderer & text, const IDxuiTheme & theme) override;
    bool                OnMouse           (const DxuiMouseEvent & ev) override;
    bool                TryGetContextMenu (const DxuiContextMenuRequest & request, std::vector<DxuiPopupMenuItem> & outItems, POINT & outAt) override;
    LPCWSTR             GetCursorForPoint (POINT clientPx) const override;
    bool                ShowScrollbarMenu (HWND hwnd, POINT pt) override { return DxuiScrollbar::ShowMenu (hwnd, pt, m_scroll.GetScrollbarMenu (pt)); }
    bool                OnKey             (const DxuiKeyEvent & ev) override { return m_scroll.OnKey (ev); }
    bool                QueryCommand      (DxuiStandardCommand command, bool & outEnabled) const override;
    bool                InvokeCommand     (DxuiStandardCommand command) override;
    DxuiAccessibleRole  GetAccessibleRole () const override { return DxuiAccessibleRole::Custom; }
    std::wstring        GetAccessibleName () const override { return L"Text"; }

private:
    static constexpr int  s_kPadDip             = 6;
    static constexpr int  s_kScrollbarWidthDip  = 10;


    //  IDxuiTextGeometry: the bounds and the place of the text in them.
    const RECT           & GetViewBounds  () const override { return m_boundsDip; }
    POINT                  GetTextOrigin  () const override { return POINT { m_boundsDip.left + m_scaler.ToPx (s_kPadDip), m_boundsDip.top + m_scaler.ToPx (s_kPadDip) }; }
    int                    GetTextColumns (bool scrollbar) const override;
    int                    GetPadPx       () const override { return m_scaler.ToPx (s_kPadDip); }
    int                    GetBarWidthPx  () const override { return m_scaler.ToPx (s_kScrollbarWidthDip); }
    const DxuiDpiScaler  & GetScaler      () const override { return m_scaler; }

    void  Rebuild        ();
    void  EnsureCellSize (IDxuiTextRenderer & text, const IDxuiTheme & theme);
    int   GetLinkRowAt   (POINT point) const;

    DxuiTextLayout     m_layout;
    DxuiTextScroll     m_scroll        { m_layout, *this };
    DxuiTextSelection  m_selection     { m_layout, *this, m_scroll };
    DxuiTextPictures   m_pictures      { m_layout, *this, m_scroll };
    DxuiTextPainter    m_painter       { m_layout, *this, m_scroll, m_selection, m_pictures };
    float              m_zoom          = 1.0f;
    float              m_textStrength  = 1.0f;
    HWND               m_hwnd          = nullptr;
    const wchar_t    * m_iconFace      = L"Segoe MDL2 Assets";
    ContextMenuFn      m_contextMenu;
    RowClickFn         m_onRowClick;
    int                m_pressedLink   = -1;     // the link row a press began on, or -1
    DxuiDpiScaler      m_scaler;

    //  The line to put back after a zoom, and its distance from the text's top,
    //  until the text is laid out again at the new size.
    struct ZoomAnchor
    {
        DxuiTextLayout::Line  line;
        int                   offsetPx = 0;
    };

    std::optional<ZoomAnchor>  m_zoomAnchor;
};
