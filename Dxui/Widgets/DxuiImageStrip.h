#pragma once

#include "Pch.h"
#include "DxuiToolbar.h"
#include "DxuiStripMarks.h"
#include "IDxuiImageStripSource.h"
#include "IDxuiImageStripPreviewHost.h"
#include "DxuiImageStripPreview.h"
#include "DxuiTooltip.h"



class DxuiHwndSource;





////////////////////////////////////////////////////////////////////////////////
//
//  DxuiImageStrip
//
//  A row of pictures as a toolbar entry: cells as thick as the entry, each
//  as long as its picture's aspect ratio makes it, laid end to end from the
//  leading edge with no gap between them, as many as fit whole. Docked
//  against a side, the toolbar stands the entry on end and the cells run top
//  to bottom. An IDxuiImageStripSource supplies the pictures.
//
//  Every pixel along the pictures is a point of its own, an offset in cells
//  from the leading edge. The pointer over a cell has a thin gray line at the
//  point under it, the playhead line's lighter form, shows the source's
//  labels for that point above and below the pictures of a strip lying down,
//  where they do not overlap the playhead line's own, and shows the cell's full-size picture in a popup
//  beside the strip, past the labels and centered on the pointer as it
//  moves: the picture's own pixels, scaled for the window's DPI, in a popup
//  that takes neither focus nor the pointer. A click goes to the source with
//  the cell and the point under the pointer. The source's playhead line is
//  dragged pixel by pixel, with the resize cursor over its grip and through
//  the drag. The labels at the strip's two ends are buttons, with the
//  toolbar's hover and pressed chrome, a tip each and a click of their own.
//
//  From the keyboard, Tab stops on the leading label, the pictures, each mark
//  with rows and the trailing label. On the pictures, Left and Right move the
//  point a cell, with its labels and preview, Home and End move it to the
//  ends, and Enter or Space is a click there. Enter or Space clicks an end
//  label, and opens a mark's rows, as Down does.
//
//  The host calls Sync once a frame, so a preview the source had not drawn
//  yet appears when it has, and keeps its popup host current as the toolbar
//  docks and floats.
//
////////////////////////////////////////////////////////////////////////////////

