#pragma once

#include "Pch.h"

#include "CassoExplorer/Window/DriveCellTips.h"
#include "CassoLink/Diagnostics/TrackVerifyTest.h"





////////////////////////////////////////////////////////////////////////////////
//
//  DriveVerifyGrid
//
//  The verify's sectors as a grid: a column for each of the 35 tracks and a
//  row for each of the 16 physical sectors, in the drive test palette
//  (DriveTestTreeModel::GetHealthColor). The track a run is writing or
//  reading is filled and outlined in the bright write or read color. Once the
//  operation ends, a sector that passed is the read color muted, and a track
//  written whose results haven't arrived, such as the neighbor-track check's,
//  is the write color muted. While a run is active, the tracks after the one
//  it is on were last tested in an earlier pass and are faded further.
//  A cell whose color changes fades to it, quickly when a run gets to its
//  track. Neighbor damage is the warning color, a sector that failed in any pass is
//  the error color, and a sector not tested is left empty. Each cell has a
//  tooltip with its result.
//
//  The cells and the gaps between them are whole pixels, so every gap is the
//  same width; the pixels left over are split between the margins. Track
//  numbers run across the top, sector numbers down the left, and a legend of
//  the colors is under the cells.
//
////////////////////////////////////////////////////////////////////////////////

class DriveVerifyGrid : public IDxuiControl, public IDriveTipCells
{
public:
    static constexpr float  kGapDip           = 1.0f;
    static constexpr float  kActiveLineDip    = 2.0f;
    static constexpr float  kRowLabelDip      = 24.0f;
    static constexpr float  kColLabelDip      = 16.0f;
    static constexpr float  kLegendRowDip     = 20.0f;
    static constexpr int    kLegendRows       = 2;
    static constexpr float  kSwatchDip        = 10.0f;
    static constexpr float  kLegendGapDip     = 16.0f;
    static constexpr float  kRadiusDip        = 2.0f;
    static constexpr float  kFontDip          = 11.0f;
    static constexpr int    kTrackLabelEvery  = 5;
    static constexpr int    kSectorLabelEvery = 4;
    static constexpr int    kActiveFadeMs     = 150;

    DriveVerifyGrid();

    //  The sectors as the page model lists them, track by track; an empty
    //  list is every sector not tested.
    void  SetSectors (const std::vector<VerifySector> & sectors);

    //  The track a run is writing or reading, or -1 for none, and a bit for
    //  each track written in this pass whose results haven't arrived.
    void  SetActiveTrack (int track, bool isWriting, uint64_t writtenTracks);

    VerifyResult  GetResult (int track, int sector) const;

    void  Layout  (const RECT & boundsPx, const DxuiDpiScaler & scaler) override;
    void  Paint   (IDxuiPainter & painter, IDxuiTextRenderer & text, const IDxuiTheme & theme) override;
    bool  OnMouse (const DxuiMouseEvent & ev) override { m_tips.HandleMouse (ev); return false; }
    bool  OnKey   (const DxuiKeyEvent & ev) override   { return m_tips.HandleKey (ev); }

    void  OnFocusChanged (bool isFocused) override { m_tips.HandleFocus (isFocused, IsFocusCueVisible()); }

    std::wstring  GetAccessibleName () const override { return m_tips.GetSelectedText(); }

    DriveCellTips  & GetTips () { return m_tips; }
    DxuiColorFade  & GetFade () { return m_fade; }

    int           GetTipCols () const override;
    int           GetTipRows () const override;
    RECT          GetTipRect (int col, int row) const override;
    std::wstring  GetTipText (int col, int row) const override;

private:
    struct Pitch
    {
        int  left   = 0;
        int  top    = 0;
        int  pitchX = 0;
        int  pitchY = 0;
        int  gap    = 0;
    };

    Pitch  GetPitch      () const;
    RECT   GetCellRect   (const Pitch & pitch, int track, int sector) const;
    bool   IsEarlierPass (int track) const;
    bool   GetFill       (int track, int sector, const IDxuiTheme & theme, uint32_t & outFill) const;
    void   PaintLabels   (IDxuiTextRenderer & text, const IDxuiTheme & theme, const Pitch & pitch) const;
    void   PaintLegend   (IDxuiPainter & painter, IDxuiTextRenderer & text, const IDxuiTheme & theme) const;

    DxuiDpiScaler                                            m_scaler;
    std::array<VerifyResult, TrackVerifyTest::kSectorCount>  m_results     {};
    std::array<int, TrackVerifyTest::kSectorCount>           m_failures    {};
    std::array<VerifyResult, TrackVerifyTest::kSectorCount>  m_failed      {};
    DriveCellTips                                            m_tips        { *this };
    int                                                      m_activeTrack = -1;
    bool                                                     m_isWriting   = false;
    uint64_t                                                 m_written     = 0;
    DxuiColorFade                                            m_fade;
};
