#pragma once

#include "Pch.h"





////////////////////////////////////////////////////////////////////////////////
//
//  DxuiCustomDrawArgs
//
//  What a custom draw gets: the painter's device and target, the target's
//  size, the rectangle to draw in and the part of it that is visible, all in
//  target pixels.
//
////////////////////////////////////////////////////////////////////////////////

struct DxuiCustomDrawArgs
{
    ID3D11Device            * device          = nullptr;
    ID3D11DeviceContext     * context         = nullptr;
    ID3D11RenderTargetView  * target          = nullptr;
    int                       targetWidthPx   = 0;
    int                       targetHeightPx  = 0;
    RECT                      rectPx          = {};
    RECT                      clipPx          = {};
};


using DxuiCustomDraw = std::function<void (const DxuiCustomDrawArgs & args)>;





////////////////////////////////////////////////////////////////////////////////
//
//  IDxuiPainter
//
//  Pure-virtual interface for the geometry painter. Widgets paint
//  through this interface so they remain mockable for unit tests; the
//  concrete DxuiPainter (Direct3D 11) implements it for the runtime.
//
//  Coordinates are pixels in the host's swap-chain space. DIP-to-pixel
//  conversion happens at the widget call site via DxuiDpiScaler.
//
//  All public methods are called on the UI thread (FR-083); the
//  concrete painter asserts this in debug builds.
//
////////////////////////////////////////////////////////////////////////////////

class IDxuiPainter
{
public:
    virtual ~IDxuiPainter() = default;

    virtual void  FillRect          (float    xPx,
                                     float    yPx,
                                     float    widthPx,
                                     float    heightPx,
                                     uint32_t argbColor)                        = 0;

    virtual void  FillGradientRect  (float    xPx,
                                     float    yPx,
                                     float    widthPx,
                                     float    heightPx,
                                     uint32_t argbTop,
                                     uint32_t argbBottom)                       = 0;

    // The same blend run left to right, for a fill that grows across a
    // field. Defaulted to the left color, solid, on the same terms as the
    // rounded shapes below: a painter without it still shows how far the fill
    // reaches, which is the part that holds the meaning.
    virtual void  FillHorizontalGradientRect (float    xPx,
                                              float    yPx,
                                              float    widthPx,
                                              float    heightPx,
                                              uint32_t argbLeft,
                                              uint32_t argbRight)
    { (void) argbRight; FillRect (xPx, yPx, widthPx, heightPx, argbLeft); }

    virtual void  OutlineRect       (float    xPx,
                                     float    yPx,
                                     float    widthPx,
                                     float    heightPx,
                                     float    thicknessPx,
                                     uint32_t argbColor)                        = 0;

    virtual void  FillCircle        (float    cxPx,
                                     float    cyPx,
                                     float    radiusPx,
                                     uint32_t argbColor)                        = 0;

    // A rounded outline, for focus rings around text-shaped controls: a
    // square ring around a run of text reads as a box the text sits in, and
    // a link is not a box.
    //
    // Defaulted to the square outline rather than made pure, so a mock or a
    // simpler painter is not obliged to implement arc slicing to compile --
    // and so a painter that cannot round corners still draws a ring, which is
    // the part that carries the meaning.
    virtual void  OutlineRoundedRect (float    xPx,
                                      float    yPx,
                                      float    widthPx,
                                      float    heightPx,
                                      float    radiusPx,
                                      float    thicknessPx,
                                      uint32_t argbColor)
    { (void) radiusPx; OutlineRect (xPx, yPx, widthPx, heightPx, thicknessPx, argbColor); }

    // A rounded fill, for hover, selection and pressed states and for any
    // surface drawn as a card. Defaulted to the square fill on the same terms
    // as the outline above: a painter that cannot round a corner still marks
    // the state, which is what the fill is for.
    virtual void  FillRoundedRect (float    xPx,
                                   float    yPx,
                                   float    widthPx,
                                   float    heightPx,
                                   float    radiusPx,
                                   uint32_t argbColor)
    { (void) radiusPx; FillRect (xPx, yPx, widthPx, heightPx, argbColor); }

