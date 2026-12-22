#include "Pch.h"

#include "Ui/PrinterStatusBand.h"

#include "Devices/Printer/PrinterChromeModel.h"
#include "Ui/Chrome/PrinterStatusLed.h"





static constexpr uint32_t  s_kRgbMask       = 0x00FFFFFFu;
static constexpr uint32_t  s_kHaloAlpha     = 0x80000000u;
static constexpr uint32_t  s_kIdleLightAlpha = 0x66000000u;   // the unlit light, a dim ring of the muted ink





////////////////////////////////////////////////////////////////////////////////
//
//  PrinterStatusBand::Create
//
//  The light's field contains a single space, because a field with no text is
//  skipped along with its overlay.
//
////////////////////////////////////////////////////////////////////////////////

void PrinterStatusBand::Create (DxuiPanel & parent, double minZoom, double maxZoom, ZoomFn onZoom, StepFn onStep)
{
    DxuiStatusBar::Field  light;
    DxuiStatusBar::Field  state;
    DxuiStatusBar::Field  hint;
    DxuiStatusBar::Field  page;
    DxuiStatusBar::Field  zoom;



    m_zoomControl = parent.CreateChild<DxuiZoomControl>();
    m_zoomControl->SetRange     (minZoom, maxZoom, false);
    m_zoomControl->SetResetZoom (minZoom);
    m_zoomControl->SetShowBox   (false);
    m_zoomControl->SetOnZoom    (std::move (onZoom));
    m_zoomControl->SetOnStep    (std::move (onStep));

    light.text     = L" ";
    light.widthDip = kLightDip;
    light.overlay  = [this] (IDxuiPainter & painter, const RECT & cell) { PaintLight (painter, cell); };

    state.widthDip = kStateDip;
    hint.stretch   = true;
    page.widthDip  = kPageDip;
    zoom.widthDip  = DxuiZoomControl::kWidthDip + 2 * kZoomPadDip;

    m_bar.SetDividers (false);
    m_bar.SetFields   ({ light, state, hint, page, zoom });

    SetStatus   (PrinterStatus::Idle);
    SetRowsUsed (0);
    m_bar.SetText (kFieldHint, PrinterChromeModel::kpszHint);
}





////////////////////////////////////////////////////////////////////////////////
//
//  PrinterStatusBand::SetStatus
//
////////////////////////////////////////////////////////////////////////////////

void PrinterStatusBand::SetStatus (PrinterStatus status)
{
    m_status = status;
    m_bar.SetText (kFieldState, PrinterChromeModel::GetStatusText (status));
}





////////////////////////////////////////////////////////////////////////////////
//
//  PrinterStatusBand::SetRowsUsed
//
////////////////////////////////////////////////////////////////////////////////

void PrinterStatusBand::SetRowsUsed (int rowsUsed)
{
    m_bar.SetText (kFieldPage, PrinterChromeModel::GetPageText (rowsUsed));
}





////////////////////////////////////////////////////////////////////////////////
//
//  PrinterStatusBand::SetZoom
//
////////////////////////////////////////////////////////////////////////////////

void PrinterStatusBand::SetZoom (double zoom)
{
    m_zoomControl->SetZoom (zoom);
}





////////////////////////////////////////////////////////////////////////////////
//
//  PrinterStatusBand::Tick
//
//  The zoom the control reported is passed back to it, so a thumb being dragged is
//  not moved. The window sets the zoom through SetZoom.
//
////////////////////////////////////////////////////////////////////////////////

bool PrinterStatusBand::Tick (HWND owner, int64_t nowMs)
{
    return m_zoomControl->Follow (owner, m_zoomControl->GetZoom(), nowMs);
}





////////////////////////////////////////////////////////////////////////////////
//
//  PrinterStatusBand::GetHeightPx
//
////////////////////////////////////////////////////////////////////////////////

int PrinterStatusBand::GetHeightPx (const DxuiDpiScaler & scaler) const
{
    return scaler.ToPx (DxuiStatusBar::GetBandDp());
}





////////////////////////////////////////////////////////////////////////////////
//
//  PrinterStatusBand::Layout
//
//  The zoom's button is centered in the bar's last field.
//
////////////////////////////////////////////////////////////////////////////////

void PrinterStatusBand::Layout (const RECT & area, const DxuiDpiScaler & scaler)
{
    RECT  zoom = {};



    m_scaler = scaler;
    m_bandPx = area;

    m_bar.Layout (area, scaler);

    zoom = m_bar.GetFieldRect (kFieldZoom);
    m_zoomControl->PlaceInRow ({ zoom.left, area.top, zoom.right - scaler.ToPx (kZoomPadDip), area.bottom }, RECT {}, scaler);
}





////////////////////////////////////////////////////////////////////////////////
//
//  PrinterStatusBand::Paint
//
//  The bar, with a divider along the band's top.
//
////////////////////////////////////////////////////////////////////////////////

void PrinterStatusBand::Paint (IDxuiPainter & painter, IDxuiTextRenderer & text, const IDxuiTheme & theme)
{
    float  lineW = (float) (std::max) (1L, std::lround (m_scaler.ToPxf (1.0f)));



    m_idleArgb = (theme.ForegroundMuted() & s_kRgbMask) | s_kIdleLightAlpha;

    m_bar.Paint (painter, text, theme);

    painter.FillRect ((float) m_bandPx.left, (float) m_bandPx.top,
                      (float) (m_bandPx.right - m_bandPx.left), lineW, theme.Divider());
}





////////////////////////////////////////////////////////////////////////////////
//
//  PrinterStatusBand::PaintLight
//
//  A lit state is a dot with a halo in the color from PrinterStatusLed. An
//  idle printer draws a dim dot, so the light can always be read.
//
////////////////////////////////////////////////////////////////////////////////

void PrinterStatusBand::PaintLight (IDxuiPainter & painter, const RECT & cell) const
{
    float     cx   = (float) (cell.left + cell.right) * 0.5f;
    float     cy   = (float) (cell.top + cell.bottom) * 0.5f;
    float     r    = m_scaler.ToPxf (kLightRadiusDip);
    uint32_t  core = PrinterStatusLed::GetStatusCoreColor (m_status);



    if (core != 0)
    {
        painter.FillCircle (cx, cy, r * kHaloScale, (core & s_kRgbMask) | s_kHaloAlpha);
        painter.FillCircle (cx, cy, r,              core);
    }
    else
    {
        painter.FillCircle (cx, cy, r, m_idleArgb);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  PrinterStatusBand::PaintFocus
//
////////////////////////////////////////////////////////////////////////////////

void PrinterStatusBand::PaintFocus (IDxuiPainter & painter, const IDxuiTheme & theme, bool isFocused) const
{
    RECT  button = m_zoomControl->GetButtonRect();



    if (isFocused)
    {
        DxuiFocusRing::Around (painter,
                               (float) button.left,
                               (float) button.top,
                               (float) (button.right - button.left),
                               (float) (button.bottom - button.top),
                               m_scaler,
                               theme.FocusRing());
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  PrinterStatusBand::IsOverZoom / IsZoomDragging
//
////////////////////////////////////////////////////////////////////////////////

bool PrinterStatusBand::IsOverZoom (POINT pointPx) const
{
    return m_zoomControl != nullptr && m_zoomControl->IsOverControls (pointPx);
}


bool PrinterStatusBand::IsZoomDragging() const
{
    return m_zoomControl != nullptr && m_zoomControl->IsDragging();
}
