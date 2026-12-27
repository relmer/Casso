#include "Pch.h"

#include "Widgets/DxuiInfoBar.h"
#include "Widgets/DxuiSeverityBadge.h"
#include "Widgets/DxuiWarningBadge.h"
#include "Core/DxuiFocusRing.h"
#include "Core/DxuiUnicodeSymbols.h"
#include "Core/DxuiSystemSettings.h"

#include "Render/IDxuiPainter.h"
#include "Render/IDxuiTextRenderer.h"
#include "Theme/IDxuiTheme.h"
#include "Window/DxuiButtonRow.h"





////////////////////////////////////////////////////////////////////////////////
//
//  DxuiInfoBar::DxuiInfoBar
//
////////////////////////////////////////////////////////////////////////////////

DxuiInfoBar::DxuiInfoBar()
{
    m_scrim.SetToken   (DxuiSurface::Token::Background);
    m_scrim.SetOpacity (kDefaultScrimOpacity);
}





////////////////////////////////////////////////////////////////////////////////
//
//  DxuiInfoBar::ResolveDefaultDurationMs
//
//  The system's notification duration is an accessibility setting -- Settings
//  > Accessibility > Visual effects, "Dismiss notifications after this amount
//  of time" -- set by people who cannot read a notice in the time a default
//  one is up. It is taken as a FLOOR rather than as the value, because its
//  default of five seconds would otherwise quietly retune every timed bar in
//  the app away from kDefaultDurationMs.
//
////////////////////////////////////////////////////////////////////////////////