    // Glyph-painting primitives (input-device selector). Defaulted
    // to no-ops on the interface so test mocks and simple painters compile
    // unchanged; the concrete DxuiPainter implements them with analytic
    // edge coverage, as it does FillCircle. The quad must be convex,
    // its points given in order (clockwise or counter-clockwise).
    virtual void  FillConvexQuad    (float x0, float y0, float x1, float y1,
                                     float x2, float y2, float x3, float y3,
                                     uint32_t argbColor)
    { (void) x0; (void) y0; (void) x1; (void) y1; (void) x2; (void) y2; (void) x3; (void) y3; (void) argbColor; }

    // A tapered capsule: a circle of radius r0 at (x0, y0) and one of radius
    // r1 at (x1, y1), joined by the lines tangent to both, filled in one
    // pass. A hole of holeRadiusPx at (x0, y0) is left out, and a rimPx
    // greater than 0 limits the fill to a band that thick inside the edge.
    // Either is off at 0.
    virtual void  FillTaperedCapsule (float x0, float y0, float r0, float x1, float y1, float r1, float holeRadiusPx, float rimPx, uint32_t argbColor)
    { (void) x0; (void) y0; (void) r0; (void) x1; (void) y1; (void) r1; (void) holeRadiusPx; (void) rimPx; (void) argbColor; }

    // The same capsule laid on a plane: (x0, y0) is where its first circle's
    // center falls on screen, (bx, by) is its second circle's center and the
    // radii, hole and rim are lengths, all in the plane's units, and
    // planeToScreen is the 2x2 map from a step in the plane to a step on
    // screen, by columns (x then y). A tilted plane's map draws the capsule
    // foreshortened as the plane is.
    virtual void  FillTaperedCapsuleOnPlane (float x0, float y0, const std::array<float, 4> & planeToScreen, float bx, float by, float r0, float r1,
                                             float hole, float rim, uint32_t argbColor)
    { (void) x0; (void) y0; (void) planeToScreen; (void) bx; (void) by; (void) r0; (void) r1; (void) hole; (void) rim; (void) argbColor; }

    // A stretch of a ring on a disk tilted back by `tilt` about its
    // horizontal diameter and seen from eyePx away: the points between radii
    // r0 and r1, at angles from angle0 to angle1 clockwise from straight up,
    // no more than a quarter turn apart. (cxPx, cyPx) is the disk's center on
    // screen; radii are in the disk's untilted pixels. The curve is exact,
    // computed per pixel. hardEdges marks edges drawn with no antialiasing,
    // so stretches that abut there tile with no seam: 1 the start, 2 the end,
    // 4 the inner radius, 8 the outer.
    virtual void  FillRingSector    (float cxPx, float cyPx, float eyePx, float tilt, float r0, float r1, double angle0, double angle1,
                                     int hardEdges, uint32_t argbColor)
    { (void) cxPx; (void) cyPx; (void) eyePx; (void) tilt; (void) r0; (void) r1; (void) angle0; (void) angle1; (void) hardEdges; (void) argbColor; }

    // A line along a circle of the same tilted disk: the points within
    // thicknessPx / 2 screen pixels of radius r on screen, at angles from
    // angle0 to angle1 as FillRingSector takes them. Its width is even all
    // the way around, however far the disk is tilted. hardEnds is bits 1
    // and 2 of FillRingSector's hardEdges.
    virtual void  StrokeRingSector  (float cxPx, float cyPx, float eyePx, float tilt, float r, float thicknessPx, double angle0, double angle1,
                                     int hardEnds, uint32_t argbColor)
    { (void) cxPx; (void) cyPx; (void) eyePx; (void) tilt; (void) r; (void) thicknessPx; (void) angle0; (void) angle1; (void) hardEnds; (void) argbColor; }

