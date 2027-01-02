#pragma once

#include "Pch.h"

#include "CassoExplorer/Window/DriveCellTips.h"





////////////////////////////////////////////////////////////////////////////////
//
//  DiskPictureMark
//
////////////////////////////////////////////////////////////////////////////////

enum class DiskPictureMark : Byte
{
    Empty,
    Good,
    Recovered,
    Weak,
    Bad
};





////////////////////////////////////////////////////////////////////////////////
//
//  DiskPictureCell
//
//  One sector: its mark, whether it was read just now, whether it is being read
//  again, whether it is one of the highlighted sectors, and whether it is
//  outlined because another picture has the same mark there.
//
////////////////////////////////////////////////////////////////////////////////

struct DiskPictureCell
{
    DiskPictureMark  mark          = DiskPictureMark::Empty;
    bool             isFresh       = false;
    bool             isRetried     = false;
    bool             isHighlighted = false;
    bool             isCommon      = false;

    bool  operator== (const DiskPictureCell &) const = default;
};





////////////////////////////////////////////////////////////////////////////////
//
//  DiskPictureArea
//
//  A part of the disk with a dashed outline and a label: its tracks, and the
//  part of a turn from startTurn, clockwise.
//
////////////////////////////////////////////////////////////////////////////////

struct DiskPictureArea
{
    int           firstTrack = 0;
    int           lastTrack  = 0;
    double        startTurn  = 0.0;
    double        sweep      = 0.0;
    std::wstring  label;
};





////////////////////////////////////////////////////////////////////////////////
//
//  DiskPicturePalette
//
////////////////////////////////////////////////////////////////////////////////

struct DiskPicturePalette
{
    uint32_t  good      = 0;
    uint32_t  fresh     = 0;
    uint32_t  weak      = 0;
    uint32_t  bad       = 0;
    uint32_t  highlight = 0;
};





////////////////////////////////////////////////////////////////////////////////
//
//  DiskPicture
//
//  A disk seen from above: a ring for each track, track 0 at the edge, and a
//  cell for each sector, at its angle on the disk. A track with no sector read
//  is a plain ring, since the angles of its sectors are unknown. Turns are
//  clockwise from the top. The head is at the bottom, on an arm from the edge.
//
//  With SetGridShown the same cells are a flat map, with a column for each
//  track and a row for each sector.
//
//  Each cell has a tooltip, and the arrow keys, Home, and End select a cell
//  when the control has the keyboard: Left and Right change the track, and Up
//  and Down the sector.
//
//  A sector that is no longer fresh fades to the color of its mark, and the
//  head slides to its track. With Windows animations off both change at once.
//  The dashes of an area's outline move clockwise around it. They don't move with
//  Windows animations off.
//
////////////////////////////////////////////////////////////////////////////////

class DiskPicture : public IDxuiControl, public IDriveTipCells
{
public:
    static constexpr int      kTrackCount       = 35;
    static constexpr int      kSectorsPerTrack  = 16;
    static constexpr size_t   kCellCount        = (size_t) kTrackCount * kSectorsPerTrack;
    static constexpr int      kNoTrack          = -1;
    static constexpr int      kFadeMs           = 400;
    static constexpr int      kHeadMs           = 120;
    static constexpr int      kDashMs           = 1000;

    using CellList  = std::array<DiskPictureCell, kCellCount>;
    using TurnList  = std::array<double, kTrackCount>;
    using TextFn    = std::function<std::wstring (int track, int sector)>;
    using PaletteFn = std::function<DiskPicturePalette (const IDxuiTheme & theme)>;
    using NowFn     = std::function<int64_t()>;

    DiskPicture();

    void  SetCells      (const CellList & cells);
    void  SetTurns      (const TurnList & turns) { m_turns = turns; }

    //  The part of a turn from one sector to the next. What is left of the turn
    //  is a gap after the last sector.
    void  SetSectorTurn (double turn) { m_sectorTurn = turn; }

    void  SetAreas      (const std::vector<DiskPictureArea> & areas) { m_areas = areas; }

    //  The track the head is on, or kNoTrack for no head.
    void  SetHead       (int track);
    void  SetGridShown  (bool isShown);
    void  SetText       (TextFn fn)    { m_getText    = std::move (fn); }
    void  SetPalette    (PaletteFn fn) { m_getPalette = std::move (fn); }

    //  The clock and the animation setting, for the tests.
    void  SetNow        (NowFn fn)     { m_now = std::move (fn); }
    void  SetAnimated   (bool isAnimated) { m_isAnimated = isAnimated; }

    bool                                  IsGridShown () const { return m_isGrid; }

    //  True with an outline to move, so the picture has to be painted again.
    bool                                  HasMotion   () const { return m_isAnimated && !m_isGrid && !m_areas.empty(); }
    const CellList                      & GetCells    () const { return m_cells; }
    const std::vector<DiskPictureArea>  & GetAreas    () const { return m_areas; }
    DriveCellTips                       & GetTips     ()       { return m_tips; }

    //  The center of a cell, in pixels.
    POINT  GetCellCenter (int track, int sector) const;

    //  The sign of a recovered, a weak, or a bad cell, drawn up to `size` from the point.
    static uint32_t  GetMarkColor (DiskPictureMark mark, const DiskPicturePalette & palette);

