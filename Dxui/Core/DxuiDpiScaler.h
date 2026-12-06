#pragma once





////////////////////////////////////////////////////////////////////////////////
//
//  DxuiDpiScaler
//
//  Per-window holder of the effective DPI (96 * scale%). Owned by
//  UiShell and updated on WM_DPICHANGED. Layout / Paint code receives
//  it by const-reference and asks for scaled values directly --
//  callers never do the MulDiv math themselves and never thread a
//  raw `dpi` parameter through every function.
//
//  A scaler also has a zoom, 1 by default. GetDpi, ToPx and ToPxf scale by
//  the monitor's DPI times the zoom, so a control laid out with a zoomed
//  scaler is drawn larger without any zoom code in the control. A zoomed
//  panel passes its children a zoomed copy (Zoomed), so zooms nest.
//
//  Multiple windows can each own their own scaler with different
//  effective DPIs, so this is deliberately a non-singleton instance
//  member.
//
////////////////////////////////////////////////////////////////////////////////

class DxuiDpiScaler
{
public:
    static constexpr UINT  kBaseDpi = 96;

    void   SetDpi        (UINT dpi)    { m_dpi  = (dpi == 0) ? kBaseDpi : dpi; }
    void   SetZoom       (float zoom)  { m_zoom = (zoom > 0.0f) ? zoom : 1.0f; }

    // The monitor's DPI times the zoom.
    UINT   GetDpi        () const      { return (UINT) lroundf ((float) m_dpi * m_zoom); }

    // The monitor's DPI, for what must not zoom: window frames, the caption,
    // the resize edges.
    UINT   GetMonitorDpi () const      { return m_dpi; }
    float  GetZoom       () const      { return m_zoom; }

    // A copy with its zoom multiplied by `zoom`.
    DxuiDpiScaler  Zoomed (float zoom) const
    {
        DxuiDpiScaler  zoomed = *this;

        zoomed.SetZoom (m_zoom * zoom);
        return zoomed;
    }

    int    ToPx   (int   dip) const { return (int) lroundf ((float) dip * GetScale()); }
    float  ToPxf  (float dip) const { return dip * GetScale(); }

    bool   operator== (const DxuiDpiScaler & other) const = default;

private:
    float  GetScale () const { return (float) m_dpi * m_zoom / (float) kBaseDpi; }

    UINT   m_dpi  = kBaseDpi;
    float  m_zoom = 1.0f;
};
