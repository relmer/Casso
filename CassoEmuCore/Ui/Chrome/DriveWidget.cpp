#include "Pch.h"
#include "DriveWidget.h"
#include "../IDriveCommandSink.h"
#include "Core/UnicodeSymbols.h"





////////////////////////////////////////////////////////////////////////////////
//
//  IsPointInRect
//
////////////////////////////////////////////////////////////////////////////////

bool DriveWidget::IsPointInRect (const RECT & rect, int x, int y)
{
    return x >= rect.left && x < rect.right && y >= rect.top && y < rect.bottom;
}





////////////////////////////////////////////////////////////////////////////////
//
//  Scale
//
////////////////////////////////////////////////////////////////////////////////

int DriveWidget::Scale (int value, UINT dpi)
{
    UINT  effectiveDpi = (dpi == 0) ? kBaseDpi : dpi;



    return MulDiv (value, (int) effectiveDpi, kBaseDpi);
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveWidget::DrawDamageBadge
//
//  A warning triangle with an exclamation mark, drawn where the padlock would
//  go when the mounted image is damaged. The shape carries the distinction:
//  a padlock says "you cannot write to this", which is true but sounds like a
//  setting, and this state is the file being wrong rather than a choice
//  anyone made.
//
//  The triangle is a degenerate convex quad (the apex given twice) rather
//  than a stack of scanlines, so it gets the painter's own edge handling.
//
////////////////////////////////////////////////////////////////////////////////

void DriveWidget::DrawDamageBadge (IDxuiPainter & painter,
                                   float left, float top, float w, float h,
                                   uint32_t fill, uint32_t edge, uint32_t mark)
{
    // The mark itself lives in Dxui: the info banner's warning severity shows
    // the same triangle, and one implementation keeps them from drifting.
    DxuiWarningBadge::Draw (painter, left, top, w, h, fill, edge, mark);
}





////////////////////////////////////////////////////////////////////////////////
//
//  Initialize
//
////////////////////////////////////////////////////////////////////////////////

void DriveWidget::Initialize (int slot, int drive, IDriveCommandSink * pSink)
{
    m_slot  = slot;
    m_drive = drive;
    m_sink  = pSink;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveWidget
//
////////////////////////////////////////////////////////////////////////////////

DriveWidget::DriveWidget()
{
    m_focusable = false;
}





////////////////////////////////////////////////////////////////////////////////
//
//  Layout
//
//  IDxuiControl override. Uses boundsDip.left / boundsDip.top as the
//  anchor; ignores boundsDip.right / bottom because the widget has an
//  intrinsic size derived from the scale constants. Calls SetBounds
//  with the computed GetOuterRect so panel hit-testing sees the actual
//  occupied region.
//
////////////////////////////////////////////////////////////////////////////////

void DriveWidget::Layout (const RECT & boundsDip, const DxuiDpiScaler & scaler)
{
    int   x       = 0;
    int   y       = 0;
    UINT  dpi     = 0;
    int   cBandW  = 0;
    int   nameH   = 0;
    int   barGap  = 0;
    int   barH    = 0;
    int   capW    = 0;
    int   capGapX = 0;
    int   capH    = 0;
    int   bandX   = 0;



    // Positioning the widget means the machine has a controller and it is on
    // screen again; clear any prior Hide() latch so Paint resumes.
    m_hidden = false;

    x = boundsDip.left;
    y = boundsDip.top;

    // The scaler's DPI includes the zoom of the panel the widget is in: the
    // desk scene's scale or the drive bar's zoom. Geometry, fonts, and the
    // probe-based band layout all scale together.
    m_dpi = (scaler.GetDpi() == 0) ? (UINT) kBaseDpi : scaler.GetDpi();

    dpi   = m_dpi;

    // No card. The stack is name, head bar, caption, and the whole band is
    // the click target.
    cBandW  = Scale (kCompactBodyWidthPx,     dpi);
    nameH   = Scale (kCompactNameHeightPx,    dpi);
    barGap  = Scale (kCompactBarGapPx,        dpi);
    barH    = Scale (kCompactBarHeightPx,     dpi);
    capW    = Scale ((m_captionWidthDip > 0) ? m_captionWidthDip : kCompactCaptionWidthPx, dpi);
    capGapX = Scale (kCompactCaptionGapXPx,   dpi);
    capH    = Scale (kCompactCaptionHeightPx, dpi);
    bandX   = x + capW + capGapX;

    // The name row IS m_labelRect, which is what PaintBasenameLabel marquees
    // and hangs the padlock off.
    m_labelRect.left   = bandX;
    m_labelRect.top    = y;
    m_labelRect.right  = bandX + cBandW;
    m_labelRect.bottom = y + nameH;

    m_barRect.left     = bandX;
    m_barRect.top      = m_labelRect.bottom + barGap;
    m_barRect.right    = bandX + cBandW;
    m_barRect.bottom   = m_barRect.top + barH;

    // Caption column to the LEFT, its text bottom aligned with the rail so
    // both drives' captions sit on one line no matter what the stack above
    // them is doing.
    m_captionRect.left   = x;
    m_captionRect.right  = x + capW;
    m_captionRect.bottom = m_barRect.bottom + Scale (kCompactCaptionDescentPx, dpi);
    m_captionRect.top    = m_captionRect.bottom - capH;

    // The band spans the whole stack and IS the door. HitTest checks the
    // eject rect first, so making it the band means a click anywhere on the
    // name, the bar or the caption ejects and browses.
    m_bodyRect.left   = bandX;
    m_bodyRect.top    = y;
    m_bodyRect.right  = bandX + cBandW;
    m_bodyRect.bottom = m_barRect.bottom + Scale (kCompactBottomPadPx, dpi);

    // Reaching back over the caption column, so the whole stack really is the
    // door rather than only the part right of "DRIVE N". The band alone left
    // the caption inside GetOuterRect, and so inside the hover test that
    // lights the button treatment, but outside every rect HitTest examines:
    // the caption advertised a click and then swallowed it.
    m_ejectRect      = m_bodyRect;
    m_ejectRect.left = m_captionRect.left;

    // No LED is drawn. Activity is the bar (Dark Modern) or the name's own
    // glow (Retro Terminal); the indicator still tracks state, which the shell
    // reads, and is parked at the anchor rather than drawn as a stray dot.
    m_led.PositionAt (x, y, dpi);

    SetBounds (GetOuterRect());
}





////////////////////////////////////////////////////////////////////////////////
//
//  CompactDisplayName
//
//  What the name row says: the mounted image's basename, or the placeholder
//  for an empty drive. An empty drive still needs a label, because the label
//  IS the control and clicking it is how a disk gets in.
//
////////////////////////////////////////////////////////////////////////////////

std::wstring DriveWidget::CompactDisplayName() const
{
    std::filesystem::path  imagePath;



    if (m_state.mountedImagePath.empty())
    {
        return std::wstring (kCompactEmptyLabel);
    }

    imagePath = m_state.mountedImagePath;

    return imagePath.filename().wstring();
}





////////////////////////////////////////////////////////////////////////////////
//
//  PaintCompactNameRoll
//
//  A mount and an eject with no door to swing.
//
//  The outgoing name slides out of the name row while the incoming one slides
//  in behind it, both clipped to the row so neither is seen outside it. Up on
//  an eject, down on a mount, so the direction carries which way the disk
//  went rather than the motion being decoration.
//
//  A SLIDE rather than a rotation on purpose. DrawString takes a rectangle
//  and nothing else, so a label cannot be foreshortened, and faking a
//  rotation by fading one string into another reads as a cross-dissolve
//  rather than as one thing replacing another. A clipped translate is the
//  motion text can actually perform, so nothing about it looks approximated.
//
//  The marquee stands down for the duration. Both own this row and both would
//  move the same string, so a long name arriving would try to travel sideways
//  and vertically at once.
//
////////////////////////////////////////////////////////////////////////////////

void DriveWidget::PaintCompactNameRoll (IDxuiTextRenderer & text,
                                        const CassoTheme  & theme,
                                        UINT                dpi,
                                        float               t)
{
    HRESULT  hr      = S_OK;
    float    rowH    = (float) (m_labelRect.bottom - m_labelRect.top);
    float    nameDip = kBasenameFontDip * (float) dpi / (float) kBaseDpi;
    float    dir     = m_rollUp ? -1.0f : 1.0f;
    float    outY    = (float) m_labelRect.top + dir * rowH * t;
    float    inY     = outY - dir * rowH;



    auto  Draw = [&] (const std::wstring & s, float y, bool muted)
    {
        if (s.empty())
        {
            return;
        }

        hr = text.DrawString (s.c_str(),
                              (float) m_labelRect.left,
                              y,
                              (float) (m_labelRect.right - m_labelRect.left),
                              rowH,
                              muted ? theme.dropdownAccel : theme.driveLabel,
                              nameDip,
                              kFontFamily,
                              DxuiTextRenderer::HAlign::Center,
                              DxuiTextRenderer::VAlign::Center);
        IGNORE_RETURN_VALUE (hr, S_OK);
    };



    hr = text.PushClipRect ((float) m_labelRect.left,
                            (float) m_labelRect.top,
                            (float) (m_labelRect.right - m_labelRect.left),
                            rowH);
    IGNORE_RETURN_VALUE (hr, S_OK);

    Draw (m_rollFromText, outY, m_rollFromText == kCompactEmptyLabel);
    Draw (m_rollToText,   inY,  m_rollToText   == kCompactEmptyLabel);

    hr = text.PopClipRect();
    IGNORE_RETURN_VALUE (hr, S_OK);
}





////////////////////////////////////////////////////////////////////////////////
//
//  GetHeadFraction
//
//  Where a head at a quarter track is along the rail, from 0 to 1.
//
////////////////////////////////////////////////////////////////////////////////

float DriveWidget::GetHeadFraction (int quarterTrack)
{
    return (float) std::clamp (quarterTrack, 0, kMaxQuarterTrack) / (float) kMaxQuarterTrack;
}





////////////////////////////////////////////////////////////////////////////////
//
//  GetHeadCoreCenterX
//
//  Where the lit core sits along the rail for a head at a given quarter-track.
//
//  The position is held to the rail's own last track first. Disk2NibbleEngine
//  clamps to ITS maximum, quarter-track 159, which is past the 140 this rail
//  spans, so a disk that steps the head outward beyond track 35 arrives with a
//  position the scale has no room for. Without the hold it produced a fraction
//  above 1 and put the core clean off the end of the bar, over whatever stood
//  to the right of it.
//
//  The span is inset by the core's own half-width at both ends so the lit spot
//  stays whole at the first and last track instead of being clipped in half by
//  the rail it rides on.
//
////////////////////////////////////////////////////////////////////////////////

float DriveWidget::GetHeadCoreCenterX (int   quarterTrack,
                                       int   barLeftPx,
                                       int   barWidthPx,
                                       float coreHalfPx)
{
    return (float) barLeftPx + coreHalfPx + GetHeadFraction (quarterTrack) * ((float) barWidthPx - 2.0f * coreHalfPx);
}





////////////////////////////////////////////////////////////////////////////////
//
//  PaintCompactHeadBar
//
//  The 2D themes' activity indicator, drawn under the disk name.
//
//  A lamp says "busy". This says WHERE, which is the thing the modeled 3D
//  drive cannot show either: on a machine whose seeks are audible, watching
//  the core travel while the drive grinds is information.
//
//  Both 2D themes track the head. Dark Modern was going to center the core
//  and read as a plain lamp, on the reasoning that a sliding instrument suits
//  a terminal and a lamp suits a flat modern shell. Seeing it move settled
//  that: the position is worth more than the idiom, and a theme flag with one
//  value everywhere is a branch pretending to be a decision. The two themes
//  still differ, because each lights its core in its own accent.
//
//  The diffuse edge is built from stacked ellipses of falling alpha rather
//  than a blur, since the painter has no blur and does not need one for a
//  shape this small. FillEllipse takes independent radii, so "very
//  oblong and very short" is the shape it was already able to draw.
//
//  An empty drive draws the rail alone, except while its motor runs, when the
//  core lights as a real drive's in-use lamp does with no disk in it. A drive
//  whose position is unknown --
//  every drive on a machine with no Disk ][ controller -- draws no core at
//  all rather than parking one at track zero, which would claim the head is
//  at the outer edge of a drive that does not exist.
//
////////////////////////////////////////////////////////////////////////////////

void DriveWidget::PaintCompactHeadBar (IDxuiPainter & painter, const CassoTheme & theme, UINT dpi)
{
    int    barW      = m_barRect.right  - m_barRect.left;
    int    barH      = m_barRect.bottom - m_barRect.top;
    float  cy        = (float) m_barRect.top + (float) barH * 0.5f;
    int    quarter   = m_state.headQuarterTrack.load (std::memory_order_relaxed);
    bool   mounted   = !m_state.mountedImagePath.empty();
    bool   motorOn   = m_state.motorOn.load (std::memory_order_relaxed);
    bool   active    = m_state.diskActive.load (std::memory_order_relaxed);
    int64_t nowMs    = (int64_t) std::chrono::duration_cast<std::chrono::milliseconds> (
                           std::chrono::steady_clock::now().time_since_epoch()).count();
    float  coreHalf  = (float) Scale (kCompactBarCoreHalfPx, dpi);
    float  cx        = 0.0f;



    if (barW <= 0 || barH <= 0)
    {
        return;
    }

    // The rail. Always drawn, so the control keeps its shape when the drive
    // is empty and the row does not collapse as disks come and go. It is the
    // 35-track scale the core travels along, so it has to be visible as a
    // span rather than only as a backing for the lit part -- ledIdle alone is
    // near black and disappeared into the panel.
    painter.FillRect ((float) m_barRect.left, (float) m_barRect.top,
                      (float) barW, (float) barH, theme.ledIdle);
    painter.FillRect ((float) m_barRect.left, (float) m_barRect.top,
                      (float) barW, (float) barH,
                      DxuiColor::ScaleAlpha (theme.driveLabel, 0.14f));

    if ((!mounted && !motorOn) || quarter < 0)
    {
        return;
    }

    cx = GetHeadCoreCenterX (quarter, m_barRect.left, barW, coreHalf);

    PaintHeadCore (painter, theme, cx, cy, coreHalf, (float) barH, active, m_state.lastActiveMs, nowMs);
}





////////////////////////////////////////////////////////////////////////////////
//
//  PaintHeadCore
//
//  The lit core on a 2D drive's rail. The Disk II widget and the drive bar's
//  3.5-inch drives and hard disks share it, so every drive's lamp glows and
//  fades the same way.
//
////////////////////////////////////////////////////////////////////////////////

void DriveWidget::PaintHeadCore (
    IDxuiPainter        & painter,
    const CassoTheme    & theme,
    float                 cx,
    float                 cy,
    float                 coreHalf,
    float                 barH,
    bool                  active,
    int64_t               lastActiveMs,
    int64_t               nowMs)
{
    int  layer = 0;



    // Stacked ellipses, widest and faintest first, so the alpha accumulates
    // toward the middle and the edge feathers out. Alpha is scaled rather
    // than the color swapped, so the two states differ in intensity and not
    // in hue -- a lamp that changes color reads as a different lamp.
    //
    // The falloff is deliberately shallow. Dividing alpha by the layer index
    // was the first cut and it left the bright middle only a couple of DIP
    // across at a seventh of full alpha, which read as a smudge rather than a
    // lit spot. The inner layers now stay near full and only the outermost
    // ones fade.
    {
        // Idle sits well down. A drive with a disk in it and the motor off is
        // not doing anything, and at 0.75 it drew the eye as hard as a drive
        // that was. The gap between the two is what makes activity readable
        // across the room without looking at it directly.
        //
        // Getting there is a FADE, not a step. The decay is fast at first and
        // then long tailed, the way a phosphor or a warm filament goes out,
        // which reads as the light dying rather than a value changing. A
        // linear ramp over the same duration looks mechanical.
        int64_t  sinceMs = nowMs - lastActiveMs;
        float    t       = (float) sinceMs / (float) DriveWidgetState::kActivityFadeMs;
        float    fall    = 0.0f;
        float    base    = kCompactBarIdleAlpha;
        float    span    = (float) (kCompactBarLayers - 1);

        if (active || sinceMs < 0)
        {
            base = 1.0f;
        }
        else if (t < 1.0f)
        {
            fall = (1.0f - t) * (1.0f - t);
            base = kCompactBarIdleAlpha + (1.0f - kCompactBarIdleAlpha) * fall;
        }

        for (layer = kCompactBarLayers; layer >= 1; layer--)
        {
            float     f    = (float) layer / (float) kCompactBarLayers;
            float     fade = (span > 0.0f) ? ((float) (layer - 1) / span) : 0.0f;
            float     rx   = coreHalf * f * 2.0f;
            float     ry   = barH * 0.5f * (0.45f + 0.55f * f);
            float     a    = base * (1.0f - 0.75f * fade);
            uint32_t  argb = DxuiColor::ScaleAlpha (theme.ledActive, a);

            painter.FillEllipse (cx, cy, rx, ry, argb);
        }
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  SyncFromState
//
////////////////////////////////////////////////////////////////////////////////

void DriveWidget::SyncFromState (const DriveWidgetState & state)
{
    bool          motorOn = state.motorOn.load (std::memory_order_relaxed);
    bool          active  = motorOn || state.diskActive.load (std::memory_order_relaxed);
    std::wstring  now;



    m_state.mountedImagePath      = state.mountedImagePath;
    m_state.doorState             = state.doorState;
    m_state.animationStartTimeMs  = state.animationStartTimeMs;
    m_state.lastSyncEventId       = state.lastSyncEventId;
    m_state.writeProtect          = state.writeProtect;
    m_state.wozConflict           = state.wozConflict;
    m_state.motorOn.store (motorOn, std::memory_order_relaxed);
    m_state.diskActive.store (active, std::memory_order_relaxed);
    m_state.headQuarterTrack.store (state.headQuarterTrack.load (std::memory_order_relaxed),
                             std::memory_order_relaxed);
    m_state.lastActiveMs = state.lastActiveMs;

    // Notice a label change and start the roll. Done on SYNC rather than in
    // paint because BeginEject has already cleared the path by the time the
    // animation runs, so this is the last moment the outgoing name exists.
    now = CompactDisplayName();

    if (!m_shownValid)
    {
        m_shownText  = now;
        m_shownValid = true;
    }
    else if (now != m_shownText)
    {
        m_rollFromText = m_shownText;
        m_rollToText   = now;
        m_shownText    = now;

        // Up on an eject, down on a mount, so the direction says which way
        // the disk went. An eject is the case that ends empty.
        m_rollUp      = m_state.mountedImagePath.empty();
        m_rollStartMs = (int64_t) std::chrono::duration_cast<std::chrono::milliseconds> (
                            std::chrono::steady_clock::now().time_since_epoch()).count();
    }

    m_led.SetState (active ? LedState::Active : LedState::Idle);
}





////////////////////////////////////////////////////////////////////////////////
//
//  Paint
//
//  Draws the drive: the "DRIVE N" caption, the head-position bar, and the
//  mounted disk's name, which is the control.
//
//  The HIDDEN latch is what actually suppresses the widget. Paint has no
//  bounds guard of its own, so on a machine with no Disk ][ controller the
//  zeroed rects alone would not stop it drawing -- the latch is checked first
//  and nothing is emitted at all.
//
//  The focus ring is drawn OUTSIDE the outer rect so it never crowds the name
//  or the bar.
//
////////////////////////////////////////////////////////////////////////////////

void DriveWidget::Paint (
    IDxuiPainter      & painter,
    IDxuiTextRenderer & text,
    const IDxuiTheme  & dxuiTheme)
{
    HRESULT             hr         = S_OK;
    UINT                dpi        = 0;
    float               capFontDip = 0.0f;
    const CassoTheme  & theme      = static_cast<const CassoTheme &> (dxuiTheme);
    wchar_t             label[32]  = {};
    bool                clipPushed = false;



    _ASSERTE (dynamic_cast<const CassoTheme *> (&dxuiTheme) != nullptr);

    // No Disk ][ controller -> Hide() latched: draw nothing at all.
    BAIL_OUT_IF (m_hidden, S_OK);

    // The fills are cropped too. On the drive bar the widget slides past the
    // //c switch strip, and its rail was drawn over the strip.
    if (m_hasTextClip)
    {
        painter.PushClipRect ((float) m_textClip.left, (float) m_textClip.top,
                              (float) (m_textClip.right  - m_textClip.left),
                              (float) (m_textClip.bottom - m_textClip.top));

        hr = text.PushClipRect ((float) m_textClip.left, (float) m_textClip.top,
                                (float) (m_textClip.right  - m_textClip.left),
                                (float) (m_textClip.bottom - m_textClip.top));
        clipPushed = SUCCEEDED (hr);
        IGNORE_RETURN_VALUE (hr, S_OK);
    }

    dpi        = (m_dpi == 0) ? (UINT) kBaseDpi : m_dpi;
    capFontDip = kCompactCaptionFontDip * (float) dpi / (float) kBaseDpi;

    if (m_focused)
    {
        int   ring = Scale (2, dpi);
        RECT  o    = GetOuterRect();

        painter.OutlineRect ((float) (o.left  - ring),
                             (float) (o.top   - ring),
                             (float) (o.right  - o.left + ring * 2),
                             (float) (o.bottom - o.top  + ring * 2),
                             (float) std::max (1, Scale (1, dpi)),
                             theme.link);
    }

    // Hover treatment. The band is the control, so it gets the button cue
    // rather than the name's own ink box: a target that changed size with the
    // filename would be a different control per disk.
    if (m_bandHovered)
    {
        // Painted to the RAIL, not to the band's full height. The band carries
        // dead space below the rail so the click target is not as thin as the
        // ink, but a highlight over that space would read as a box hanging
        // below the control.
        painter.FillRect ((float) m_bodyRect.left,
                          (float) m_bodyRect.top,
                          (float) (m_bodyRect.right - m_bodyRect.left),
                          (float) (m_barRect.bottom - m_bodyRect.top),
                          theme.buttonHover);
    }

    PaintCompactHeadBar (painter, theme, dpi);

    swprintf_s (label, L"DRIVE %d", m_drive + 1);

    // On the drive bar, the drive's name is level with the image's name, and
    // the form factor takes the caption's place on the rail.
    if (!m_barTitle.empty())
    {
        hr = text.DrawString (m_barTitle.c_str(),
                              (float) m_captionRect.left,
                              (float) m_labelRect.top,
                              (float) (m_captionRect.right - m_captionRect.left),
                              (float) (m_labelRect.bottom  - m_labelRect.top),
                              theme.driveLabel,
                              capFontDip,
                              kFontFamily,
                              DxuiTextRenderer::HAlign::Left,
                              DxuiTextRenderer::VAlign::Center);
        IGNORE_RETURN_VALUE (hr, S_OK);
    }

    // Bottom aligned so the caption sits on the rail's baseline rather than
    // floating in the middle of a taller box. Centering it left the word
    // riding above the bar it labels.
    hr = text.DrawString (m_barTitle.empty() ? label : m_barDetail.c_str(),
                          (float) m_captionRect.left,
                          (float) m_captionRect.top,
                          (float) (m_captionRect.right  - m_captionRect.left),
                          (float) (m_captionRect.bottom - m_captionRect.top),
                          theme.dropdownAccel,
                          capFontDip,
                          kFontFamily,
                          DxuiTextRenderer::HAlign::Left,
                          DxuiTextRenderer::VAlign::Bottom);
    IGNORE_RETURN_VALUE (hr, S_OK);

    // The name row. While a roll is running it owns the row outright: the
    // marquee and the badges stand down, because both would move or pin the
    // same string the roll is sliding. The info icon's target is cleared
    // first and only the basename path puts it back, so no path that hides
    // the icon leaves its hover target behind.
    m_infoIconRect = {};

    {
        int64_t  nowMs = (int64_t) std::chrono::duration_cast<std::chrono::milliseconds> (
                             std::chrono::steady_clock::now().time_since_epoch()).count();
        int64_t  since = nowMs - m_rollStartMs;



        if (m_rollStartMs != 0 && since >= 0 && since < DriveWidgetState::kDoorAnimationMs)
        {
            float  t = (float) since / (float) DriveWidgetState::kDoorAnimationMs;

            // Ease out, so the label arrives rather than stopping.
            t = 1.0f - (1.0f - t) * (1.0f - t);

            PaintCompactNameRoll (text, theme, dpi, t);
        }
        else if (m_state.mountedImagePath.empty())
        {
            // An empty drive still needs a name to click.
            // PaintBasenameLabel draws nothing without a mount.
            float  nameDip = kBasenameFontDip * (float) dpi / (float) kBaseDpi;

            hr = text.DrawString (kCompactEmptyLabel,
                                  (float) m_labelRect.left,
                                  (float) m_labelRect.top,
                                  (float) (m_labelRect.right  - m_labelRect.left),
                                  (float) (m_labelRect.bottom - m_labelRect.top),
                                  theme.dropdownAccel,
                                  nameDip,
                                  kFontFamily,
                                  DxuiTextRenderer::HAlign::Center,
                                  DxuiTextRenderer::VAlign::Center);
            IGNORE_RETURN_VALUE (hr, S_OK);
        }
        else
        {
            PaintBasenameLabel (painter, text, theme, dpi);
        }
    }

Error:
    if (clipPushed)
    {
        hr = text.PopClipRect();
        IGNORE_RETURN_VALUE (hr, S_OK);
    }

    if (m_hasTextClip && !m_hidden)
    {
        painter.PopClipRect();
    }

    return;
}





////////////////////////////////////////////////////////////////////////////////
//
//  PaintBasenameLabel
//
//  Paints the mounted disk's basename inside m_labelRect, the name row.
//  Hidden when no disk is mounted; ellipsis-truncated to the label
//  strip width.
//
//  THE WRITE-PROTECT PADLOCK SITS HERE TOO, and it does not scroll. Protection
//  is a fact about the mounted image, so it belongs with the image's name --
//  but the name is a marquee, and a badge carried along inside it would slide
//  off the edge and leave the drive looking unprotected for most of every
//  cycle. So the badge is drawn OUTSIDE the marquee's clip and given its own
//  fixed place, and only the text moves.
//
//  The badge is the write-protect padlock, or the damage warning triangle
//  when the image failed its checksum -- one badge either way, because a
//  damaged image is already write-protected and the padlock beside the
//  triangle would only restate the milder half.
//
//  The info icon after the name works the same way from the other end. It
//  appears only when the mounted WOZ image's declared hardware or RAM
//  conflicts with the running machine.
//
//  When the name fits, the badge, the name and the icon are centered as a
//  GROUP: pinning the badge at the left edge of a strip whose text is centered
//  leaves a hole between them, and they stop reading as one label about one
//  disk. When the name overflows there is nothing to center, so the badge
//  takes the left edge, the icon the right, and the text marquees through
//  what is left between them.
//
////////////////////////////////////////////////////////////////////////////////

void DriveWidget::PaintBasenameLabel (
    IDxuiPainter      & painter,
    IDxuiTextRenderer & text,
    const CassoTheme & theme,
    UINT                dpi)
{
    HRESULT                hr            = S_OK;
    float                  basenameDip   = 0.0f;
    float                  labelLeft     = 0.0f;
    float                  labelTop      = 0.0f;
    float                  labelW        = 0.0f;
    float                  labelH        = 0.0f;
    float                  speedPxPerSec = 0.0f;
    float                  gap           = 0.0f;
    std::filesystem::path  imagePath;
    std::wstring           basename;
    float                  textW         = 0.0f;
    float                  textH         = 0.0f;
    float                  offset        = 0.0f;
    float                  drawX         = 0.0f;
    bool                   clipped       = false;
    bool                   locked        = m_state.writeProtect.Any();
    bool                   damaged       = m_state.writeProtect.IsDamaged();
    float                  badgeW        = 0.0f;
    float                  badgeH        = 0.0f;
    float                  partGap       = 0.0f;
    float                  badgeX        = 0.0f;
    float                  badgeY        = 0.0f;
    float                  nameLeft      = 0.0f;
    float                  nameW         = 0.0f;
    float                  iconW         = 0.0f;
    float                  iconH         = 0.0f;
    DriveNameRowLayout     row;
    int64_t                nowMs          = (int64_t) std::chrono::duration_cast<std::chrono::milliseconds> (
                                                std::chrono::steady_clock::now().time_since_epoch()).count();



    basenameDip = kBasenameFontDip * (float) dpi / (float) kBaseDpi;
    labelLeft = (float) m_labelRect.left;
    labelTop = (float) m_labelRect.top;
    labelW = (float) (m_labelRect.right  - m_labelRect.left);
    labelH = (float) (m_labelRect.bottom - m_labelRect.top);
    speedPxPerSec = kMarqueeSpeedDipPerSec * (float) dpi / (float) kBaseDpi;
    gap = kMarqueeGapDip * (float) dpi / (float) kBaseDpi;
    partGap = (float) Scale (kWpBadgeLabelGapPx, dpi);

    if (m_state.mountedImagePath.empty())
    {
        m_marqueePath.clear();
        return;
    }

    imagePath = std::filesystem::path (m_state.mountedImagePath);
    basename  = imagePath.filename().wstring();

    // A fresh mount resets the schedule; the scroll does not start until the
    // pointer arrives, which sets it to "now" (UpdateMarqueeHover).
    if (m_state.mountedImagePath != m_marqueePath)
    {
        m_marqueePath    = m_state.mountedImagePath;
        m_marqueeStartMs = nowMs + kMarqueeHoldMs;
    }

    hr = text.MeasureString (basename.c_str(), basenameDip, kFontFamily, textW, textH);
    IGNORE_RETURN_VALUE (hr, S_OK);

    if (locked)
    {
        // The padlock is a glyph, so its box is the glyph's own measure at
        // the label's size; the fixed size only stands in when measuring
        // fails.
        badgeW = (float) Scale (damaged ? kDamageBadgeWidthPx  : kWpBadgeWidthPx,  dpi);
        badgeH = (float) Scale (damaged ? kDamageBadgeHeightPx : kWpBadgeHeightPx, dpi);

        if (!damaged)
        {
            float  glyphW = 0.0f;
            float  glyphH = 0.0f;

            hr = text.MeasureString (s_kpszLock, basenameDip, kFontFamily, glyphW, glyphH);

            if (SUCCEEDED (hr) && glyphW > 0.0f && glyphH > 0.0f)
            {
                badgeW = glyphW;
                badgeH = glyphH;
            }

            IGNORE_RETURN_VALUE (hr, S_OK);
        }
    }

    if (m_state.wozConflict)
    {
        float  glyphW = 0.0f;
        float  glyphH = 0.0f;

        // Measured like the padlock, in its own family: the glyph is in the
        // private use area and no other font has it.
        iconW = (float) Scale (kInfoIconWidthPx,  dpi);
        iconH = (float) Scale (kInfoIconHeightPx, dpi);

        hr = text.MeasureString (s_kpszMdl2Info, basenameDip, kInfoIconFamily, glyphW, glyphH);

        if (SUCCEEDED (hr) && glyphW > 0.0f && glyphH > 0.0f)
        {
            iconW = glyphW;
            iconH = glyphH;
        }

        IGNORE_RETURN_VALUE (hr, S_OK);
    }

    // What the name gets: the strip, less the badge, the icon and their gaps.
    row      = LayoutNameRow (labelLeft, labelW, textW, badgeW, iconW, partGap);
    badgeX   = row.badgeX;
    nameLeft = row.nameLeft;
    nameW    = row.nameW;

    if (iconW > 0.0f)
    {
        // The icon is drawn outside the marquee's clip, like the badge, so it
        // stays put while the name scrolls. Its target is the icon plus half
        // a gap either side, the full height of the row.
        float  iconY   = labelTop + (labelH - iconH) * 0.5f + basenameDip * kInfoIconDropEm;
        float  halfGap = partGap * 0.5f;

        hr = text.DrawString (s_kpszMdl2Info, row.iconX, iconY, iconW, iconH,
                              theme.link, basenameDip, kInfoIconFamily,
                              DxuiTextHAlign::Center, DxuiTextVAlign::Center,
                              DxuiFontWeight::Normal, false);
        IGNORE_RETURN_VALUE (hr, S_OK);

        m_infoIconRect = { (LONG) std::floor (row.iconX - halfGap),
                           m_labelRect.top,
                           (LONG) std::ceil  (row.iconX + iconW + halfGap),
                           m_labelRect.bottom };
    }

    if (locked)
    {
        badgeY = labelTop + (labelH - badgeH) * 0.5f;

        // A damaged image shows the warning triangle in the badge's place
        // rather than beside it: damage already implies write protection, and
        // drawing both would say the milder half twice.
        if (damaged)
        {
            DrawDamageBadge (painter, badgeX, badgeY, badgeW, badgeH,
                             kDamageFillArgb, kDamageEdgeArgb, kDamageMarkArgb);
        }
        else
        {
            // The same lock glyph the 3D scene's name strip shows, so the two
            // presentations wear one badge.
            hr = text.DrawString (s_kpszLock, badgeX, badgeY, badgeW, badgeH,
                                  theme.driveLabel, basenameDip, kFontFamily,
                                  DxuiTextHAlign::Center, DxuiTextVAlign::Center,
                                  DxuiFontWeight::Normal, false);
            IGNORE_RETURN_VALUE (hr, S_OK);
        }
    }

    // Confine all drawing to the drive's label strip so a long name never
    // spills past the drive's left / right bounds or wraps below the strip.
    hr      = text.PushClipRect (nameLeft, labelTop, nameW, labelH);
    clipped = SUCCEEDED (hr);

    if (row.fits)
    {
        // Fits: static and centered.
        hr = text.DrawString (basename.c_str(),
                              nameLeft,
                              labelTop,
                              nameW,
                              labelH,
                              theme.driveLabel,
                              basenameDip,
                              kFontFamily,
                              DxuiTextRenderer::HAlign::Center,
                              DxuiTextRenderer::VAlign::Center);
        IGNORE_RETURN_VALUE (hr, S_OK);
    }
    else
    {
        int64_t  scrollMs  = 0;
        int64_t  scrollEnd = 0;
        float    period    = textW + gap;
        auto     drawCopy  = [&] (float x)
        {
            HRESULT  dhr = text.DrawString (basename.c_str(),
                                            x,
                                            labelTop,
                                            textW + 1.0f,
                                            labelH,
                                            theme.driveLabel,
                                            basenameDip,
                                            kFontFamily,
                                            DxuiTextRenderer::HAlign::Left,
                                            DxuiTextRenderer::VAlign::Center);
            IGNORE_RETURN_VALUE (dhr, S_OK);
        };

        // m_marqueeStartMs is when scroll motion begins (it sits in the
        // future during a mount's lead-in delay; a hover enter sets it to
        // "now"). One scroll travels a full name-plus-gap period; at the
        // period's end the second copy's head sits where the first began,
        // so resting at offset 0 is seamless.
        scrollMs  = (speedPxPerSec > 0.0f)
                        ? (int64_t) (period / speedPxPerSec * 1000.0f)
                        : 0;
        scrollEnd = m_marqueeStartMs + scrollMs;

        // Only under the pointer: at rest a long name shows its head, and the
        // rest scrolls into view only while the user hovers over it.
        if (scrollMs <= 0 || nowMs < m_marqueeStartMs || !m_marqueeHovered)
        {
            offset = 0.0f;                                        // pre-scroll or not hovered, at head
        }
        else if (nowMs < scrollEnd)
        {
            offset = period * (float) (nowMs - m_marqueeStartMs) / (float) scrollMs;
        }
        else
        {
            offset = 0.0f;                                        // finished, rest at head

            // While the pointer lingers over the widget, replay the scroll
            // after the inter-scroll delay (the lead-in delay only applies
            // here, between repeats -- the initial hover scroll is instant).
            if (m_marqueeHovered && (nowMs - scrollEnd) >= kMarqueeHoldMs)
            {
                m_marqueeStartMs = nowMs;
            }
        }

        drawX = nameLeft - offset;

        // Two copies a period apart: as the first scrolls off the left, the
        // gap then the second copy's head follow it in from the right. The
        // clip rect trims whatever falls outside the drive bounds.
        drawCopy (drawX);
        drawCopy (drawX + period);
    }

    if (clipped)
    {
        hr = text.PopClipRect();
        IGNORE_RETURN_VALUE (hr, S_OK);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  LayoutNameRow
//
//  The badge leads the name and the icon trails it, each with a gap. When the
//  name fits in what is left, the three center as a group; otherwise the
//  badge takes the left edge, the icon the right, and the name gets the space
//  between. With neither part the name has the whole strip, as it always had.
//
////////////////////////////////////////////////////////////////////////////////

DriveNameRowLayout DriveWidget::LayoutNameRow (
    float  labelLeft,
    float  labelW,
    float  textW,
    float  badgeW,
    float  iconW,
    float  gap)
{
    DriveNameRowLayout  row;
    float               lead  = (badgeW > 0.0f) ? badgeW + gap : 0.0f;
    float               trail = (iconW  > 0.0f) ? gap + iconW  : 0.0f;



    row.badgeX   = labelLeft;
    row.nameLeft = labelLeft + lead;
    row.nameW    = labelW - lead - trail;
    row.iconX    = labelLeft + labelW - iconW;
    row.fits     = textW <= row.nameW;

    if (row.fits && (lead > 0.0f || trail > 0.0f))
    {
        row.badgeX   = labelLeft + (labelW - (lead + textW + trail)) * 0.5f;
        row.nameLeft = row.badgeX + lead;
        row.nameW    = textW;
        row.iconX    = row.nameLeft + textW + gap;
    }

    return row;
}





////////////////////////////////////////////////////////////////////////////////
//
//  HitTest
//
////////////////////////////////////////////////////////////////////////////////

DriveWidgetRegion DriveWidget::HitTest (int x, int y) const
{
    // The eject rect is the whole control, caption column included (see
    // Layout). The info icon sits inside it and wins, so a click meant for
    // the explanation does not eject the disk.
    DriveWidgetRegion  region = DriveWidgetRegion::None;



    if (IsPointInRect (m_infoIconRect, x, y))
    {
        region = DriveWidgetRegion::Info;
    }
    else if (IsPointInRect (m_ejectRect, x, y))
    {
        region = DriveWidgetRegion::Eject;
    }

    return region;
}





////////////////////////////////////////////////////////////////////////////////
//
//  OnDrop
//
////////////////////////////////////////////////////////////////////////////////

HRESULT DriveWidget::OnDrop (const std::wstring & path)
{
    HRESULT  hr = S_OK;



    CBRA (m_sink);

    hr = m_sink->Mount (m_slot, m_drive, path);
    CHR (hr);

Error:
    return hr;
}
