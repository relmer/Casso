#pragma once

#include "Pch.h"

#include "Devices/Disk/Inspector/FileMap/FileMap.h"
#include "Ui/DiskInspector/DiskInspectorPalette.h"





////////////////////////////////////////////////////////////////////////////////
//
//  InspectorMarquee
//
//  The marquee around the selected file's sectors (FR-090): dashes in the
//  selection color and its contrasting black or white, marching along the
//  outline, and the color of everything else dimmed by half.
//
////////////////////////////////////////////////////////////////////////////////

class InspectorMarquee
{
public:
    static constexpr float  kDashDip     = 4.0f;
    static constexpr int    kStepMs      = 80;
    //  The time the shimmer's band takes to cross any object, small or
    //  large, from its top left to its bottom right, and the rest between
    //  one sweep and the next.
    static constexpr int    kSweepMs     = 2000;
    static constexpr int    kRestMs      = 6000;
    static constexpr int    kFadeMs      = 200;

    //  The shimmer: its peak alpha; the share of it the glow outside the band
    //  has; the band's width along (x + y), a share of the object's shorter
    //  side within limits in pixels; and how many widths on each side of the
    //  band's center its stripes span.
    static constexpr double  kShimmerPeakAlpha = 150.0;
    static constexpr double  kShimmerGlowShare = 0.2;
    static constexpr double  kShimmerBandShare = 0.6;
    static constexpr double  kShimmerMinBandPx = 12.0;
    static constexpr double  kShimmerMaxBandPx = 160.0;
    static constexpr double  kShimmerReach     = 3.0;

    //  One device pixel at any scale, as thin as the platter's and the grid's
    //  own lines.
    static constexpr float  kThicknessPx = 1.0f;

    //  A stretch of a track between two turns; `b` passes 1 when the
    //  stretch crosses the index.
    struct Span
    {
        double  a = 0;
        double  b = 0;
    };

    InspectorMarquee (const DiskInspectorPalette & palette, float dashPx, float thicknessPx, int64_t nowMs);

    //  The two colors the dashes alternate between, in place of the
    //  selection color and the text color on it.
    void  SetColors (uint32_t argbA, uint32_t argbB) { m_colorA = argbA; m_colorB = argbB; }

    //  Only the parts of segments inside the rectangle are drawn; the rest of
    //  their length counts toward the dash pattern all the same.
    void   SetCullRect (const RECT & rectPx) { m_cull = rectPx; m_isCulled = true; }

    //  A dashed segment whose dashes start at whole multiples of the dash
    //  length along it, counted from `startPx`; returns the distance at its
    //  end, so a polyline's next segment continues the pattern.
    float  DrawLine (IDxuiPainter & painter, float x0, float y0, float x1, float y1, float startPx) const;

    //  The light a selected object shimmers with at a point: white,
    //  brightest in a band at 45 degrees that sweeps across the object's box
    //  from its top left to its bottom right every kSweepMs.
    static uint32_t  GetShimmer (double nowMs, float xPx, float yPx, const RECT & boxPx);

    //  The band alone, with none of the glow: clear away from it, for light
    //  laid over a line.
    static uint32_t  GetShimmerBand (double nowMs, float xPx, float yPx, const RECT & boxPx);

    //  The shimmer painted over a rectangle of an object with the given box,
    //  the band a stripe at 45 degrees.
    static void  PaintShimmer (IDxuiPainter & painter, float x, float y, float w, float h, double nowMs, const RECT & boxPx);

    //  Which of the shimmer PaintShimmer and the platter's selection draw.
    //  The disk inspector paints the glow with the rest of its content and
    //  the band in a later pass over a copy of that content, so a sweep
    //  redraws the band alone. Whole is both at once, for everything else.
    enum class Part
    {
        Whole,
        Glow,
        Band,
    };

    static Part  GetPart   ()           { return s_part; }
    static void  SetPart   (Part part)  { s_part = part; }

    //  The rectangles of what is drawn over the object the band pass is on.
    //  A band that would cross one is left out, as the pass draws over all.
    static void  SetCovers (vector<RECT> coversPx)  { s_covers = std::move (coversPx); }
    static bool  IsCovered (const RECT & rectPx);

    //  The scale for the band's alpha when it is drawn over the glow instead
    //  of with it, so the two layers match one fill of both.
    static double  GetBandAloneScale () { return 1.0 / (1.0 - kShimmerPeakAlpha * kShimmerGlowShare / 255.0); }

    //  The band for an object's box: its width, its center along the box's
    //  diagonal, and its strength at a distance from that center.
    static double  GetBandPx     (const RECT & boxPx);
    static double  GetBandCenter (double nowMs, const RECT & boxPx);
    static double  GetBand       (double distance, const RECT & boxPx);

    //  How far into a sweep the moment is, from 0 at rest to 1 within it,
    //  rising over the sweep's first kFadeMs and falling over its last, for
    //  a change that follows the sweep without a jump.
    static double  GetSweepWeight (double nowMs);

    //  True while a sweep is under way, when the shimmer moves each frame.
    static bool    IsSweeping     (double nowMs) { return std::fmod (nowMs, static_cast<double> (kSweepMs + kRestMs)) < kSweepMs; }

    //  A clock in milliseconds fine enough that the shimmer moves a little
    //  every frame; GetTickCount64 advances only every 15.6 ms or so.
    static double    GetClockMs ();

    //  Stops the clock at `ms` so that two paints draw alike, or restarts it
    //  when `ms` is negative. For tests.
    static void      SetFrozenClockMs (double ms) { s_frozenClockMs = ms; }

    //  The selection color, or white, at the given alpha, for a hover mark.
    static uint32_t  GetHoverFill () { return 0x38FFFFFFu; }
    static uint32_t  GetHoverLine () { return 0xD0FFFFFFu; }

    //  An issue box's color as it pulses: the color, brightening toward
    //  white and back once every kPulseMs, in steps of kPulseStepMs so a
    //  window repaints only when the color changes.
    static constexpr int  kPulseMs     = 1200;
    static constexpr int  kPulseStepMs = 60;

    static uint32_t  GetPulse     (uint32_t argb, double nowMs);
    static int64_t   GetPulseStep (double nowMs) { return static_cast<int64_t> (nowMs) / kPulseStepMs; }

    //  A color dimmed by half toward the palette's background.
    static uint32_t  Dim (const DiskInspectorPalette & palette, uint32_t argb);

    //  The stretches of a whole track that a file's sectors cover, as turns
    //  of `nibbleTurns`: each sector from its address field to the end of its
    //  data field, and a run of the file's sectors that follow one another
    //  around the track as one stretch, `a` within the first turn.
    static vector<Span>  GetFileSpans (const TrackAnalysis & track, const vector<double> & nibbleTurns, const FileMap & map, int wholeTrack, int file);

private:
    void  ClipToCull (float x0, float y0, float x1, float y1, float pad, double & ioFirst, double & ioLast) const;

    float     m_dashPx      = 1.0f;
    float     m_thicknessPx = 1.0f;
    float     m_phasePx     = 0.0f;
    uint32_t  m_colorA      = 0;
    uint32_t  m_colorB      = 0;
    RECT      m_cull        = {};
    bool      m_isCulled    = false;

    static inline Part          s_part          = Part::Whole;
    static inline vector<RECT>  s_covers;
    static inline double        s_frozenClockMs = -1.0;
};
