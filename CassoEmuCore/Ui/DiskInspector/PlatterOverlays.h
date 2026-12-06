#pragma once

#include "Pch.h"

#include "Ui/DiskInspector/PlatterView.h"
#include "Ui/DiskInspector/SectorAccess.h"

class InspectorMarquee;





////////////////////////////////////////////////////////////////////////////////
//
//  PlatterOverlays
//
//  What the platter draws over its rings: the Files overlay and the selected
//  file's marquee, the issues, the differences, Find's hits, the reads, the alignment
//  marks, and the selected sector's arc (FR-031, FR-090, FR-121, FR-056). It
//  draws through its view's placement and ring timing.
//
////////////////////////////////////////////////////////////////////////////////

class PlatterOverlays
{
public:
    //  A data field of the selected file on a whole track's rings, between
    //  two turns; `b` passes 1 when the field crosses the index.
    struct FileArc
    {
        int     wholeTrack = 0;
        double  a          = 0;
        double  b          = 0;
    };

    //  A problem the issues overlay boxes: a stretch of a whole track's ring
    //  between two turns, its box color, and the text its tooltip shows.
    struct Issue
    {
        int           quarterTrack = 0;
        double        start        = 0;
        double        end          = 0;
        uint32_t      argb         = 0;
        std::wstring  text;
    };

    explicit PlatterOverlays (PlatterView & view) : m_view (view) {}

    void                                 PaintFiles       (IDxuiPainter & painter, const IDxuiTheme & theme, const PlatterPlacement & view);
    void                                 PaintDiffs       (IDxuiPainter & painter, const PlatterPlacement & view);
    void                                 PaintIssues      (IDxuiPainter & painter, const PlatterPlacement & view) const;
    void                                 GetIssues        (vector<Issue> & outIssues) const;
    bool                                 HasIssues        () const;

    //  Whether the last paint drew a red issue box, which pulses.
    bool                                 HasErrorIssues   () const { return m_hasErrors; }
    void                                 PaintHits        (IDxuiPainter & painter, const PlatterPlacement & view);
    void                                 PaintAlignment   (IDxuiPainter & painter, const IDxuiTheme & theme, const PlatterPlacement & view);
    void                                 PaintAccess      (IDxuiPainter & painter, const PlatterPlacement & view, AccessKind kind) const;
    void                                 DimForAccess     (IDxuiPainter & painter, const PlatterPlacement & view) const;
    static uint32_t                      GetHeatColor     (uint32_t rgb, uint32_t count, uint32_t most);
    static const DiskAccessLog::Spans  & GetSpans         (const DriveAccess & access, AccessKind kind);
    void                                 PaintSelectedArc (IDxuiPainter & painter, const IDxuiTheme & theme, const PlatterPlacement & view) const;
    void                                 GetFileArcs      (vector<FileArc> & outArcs) const;
    void                                 DimOutsideFile   (IDxuiPainter & painter, const PlatterPlacement & view, const vector<FileArc> & arcs) const;
    void                                 PaintMarquee     (IDxuiPainter & painter, const PlatterPlacement & view, const vector<FileArc> & arcs) const;
    bool                                 IsOverSelection  (const PlatterPlacement & view, POINT pointPx) const;

private:
    //  The stretches of a range of turns in view: at most one a turn for the
    //  turns either side of the view's.
    struct VisibleParts
    {
        std::array<std::pair<double, double>, 5>  parts = {};
        size_t                                    count = 0;

        const std::pair<double, double> *  begin () const { return parts.data(); }
        const std::pair<double, double> *  end   () const { return parts.data() + count; }
    };

    void                               OutlineIssue       (IDxuiPainter & painter, const PlatterPlacement & view, int quarterTrack, double start, double end, uint32_t argb) const;
    void                               PaintArcMark       (IDxuiPainter & painter, const PlatterPlacement & view, int quarterTrack, double start, double end, bool isSelected) const;
    void                               GetMarkBand        (const PlatterPlacement & view, int quarterTrack, double & outR0, double & outR1) const;
    RECT                               GetArcBox          (const PlatterPlacement & view, double start, double end, double r0, double r1) const;
    static void                        GetDiffTurns       (const Difference & difference, bool isSecondImage, const TrackAnalysis & track, const PlatterView::RingTurns & turns, double & outA, double & outB);
    void                               ShadeRingArc       (IDxuiPainter & painter, const PlatterPlacement & view, double a, double b, double r0, double r1, uint32_t argb) const;
    void                               ShadeTrackField    (IDxuiPainter & painter, const PlatterPlacement & view, double a, double b, int ring, uint32_t argb) const;
    VisibleParts                       GetVisibleParts    (const PlatterPlacement & view, double a, double b) const;
    bool                               IsBandVisible      (const PlatterPlacement & view, double r0, double r1) const;
    bool                               IsPieceVisible     (const PlatterPlacement & view, double a, double b, double r0, double r1) const;
    void                               DrawMarqueeArc     (const InspectorMarquee & marquee, IDxuiPainter & painter, const PlatterPlacement & view, double a, double b, double r) const;
    void                               DrawMarqueeClear   (const InspectorMarquee & marquee, IDxuiPainter & painter, const PlatterPlacement & view, double a, double b, double r) const;
    double                             GetClearTurn       (const PlatterPlacement & view, double turn, double inner, double outer) const;
    bool                               GetSelectionBorder (const PlatterPlacement & view, double & outStart, double & outEnd, double & outR0, double & outR1) const;

    PlatterView       & m_view;

    //  The view's turns, as GetVisibleParts last found them.
    mutable PlatterPlacement  m_turnsView    = {};
    mutable RECT              m_turnsBounds  = {};
    mutable double            m_turnsStart   = 0;
    mutable double            m_turnsEnd     = 1;
    mutable bool              m_isTurnsPart  = false;
    mutable bool              m_hasTurns     = false;
    mutable bool              m_hasErrors    = false;   // the last paint drew a red issue box
};
