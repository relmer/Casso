#include "Pch.h"

#include "CassoExplorer/CassoLinkBootstrapDialog.h"
#include "CassoExplorer/Window/ExplorerMetrics.h"
#include "CassoExplorer/Window/ExplorerTextStyles.h"





////////////////////////////////////////////////////////////////////////////////
//
//  CassoLinkCommandBox::CassoLinkCommandBox
//
////////////////////////////////////////////////////////////////////////////////

CassoLinkCommandBox::CassoLinkCommandBox()
{
    m_text.SetFontFace (DxuiTheme::kMonoFace);
    m_text.SetTextAlign (DxuiTextHAlign::Left, DxuiTextVAlign::Top);
    ExplorerTextStyles::Apply (m_text, ExplorerTextStyles::kFormLabel);

    Adopt (m_text);
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoLinkCommandBox::MeasureHeightPx
//
////////////////////////////////////////////////////////////////////////////////

int CassoLinkCommandBox::MeasureHeightPx (int widthPx, const DxuiDpiScaler & scaler) const
{
    HRESULT  hr       = S_OK;
    int      textPx   = std::max (1, widthPx - 2 * scaler.ToPx (kPadXDip));
    float    widthDip = (float) textPx * (float) DxuiDpiScaler::kBaseDpi / (float) scaler.GetDpi();
    float    textDip  = 0.0f;
    int      heightPx = scaler.ToPx (ExplorerMetrics::kStackLabelHeightDip);



    hr = m_text.MeasureWrappedDip (widthDip, textDip);

    if (SUCCEEDED (hr))
    {
        heightPx = std::max (heightPx, scaler.ToPx ((int) std::ceil (textDip)));
    }

    return heightPx + 2 * scaler.ToPx (kPadYDip);
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoLinkCommandBox::Layout
//
////////////////////////////////////////////////////////////////////////////////

void CassoLinkCommandBox::Layout (const RECT & boundsDip, const DxuiDpiScaler & scaler)
{
    int  padX = scaler.ToPx (kPadXDip);
    int  padY = scaler.ToPx (kPadYDip);



    SetBounds (boundsDip);

    m_scaler = scaler;

    m_text.Layout (RECT { boundsDip.left + padX, boundsDip.top + padY, boundsDip.right - padX, boundsDip.bottom - padY }, scaler);
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoLinkCommandBox::Paint
//
////////////////////////////////////////////////////////////////////////////////

void CassoLinkCommandBox::Paint (IDxuiPainter & painter, IDxuiTextRenderer & text, const IDxuiTheme & theme)
{
    RECT   bounds = GetBounds();
    float  radius = (float) m_scaler.ToPxf (kRadiusDip);
    float  width  = (float) (bounds.right - bounds.left);
    float  height = (float) (bounds.bottom - bounds.top);



    painter.FillRoundedRect    ((float) bounds.left, (float) bounds.top, width, height, radius, theme.TextViewBackground());
    painter.OutlineRoundedRect ((float) bounds.left, (float) bounds.top, width, height, radius, 1.0f, theme.Border());

    DxuiPanel::Paint (painter, text, theme);
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoLinkBootstrapPanel::Init
//
////////////////////////////////////////////////////////////////////////////////

void CassoLinkBootstrapPanel::Init (const Parts & parts)
{
    m_parts = parts;

    Adopt (*parts.connectedLabel);
    Adopt (*parts.connected);
    Adopt (*parts.detailLabel);
    Adopt (*parts.detail);
    Adopt (*parts.osLabel);
    Adopt (*parts.os);

    for (size_t index = 0; index < kMaxSteps; index++)
    {
        Adopt (*parts.steps[index]);
        Adopt (*parts.boxes[index]);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoLinkBootstrapPanel::Layout
//
////////////////////////////////////////////////////////////////////////////////

void CassoLinkBootstrapPanel::Layout (const RECT & boundsDip, const DxuiDpiScaler & scaler)
{
    SetBounds (boundsDip);

    m_scaler = scaler;

    Arrange (boundsDip, scaler, true);
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoLinkBootstrapPanel::OnMouse
//
////////////////////////////////////////////////////////////////////////////////

bool CassoLinkBootstrapPanel::OnMouse (const DxuiMouseEvent & ev)
{
    return m_parts.connected->OnMouse (ev)
        || (m_parts.detail->IsVisible() && m_parts.detail->OnMouse (ev))
        || (m_parts.os->IsVisible()     && m_parts.os->OnMouse (ev));
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoLinkBootstrapPanel::TryMeasureHeightPx
//
////////////////////////////////////////////////////////////////////////////////

bool CassoLinkBootstrapPanel::TryMeasureHeightPx (IDxuiTextRenderer & text, const IDxuiTheme & theme, int widthPx, int & heightPx)
{
    UNREFERENCED_PARAMETER (text);
    UNREFERENCED_PARAMETER (theme);

    heightPx = GetRequiredHeightPx (widthPx);

    return true;
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoLinkBootstrapPanel::GetLabelHeightPx
//
////////////////////////////////////////////////////////////////////////////////

int CassoLinkBootstrapPanel::GetLabelHeightPx (const DxuiLabel & label, int widthPx, const DxuiDpiScaler & scaler)
{
    HRESULT  hr       = S_OK;
    float    widthDip = (float) widthPx * (float) DxuiDpiScaler::kBaseDpi / (float) scaler.GetDpi();
    float    textDip  = 0.0f;
    int      heightPx = scaler.ToPx (ExplorerMetrics::kStackLabelHeightDip);



    hr = label.MeasureWrappedDip (widthDip, textDip);

    if (SUCCEEDED (hr))
    {
        heightPx = std::max (heightPx, scaler.ToPx ((int) std::ceil (textDip)));
    }

    return heightPx;
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoLinkBootstrapPanel::Arrange
//
//  Returns the height of the stack. Hidden rows take no room.
//
////////////////////////////////////////////////////////////////////////////////

int CassoLinkBootstrapPanel::Arrange (const RECT & bounds, const DxuiDpiScaler & scaler, bool place)
{
    int  width   = bounds.right - bounds.left;
    int  gap     = scaler.ToPx (kSectionGapDip);
    int  nearGap = scaler.ToPx (ExplorerMetrics::kStackGapDip);
    int  boxGap  = scaler.ToPx (kBoxGapDip);
    int  field   = scaler.ToPx (ExplorerMetrics::kStackFieldHeightDip);
    int  labelW  = width * 2 / 5;
    int  top     = bounds.top;



    for (auto [label, box] : { std::pair { m_parts.connectedLabel, m_parts.connected }, std::pair { m_parts.detailLabel, m_parts.detail }, std::pair { m_parts.osLabel, m_parts.os } })
    {
        if (!box->IsVisible())
        {
            continue;
        }

        if (place)
        {
            label->Layout (RECT { bounds.left, top, bounds.left + labelW, top + field }, scaler);
            box->Layout   (RECT { bounds.left + labelW, top, bounds.right, top + field }, scaler);
        }

        top += field + nearGap;
    }

    top += gap - nearGap;

    for (size_t index = 0; index < kMaxSteps; index++)
    {
        DxuiLabel            * step = m_parts.steps[index];
        CassoLinkCommandBox  * box  = m_parts.boxes[index];
        int                    tall = 0;

        if (!step->IsVisible())
        {
            continue;
        }

        tall = GetLabelHeightPx (*step, width, scaler);

        if (place)
        {
            step->Layout (RECT { bounds.left, top, bounds.right, top + tall }, scaler);
        }

        top += tall;

        if (box->IsVisible())
        {
            tall = box->MeasureHeightPx (width, scaler);

            if (place)
            {
                box->Layout (RECT { bounds.left, top + boxGap, bounds.right, top + boxGap + tall }, scaler);
            }

            top += boxGap + tall;
        }

        top += gap;
    }

    return top - gap - bounds.top;
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoLinkBootstrapDialog::GetPorts
//
////////////////////////////////////////////////////////////////////////////////

std::vector<LinkBootstrapChoices::Port> CassoLinkBootstrapDialog::GetPorts() const
{
    if (m_cassette.cassetteLink)
    {
        return { LinkBootstrapChoices::Port::Cassette };
    }

    return { LinkBootstrapChoices::Port::SuperSerialCard, LinkBootstrapChoices::Port::AppleIIcSerial, LinkBootstrapChoices::Port::AppleIIgsModem, LinkBootstrapChoices::Port::Cassette };
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoLinkBootstrapDialog::OnCreate
//
////////////////////////////////////////////////////////////////////////////////

void CassoLinkBootstrapDialog::OnCreate()
{
    std::vector<LinkBootstrapChoices::Port>  ports    = GetPorts();
    std::vector<std::wstring>                labels;
    CassoLinkBootstrapPanel::Parts           parts;
    DxuiButton                             * start    = nullptr;
    auto                                     selected = std::ranges::find (ports, m_choices.port);



    for (DxuiLabel * label : { &m_connectedLabel, &m_detailLabel, &m_osLabel })
    {
        ExplorerTextStyles::Apply (*label, ExplorerTextStyles::kFormLabel);
        label->SetTextAlign (DxuiTextHAlign::Left, DxuiTextVAlign::Center);
    }

    m_connectedLabel.SetText (L"How is the computer connected?");
    m_osLabel.SetText        (L"Which OS is booted on the computer?");

    for (LinkBootstrapChoices::Port port : ports)
    {
        labels.push_back (port == LinkBootstrapChoices::Port::SuperSerialCard ? L"Super Serial Card"
                        : port == LinkBootstrapChoices::Port::AppleIIcSerial  ? L"Apple //c serial port"
                        : port == LinkBootstrapChoices::Port::AppleIIgsModem  ? L"Apple IIgs modem port"
                        :                                                       L"Cassette input");
    }

    if (selected == ports.end())
    {
        m_choices.port = ports.front();
        selected       = ports.begin();
    }

    m_connected.SetPopupHost (GetPopupHost());
    m_connected.SetItems     (labels);
    m_connected.SetSelected  ((int) (selected - ports.begin()));
    m_connected.SetSelect    ([this] (int index) { ChooseConnected (index); });

    m_detail.SetPopupHost (GetPopupHost());
    m_detail.SetSelect    ([this] (int index) { ChooseDetail (index); });

    m_os.SetPopupHost (GetPopupHost());
    m_os.SetItems     ({ L"None", L"DOS 3.3", L"ProDOS" });
    m_os.SetSelected  ((int) m_choices.os);
    m_os.SetSelect    ([this] (int index) { m_choices.os = (LinkBootstrapChoices::Os) index; ShowChoices(); });

    parts.connectedLabel = &m_connectedLabel;
    parts.connected      = &m_connected;
    parts.detailLabel    = &m_detailLabel;
    parts.detail         = &m_detail;
    parts.osLabel        = &m_osLabel;
    parts.os             = &m_os;

    for (size_t index = 0; index < CassoLinkBootstrapPanel::kMaxSteps; index++)
    {
        ExplorerTextStyles::Apply (m_steps[index], ExplorerTextStyles::kFormLabel);
        m_steps[index].SetTextAlign (DxuiTextHAlign::Left, DxuiTextVAlign::Top);

        parts.steps[index] = &m_steps[index];
        parts.boxes[index] = &m_boxes[index];
    }

    m_body = CreateDialogContent<CassoLinkBootstrapPanel>();
    m_body->Init (parts);

    ChooseConnected ((int) (selected - ports.begin()));

    start = AddDialogButton (L"Bootstrap", IDOK);
    AddDialogButton (L"Cancel", IDCANCEL);

    start->SetOnClick ([this]()
    {
        m_confirmed = true;
        EndDialog (IDOK);
    });

    SetInitialFocus (start);
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoLinkBootstrapDialog::ChooseConnected
//
//  The second dropdown lists a Super Serial Card's slots or the //c's ports,
//  and is hidden for the cassette input.
//
////////////////////////////////////////////////////////////////////////////////

void CassoLinkBootstrapDialog::ChooseConnected (int index)
{
    std::vector<LinkBootstrapChoices::Port>  ports = GetPorts();
    std::vector<std::wstring>                items;



    if (index >= 0 && (size_t) index < ports.size())
    {
        m_choices.port = ports[(size_t) index];
    }

    if (m_choices.port == LinkBootstrapChoices::Port::SuperSerialCard)
    {
        for (int slot = LinkBootstrapChoices::kMinSlot; slot <= LinkBootstrapChoices::kMaxSlot; slot++)
        {
            items.push_back (std::format (L"Slot {}", slot));
        }

        m_detailLabel.SetText (L"Which slot is the card in?");
        m_detail.SetItems     (items);
        m_detail.SetSelected  (m_choices.slot - LinkBootstrapChoices::kMinSlot);
    }
    else if (m_choices.port == LinkBootstrapChoices::Port::AppleIIcSerial)
    {
        m_detailLabel.SetText (L"Which port is the cable in?");
        m_detail.SetItems     ({ L"Port 1 (printer)", L"Port 2 (modem)" });
        m_detail.SetSelected  (m_choices.iicPort - 1);
    }

    ShowChoices();
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoLinkBootstrapDialog::ChooseDetail
//
////////////////////////////////////////////////////////////////////////////////

void CassoLinkBootstrapDialog::ChooseDetail (int index)
{
    if (m_choices.port == LinkBootstrapChoices::Port::SuperSerialCard)
    {
        m_choices.slot = LinkBootstrapChoices::kMinSlot + index;
    }
    else
    {
        m_choices.iicPort = index + 1;
    }

    ShowChoices();
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoLinkBootstrapDialog::ShowChoices
//
//  The rows and steps for the choices, numbered, and the window fitted to
//  them.
//
////////////////////////////////////////////////////////////////////////////////

void CassoLinkBootstrapDialog::ShowChoices()
{
    std::vector<LinkBootstrapSteps::Step>  steps  = LinkBootstrapSteps::Build (m_choices, m_cassette);
    bool                                   serial = m_choices.port == LinkBootstrapChoices::Port::SuperSerialCard || m_choices.port == LinkBootstrapChoices::Port::AppleIIcSerial;
    bool                                   port1  = m_choices.port == LinkBootstrapChoices::Port::AppleIIcSerial && m_choices.iicPort == 1;



    m_detailLabel.SetVisible (serial);
    m_detail.SetVisible      (serial);
    m_osLabel.SetVisible     (port1);
    m_os.SetVisible          (port1);

    for (size_t index = 0; index < CassoLinkBootstrapPanel::kMaxSteps; index++)
    {
        bool  shown = index < steps.size();

        m_steps[index].SetVisible (shown);
        m_boxes[index].SetVisible (shown && !steps[index].command.empty());

        if (shown)
        {
            m_steps[index].SetText   (std::format (L"{}. {}", index + 1, steps[index].text));
            m_boxes[index].SetCommand (steps[index].command);
        }
    }

    FitToContent();

    //  Rebuild the Tab order so that it includes the rows visible now.
    if (GetHwnd() != nullptr)
    {
        RefreshFocusOrder (&m_connected);
        Invalidate();
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoLinkBootstrapDialog::FitToContent
//
//  The window grows or shrinks so the buttons, anchored to its bottom, sit
//  just under the steps.
//
////////////////////////////////////////////////////////////////////////////////

void CassoLinkBootstrapDialog::FitToContent()
{
    RECT  content = {};
    RECT  window  = {};
    int   delta   = 0;



    if (m_body == nullptr || GetHwnd() == nullptr)
    {
        return;
    }

    content = m_body->GetBounds();

    if (content.bottom <= content.top || content.right <= content.left)
    {
        return;
    }

    delta = m_body->GetRequiredHeightPx (content.right - content.left) - (int) (content.bottom - content.top);

    if (delta != 0 && GetWindowRect (GetHwnd(), &window))
    {
        SetWindowPos (GetHwnd(), nullptr, 0, 0, window.right - window.left, window.bottom - window.top + delta,
                      SWP_NOMOVE | SWP_NOZORDER | SWP_NOACTIVATE);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoLinkBootstrapDialog::OnDialogTick
//
////////////////////////////////////////////////////////////////////////////////

void CassoLinkBootstrapDialog::OnDialogTick()
{
    if (!m_fitted && m_body != nullptr && m_body->GetBounds().bottom > m_body->GetBounds().top)
    {
        m_fitted = true;
        FitToContent();
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoLinkBootstrapDialog::Ask
//
////////////////////////////////////////////////////////////////////////////////

bool CassoLinkBootstrapDialog::Ask (HWND owner, const IDxuiTheme * theme, const LinkBootstrapSteps::Cassette & cassette, LinkBootstrapChoices & ioChoices)
{
    HRESULT                   hr = S_OK;
    CassoLinkBootstrapDialog  dialog;
    DxuiWindow::CreateParams  params;



    dialog.m_cassette = cassette;
    dialog.m_choices  = ioChoices;

    params.title                    = L"Bootstrap the computer";
    params.hInstance                = GetModuleHandleW (nullptr);
    params.ownerHwnd                = owner;
    params.initialSizeDip           = { 620, 420 };
    params.minSizeDip               = { 480, 260 };
    params.resizable                = false;
    params.insetContentBelowCaption = true;
    params.captionStyle             = DxuiCaptionStyle::CloseOnly;
    params.placement                = DxuiWindowPlacement::CenteredOnOwner;

    hr = dialog.Create (params);

    if (FAILED (hr))
    {
        return false;
    }

    dialog.SetTheme (theme);
    dialog.ShowModalDialog (IDOK);

    if (dialog.m_confirmed)
    {
        ioChoices = dialog.m_choices;
    }

    return dialog.m_confirmed;
}
