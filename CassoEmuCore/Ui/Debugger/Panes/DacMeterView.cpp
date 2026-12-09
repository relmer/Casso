#include "Pch.h"

#include "Ui/Debugger/Panes/DacMeterView.h"





////////////////////////////////////////////////////////////////////////////////
//
//  DacMeterView::GetPreferredHeightPx
//
////////////////////////////////////////////////////////////////////////////////

int DacMeterView::GetPreferredHeightPx (const DxuiDpiScaler & scaler) const
{
    return scaler.ToPx (kRowDip + kGapDip + kWaveDip);
}





////////////////////////////////////////////////////////////////////////////////
//
//  DacMeterView::GetFraction
//
////////////////////////////////////////////////////////////////////////////////

float DacMeterView::GetFraction (Byte level)
{
    return std::clamp ((float) level / (float) DiagnosticsDacTrace::kMaxLevel, 0.0f, 1.0f);
}





////////////////////////////////////////////////////////////////////////////////
//
//  DacMeterView::GetFillWidth
//
////////////////////////////////////////////////////////////////////////////////

float DacMeterView::GetFillWidth() const
{
    float  bar = std::max (0.0f, (float) (m_boundsDip.right - m_boundsDip.left) - m_scaler.ToPxf ((float) kLabelDip));



    return bar * GetFraction (m_trace.value);
}





////////////////////////////////////////////////////////////////////////////////
//
//  DacMeterView::GetWaveRect
//
////////////////////////////////////////////////////////////////////////////////

RECT DacMeterView::GetWaveRect() const
{
    LONG  top = m_boundsDip.top + m_scaler.ToPx (kRowDip + kGapDip);



    return RECT { m_boundsDip.left, top, m_boundsDip.right, std::min<LONG> (m_boundsDip.bottom, top + m_scaler.ToPx (kWaveDip)) };
}





////////////////////////////////////////////////////////////////////////////////
//
//  DacMeterView::GetLevelY
//
//  The highest level is the top of the waveform's box and level 0 is its
//  foot.
//
////////////////////////////////////////////////////////////////////////////////

float DacMeterView::GetLevelY (Byte level) const
{
    RECT  wave = GetWaveRect();



    return (float) wave.bottom - GetFraction (level) * (float) (wave.bottom - wave.top);
}





////////////////////////////////////////////////////////////////////////////////
//
//  DacMeterView::TryGetTipAt
//
//  Over the waveform, the level the trace had at that column; over the
//  meter, the level now.
//
////////////////////////////////////////////////////////////////////////////////

bool DacMeterView::TryGetTipAt (POINT point, std::wstring & text) const
{
    RECT    wave   = GetWaveRect();
    size_t  count  = m_trace.recent.size();
    size_t  index  = 0;
    int     width  = (int) (wave.right - wave.left);



    if (!m_visible || point.x < m_boundsDip.left || point.x >= m_boundsDip.right || point.y < m_boundsDip.top || point.y >= wave.bottom)
    {
        return false;
    }

    if (point.y < wave.top || count == 0 || width <= 0)
    {
        text = std::format (L"DAC level ${:02X} ({})", m_trace.value, m_trace.value);
        return true;
    }

    index = std::min (count - 1, (size_t) (point.x - wave.left) * count / (size_t) width);
    text  = std::format (L"DAC level ${:02X} ({})", m_trace.recent[index], m_trace.recent[index]);
    return true;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DacMeterView::Layout
//
////////////////////////////////////////////////////////////////////////////////

void DacMeterView::Layout (const RECT & boundsPx, const DxuiDpiScaler & scaler)
{
    m_boundsDip = boundsPx;
    m_scaler    = scaler;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DacMeterView::Paint
//
//  The waveform has a column of pixels for each pixel of its width, each
//  taking the level at its place in the trace. A column joins the one before
//  it with a vertical stroke where the level changed.
//
////////////////////////////////////////////////////////////////////////////////

void DacMeterView::Paint (IDxuiPainter & painter, IDxuiTextRenderer & text, const IDxuiTheme & theme)
{
    DxuiFontHandle  font   = theme.MonospaceFont();
    float           row    = m_scaler.ToPxf ((float) kRowDip);
    float           label  = m_scaler.ToPxf ((float) kLabelDip);
    float           left   = (float) m_boundsDip.left;
    float           top    = (float) m_boundsDip.top;
    float           bar    = std::max (0.0f, (float) (m_boundsDip.right - m_boundsDip.left) - label);
    float           textH  = m_scaler.ToPxf ((float) kTextDip);
    float           textY  = top + (row - textH) * 0.5f;
    float           line   = std::max (1.0f, std::round (m_scaler.ToPxf (1.0f)));
    RECT            wave   = GetWaveRect();
    size_t          count  = m_trace.recent.size();
    int             width  = (int) (wave.right - wave.left);
    float           yThis  = 0.0f;
    float           yPrev  = 0.0f;
    float           yHigh  = 0.0f;
    float           yLow   = 0.0f;
    size_t          index  = 0;
    std::wstring    value;
    HRESULT         hr     = S_OK;



    if (!m_visible)
    {
        return;
    }

    painter.FillRect (left + label, top, bar, row, theme.ControlBackground());
    painter.FillRect (left + label, top, GetFillWidth(), row, theme.Accent());

    hr = text.DrawString (L"DAC", left, textY, label, textH, theme.ForegroundMuted(), m_scaler.ToPxf (font.sizeDip), font.face,
                          DxuiTextHAlign::Left, DxuiTextVAlign::Center, DxuiFontWeight::Normal, false);
    IGNORE_RETURN_VALUE (hr, S_OK);

    value = std::format (L"${:02X}", m_trace.value);
    hr    = text.DrawString (value.c_str(), left + label + m_scaler.ToPxf ((float) kGapDip), textY, bar, textH, theme.Foreground(), m_scaler.ToPxf (font.sizeDip), font.face,
                             DxuiTextHAlign::Left, DxuiTextVAlign::Center, DxuiFontWeight::Normal, false);
    IGNORE_RETURN_VALUE (hr, S_OK);

    painter.FillRect ((float) wave.left, (float) wave.top, (float) width, (float) (wave.bottom - wave.top), theme.ControlBackground());

    for (int x = 0; x < width && count > 0; x++)
    {
        index = std::min (count - 1, (size_t) x * count / (size_t) width);
        yThis = GetLevelY (m_trace.recent[index]);
        yPrev = (x == 0) ? yThis : yPrev;
        yHigh = std::min (yThis, yPrev);
        yLow  = std::max (yThis, yPrev);

        painter.FillRect ((float) (wave.left + x), yHigh, 1.0f, std::max (line, yLow - yHigh + line), theme.Accent());
        yPrev = yThis;
    }
}
