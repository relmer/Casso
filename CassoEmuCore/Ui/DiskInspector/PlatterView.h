#pragma once

#include "Pch.h"

#include "Ui/DiskInspector/InspectorView.h"
#include "Ui/DiskInspector/PlatterGeometry.h"
#include "Ui/DiskInspector/PlatterRenderer.h"


class InspectorMarquee;
class PlatterOverlays;
class InspectorTip;





////////////////////////////////////////////////////////////////////////////////
//
//  PlatterView
//
//  The platter: its rings drawn on the GPU by PlatterRenderer, then over
//  them the hub, the index mark, the line at the head's limit, and outlines
//  around the ring under the pointer and, more strongly, the selected ring
//  (FR-022, FR-023, FR-028). The wheel zooms about the pointer, a drag pans,
//  a click selects the quarter track and the sector whose field is under
//  the pointer, and a double-click zooms to the field under the pointer.
//
////////////////////////////////////////////////////////////////////////////////

class PlatterView : public InspectorView
{
public:

    explicit PlatterView (InspectorViewContext & context);
    ~PlatterView () override;

    void  Paint              (IDxuiPainter & painter, IDxuiTextRenderer & text, const IDxuiTheme & theme) override;
    void  PaintSweep         (IDxuiPainter & painter, const IDxuiTheme & theme) override;
    bool  OnMouse            (const DxuiMouseEvent & ev) override;
    bool  GetTooltip         (POINT pointPx, std::wstring & outText, RECT & outAnchorPx) const override;
    bool  GetTooltipSwatches (POINT pointPx, vector<DxuiTooltipSwatch> & outSwatches) const override;
    bool  BuildTipFor        (POINT pointPx, const InspectorViewContext & context, InspectorTip & outTip) const;

    PlatterRenderer  & GetRenderer     ()       { return m_renderer; }
    PlatterHit         HitTest         (POINT pointPx) const;
    bool               IsEcho          (int quarterTrack) const;
    bool               IsDragging      () const { return m_isPanning || m_isTilting; }
    void               ZoomBy          (double factor, POINT anchorPx);
    void               ZoomAboutCenter (double factor);
    void               StepZoom        (int steps);
    void               StepZoomAt      (int steps, POINT anchorPx);
    vector<double>     GetZoomStops    () const;
    //  Where the head's bullseye is drawn, or false when there is no head.
    bool  GetHeadPoint      (POINT & outPointPx) const;
    void  SetAlignmentShown (bool isShown) { m_isAlignmentShown = isShown; }

    //  Zooms to the boxed issues, or leaves the view alone when there are none.
    void  FitIssues ();

    //  Whether red issue boxes are on screen, pulsing.
    bool  IsPulsing () const;

    //  Whether the disk has any issue for the issues overlay to box.
    bool  HasIssues () const;

    //  Whether the selected ring is outlined; off for the preview's thumbnail.
    void  SetSelectionShown (bool isShown) { m_isSelectionShown = isShown; }

private:
    friend class PlatterOverlays;

    struct RingTurns
    {
        const TrackAnalysis *  of = nullptr;
        vector<double>         nibbles;
        vector<double>         cells;
    };