    void  Layout         (const RECT & boundsPx, const DxuiDpiScaler & scaler) override;
    void  Paint          (IDxuiPainter & painter, IDxuiTextRenderer & text, const IDxuiTheme & theme) override;
    bool  OnMouse        (const DxuiMouseEvent & ev) override { m_tips.HandleMouse (ev); return false; }
    bool  OnKey          (const DxuiKeyEvent & ev) override   { return m_tips.HandleKey (ev); }
    void  OnFocusChanged (bool isFocused) override            { m_tips.HandleFocus (isFocused, IsFocusCueVisible()); }

    std::wstring  GetAccessibleName () const override { return m_tips.GetSelectedText(); }

    int           GetTipCols     () const override { return kTrackCount; }
    int           GetTipRows     () const override { return kSectorsPerTrack; }
    RECT          GetTipRect     (int col, int row) const override;
    std::wstring  GetTipText     (int col, int row) const override;
    bool          TryFindTipCell (POINT point, int & outCol, int & outRow) const override;

private:
    //  Shares of the disk's radius.
    static constexpr float    kEdgeShare        = 0.987f;
    static constexpr float    kOuterShare       = 0.953f;
    static constexpr float    kPitchShare       = 0.0212f;
    static constexpr float    kThickShare       = 0.0160f;
    static constexpr float    kHubShare         = 0.193f;

    static constexpr double   kTwoPi            = 6.283185307179586;
    static constexpr double   kCellGapTurn      = 0.0028;
    static constexpr double   kMaxArcTurn       = 0.24;
    static constexpr double   kHeadTurn         = 0.5;
    static constexpr double   kAreaMarginTurn   = 0.01;
    static constexpr float    kEyePx            = 1.0e6f;
    static constexpr float    kDashDip          = 5.0f;
    static constexpr double   kDashShare        = 0.6;
    static constexpr float    kOutlineEdgeDip   = 1.0f;
    static constexpr float    kAreaLineDip      = 1.5f;
    static constexpr float    kCommonLineDip    = 1.0f;
    static constexpr float    kLabelFontDip     = 12.0f;
    static constexpr float    kLabelPadDip      = 6.0f;
    static constexpr float    kLabelHeightDip   = 20.0f;
    static constexpr float    kLabelRadiusDip   = 4.0f;
    static constexpr float    kArmWidthDip      = 4.0f;
    static constexpr float    kHeadWidthDip     = 16.0f;
    static constexpr float    kHeadHeightDip    = 10.0f;
    static constexpr float    kGridLabelDip     = 20.0f;
    static constexpr float    kGridTopDip       = 16.0f;
    static constexpr float    kGridFontDip      = 11.0f;
    static constexpr float    kGridGapDip       = 1.0f;
    static constexpr float    kGridRadiusDip    = 2.0f;
    static constexpr int      kGridLabelEvery   = 5;
    static constexpr uint32_t kDarkArgb         = 0xFF10151B;
    static constexpr uint32_t kLightArgb        = 0xFFFFFFFF;

    int64_t   GetNow        () const { return m_now ? m_now() : (int64_t) GetTickCount64(); }
    float     GetRadius     () const;
    float     GetTrackOuter (float track) const;
    double    GetCellTurn   (int track, int sector) const;
    uint32_t  GetCellColor  (size_t at, const DiskPicturePalette & palette, const IDxuiTheme & theme, int64_t now) const;
    float     GetHeadTrack  (int64_t now) const;
    bool      IsTrackEmpty  (int track) const;
    void      GetPoint      (float radius, double turn, float & outX, float & outY) const;

    void  PaintDisk       (IDxuiPainter & painter, IDxuiTextRenderer & text, const IDxuiTheme & theme, const DiskPicturePalette & palette);
    void  PaintGrid       (IDxuiPainter & painter, IDxuiTextRenderer & text, const IDxuiTheme & theme, const DiskPicturePalette & palette);
    void  PaintEmptyRing  (IDxuiPainter & painter, const IDxuiTheme & theme, int track) const;
    void  PaintCellFrame  (IDxuiPainter & painter, int track, int sector, float linePx, uint32_t color) const;
    void  PaintArea       (IDxuiPainter & painter, IDxuiTextRenderer & text, const DiskPictureArea & area, double phase) const;
    void  PaintArc        (IDxuiPainter & painter, float radius, double from, double to, float linePx, uint32_t color) const;
    void  PaintDashedArc  (IDxuiPainter & painter, float radius, double startTurn, double sweep, float linePx, double phase) const;
    void  PaintDashedEnd  (IDxuiPainter & painter, float from, float to, double turn, float linePx, double phase) const;
    void  PaintHead       (IDxuiPainter & painter, const IDxuiTheme & theme, const DiskPicturePalette & palette, int64_t now) const;

    //  Each dash of a line of `count`, as its start and its end in dashes from
    //  the line's start. `phase` is how far they have moved, from 0 to 1.
    using DashFn = std::function<void (double from, double to)>;
    static void  ForEachDash (int count, double phase, const DashFn & fn);

    DxuiDpiScaler                    m_scaler;
    CellList                         m_cells      = {};
    TurnList                         m_turns      = {};
    double                           m_sectorTurn = 1.0 / kSectorsPerTrack;
    std::array<int64_t, kCellCount>  m_settledMs  = {};
    std::vector<DiskPictureArea>     m_areas;
    TextFn                           m_getText;
    PaletteFn                        m_getPalette;
    NowFn                            m_now;
    DriveCellTips                    m_tips       { *this };
    int                              m_head       = kNoTrack;
    float                            m_headFrom   = 0.0f;
    int64_t                          m_headMs     = 0;
    bool                             m_isGrid     = false;
    bool                             m_isAnimated = true;
};