    // A band of light at 45 degrees over the ring sectors filled after it:
    // each pixel's share of the color is a function of its distance from
    // the band's center along (x + y): a bell curve widthPx wide falling to
    // baseShare. A width of 0 turns it off.
    virtual void  SetShimmerBand    (float centerPx, float widthPx, float baseShare)
    { (void) centerPx; (void) widthPx; (void) baseShare; }

    virtual void  FillEllipse       (float cxPx, float cyPx,
                                     float radiusXPx, float radiusYPx,
                                     uint32_t argbColor)
    { (void) cxPx; (void) cyPx; (void) radiusXPx; (void) radiusYPx; (void) argbColor; }

    virtual void  DrawLine          (float x0, float y0, float x1, float y1,
                                     float thicknessPx, uint32_t argbColor)
    { (void) x0; (void) y0; (void) x1; (void) y1; (void) thicknessPx; (void) argbColor; }

    // Global alpha multiplier applied to every vertex's alpha channel.
    // Defaulted to a no-op on the interface so test mocks don't have to
    // implement alpha tracking; the concrete DxuiPainter overrides
    // these to drive the live-preview fade pipeline.
    virtual void   SetGlobalAlpha (float alpha)                               { (void) alpha; }

    // Offset added to every coordinate drawn after it, in pixels. A popup
    // host sets it so a content hook that paints from (0,0) lands inside a
    // shadow margin the hook knows nothing about. Defaulted to a no-op so a
    // mock or a simple painter compiles unchanged.
    virtual void   SetOrigin (float xPx, float yPx)                           { (void) xPx; (void) yPx; }

    // Clip every shape drawn after it to `clipPx` (same coordinates as the
    // draw calls), or stop clipping with nullptr. One level, not a stack: a
    // scrolling container sets it around its children and clears it after.
    // A container nested in another reads the clip in force with GetClipRect
    // first, clips to the overlap, and sets the one it found again after;
    // GetClipRect returns false while nothing clips.
    virtual void   SetClipRect    (const RECT * clipPx)                          { (void) clipPx; }
    virtual bool   GetClipRect    (RECT & clipPx) const                          { (void) clipPx; return false; }
    virtual float  GetGlobalAlpha () const                                    { return 1.0f; }

    // A rectangle nothing drawn after it reaches outside of, until the
    // matching PopClip. Clips nest, each inside the one before. Defaulted to
    // a no-op so a mock or a simple painter compiles unchanged.
    virtual void   PushClip (float xPx, float yPx, float widthPx, float heightPx) { (void) xPx; (void) yPx; (void) widthPx; (void) heightPx; }
    virtual void   PopClip  ()                                                    {}

    // While set, everything drawn up to the batch's end takes coverage away
    // from what is under it instead of drawing over it: a shape of alpha a
    // leaves (1 - a) of each pixel, alpha included, so a composited window
    // shows the desktop through it. Source-over cannot do that, since it
    // never lowers an opaque pixel's alpha. Cleared by the next batch.
    virtual void   SetErase (bool erase)                                          { (void) erase; }

    // Runs `draw` to render D3D11 content of its own into `rectPx`, between
    // the shapes drawn before this call, which it covers, and the shapes and
    // text drawn after it, which cover it. The painter draws its queued shapes
    // first; `draw` sets every pipeline state it uses and must leave the
    // render target, viewport and scissor for the painter to set again. Not
    // called where the painter has no render target to share, as in a popup;
    // defaulted to a no-op so a mock compiles unchanged.
    virtual void   DrawCustom (const RECT & rectPx, const DxuiCustomDraw & draw) { (void) rectPx; (void) draw; }

    // Draws the fills queued so far and then the text drawn so far, so the
    // fills and text drawn after this call cover both. Without it, all text
    // in a pass is drawn over all of its fills, whatever the order of the
    // calls. A control calls it before an opaque fill that has to cover text
    // drawn earlier in the pass. Like DrawCustom, it does nothing where the
    // painter has no render target to share, as in a popup; defaulted to a
    // no-op so a mock does not have to implement it.
    virtual void   FlushLayer () {}
};
