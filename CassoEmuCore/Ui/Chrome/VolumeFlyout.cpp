#include "Pch.h"

#include "VolumeFlyout.h"





////////////////////////////////////////////////////////////////////////////////
//
//  VolumeFlyout::VolumeFlyout
//
//  The readout names the state, not just the number: "Muted" while muted
//  (the slider shows 0 then), the percentage otherwise.
//
////////////////////////////////////////////////////////////////////////////////

VolumeFlyout::VolumeFlyout()
{
    m_focusable = false;

    m_slider.SetVertical      (true);
    m_slider.SetRange         (0.0f, 100.0f);
    m_slider.SetStep          (1.0f);
    m_slider.SetSuffix        (L"%");
    m_slider.SetDecimalPlaces (0);
    m_slider.SetShowTicks     (false);
    m_slider.SetValue         (100.0f);

    m_slider.SetOnChange ([this] (float v)
    {
        m_volume01 = v / 100.0f;
        if (m_sink) { m_sink (m_volume01, m_muted); }
    });

    m_slider.SetValueFormatter ([this] (float v) -> std::wstring
    {
        wchar_t  buf[16] = {};

        if (m_muted)
        {
            return L"Muted";
        }

        swprintf_s (buf, L"%d%%", (int) std::lround (v));
        return buf;
    });
}





////////////////////////////////////////////////////////////////////////////////
//
//  VolumeFlyout::SetVolume / ToggleMute
//
//  Muted DISPLAYS as silence -- slider at the bottom, 0% -- while the stored
//  level survives underneath, so unmuting restores exactly what the user
//  had. A press on the slider while muted unmutes, and the drag from 0 sets
//  the new level.
//
////////////////////////////////////////////////////////////////////////////////

void VolumeFlyout::SetVolume (float volume01, bool muted)
{
    m_volume01 = std::clamp (volume01, 0.0f, 1.0f);
    m_muted    = muted;

    m_slider.SetValue (m_muted ? 0.0f : m_volume01 * 100.0f);
}


void VolumeFlyout::ToggleMute()
{
    SetVolume (m_volume01, !m_muted);

    if (m_sink) { m_sink (m_volume01, m_muted); }
}





////////////////////////////////////////////////////////////////////////////////
//
//  VolumeFlyout::Layout / Paint / OnMouse
//
//  Motion goes to the slider first while it is tracking a drag. A wheel notch
//  moves the level by kWheelNotchPercent.
//
////////////////////////////////////////////////////////////////////////////////

void VolumeFlyout::Layout (const RECT & boundsDip, const DxuiDpiScaler & scaler)
{
    m_slider.Layout (boundsDip, scaler);
    SetBounds (boundsDip);
}


void VolumeFlyout::Paint (IDxuiPainter & painter, IDxuiTextRenderer & text, const IDxuiTheme & theme)
{
    m_slider.Paint (painter, text, theme);
}





////////////////////////////////////////////////////////////////////////////////
//
//  VolumeFlyout::OnMouse
//
////////////////////////////////////////////////////////////////////////////////

bool VolumeFlyout::OnMouse (const DxuiMouseEvent & ev)
{
    bool  handled = false;



    switch (ev.kind)
    {
    case DxuiMouseEventKind::Move:
        handled = m_slider.OnMouseMove (ev.positionDip.x, ev.positionDip.y);
        m_slider.SetMouseHover (ev.positionDip.x, ev.positionDip.y);
        break;

    case DxuiMouseEventKind::Down:
    {
        bool  wasMuted = m_muted;

        m_muted = false;
        handled = m_slider.OnLButtonDown (ev.positionDip.x, ev.positionDip.y);

        if (!handled)
        {
            m_muted = wasMuted;
        }
        else if (wasMuted && m_sink)
        {
            m_sink (m_volume01, m_muted);
        }

        break;
    }

    case DxuiMouseEventKind::Up:
        handled = m_slider.OnLButtonUp (ev.positionDip.x, ev.positionDip.y);
        break;

    //  Muted, the wheel is inert, as the keys are. The level is stepped from
    //  the stored value, so a touchpad's fractions of a notch add up.
    case DxuiMouseEventKind::Wheel:
        if (!m_muted)
        {
            SetVolume (m_volume01 + ev.wheelDelta * kWheelNotchPercent / 100.0f, false);

            if (m_sink) { m_sink (m_volume01, m_muted); }

            handled = true;
        }

        break;

    default:
        break;
    }

    return handled;
}