int64_t DxuiInfoBar::ResolveDefaultDurationMs()
{
    int64_t  systemMs = (int64_t) DxuiSystemSettings::Instance().GetMessageDurationMs();



    return (systemMs > kDefaultDurationMs) ? systemMs : kDefaultDurationMs;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DxuiInfoBar::Show
//
////////////////////////////////////////////////////////////////////////////////

void DxuiInfoBar::Show (const std::wstring & text, int64_t nowMs)
{
    SetText (text);
    m_untilMs = (m_durationMs > 0) ? nowMs + m_durationMs : INT64_MAX;
    SetVisible (true);
}





////////////////////////////////////////////////////////////////////////////////
//
//  DxuiInfoBar::Dismiss
//
////////////////////////////////////////////////////////////////////////////////

void DxuiInfoBar::Dismiss()
{
    m_untilMs = 0;
    SetVisible (false);
}





////////////////////////////////////////////////////////////////////////////////
//
//  DxuiInfoBar::Tick
//
//  Takes a timed bar down once its countdown runs out. A bar shown with
//  SetVisible rather than Show has no countdown.
//
////////////////////////////////////////////////////////////////////////////////

void DxuiInfoBar::Tick (int64_t nowMs)
{
    if (m_visible && m_untilMs != 0 && !IsShowing (nowMs))
    {
        DxuiFrameRequest::NoteNow();
        SetVisible (false);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  DxuiInfoBar::EstimateLines
//
//  Renderer-free wrapped-line estimate: how many lines the text takes at
//  `textWidthPx`, from an average glyph width. Deliberately generous (a wide
//  average) so the count rounds up and the caller never sizes the banner too
//  short to show every line.
//
//  MEASURED PER PARAGRAPH, BECAUSE A FORCED BREAK ENDS A LINE WHEREVER IT
//  FALLS. Dividing the whole string by the characters that fit assumes every
//  line is full, which undercounts by one for each partly-filled line a break
//  leaves behind -- so a two-paragraph notice was sized as though it were one
//  flowing sentence and lost its last lines off the bottom. GetMeasuredHeightPx
//  does not share the fault, having a real renderer to ask, but the change
//  banner over the machine is laid out without one.
//
////////////////////////////////////////////////////////////////////////////////

int DxuiInfoBar::EstimateLines (float textWidthPx, const DxuiDpiScaler & scaler) const
{
    float   glyphPx = scaler.ToPxf (s_kFontDip) * s_kEstGlyphEm;
    float   perLine = (glyphPx > 0.0f) ? (textWidthPx / glyphPx) : 1.0f;
    size_t  start   = 0;
    size_t  breakAt = 0;
    int     lines   = 0;



    //  NARROWER THAN A SINGLE GLYPH ESTIMATES NOTHING, and must not fall
    //  through to one line per character: the printer page sizes its banner
    //  from a page rect that is briefly tiny, and a 250-character notice
    //  would ask for 250 lines of height. One line, which is what this
    //  returned before it counted paragraphs.
    if (perLine < 1.0f)
    {
        return 1;
    }

    for (start = 0; start <= m_text.size(); start = breakAt + 1)
    {
        breakAt = m_text.find (L'\n', start);

        if (breakAt == std::wstring::npos)
        {
            breakAt = m_text.size();
        }

        //  An empty paragraph is the blank line between two others, and takes
        //  a line of its own.
        lines += (breakAt > start)
                     ? (int) std::ceil ((float) (breakAt - start) / perLine)
                     : 1;

        if (breakAt == m_text.size())
        {
            break;
        }
    }

    if (lines < 1)
    {
        lines = 1;
    }

    return lines;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DxuiInfoBar::ResolveCenteredLinePx
//
//  How wide one line of a centered banner is allowed to be.
//
//  TWO REASONS TO WRAP, and the cap is the one a bar has that a dialog box
//  does not: the banner is as wide as the window, so text that fits on one
//  line can still be a line nobody wants to read. Past s_kMaxLineDip it wraps
//  even though there was room.
//
//  EVENLY, so the last line is as full as the others. Filling each line to the
//  cap and letting what is left fall onto the last one strands a word or two
//  under a full-width block; dividing the text's own width by the number of
//  lines it needs gives each the same share. The result is never wider than
//  the cap, because dividing by a count that came from the cap cannot be.
//
////////////////////////////////////////////////////////////////////////////////

float DxuiInfoBar::ResolveCenteredLinePx (float availableTextPx, float wantedWidthPx,
                                             const DxuiDpiScaler & scaler) const
{
    float  cap   = scaler.ToPxf (s_kMaxLineDip);
    int    lines = 0;



    if (cap > availableTextPx)
    {
        cap = availableTextPx;
    }

    if (cap < 1.0f)
    {
        cap = 1.0f;
    }

    if (wantedWidthPx <= cap)
    {
        return (wantedWidthPx > 1.0f) ? wantedWidthPx : 1.0f;
    }

    lines = (int) std::ceil (wantedWidthPx / cap);

    return wantedWidthPx / (float) lines;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DxuiInfoBar::ResolveCenteredBoxPx
//
//  The same rule as ResolveCenteredLinePx, asked of the renderer instead of
//  the estimate -- and this is the answer that counts. The estimate exists for
//  a caller with no renderer to ask; it is an AVERAGE glyph width, so a wide
//  face or a line of capitals measures past it, and a width taken from it
//  would reserve a line fewer than the paint then needs.
//
//  CACHED, because Paint runs every frame and this changes only when the text,
//  the width it has to fit, or the DPI does. That is also what lets the height
//  query and the paint share one number rather than each work one out.
//
////////////////////////////////////////////////////////////////////////////////

float DxuiInfoBar::ResolveCenteredBoxPx (IDxuiTextRenderer   &  text,
                                            float                  availableTextPx,
                                            const DxuiDpiScaler &  scaler) const
{
    HRESULT  hr        = S_OK;
    float    measuredW = 0.0f;
    float    measuredH = 0.0f;



    if (m_fitValid && m_fitText == m_text && m_fitDpi == scaler.GetDpi()
        && m_fitAvailPx == availableTextPx)
    {
        return m_fitBoxPx;
    }

    hr = text.MeasureString (m_text.c_str(), scaler.ToPxf (s_kFontDip),
                             DxuiTheme::GetUiFace(), measuredW, measuredH);

    //  A measurement that failed says nothing about the text; the full width
    //  is what the banner used before it was centered, and it wraps to the
    //  fewest lines, which is the safe way to be wrong.
    if (FAILED (hr) || measuredW <= 0.0f)
    {
        return (availableTextPx > 1.0f) ? availableTextPx : 1.0f;
    }

    m_fitText    = m_text;
    m_fitDpi     = scaler.GetDpi();
    m_fitAvailPx = availableTextPx;
    m_fitBoxPx   = FitCenteredBoxPx (text, availableTextPx,
                                     ResolveCenteredLinePx (availableTextPx, measuredW, scaler),
                                     measuredW, scaler);
    m_fitValid   = true;

    return m_fitBoxPx;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DxuiInfoBar::FitCenteredBoxPx
//
//  Widens the even-split box until the text actually wraps into the number of
//  lines that split was calculated for.
//
//  THE EVEN SPLIT IS AN IDEAL WIDTH, NOT AN ACHIEVABLE ONE. It divides the
//  text's measured width by the line count, but the renderer breaks at word
//  boundaries, and a box that is one character narrower than the break it
//  needs pushes a whole word to a line of its own. That is how a two-line
//  notice paints as two full lines and a stranded "1.", which is what a
//  narrow bar showed.
//
//  So the split is a starting point and the renderer has the last word:
//  measure the wrap, and while it needs more lines than were reserved, give
//  it a few more percent. Bounded, and it stops at the cap the split already
//  respected, so this can only widen a box within the width the height query
//  reserved -- never past it, and never onto a line that was not counted.
//
////////////////////////////////////////////////////////////////////////////////

float DxuiInfoBar::FitCenteredBoxPx (IDxuiTextRenderer   &  text,
                                        float                  availableTextPx,
                                        float                  splitPx,
                                        float                  measuredWidthPx,
                                        const DxuiDpiScaler &  scaler) const
{
    constexpr int    kMaxSteps  = 16;
    constexpr float  kGrowth    = 1.06f;
    HRESULT          hr         = S_OK;
    float            box        = splitPx;
    float            lineHeight = scaler.ToPxf (s_kFontDip) * s_kLineHeightEm;
    float            wrappedW   = 0.0f;
    float            wrappedH   = 0.0f;
    int              wanted     = 0;
    int              step       = 0;



    if (box >= measuredWidthPx || box >= availableTextPx || lineHeight < 1.0f)
    {
        return box;
    }

    wanted = (int) std::lround (measuredWidthPx / box);

    if (wanted < 1)
    {
        wanted = 1;
    }

    for (step = 0; step < kMaxSteps; step++)
    {
        hr = text.MeasureStringWrapped (m_text.c_str(), scaler.ToPxf (s_kFontDip),
                                        DxuiTheme::GetUiFace(), box, wrappedW, wrappedH);

        //  A renderer that cannot measure a wrap leaves the split as it was,
        //  which is what this widget did before.
        if (FAILED (hr) || wrappedH < 1.0f)
        {
            return box;
        }

        if ((int) std::lround (wrappedH / lineHeight) <= wanted)
        {
            return box;
        }

        box *= kGrowth;

        if (box >= availableTextPx)
        {
            return availableTextPx;
        }
    }

    return box;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DxuiInfoBar::GetPreferredHeightPx
//
////////////////////////////////////////////////////////////////////////////////

float DxuiInfoBar::GetPreferredHeightPx (float widthPx, const DxuiDpiScaler & scaler) const
{
    float    padX        = scaler.ToPxf (s_kPadXDip);
    float    padY        = scaler.ToPxf (m_padYDip);
    float    iconCol     = scaler.ToPxf (s_kIconBoxDip) + scaler.ToPxf (s_kIconGapDip);
    float    textWidth   = widthPx - padX * 2.0f - iconCol - GetTextReservePx (widthPx, scaler);
    float    lineH       = scaler.ToPxf (s_kFontDip) * s_kLineHeightEm;
    float    lineBox     = (textWidth > 1.0f) ? textWidth : 1.0f;
    int      lines       = 0;
    float    textH       = 0.0f;
    float    iconH       = scaler.ToPxf (s_kIconBoxDip);
    float    scale       = scaler.ToPxf (1.0f);
    float    measuredDip = 0.0f;
    HRESULT  hr          = S_OK;



    //  A CENTERED BANNER IS MEASURED IN THE BOX IT WILL ACTUALLY USE, not the
    //  whole width: it caps and evenly splits its lines (see
    //  ResolveCenteredLinePx), so a height taken from the full width would be
    //  a line short of what the paint needs. The estimate that feeds the split
    //  is the generous one this class already uses, which is what keeps the
    //  count at or above what the real text turns out to need.
    if (m_centered)
    {
        float  glyphPx = scaler.ToPxf (s_kFontDip) * s_kEstGlyphEm;

        lineBox = ResolveCenteredLinePx (lineBox, (float) m_text.size() * glyphPx, scaler);
    }

    lines = EstimateLines (lineBox, scaler);
    textH = lineH * (float) lines;

    //  MEASURED WHERE IT CAN BE. The estimate rounds up, so a one-line notice
    //  often came out two lines tall. A left-aligned banner wraps as
    //  DrawString does, which the renderer-free measure matches; the count of
    //  lines it finds is kept at the banner's line height. Narrower than a
    //  glyph, the estimate's single line stands.
    if (!m_centered && lineBox >= scaler.ToPxf (s_kFontDip))
    {
        hr = DxuiTextRenderer::MeasureWrappedDip (m_text.c_str(), s_kFontDip, DxuiTheme::GetUiFace(), DxuiFontWeight::Normal,
                                                  lineBox / scale, measuredDip);

        if (SUCCEEDED (hr) && measuredDip > 0.0f)
        {
            lines = (std::max) (1, (int) std::lround (measuredDip / (s_kFontDip * s_kLineHeightEm)));
            textH = lineH * (float) lines;
        }
    }



    // The content is the taller of the wrapped text and the icon, plus padding,
    // and never shorter than the controls, since a clipped button offers nothing.
    (void) iconH;
    (void) padY;

    return GetBoxHeightPx (textH, widthPx, scaler);
}





////////////////////////////////////////////////////////////////////////////////
//
//  DxuiInfoBar::GetMeasuredHeightPx
//
////////////////////////////////////////////////////////////////////////////////

float DxuiInfoBar::GetMeasuredHeightPx (IDxuiTextRenderer   &  text,
                                           float                  widthPx,
                                           const DxuiDpiScaler &  scaler) const
{
    HRESULT  hr        = S_OK;
    float    padX      = scaler.ToPxf (s_kPadXDip);
    float    padY      = scaler.ToPxf (m_padYDip);
    float    iconCol   = scaler.ToPxf (s_kIconBoxDip) + scaler.ToPxf (s_kIconGapDip);
    float    textWidth = widthPx - padX * 2.0f - iconCol - GetTextReservePx (widthPx, scaler);
    float    iconH     = scaler.ToPxf (s_kIconBoxDip);
    float    outW      = 0.0f;
    float    outH      = 0.0f;



    if (textWidth < 1.0f)
    {
        textWidth = 1.0f;
    }

    //  THE BOX THE CENTERED PAINT WILL USE, not the full width: capped and
    //  evenly split, measured rather than estimated, and cached -- so the
    //  height reserved here and the lines the paint lays down are the same
    //  count by construction, with nothing left for a fit-up pass to rescue.
    if (m_centered)
    {
        textWidth = ResolveCenteredBoxPx (text, textWidth, scaler);
    }

    hr = text.MeasureStringWrapped (m_text.c_str(), scaler.ToPxf (s_kFontDip),
                                    DxuiTheme::GetUiFace(), textWidth, outW, outH);

    if (FAILED (hr) || outH <= 0.0f)
    {
        return GetPreferredHeightPx (widthPx, scaler);
    }

    (void) iconH;
    (void) padY;

    return GetBoxHeightPx (outH, widthPx, scaler);
}





////////////////////////////////////////////////////////////////////////////////
//
//  DxuiInfoBar::StrokeCircle
//
//  A ring, walked as chords. Twenty segments is past the point where a mark
//  this size shows corners, and the painter has no arc of its own.
//
////////////////////////////////////////////////////////////////////////////////

void DxuiInfoBar::StrokeCircle (IDxuiPainter & painter, float cx, float cy,
                                   float radiusPx, float strokePx, uint32_t argb)
{
    constexpr int  s_kSegments = 20;
    int            i           = 0;



    for (i = 0; i < s_kSegments; i++)
    {
        float  a0 = 6.2831853f * (float) i       / (float) s_kSegments;
        float  a1 = 6.2831853f * (float) (i + 1) / (float) s_kSegments;

        painter.DrawLine (cx + radiusPx * std::cos (a0), cy + radiusPx * std::sin (a0),
                          cx + radiusPx * std::cos (a1), cy + radiusPx * std::sin (a1),
                          strokePx, argb);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  DxuiInfoBar::PaintIconGlyph
//
//  Draws the caller's Segoe MDL2 Assets glyph in the icon box, in place of the
//  drawn badge: the same face the toolbar's icons use, sized so the em fills
//  the box, and centered both ways in it. The box is already centered on the
//  banner's height, which is where a one-line notice's text sits too.
//
//  The glyph takes the severity's color, so a glyph on a warning reads as a
//  warning and one on a notice reads as the accent.
//
////////////////////////////////////////////////////////////////////////////////

void DxuiInfoBar::PaintIconGlyph (IDxuiTextRenderer & text, const IDxuiTheme & theme,
                                     float iconLeft, float iconTop, float iconBox) const
{
    constexpr wchar_t  kMdl2Family[] = L"Segoe MDL2 Assets";
    HRESULT            hr            = S_OK;
    uint32_t           argb          = theme.Accent();



    if (m_severity == Severity::Warning)
    {
        argb = theme.WarningAccent();
    }
    else if (m_severity == Severity::Error)
    {
        argb = theme.ErrorForeground();
    }

    hr = text.DrawString (m_iconGlyph,
                          iconLeft,
                          iconTop,
                          iconBox,
                          iconBox,
                          argb,
                          iconBox,
                          kMdl2Family,
                          DxuiTextHAlign::Center,
                          DxuiTextVAlign::Center);
    IGNORE_RETURN_VALUE (hr, S_OK);
}





////////////////////////////////////////////////////////////////////////////////
//
//  DxuiInfoBar::Paint
//
//  Draws an informational notice: an accent-tinted surface, an info badge, and
//  wrapping body text.
//
//  A tinted fill inside a MUTED accent border, rather than a solid accent
//  panel, so the banner reads as a notice and not as a button. That
//  distinction is the widget's entire job -- it must be noticed without
//  inviting a click. The info badge is monoline for the same reason: a filled
//  disc is the heaviest mark the strip has.
//
//  The badge is drawn from PRIMITIVES rather than an icon-font glyph. That
//  avoids a font dependency for one symbol, and more importantly gives exact
//  centering: a glyph's optical center rarely coincides with its line-box
//  center, so a font-drawn "i" sits visibly off inside a disc.
//
//  The badge geometry is expressed as fractions of the disc radius, so it
//  scales with DPI and with any icon size without a second set of constants.
//
//  Text is inset past the badge and wraps, since a notice is prose of
//  unpredictable length -- unlike a label, it must not be clipped.
//
////////////////////////////////////////////////////////////////////////////////

void DxuiInfoBar::Paint (IDxuiPainter & painter, IDxuiTextRenderer & text, const IDxuiTheme & theme)
{
    HRESULT         hr       = S_OK;
    float           left     = (float) m_boundsDip.left;
    float           top      = (float) m_boundsDip.top;
    float           width    = (float) (m_boundsDip.right  - m_boundsDip.left);
    float           height   = (float) (m_boundsDip.bottom - m_boundsDip.top);
    float           padX     = m_scaler.ToPxf (s_kPadXDip);
    float           padY     = m_scaler.ToPxf (m_padYDip);
    float           borderPx = m_scaler.ToPxf (s_kBorderDip);
    float           iconBox  = m_scaler.ToPxf (s_kIconBoxDip);
    float           iconGap  = m_scaler.ToPxf (s_kIconGapDip);
    float           fontPx   = m_scaler.ToPxf (s_kFontDip);
    float           textX    = left + padX + iconBox + iconGap;
    bool            stacked  = IsStacked (width, m_scaler);
    float           reserve  = GetTextReservePx (width, m_scaler);
    float           textH    = height - padY * 2.0f - (stacked ? GetControlHeightPx (m_scaler) - m_scaler.ToPxf (s_kEdgePadDip) : 0.0f);
    float           textW    = width - padX * 2.0f - iconBox - iconGap - reserve;
    float           iconR    = iconBox * 0.5f;
    float           iconCx   = left + padX + iconR;
    float           iconCy   = top + padY + textH * 0.5f;   // vertically centered on the text
    DxuiTextHAlign  hAlign   = DxuiTextHAlign::Left;



    if (!m_visible)
    {
        return;
    }

    //  An overlay's scrim first, sharing the bar's bounds exactly: it is the
    //  bar's backing, not a margin around it.
    if (m_placement == Placement::Overlay)
    {
        m_scrim.Paint (painter, text, theme);
    }

    //  CENTERED AS A GROUP when the caller asked for it: the badge, the gap and
    //  the text measured together and slid to the middle. Measured rather than
    //  estimated -- Paint has the renderer that Layout does not.
    //
    //  THE LINE BOX IS THE ONE THE HEIGHT WAS RESERVED FOR -- literally the
    //  same call, off the same cache: capped at s_kMaxLineDip and split evenly
    //  when the text has to wrap. Nothing is fitted up or retried here; a box
    //  the height query measured cannot need a line the height query did not
    //  reserve.
    if (m_centered && textW > 1.0f)
    {
        float  lineBox = ResolveCenteredBoxPx (text, textW, m_scaler);
        float  groupW  = iconBox + iconGap + lineBox;
        float  startX  = left + (width - reserve - groupW) * 0.5f;

        if (startX < left + padX)
        {
            startX = left + padX;
        }

        iconCx = startX + iconR;
        textX  = startX + iconBox + iconGap;
        textW  = lineBox;
        hAlign = DxuiTextHAlign::Center;
    }

    m_iconRect = { (LONG) (iconCx - iconR), (LONG) (iconCy - iconR), (LONG) std::ceil (iconCx + iconR), (LONG) std::ceil (iconCy + iconR) };

    // Themed surface: a subtle tinted fill inside a muted border, so the banner
    // reads as a notice, not a button. A warning carries its own hue rather
    // than the theme accent -- caution should not depend on what the accent
    // happens to be.
    if (m_isOverContent)
    {
        painter.FillRect (left, top, width, height, theme.Background());
    }

    if (m_severity == Severity::Warning)
    {
        painter.FillRect    (left, top, width, height, theme.InfoBarWarningBackground());
        painter.OutlineRect (left, top, width, height, borderPx, theme.InfoBarWarningBorder());
    }
    else if (m_severity == Severity::Error)
    {
        painter.FillRect    (left, top, width, height, theme.InfoBarErrorBackground());
        painter.OutlineRect (left, top, width, height, borderPx, theme.InfoBarErrorBorder());
    }
    else
    {
        painter.FillRect    (left, top, width, height, theme.InfoBarBackground());
        painter.OutlineRect (left, top, width, height, borderPx, theme.InfoBarBorder());
    }

    if (m_iconGlyph != nullptr)
    {
        PaintIconGlyph (text, theme, iconCx - iconR, iconCy - iconR, iconBox);
    }
    else if (m_severity == Severity::Warning)
    {
        // The same triangle the drive widget shows on a damaged disk, so the
        // two read as one idea rather than two similar-looking marks.
        DxuiWarningBadge::Draw (painter,
                                iconCx - iconR, iconCy - iconR,
                                iconBox, iconBox,
                                theme.WarningAccent(), theme.WarningEdge(), theme.WarningMark());
    }
    else if (m_severity == Severity::Error)
    {
        DxuiSeverityBadge::Draw (painter, DxuiSeverity::Error, iconCx - iconR, iconCy - iconR, iconBox, theme);
    }
    else
    {
        // Info badge, drawn from primitives (no icon-font dependency, exact
        // centering): a RING with an "i" inside it, one pen weight throughout.
        // Monoline, because a filled accent disc is the heaviest mark on a
        // strip whose whole job is to be noticed without shouting -- and it
        // sat next to line-drawn chrome that shares this weight.
        //
        // Inset by half the stroke so the pen's outer edge lands on the icon
        // box rather than straddling it, and the "i" is proportioned off the
        // ring's inner space so it stays centered at any size.
        //  The pen is clamped FIRST: the ring's inset and the dot are both
        //  proportions of it, and sizing them from a hairline the painter
        //  would then draw a pixel wide pushes the ring past the icon box.
        float  stroke = iconBox * s_kBadgeStrokeEm;
        float  ringR  = 0.0f;
        float  dotR   = 0.0f;
        float  stemH  = iconR * 0.58f;

        if (stroke < 1.0f)
        {
            stroke = 1.0f;
        }

        ringR = iconR - stroke * 0.5f;
        dotR  = stroke * 0.55f;

        StrokeCircle     (painter, iconCx, iconCy, ringR, stroke, theme.Accent());
        painter.FillCircle (iconCx, iconCy - iconR * 0.42f, dotR, theme.Accent());
        painter.FillRect         (iconCx - stroke * 0.5f, iconCy - iconR * 0.12f,
                                  stroke, stemH, theme.Accent());
    }

    // Wrapping body text, VERTICALLY CENTERED IN WHATEVER HEIGHT THE BANNER HAS.
    //
    // Top alignment is right only when the banner was sized to exactly the text
    // -- which is true in a dialog and false in a message bar, where the height
    // is the taller of the text and whatever the bar contains. A single line
    // then sat against the top edge with the whole button's worth of space
    // beneath it. Centering is identical in the sized-to-text case, so nothing
    // that used this before moves.
    hr = text.DrawString (m_text.c_str(),
                          textX,
                          top + padY,
                          (textW > 1.0f) ? textW : 1.0f,
                          textH,
                          theme.InfoBarForeground(),
                          fontPx,
                          DxuiTheme::GetUiFace(),
                          hAlign,
                          DxuiTextVAlign::Center,
                          DxuiFontWeight::Normal,
                          true);
    IGNORE_RETURN_VALUE (hr, S_OK);

    for (const std::unique_ptr<DxuiButton> & action : m_actions)
    {
        action->SetFocusCueVisible (m_focusCueVisible);
        action->Paint (painter, text, theme);
    }

    if (m_dismissible)
    {
        PaintCloseBox (painter, text, theme);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  DxuiInfoBar::SetActions
//
//  REPLACED RATHER THAN ADDED TO. A standing notice absorbs further changes
//  instead of stacking, so setting its actions again must result in one
//  Restart button and not three.
//
////////////////////////////////////////////////////////////////////////////////

void DxuiInfoBar::SetActions (const std::vector<std::wstring> & labels)
{
    size_t  i = 0;



    m_actions.clear();

    for (i = 0; i < labels.size(); i++)
    {
        auto    button = std::make_unique<DxuiButton> (labels[i]);
        size_t  index  = i;

        //  PRIMARY, NOT DEFAULT. A neutral button sits on the banner's tinted
        //  fill at almost the same value and disappears -- measured on the dark
        //  themes, where the notice's text was visible and its action could not
        //  be found at all. The accent fill is what makes the one thing here that
        //  can be pressed look pressable.
        button->SetVariant (DxuiButton::Variant::Primary);
        button->SetOnClick ([this, index] ()
        {
            if (m_onAction)
            {
                m_onAction (index);
            }
        });

        m_actions.push_back (std::move (button));
    }

    UpdateFocusable();
}





////////////////////////////////////////////////////////////////////////////////
//
//  DxuiInfoBar::SetDismissible
//
////////////////////////////////////////////////////////////////////////////////

void DxuiInfoBar::SetDismissible (bool dismissible)
{
    m_dismissible = dismissible;

    UpdateFocusable();
}





////////////////////////////////////////////////////////////////////////////////
//
//  DxuiInfoBar::UpdateFocusable
//
//  The bar is in the tab order while it has a stop. The focused stop stays in
//  range when the actions change under it.
//
////////////////////////////////////////////////////////////////////////////////

void DxuiInfoBar::UpdateFocusable()
{
    m_focusable = GetStopCount() > 0;

    SetFocusStop (std::min (m_focusStop, GetStopCount() - 1));
}





////////////////////////////////////////////////////////////////////////////////
//
//  DxuiInfoBar::SetFocusStop
//
////////////////////////////////////////////////////////////////////////////////

void DxuiInfoBar::SetFocusStop (int stop)
{
    size_t  i = 0;



    m_focusStop = stop;

    for (i = 0; i < m_actions.size(); i++)
    {
        m_actions[i]->SetFocused ((int) i == stop);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  DxuiInfoBar::PressFocusStop
//
//  The action's function can replace the actions, so nothing here uses the
//  button after the click.
//
////////////////////////////////////////////////////////////////////////////////

void DxuiInfoBar::PressFocusStop()
{
    if (m_focusStop < (int) m_actions.size())
    {
        m_actions[(size_t) m_focusStop]->Click();
    }
    else if (m_onDismiss)
    {
        m_onDismiss();
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  DxuiInfoBar::OnKey
//
//  A repeat of Enter or Space is ignored, so one key press that presses a button
//  doesn't also press one of the next notice's.
//
////////////////////////////////////////////////////////////////////////////////

bool DxuiInfoBar::OnKey (const DxuiKeyEvent & ev)
{
    int   next      = m_focusStop;
    bool  isHandled = false;



    if (ev.kind != DxuiKeyEventKind::Down || ev.ctrl || ev.alt || !m_visible || m_focusStop < 0)
    {
        return false;
    }

    switch (ev.vk)
    {
    case VK_TAB:
        next     += ev.shift ? -1 : 1;
        isHandled = next >= 0 && next < GetStopCount();
        break;

    case VK_LEFT:
    case VK_RIGHT:
        next      = std::clamp (next + (ev.vk == VK_RIGHT ? 1 : -1), 0, GetStopCount() - 1);
        isHandled = true;
        break;

    case VK_RETURN:
    case VK_SPACE:
        if (!ev.repeat)
        {
            PressFocusStop();
        }

        return true;

    case VK_ESCAPE:
        isHandled = m_dismissible && m_onDismiss;

        if (isHandled)
        {
            m_onDismiss();
        }

        return isHandled;

    default:
        break;
    }

    if (isHandled)
    {
        m_focusCueVisible = true;
        SetFocusStop (next);
    }

    return isHandled;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DxuiInfoBar::OnFocusChanged
//
//  A press on a stop can set it before the bar gets the focus.
//
////////////////////////////////////////////////////////////////////////////////

void DxuiInfoBar::OnFocusChanged (bool focused)
{
    if (!focused)
    {
        SetFocusStop (-1);
    }
    else if (m_focusStop < 0 && GetStopCount() > 0)
    {
        SetFocusStop (0);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  DxuiInfoBar::OnFocusEntered
//
////////////////////////////////////////////////////////////////////////////////

void DxuiInfoBar::OnFocusEntered (bool forward)
{
    SetFocusStop (forward ? std::min (0, GetStopCount() - 1) : GetStopCount() - 1);
}





////////////////////////////////////////////////////////////////////////////////
//
//  DxuiInfoBar::OnVisibilityChanged
//
//  A bar that is hidden loses its stop, since the focus manager drops a hidden
//  control without a call to it.
//
////////////////////////////////////////////////////////////////////////////////

void DxuiInfoBar::OnVisibilityChanged()
{
    if (!m_visible)
    {
        SetFocusStop (-1);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  DxuiInfoBar::GetAction
//
////////////////////////////////////////////////////////////////////////////////

DxuiButton * DxuiInfoBar::GetAction (size_t index)
{
    return (index < m_actions.size()) ? m_actions[index].get() : nullptr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DxuiInfoBar::GetControlColumnPx
//
//  The buttons and the close box, a gap after each, and the trailing edge pad
//  the last of them is inset by. Leaving the pad out reserves less than Layout
//  then uses, so the text runs the last few pixels underneath a button.
//
////////////////////////////////////////////////////////////////////////////////

float DxuiInfoBar::GetControlColumnPx (const DxuiDpiScaler & scaler) const
{
    float  width = 0.0f;



    if (!m_actions.empty() || m_dismissible)
    {
        for (const std::unique_ptr<DxuiButton> & action : m_actions)
        {
            width += scaler.ToPxf (GetActionWidthDip (*action)) + scaler.ToPxf (s_kActionGapDip);
        }

        width += scaler.ToPxf (s_kEdgePadDip);
    }

    if (m_dismissible)
    {
        width += scaler.ToPxf (s_kCloseBoxDip) + scaler.ToPxf (s_kActionGapDip);
    }

    return width;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DxuiInfoBar::GetTextReservePx
//
////////////////////////////////////////////////////////////////////////////////

float DxuiInfoBar::GetTextReservePx (float widthPx, const DxuiDpiScaler & scaler) const
{
    return m_trailingReservePx + (IsStacked (widthPx, scaler) ? 0.0f : GetControlColumnPx (scaler));
}





////////////////////////////////////////////////////////////////////////////////
//
//  DxuiInfoBar::IsStacked
//
////////////////////////////////////////////////////////////////////////////////

bool DxuiInfoBar::IsStacked (float widthPx, const DxuiDpiScaler & scaler) const
{
    float  iconCol = scaler.ToPxf (s_kIconBoxDip) + scaler.ToPxf (s_kIconGapDip);
    float  besideW = widthPx - scaler.ToPxf (s_kPadXDip) * 2.0f - iconCol - m_trailingReservePx - GetControlColumnPx (scaler);



    return !m_actions.empty() && (m_isActionsBelow || (m_stackBelowDip > 0.0f && besideW < scaler.ToPxf (m_stackBelowDip)));
}





////////////////////////////////////////////////////////////////////////////////
//
//  DxuiInfoBar::GetBoxHeightPx
//
//  Stacked, the controls' row is under the padded text, its bottom pad
//  replacing the text's; beside it, the box is at least the controls' height.
//
////////////////////////////////////////////////////////////////////////////////

float DxuiInfoBar::GetBoxHeightPx (float textH, float widthPx, const DxuiDpiScaler & scaler) const
{
    float  padY    = scaler.ToPxf (m_padYDip);
    float  iconH   = scaler.ToPxf (s_kIconBoxDip);
    float  content = ((textH > iconH) ? textH : iconH) + padY * 2.0f;



    if (IsStacked (widthPx, scaler))
    {
        return content + GetControlHeightPx (scaler) - scaler.ToPxf (s_kEdgePadDip);
    }

    return (std::max) (content, GetControlHeightPx (scaler));
}





////////////////////////////////////////////////////////////////////////////////
//
//  DxuiInfoBar::GetControlHeightPx
//
////////////////////////////////////////////////////////////////////////////////

float DxuiInfoBar::GetControlHeightPx (const DxuiDpiScaler & scaler) const
{
    float  height = 0.0f;



    if (!m_actions.empty())
    {
        height = scaler.ToPxf (s_kActionHeightDip);
    }

    if (m_dismissible)
    {
        height = (std::max) (height, scaler.ToPxf (s_kCloseBoxDip));
    }

    if (height > 0.0f)
    {
        height += scaler.ToPxf (s_kEdgePadDip) * 2.0f;
    }

    return height;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DxuiInfoBar::Layout
//
//  The strip takes the whole bounds, and the controls sit inside it against
//  the trailing edge, vertically centered: the close box last, the buttons
//  before it in the order given. The border spans everything; the text
//  reserve, not a narrower box, separates the text from the controls.
//
////////////////////////////////////////////////////////////////////////////////

void DxuiInfoBar::Layout (const RECT & boundsDip, const DxuiDpiScaler & scaler)
{
    float  actionW = 0.0f;
    float  actionH = scaler.ToPxf (s_kActionHeightDip);
    float  gap     = scaler.ToPxf (s_kActionGapDip);
    float  closeW  = scaler.ToPxf (s_kCloseBoxDip);
    float  right   = (float) boundsDip.right - scaler.ToPxf (s_kEdgePadDip);
    float  midY    = (float) (boundsDip.top + boundsDip.bottom) * 0.5f;
    size_t i       = 0;



    m_scrim.Layout (boundsDip, scaler);

    //  Stacked, the controls are centered on a row along the bottom.
    if (IsStacked ((float) (boundsDip.right - boundsDip.left), scaler))
    {
        midY = (float) boundsDip.bottom - scaler.ToPxf (s_kEdgePadDip) - actionH * 0.5f;
    }



    SetBounds (boundsDip);
    m_scaler = scaler;

    m_dismissRect = {};

    if (m_dismissible)
    {
        m_dismissRect = RECT { (LONG) (right - closeW), (LONG) (midY - closeW * 0.5f), (LONG) right, (LONG) (midY + closeW * 0.5f) };
        right        -= closeW + gap;
    }

    //  From the trailing edge back, so the first action is the one furthest
    //  from the edge and the buttons read left to right in the order given.
    for (i = m_actions.size(); i > 0; i--)
    {
        actionW = scaler.ToPxf (GetActionWidthDip (*m_actions[i - 1]));

        RECT  slot = { (LONG) (right - actionW), (LONG) (midY - actionH * 0.5f), (LONG) right, (LONG) (midY + actionH * 0.5f) };

        m_actions[i - 1]->Layout (slot, scaler);

        right -= actionW + gap;
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  DxuiInfoBar::OnMouse
//
//  Offered to each action, then to the close box, which closes on a release
//  inside it after a press inside it, as a button does. The strip itself
//  takes nothing.
//
////////////////////////////////////////////////////////////////////////////////

bool DxuiInfoBar::OnMouse (const DxuiMouseEvent & ev)
{
    bool    handled = false;
    bool    inClose = m_dismissible && PtInRect (&m_dismissRect, ev.positionDip);
    size_t  i       = 0;



    for (i = 0; i < m_actions.size() && !handled; i++)
    {
        handled = m_actions[i]->OnMouse (ev);

        //  A click's function can replace the actions, so the stop is set on
        //  the press.
        if (handled && ev.kind == DxuiMouseEventKind::Down && m_focusStop >= 0)
        {
            SetFocusStop ((int) i);
        }
    }

    if (!handled && m_dismissible)
    {
        if (ev.kind == DxuiMouseEventKind::Move || ev.kind == DxuiMouseEventKind::Leave)
        {
            m_dismissHover = inClose && ev.kind == DxuiMouseEventKind::Move;
        }
        else if (ev.kind == DxuiMouseEventKind::Down && inClose)
        {
            m_dismissPressed = true;
            handled          = true;

            if (m_focusStop >= 0)
            {
                SetFocusStop ((int) m_actions.size());
            }
        }
        else if (ev.kind == DxuiMouseEventKind::Up && m_dismissPressed)
        {
            m_dismissPressed = false;
            handled          = true;

            if (inClose && m_onDismiss)
            {
                m_onDismiss();
            }
        }
    }

    return handled;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DxuiInfoBar::PaintCloseBox
//
//  The X a tab closes with, in the notice's text color, over a faint wash of
//  that color while the pointer is on it and a stronger one while pressed.
//
////////////////////////////////////////////////////////////////////////////////

void DxuiInfoBar::PaintCloseBox (IDxuiPainter & painter, IDxuiTextRenderer & text, const IDxuiTheme & theme) const
{
    constexpr uint32_t  kHoverAlpha   = 0x1F000000u;
    constexpr uint32_t  kPressedAlpha = 0x33000000u;
    constexpr wchar_t   kMdl2Family[] = L"Segoe MDL2 Assets";
    HRESULT             hr            = S_OK;
    float               left          = (float) m_dismissRect.left;
    float               top           = (float) m_dismissRect.top;
    float               width         = (float) (m_dismissRect.right  - m_dismissRect.left);
    float               height        = (float) (m_dismissRect.bottom - m_dismissRect.top);
    uint32_t            glyph         = theme.InfoBarForeground();



    if (m_dismissHover || m_dismissPressed)
    {
        painter.FillRoundedRect (left, top, width, height, m_scaler.ToPxf (4.0f),
                                 (glyph & 0x00FFFFFFu) | (m_dismissPressed ? kPressedAlpha : kHoverAlpha));
    }

    hr = text.DrawString (s_kpszMdl2ChromeClose, left, top, width, height, glyph,
                          m_scaler.ToPxf (s_kCloseGlyphDip), kMdl2Family,
                          DxuiTextHAlign::Center, DxuiTextVAlign::Center);
    IGNORE_RETURN_VALUE (hr, S_OK);

    if (m_focusStop == (int) m_actions.size() && m_focusCueVisible)
    {
        DxuiFocusRing::Around (painter, left, top, width, height, m_scaler, theme.FocusRing());
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  DxuiInfoBar::GetActionWidthDip
//
//  A fixed width put a longer label such as "Show invocation" against the
//  button's sides, so each is sized to its label as dialog buttons are.
//
////////////////////////////////////////////////////////////////////////////////

float DxuiInfoBar::GetActionWidthDip (const DxuiButton & action) const
{
    float  width = (float) DxuiButtonRow::GetWidthForLabel (action.GetAccessibleName());



    if (m_isActionWidthSet)
    {
        return m_actionWidthDip;
    }

    return (width > s_kActionWidthDip) ? width : s_kActionWidthDip;
}