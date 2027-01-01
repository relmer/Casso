#include "Pch.h"
#include "Theme/DxuiTheme.h"
#include "Render/DxuiTextRenderer.h"

#include "DxuiRadio.h"

#include "Core/DxuiFocusRing.h"
#include "Render/IDxuiPainter.h"
#include "Render/IDxuiTextRenderer.h"
#include "Core/DxuiEvents.h"





////////////////////////////////////////////////////////////////////////////////
//
//  SetSelected
//
////////////////////////////////////////////////////////////////////////////////

void DxuiRadioGroup::SetSelected (int index)
{
    if (index < 0 || index >= (int) m_options.size())
    {
        m_selected = -1;
        return;
    }

    m_selected = index;
}





////////////////////////////////////////////////////////////////////////////////
//
//  HitTest
//
////////////////////////////////////////////////////////////////////////////////

int DxuiRadioGroup::HitTest (int x, int y) const
{
    int     i   = 0;
    size_t  n   = m_options.size();
    int     hit = -1;



    if (m_enabled)
    {
        for (i = 0; i < (int) n && hit < 0; ++i)
        {
            const RECT & r = m_options[(size_t) i].rect;

            if (m_options[(size_t) i].enabled && x >= r.left && x < r.right && y >= r.top && y < r.bottom)
            {
                hit = i;
            }
        }
    }

    return hit;
}





////////////////////////////////////////////////////////////////////////////////
//
//  GetLabelLeft
//
//  Where an option's label begins, for text lined up under it.
//
////////////////////////////////////////////////////////////////////////////////

int DxuiRadioGroup::GetLabelLeft (int index) const
{
    return m_options[(size_t) index].rect.left + (int) std::ceil (m_scaler.ToPxf (kBoxSizeDip + kLabelGapDip));
}





////////////////////////////////////////////////////////////////////////////////
//
//  GetLabelRight
//
//  Where an option's label ends, for a control placed just past it.
//
////////////////////////////////////////////////////////////////////////////////

int DxuiRadioGroup::GetLabelRight (int index, IDxuiTextRenderer & text) const
{
    const RECT &  rect     = m_options[(size_t) index].rect;
    float         widthPx  = 0.0f;
    float         heightPx = 0.0f;
    HRESULT       hr       = text.MeasureString (m_options[(size_t) index].label.c_str(), m_scaler.ToPxf (kFontDip), DxuiTheme::kBodyFace, widthPx, heightPx);



    IGNORE_RETURN_VALUE (hr, S_OK);

    return rect.left + (int) std::ceil (m_scaler.ToPxf (kBoxSizeDip + kLabelGapDip) + widthPx);
}





////////////////////////////////////////////////////////////////////////////////
//
//  SetMouseHover
//
////////////////////////////////////////////////////////////////////////////////