class DxuiImageStrip : public IDxuiToolbarCustomEntry,
                       private IDxuiImageStripPreviewHost
{
public:
    //  Room the entry asks for when the host gives it no length of its own.
    static constexpr int  kDefaultLengthDp = 480;

    ~DxuiImageStrip() override;

    //  The flyout and the preview of the old source close first, so change it
    //  before the old source is destroyed.
    void  SetSource        (IDxuiImageStripSource * source);
    void  SetAspect        (float widthOverHeight)          { m_aspect = widthOverHeight; m_marks.GetFlyout().SetAspect (widthOverHeight); }
    void  SetPopupHost     (DxuiHwndSource * host);

    //  The length the entry asks for, in pixels; 0 asks for kDefaultLengthDp.
    void  SetPreferredLengthPx (int lengthPx)                { m_preferredPx = lengthPx; }

    //  Room kept above and below the pictures of a strip lying down, for the
    //  labels of the source's playhead line and its leading end.
    void  SetLabelRoomDp   (float roomDp)                   { m_labelRoomDp = roomDp; }

    //  The playhead's and the pointer's labels in balloons above and below a
    //  strip lying down, outside its bounds, in place of the label room.
    void  SetLabelsOutside (bool isOutside)                 { m_isLabelsOutside = isOutside; }

    //  Text in the leading room in place of the leading label, lying down
    //  with the labels outside. The leading label is then drawn in a box
    //  over the first picture, centered top to bottom. It fades out as the
    //  pointer nears it, since the pointer's own label has the time there,
    //  and back in as the pointer moves away.
    void  SetLeadingCaption (const std::wstring & caption)  { m_leadCaption = caption; }

    //  The end labels of a strip lying down in a row under the pictures, the
    //  leading one under the first picture and aligned to its left edge, the
    //  trailing one under the last and aligned to its right edge, in place of
    //  beside the pictures.
    void  SetEndLabelsBelow (bool isBelow)                  { m_isEndLabelsBelow = isBelow; }

    //  Measures the labels at the strip's two ends, which sit beside the
    //  pictures of a strip lying down, and above and below those of a strip
    //  standing up.
    void  SetTextRenderer  (IDxuiTextRenderer * text)       { m_text = text; }

    //  Whether a label at either end has grown past the room the last layout
    //  kept for it, so the strip needs laying out again.
    bool  HasOutgrownLabelRoom ();

    RECT  GetPicturesRect  () const { return m_rc; }

    RECT  GetLeadingLabelRect  () const { return m_lead; }
    RECT  GetTrailingLabelRect () const { return m_trail; }

    bool  IsDraggingPlayhead () const { return m_isDragging; }

    //  How far either side of the playhead line a press takes hold of it.
    static constexpr float  kPlayheadGripDip = 9.0f;

    //  Whether a point along the strip is close enough to the line to grab it.
    static bool  IsOnPlayhead  (int along, float lineAlong, float gripPx);

    //  The offset in cells from the leading edge of a point, every pixel along
    //  the pictures its own, the first the leading end and the last the
    //  trailing end; and where along the strip an offset lies, in pixels.
    float  GetOffsetAt     (int x, int y) const;
    float  GetLineAlong    (float offset) const;

    int   GetCellCount     () const { return m_count; }
    int   GetHoveredCell   () const { return m_hovered; }
    bool  IsPreviewShown   () const { return m_preview.IsShown(); }

    //  The marks' badges as the last paint placed them, and the flyout a mark
    //  with rows opens.
    const std::vector<DxuiStripMarks::Badge> &  GetMarkBadges () const { return m_marks.GetBadges(); }
    DxuiStripFlyout                          &  GetFlyout     ()       { return m_marks.GetFlyout(); }
    const DxuiStripFlyout                    &  GetFlyout     () const { return m_marks.GetFlyout(); }

    //  Where the preview opens against, in screen pixels: the strip and its
    //  balloons, so the preview clears them on either side; and a balloon's
    //  height.
    RECT  GetPreviewAnchor () const { return GetPreviewAnchorFor (m_preview.GetSizeDip()); }
    int   GetBalloonPx     (const DxuiDpiScaler & scaler) const;

    //  The balloon above the strip and the one below, shown with the labels
    //  outside.
    const DxuiTooltip & GetTopBalloon    () const { return m_topLabel;    }
    const DxuiTooltip & GetBottomBalloon () const { return m_bottomLabel; }

    //  The popup's size: the picture and the frame's padding on each side.
    SIZE  GetPreviewSizeDip () const { return m_preview.GetSizeDip(); }

    //  Where the preview's popup sits on screen, empty with none up, and
    //  the picture it shows.
    RECT                                  GetPreviewRectPx () const { return m_preview.GetRectPx(); }
    const IDxuiImageStripSource::Image &  GetShownPreview  () const { return m_preview.GetShownImage(); }

    void  Sync             ();
    void  HidePreview      ();

    //  The cell's length along the strip that keeps the picture's aspect for a
    //  strip `thicknessPx` thick, the whole number of such cells nearest to
    //  filling `lengthPx`, where cell `index` of `count` lies in `rc` (the
    //  last reaching the far edge), and which cell a point is over (-1 for none).
    static int   GetCellLength (int thicknessPx, float aspect, bool vertical);
    static int   GetCellCount  (int lengthPx, int cellPx);
    static RECT  GetCellRect   (const RECT & rc, int index, int count, int cellPx, bool vertical);
    static int   HitTestCell   (const RECT & rc, int count, int cellPx, bool vertical, int x, int y);

    int              GetWidthPx    (bool labeled, const DxuiDpiScaler & scaler, IDxuiTextRenderer * text) const override;
    int              GetMinWidthPx (bool labeled, const DxuiDpiScaler & scaler, IDxuiTextRenderer * text) const override;
    void             Layout        (const RECT & rc, bool labeled, const DxuiDpiScaler & scaler) override;
    void             Paint         (IDxuiPainter      & painter,
                                    IDxuiTextRenderer & text,
                                    const IDxuiTheme  & theme,
                                    bool                hovered,
                                    bool                pressed,
                                    bool                labeled) override;
    const wchar_t *  GetTooltipAt  (int x, int y, RECT & anchor) const override;
    bool             OnClick       (int x, int y) override;
    bool             OnMouseMove   (int x, int y) override;
    bool             OnLButtonDown (int x, int y) override;
    void             OnMouseLeave  () override;
    void             OnLButtonUp   (int x, int y) override;
    LPCWSTR          GetCursorAt   (int x, int y) const override;

    void             OnFocusEntered  (bool forward) override;
    void             OnFocusLeft     () override;
    bool             OnFocusKey      (const DxuiKeyEvent & ev) override;
    bool             TryGetFocusRect (RECT & outRect) const override;

private:
    static constexpr float  kDefaultAspect    = 560.0f / 384.0f;
    static constexpr float  kMarkerDip        = 4.0f;
    static constexpr int    kMinThicknessPx   = 1;
    static constexpr float  kPlayheadDip      = 3.0f;
    static constexpr float  kLineReachDip     = 4.0f;   // how far the line runs past the pictures
    static constexpr float  kLabelFontDip     = 11.0f;
    static constexpr float  kLabelPadDip      = 3.0f;
    static constexpr float  kSidePadDip       = 6.0f;
    static constexpr float  kCornerFadeDip    = 48.0f;  // how far from the corner label the pointer starts to fade it
    static constexpr float  kLiveDotDip       = 6.0f;
    static constexpr float  kHoverLineDip     = 1.0f;   // the line at the pointer, thinner than the playhead's

    //  The corner label's shadow: the label in near-black, one pixel out in
    //  each of the eight directions, under the label itself.
    static constexpr uint32_t  kShadowArgb        = 0xE0000000u;
    static constexpr POINT     s_kShadowOffsets[] = { { -1, -1 }, { 0, -1 }, { 1, -1 }, { -1, 0 }, { 1, 0 }, { -1, 1 }, { 0, 1 }, { 1, 1 } };

    //  The end labels, each a button.
    enum class Part { None, Leading, Trailing };

    //  Where Tab stops: each mark is a stop, with the mark's id.
    enum class StopKind { None, Leading, Pictures, Mark, Trailing };

    struct KeyStop
    {
        StopKind  kind   = StopKind::None;
        uint64_t  markId = 0;

        bool operator== (const KeyStop &) const = default;
    };

    std::vector<KeyStop>  GetKeyStops () const;
    KeyStop               FindKeyStop () const;

    void  SetKeyStop        (const KeyStop & stop);
    bool  StepKeyStop       (int dir);
    void  ActivateKeyStop   ();
    bool  MoveKeyPoint      (WPARAM vk);
    void  ShowKeyPoint      ();
    void  HideKeyPoint      ();

    void  SetHovered        (int index);
    Part  HitTestPart       (int x, int y) const;
    bool  IsPartClickable   (Part part) const;
    void  PaintPartChrome   (IDxuiPainter & painter, const IDxuiTheme & theme, const RECT & rc, Part part);
    void  PaintHoverLine    (IDxuiTextRenderer & text, const IDxuiTheme & theme);
    void  ShowOutsideLabels (const IDxuiTheme & theme);
    void  PaintLabelPair    (IDxuiPainter & painter, IDxuiTextRenderer & text, const IDxuiTheme & theme, const std::wstring & top, const std::wstring & bottom, float centerX);
    void  GetLabelSpan      (IDxuiTextRenderer & text, const std::wstring & label, float centerX, float & outLeft, float & outWidth) const;
    void  HideOverlap       (IDxuiTextRenderer & text, std::wstring & label, float centerX, const std::wstring & other, float otherX) const;
    int   GetSideLabelPx    (const std::wstring & label, bool isTrailing) const;
    void  PaintSideLabel    (IDxuiPainter & painter, IDxuiTextRenderer & text, const IDxuiTheme & theme, const std::wstring & label, const RECT & rc, bool isTrailing);
    void  PaintCornerLabel  (IDxuiPainter & painter, IDxuiTextRenderer & text, const IDxuiTheme & theme, const std::wstring & label);

    void  PlaceEndLabelsBelow();

    void  PaintPlayhead     (IDxuiPainter & painter, IDxuiTextRenderer & text, const IDxuiTheme & theme, float offset, const std::wstring & top, const std::wstring & bottom);
    void  PaintLabel        (IDxuiPainter & painter, IDxuiTextRenderer & text, const IDxuiTheme & theme, const std::wstring & label, float centerX, float top, float height);
    void  GetLastCellSpan   (float & outStart, float & outLastPixel) const;
    int   GetCellAtOffset   (float offset) const;
    bool  IsOverPlayhead    (int x, int y, float & outLine) const;

    //  A strip standing up: its end labels above and below the pictures,
    //  and its playhead line's labels beside the line, across the strip.
    int    GetStandingLabelPx          (const std::wstring & label) const;
    float  GetFittedFontPx             (IDxuiTextRenderer & text, const std::wstring & label, float maxWidthPx, float & outWidthPx) const;
    void   PlaceStandingEndLabels      ();
    void   PaintStandingPlayheadLabels (IDxuiPainter & painter, IDxuiTextRenderer & text, const IDxuiTheme & theme, float along, float thick, const std::wstring & top, const std::wstring & bottom);
    void   PaintStandingLabel          (IDxuiPainter & painter, IDxuiTextRenderer & text, const IDxuiTheme & theme, const std::wstring & label, float top, float height);

    RECT                GetPreviewAnchorFor (SIZE sizeDip) const override;
    DxuiPopupPlacement  GetPreviewPlacement () const override { return m_vertical ? DxuiPopupPlacement::Right : DxuiPopupPlacement::Below; }

    IDxuiImageStripSource         * m_source             = nullptr;
    IDxuiTextRenderer             * m_text               = nullptr;
    DxuiHwndSource                * m_popupHost          = nullptr;
    DxuiImageStripPreview           m_preview            { *this };
    DxuiTooltip                     m_topLabel;
    DxuiTooltip                     m_bottomLabel;
    bool                            m_isLabelsOutside    = false;
    std::wstring                    m_leadCaption;
    bool                            m_isEndLabelsBelow   = false;
    bool                            m_isLabelPairPending = false;
    std::wstring                    m_pendingTop;
    std::wstring                    m_pendingBottom;
    float                           m_pendingCenterX     = 0.0f;
    POINT                           m_pointer            = {};   // where the pointer last moved over the strip
    float                           m_aspect             = kDefaultAspect;
    int                             m_preferredPx        = 0;

    DxuiDpiScaler  m_scaler;
    RECT           m_rc           = {};   // the pictures
    RECT           m_outer        = {};   // the whole entry, labels included
    RECT           m_lead         = {};   // the label before the pictures
    RECT           m_trail        = {};   // the label after them
    float          m_labelRoomDp  = 0.0f;
    float          m_dragOffset   = 0.0f;
    bool           m_isDragging   = false;
    bool           m_isClickEaten = false;
    Part           m_hoverPart    = Part::None;
    Part           m_pressPart    = Part::None;
    Part           m_armedPart    = Part::None;   // the label pressed for the click that follows the release
    bool           m_vertical     = false;
    int            m_cellPx       = 0;
    int            m_idealPx      = 0;
    int            m_count        = 0;
    int            m_hovered      = -1;

    mutable std::wstring  m_tip;          // an end label's tip, kept while it shows

    DxuiStripMarks  m_marks;

    KeyStop  m_keyStop;                 // the part with the keyboard focus
    float    m_keyOffset  = 0.0f;       // the point the arrows moved to, in cells
    bool     m_isKeyPoint = false;      // the hover line, labels and preview are at that point, not at the pointer
};