    void           Draw           (const DxuiCustomDrawArgs & args);
    void           ZoomToFieldAt  (POINT pointPx);
    void           PaintNibbles   (IDxuiPainter & painter, IDxuiTextRenderer & text, const IDxuiTheme & theme, const PlatterPlacement & view);
    void           PaintRing      (IDxuiPainter & painter, IDxuiTextRenderer & text, const IDxuiTheme & theme, const PlatterPlacement & view, int quarterTrack,
                                   const TrackAnalysis & track, const RingTurns & turns, double start, double end);
    static void  ShadeArc         (IDxuiPainter & painter, const PlatterPlacement & view, double a, double b, double r0, double r1, uint32_t argb, int hardEdges = 0);
    bool         IsSelectedNibble (int quarterTrack, int nibble) const;
    int          GetOtherNibble   (int quarterTrack, int nibble) const;
    int          GetOtherBit      (const TrackAnalysis & track, int quarterTrack, uint32_t cell) const;
    static void  DrawRadial       (IDxuiPainter & painter, const PlatterPlacement & view, double turn, double r0, double r1, float thicknessPx, uint32_t argb);
    void           DrawUpright    (IDxuiTextRenderer & text, const PlatterPlacement & view, double turn, double radius, const std::wstring & value, float widthPx,
                                   float textPx, uint32_t argb, float dyPx = 0.0f) const;
    void           DrawTag        (IDxuiTextRenderer & text, const IDxuiTheme & theme, const PlatterPlacement & view, double turn, double radius,
                                   const std::wstring & value, float textPx, float dyPx = 0.0f, uint32_t argb = 0) const;
    void           DrawAddressBlock (IDxuiTextRenderer & text, const IDxuiTheme & theme, const PlatterPlacement & view, const TrackAnalysis & track,
                                     const RingTurns & turns, int body, int lap, double radius, float textPx, uint32_t ink) const;
    bool                           BuildTip          (POINT pointPx, InspectorTip & outTip) const;
    bool                           IsShowingValues   (const PlatterPlacement & view, int quarterTrack) const;
    bool                           IsShowingTicks    (const PlatterPlacement & view, int quarterTrack) const;
    bool                           IsShowingBits     (const PlatterPlacement & view, int quarterTrack) const;
    const TrackAnalysis          * GetRingTrack      (int quarterTrack) const;
    const RingTurns              & GetRingTurns      (int slot, const TrackAnalysis & track) const;
    void                           PaintDisk         (IDxuiPainter & painter, const IDxuiTheme & theme, const PlatterPlacement & view, bool isStill);
    void                           PaintHead         (IDxuiPainter & painter, const IDxuiTheme & theme, const PlatterPlacement & view) const;
    static void                    GetHeadPlace      (const PlatterPlacement & view, double radius, float drop, float along, float across, float & outX, float & outY);
    void                           PaintIndexLabel   (IDxuiPainter & painter, IDxuiTextRenderer & text, const IDxuiTheme & theme, const PlatterPlacement & view) const;
    static void                    PaintHeadShape    (IDxuiPainter & painter, const PlatterPlacement & view, double radius, float drop, float tip, float hole, float reach, uint32_t argb, float line, uint32_t edge);
    bool                           IsIndexStill      (const PlatterPlacement & view);
    bool                           IsIndexLabelClear (const PlatterPlacement & view, float cx, float cy, float w, float h) const;
    static std::array<float, 4>    GetPlaneMap       (const PlatterPlacement & view, double dx, double dy, float & outX, float & outY);
    bool                           OnTiltMouse       (const DxuiMouseEvent & ev);
    void                           OutlineRing       (IDxuiPainter & painter, const PlatterPlacement & view, int quarterTrack, float thicknessPx, uint32_t argb) const;
    static void                    OutlineCircle     (IDxuiPainter & painter, float cx, float cy, float radius, float thicknessPx, uint32_t argb);

    //  A circle on the disk around its center: round in the flat view, and
    //  drawn through Project in the tilted one.
    static void    StrokeDiskCircle (IDxuiPainter & painter, const PlatterPlacement & view, float radiusPx, float thicknessPx, uint32_t argb);
    static void    FillDiskCircle   (IDxuiPainter & painter, const PlatterPlacement & view, float radiusPx, uint32_t argb);

    //  How many pixels one pixel of the flat disk at a point is drawn as,
    //  the smaller of along the ring and across it; 1 in the flat view.
    PlatterPlacement           MakeView    () const;
    InspectorViewModel::Point  ToViewPoint (POINT pointPx) const;

    PlatterRenderer                   m_renderer;
    bool                              m_isRendererReady  = false;
    bool                              m_isAlignmentShown = false;
    bool                              m_isSelectionShown = true;
    bool                              m_isPressed        = false;
    bool                              m_isPanning        = false;
    PlatterPlacement                  m_indexView;
    int64_t                           m_indexMovedMs     = 0;
    bool                              m_isTilting        = false;
    bool                              m_isTiltOn         = false;
    double                            m_tiltDx           = 0.0;
    double                            m_tiltDy           = 0.0;
    double                            m_pressTilt        = 0.0;
    POINT                             m_tiltAt           = {};
    POINT                             m_pressAt          = {};
    POINT                             m_lastAt           = {};
    int64_t                           m_lastClickMs      = 0;
    int                               m_hoverRing        = -1;
    mutable vector<RingTurns>         m_ringTurns;
    std::unique_ptr<PlatterOverlays>  m_overlays;
};
