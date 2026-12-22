#pragma once

#include "Pch.h"

#include "Devices/Disk/Inspector/AddressDecoder.h"
#include "Ui/DiskInspector/StripPaintScene.h"





////////////////////////////////////////////////////////////////////////////////
//
//  StripTrackPainter
//
//  The track strip's nibbles, cells and timing line in the bar, and over
//  the bar the write seam, each sector's bracket and label, and the label
//  of each stretch of one kind.
//
////////////////////////////////////////////////////////////////////////////////

class StripTrackPainter
{
public:
    explicit StripTrackPainter (const StripPaintScene & scene) : m_scene (scene) {}

    float  PaintNibbles       (IDxuiPainter & painter, IDxuiTextRenderer & text, const IDxuiTheme & theme, const TrackAnalysis & track, const StripGeometry & g) const;
    void   PaintSeam          (IDxuiPainter & painter, IDxuiTextRenderer & text, const IDxuiTheme & theme, const TrackAnalysis & track, const StripGeometry & g) const;
    void   PaintLabels        (IDxuiPainter & painter, IDxuiTextRenderer & text, const IDxuiTheme & theme, const TrackAnalysis & track, const StripGeometry & g) const;
    void   PaintStretchLabels (IDxuiTextRenderer & text, const IDxuiTheme & theme, const TrackAnalysis & track, const StripGeometry & g, bool isInLabelRow) const;

private:
    void                 PaintCells           (IDxuiPainter & painter, IDxuiTextRenderer & text, const IDxuiTheme & theme, const TrackAnalysis & track, const StripGeometry & g) const;
    void                 PaintTimingLine      (IDxuiPainter & painter, const IDxuiTheme & theme, const TrackAnalysis & track, const StripGeometry & g, float top, float bottom) const;
    float                GetLabelRowClearance (IDxuiTextRenderer & text, const TrackAnalysis & track, const StripGeometry & g, float x0, float x1, float labelW) const;
    vector<std::pair<float, float>>
                         GetBracketLabelSpans (IDxuiTextRenderer & text, const TrackAnalysis & track, const StripGeometry & g) const;
    bool                 HasNibbleValues      (IDxuiTextRenderer & text, const StripGeometry & g, const NibbleSection & section) const;
    int                  GetOrphanParts       (const TrackAnalysis & track, const StripGeometry & g, int field, std::array<StripSegment, 2> & parts) const;
    void                 PaintOrphanLabels    (IDxuiPainter & painter, IDxuiTextRenderer & text, const IDxuiTheme & theme, const TrackAnalysis & track, const StripGeometry & g,
                                               const vector<float> & starts) const;
    vector<float>        GetLabelStarts       (const TrackAnalysis & track, const StripGeometry & g) const;
    static float         GetLabelRight        (const vector<float> & starts, float x0, float x1);
    void                 PaintDecode          (IDxuiTextRenderer & text, const IDxuiTheme & theme, const std::array<AddressPart, AddressDecoder::kPartCount> & parts,
                                               float x0, float x1, float center, float top, float height, float textPx) const;
    static bool          HasAddressFields     (const TrackAnalysis & track);
    static float         GetValueShare        (const TrackAnalysis & track);
    float                GetSectorLabel       (IDxuiTextRenderer & text, const AnalyzedSector & sector, float widthPx, std::wstring & outLabel) const;
    float                GetFittingLabel      (IDxuiTextRenderer & text, std::initializer_list<std::wstring> labels, float widthPx, std::wstring & outLabel) const;
    static std::wstring  GetNibbleKindLabel   (NibbleKind kind);

    const StripPaintScene  & m_scene;
};