void DxuiRadioGroup::SetMouseHover (int x, int y)
{
    m_hover = HitTest (x, y);

    if (m_pressedIdx >= 0 && m_pressedIdx != m_hover)
    {
        m_pressedIdx = -1;
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  OnLButtonDown
//
////////////////////////////////////////////////////////////////////////////////

bool DxuiRadioGroup::OnLButtonDown (int x, int y)
{
    int   hit      = HitTest (x, y);
    bool  wasHit   = (hit >= 0);



    if (wasHit)
    {
        m_pressedIdx = hit;
    }

    return wasHit;
}





////////////////////////////////////////////////////////////////////////////////
//
//  OnLButtonUp
//
////////////////////////////////////////////////////////////////////////////////

bool DxuiRadioGroup::OnLButtonUp (int x, int y)
{
    int  hit      = HitTest (x, y);
    bool consumed = m_pressedIdx >= 0 && hit == m_pressedIdx;



    m_pressedIdx = -1;

    if (consumed)
    {
        Commit (hit);
    }

    return consumed;
}





////////////////////////////////////////////////////////////////////////////////
//
//  OnKey
//
//  Arrow-key navigation within the group.
//
//  All four arrows work, in pairs. A radio group may be laid out horizontally
//  or vertically and the widget does not know which, so binding only one axis
//  would leave half the layouts unnavigable.
//
//  Selection WRAPS at both ends, matching the Windows radio-group convention.
//
//  Moving the selection COMMITS it immediately rather than merely previewing
//  it, which is how a radio group differs from a list: there is no separate
//  activation step, so arrowing through options is choosing them.
//
//  An unselected group (index -1) enters at the first option going forward and
//  the last going backward, so the first arrow press always lands somewhere
//  sensible. A disabled option is passed over.
//
////////////////////////////////////////////////////////////////////////////////

bool DxuiRadioGroup::OnKey (WPARAM vk)
{
    int     next     = m_selected;
    int     step     = 0;
    size_t  n        = m_options.size();
    bool    isActive = false;
    bool    handled  = false;



    isActive = m_enabled && m_focused && n != 0;

    if (isActive && (vk == VK_LEFT || vk == VK_UP))
    {
        step = -1;
    }
    else if (isActive && (vk == VK_RIGHT || vk == VK_DOWN))
    {
        step = 1;
    }
    else if (isActive && vk == VK_SPACE && m_selected < 0)
    {
        step = 1;
    }

    for (size_t tries = 0; step != 0 && tries < n && !handled; tries++)
    {
        if (step < 0)
        {
            next = (next <= 0) ? (int) (n - 1) : next - 1;
        }
        else
        {
            next = (next < 0 || next >= (int) n - 1) ? 0 : next + 1;
        }

        handled = m_options[(size_t) next].enabled;
    }

    if (handled)
    {
        Commit (next);
    }

    return handled;
}





////////////////////////////////////////////////////////////////////////////////
//
//  Commit
//
////////////////////////////////////////////////////////////////////////////////

void DxuiRadioGroup::Commit (int newIndex)
{
    bool  changed = (newIndex != m_selected);



    m_selected = newIndex;

    if (changed && m_change)
    {
        m_change (newIndex);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  DxuiRadioGroup::MeasureOptionHeightPx
//
//  The description wraps in the width beside the button, in the label's
//  font, as Paint draws it.
//
////////////////////////////////////////////////////////////////////////////////

int DxuiRadioGroup::MeasureOptionHeightPx (const DxuiRadioOption & option, int widthPx, const DxuiDpiScaler & scaler)
{
    HRESULT  hr        = S_OK;
    float    textPx    = (float) widthPx - scaler.ToPxf (s_kBoxSizeDip) - scaler.ToPxf (s_kLabelGapDip);
    float    widthDip  = textPx * (float) DxuiDpiScaler::kBaseDpi / (float) scaler.GetDpi();
    float    heightDip = 0.0f;
    int      heightPx  = (int) std::ceil (scaler.ToPxf (s_kLabelLineDip));



    if (!option.description.empty() && widthDip > 0.0f)
    {
        hr = DxuiTextRenderer::MeasureWrappedDip (option.description.c_str(), s_kFontDip, DxuiTheme::GetUiFace(), DxuiFontWeight::Normal, widthDip, heightDip);

        if (SUCCEEDED (hr))
        {
            heightPx += (int) std::ceil (scaler.ToPxf (heightDip));
        }
    }

    return heightPx;
}





////////////////////////////////////////////////////////////////////////////////
//
//  Paint
//
//  Draws each option: the circle, the selected dot, the focus ring, and the
//  label.
//
//  The circle centers on the LABEL, not on the option rect. For a plain
//  option those are the same thing. For a described one they are not: the box
//  is two lines tall, and centering on it would float the circle down between
//  the label and the description, pointing at neither.
//
//  Circles are drawn with the painter's polygon approximation because the
//  painter has no true circle primitive -- it is a solid-triangle batcher, and
//  keeping it that way is what makes it cheap.
//
//  The focus ring is drawn only on the SELECTED option, not on every option or
//  on a separately-tracked focused one. A radio group commits as it navigates,
//  so selection and keyboard position are always the same thing, and a second
//  indicator would imply a distinction that does not exist.
//
//  Disabled state changes three colors together -- circle, dot, and label -- so
//  the row reads as disabled as a whole rather than as a grayed label beside a
//  live-looking control. A disabled option in an enabled group is drawn the
//  same way.
//
////////////////////////////////////////////////////////////////////////////////

void DxuiRadioGroup::Paint (IDxuiPainter & painter, IDxuiTextRenderer & text, const IDxuiTheme & theme)
{



    HRESULT  hr         = S_OK;
    int      i          = 0;
    size_t   n          = m_options.size();
    float    boxSize    = m_scaler.ToPxf (kBoxSizeDip);
    float    dotInset   = m_scaler.ToPxf (s_kDotInsetDip);
    float    labelGap   = m_scaler.ToPxf (kLabelGapDip);
    float    fontDip    = m_scaler.ToPxf (kFontDip);
    float    labelsW    = 0.0f;



    //  The samples start in one column, after the widest label.
    for (const DxuiRadioOption & opt : m_options)
    {
        float    width    = 0.0f;
        float    height   = 0.0f;
        HRESULT  measured = opt.sample.empty() ? S_FALSE : text.MeasureString (opt.label.c_str(), fontDip, DxuiTheme::GetUiFace(), width, height);

        if (measured == S_OK)
        {
            labelsW = (std::max) (labelsW, width);
        }
    }

    for (i = 0; i < (int) n; ++i)
    {
        const DxuiRadioOption  & opt        = m_options[(size_t) i];
        bool                     live       = m_enabled && opt.enabled;
        uint32_t                 textColor  = live ? theme.Foreground() : theme.ForegroundDisabled();
        uint32_t                 outline    = live ? ((theme.Foreground() & 0x00FFFFFFu) | 0x99000000u) : theme.ForegroundDisabled();
        uint32_t                 chosenFill = live ? theme.Accent() : theme.ForegroundDisabled();
        uint32_t                 dotColor   = DxuiTheme::GetContrastingText (chosenFill);
        float                    boxLeft    = (float) opt.rect.left;
        float                    cx         = 0.0f;
        float                    cy         = 0.0f;
        float                    outerR     = 0.0f;
        float                    innerR     = 0.0f;
        float               labelBand = opt.description.empty()
                                        ? (float) (opt.rect.bottom - opt.rect.top)
                                        : m_scaler.ToPxf (s_kLabelLineDip);
        float               boxTop    = (float) opt.rect.top + (labelBand - boxSize) * 0.5f;
        cx = boxLeft + boxSize * 0.5f;
        cy = boxTop  + boxSize * 0.5f;
        outerR = boxSize * 0.5f;
        innerR = (boxSize - dotInset * 2.0f) * 0.5f;
        uint32_t            boxColor = live
                                            ? (m_hover == i ? theme.ButtonHover() : theme.ButtonIdle())
                                            : theme.PressedBackground();

        //  As Windows 11 draws one: an empty button is outlined in the text
        //  color at 60%, so it is visible on any background, and the selected one
        //  is filled with the accent color around its dot.
        if (m_selected == i)
        {
            painter.FillCircle (cx, cy, outerR, chosenFill);
            painter.FillCircle (cx, cy, innerR, dotColor);
        }
        else
        {
            painter.FillCircle         (cx, cy, outerR, boxColor);
            painter.OutlineRoundedRect (cx - outerR, cy - outerR, outerR * 2.0f, outerR * 2.0f, outerR, m_scaler.ToPxf (1.0f), outline);
        }

        float   textLeft  = boxLeft + boxSize + labelGap;
        float   textWidth = (float) (opt.rect.right - opt.rect.left) - boxSize - labelGap;
        float   rowHeight = (float) (opt.rect.bottom - opt.rect.top);
        float   labelH    = opt.description.empty() ? rowHeight : m_scaler.ToPxf (s_kLabelLineDip);

        //  An undescribed option centers its label in the whole row, exactly
        //  as before. A described one puts the label on the first line and
        //  gives the rest to the description, so adding descriptions to one
        //  option in a group does not shift the others.
        hr = text.DrawString (opt.label.c_str(),
                              textLeft,
                              (float) opt.rect.top,
                              textWidth,
                              labelH,
                              textColor,
                              fontDip,
                              DxuiTheme::GetUiFace(),
                              DxuiTextHAlign::Left,
                              DxuiTextVAlign::Center);
        IGNORE_RETURN_VALUE (hr, S_OK);

        if (!opt.sample.empty())
        {
            constexpr float  s_kSampleGapDip = 16.0f;
            float            sampleLeft      = textLeft + labelsW + m_scaler.ToPxf (s_kSampleGapDip);

            hr = text.DrawString (opt.sample.c_str(),
                                  sampleLeft,
                                  (float) opt.rect.top,
                                  textLeft + textWidth - sampleLeft,
                                  labelH,
                                  live ? theme.ForegroundMuted() : theme.ForegroundDisabled(),
                                  fontDip,
                                  DxuiTheme::kMonoFace,
                                  DxuiTextHAlign::Left,
                                  DxuiTextVAlign::Center);
            IGNORE_RETURN_VALUE (hr, S_OK);
        }

        //  The ring encloses the CIRCLE AND ITS LABEL, on the label's line.
        //  An option is one control; ringing the 16 DIP circle alone marked
        //  the smallest part of it. The description is left outside: it is
        //  explanatory text, not the control, and a ring two lines tall in a
        //  three-option group is a block, not a mark.
        //  With none selected the first option has the ring.
        if (m_focused && IsFocusCueVisible() && std::max (m_selected, 0) == i)
        {
            DxuiFocusRing::AroundRun (painter, text, opt.label, fontDip, DxuiTheme::GetUiFace(),
                                      boxLeft,
                                      textLeft,
                                      (float) opt.rect.top,
                                      labelH,
                                      boxSize,
                                      m_scaler,
                                      theme.FocusRing());
        }

        if (!opt.description.empty())
        {
            //  Muted, and disabled-muted when the group is: a description
            //  that stayed sharp while its label dimmed would read as the
            //  live part of a dead control.
            uint32_t   descColor = live ? theme.ForegroundMuted() : theme.ForegroundDisabled();

            hr = text.DrawString (opt.description.c_str(),
                                  textLeft,
                                  (float) opt.rect.top + labelH,
                                  textWidth,
                                  rowHeight - labelH,
                                  descColor,
                                  fontDip,
                                  DxuiTheme::GetUiFace(),
                                  DxuiTextHAlign::Left,
                                  DxuiTextVAlign::Top);
            IGNORE_RETURN_VALUE (hr, S_OK);
        }
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  DxuiRadioGroup::Layout  (IDxuiControl override)
//
//  Snaps the group's bounding box; per-option rects were already
//  populated by the caller via SetOptions and remain unchanged.
//
////////////////////////////////////////////////////////////////////////////////

void DxuiRadioGroup::Layout (const RECT & boundsDip, const DxuiDpiScaler & scaler)
{
    SetBounds (boundsDip);
    m_scaler = scaler;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DxuiRadioGroup::OnMouse
//
//  The IDxuiControl entry point: unpacks the event and forwards to the
//  per-gesture handlers, which take plain coordinates and are testable without
//  framework events.
//
//  A move only updates hover and is reported unhandled, so the pointer
//  crossing the group does not consume moves other widgets want.
//
//  Only the left button acts; a right-click belongs to the host.
//
////////////////////////////////////////////////////////////////////////////////

bool DxuiRadioGroup::OnMouse (const DxuiMouseEvent & ev)
{
    bool  handled = false;



    switch (ev.kind)
    {
    case DxuiMouseEventKind::Move:
        SetMouseHover (ev.positionDip.x, ev.positionDip.y);
        break;
    case DxuiMouseEventKind::Down:
        if (ev.button == DxuiMouseButton::Left)
        {
            handled = OnLButtonDown (ev.positionDip.x, ev.positionDip.y);
        }

        break;
    case DxuiMouseEventKind::Up:
        if (ev.button == DxuiMouseButton::Left)
        {
            handled = OnLButtonUp (ev.positionDip.x, ev.positionDip.y);
        }

        break;
    default:
        break;
    }

    return handled;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DxuiRadioGroup::OnKey  (IDxuiControl override)
//
////////////////////////////////////////////////////////////////////////////////

bool DxuiRadioGroup::OnKey (const DxuiKeyEvent & ev)
{
    bool  handled = false;



    if (ev.kind == DxuiKeyEventKind::Down)
    {
        handled = OnKey (ev.vk);
    }

    return handled;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DxuiRadioGroup::GetAccessibleName  (IDxuiControl override)
//
//  Returns the label of the selected option (or empty if no selection),
//  followed by its description where it has one.
//
//  THE DESCRIPTION IS PART OF THE NAME, not decoration. It exists precisely
//  because the label alone does not say what the option means -- so a reader
//  given the label by itself is left with the same guess the description was
//  added to remove, which is the one user who can least afford it.
//
////////////////////////////////////////////////////////////////////////////////

std::wstring DxuiRadioGroup::GetAccessibleName() const
{
    std::wstring  name;
    bool          hasSelection = false;



    hasSelection = m_selected >= 0 && m_selected < (int) m_options.size();

    if (hasSelection)
    {
        const DxuiRadioOption &  opt = m_options[(size_t) m_selected];

        name = opt.label;

        if (!opt.description.empty())
        {
            name += L". ";
            name += opt.description;
        }
    }

    return name;
}
