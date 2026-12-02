#include "Pch.h"

#include "CassoExplorer/CassoLinkDiskDialog.h"
#include "CassoExplorer/Window/ExplorerMetrics.h"
#include "CassoExplorer/Window/ExplorerTextStyles.h"





////////////////////////////////////////////////////////////////////////////////
//
//  CassoLinkDiskPanel::Init
//
////////////////////////////////////////////////////////////////////////////////

void CassoLinkDiskPanel::Init (const Parts & parts)
{
    m_parts = parts;

    Adopt (*parts.kinds);
    Adopt (*parts.label);
    Adopt (*parts.disks);
    Adopt (*parts.browse);
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoLinkDiskPanel::Layout
//
////////////////////////////////////////////////////////////////////////////////

void CassoLinkDiskPanel::Layout (const RECT & boundsDip, const DxuiDpiScaler & scaler)
{
    SetBounds (boundsDip);

    m_scaler = scaler;

    Arrange (boundsDip, scaler, true);
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoLinkDiskPanel::OnMouse
//
////////////////////////////////////////////////////////////////////////////////

bool CassoLinkDiskPanel::OnMouse (const DxuiMouseEvent & ev)
{
    if (m_onMouse)
    {
        m_onMouse (ev);
    }

    return DxuiPanel::OnMouse (ev);
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoLinkDiskPanel::TryMeasureHeightPx
//
////////////////////////////////////////////////////////////////////////////////

bool CassoLinkDiskPanel::TryMeasureHeightPx (IDxuiTextRenderer & text, const IDxuiTheme & theme, int widthPx, int & heightPx)
{
    UNREFERENCED_PARAMETER (text);
    UNREFERENCED_PARAMETER (theme);

    heightPx = GetRequiredHeightPx (widthPx);

    return true;
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoLinkDiskPanel::Arrange
//
//  Returns the height of the options and, when it is visible, the disk row
//  under them. Each option is as tall as its description wraps.
//
////////////////////////////////////////////////////////////////////////////////

int CassoLinkDiskPanel::Arrange (const RECT & bounds, const DxuiDpiScaler & scaler, bool place)
{
    int                           width   = bounds.right - bounds.left;
    int                           gap     = scaler.ToPx (ExplorerMetrics::kStackGapDip);
    int                           field   = scaler.ToPx (ExplorerMetrics::kStackFieldHeightDip);
    int                           fieldX  = bounds.left + scaler.ToPx (kLabelWidthDip);
    int                           browseX = bounds.right - scaler.ToPx (kBrowseWidthDip);
    int                           optGap  = scaler.ToPx (kOptionGapDip);
    int                           top     = bounds.top;
    std::vector<DxuiRadioOption>  options = m_parts.kinds->GetOptions();



    for (DxuiRadioOption & option : options)
    {
        int  height = DxuiRadioGroup::MeasureOptionHeightPx (option, width, scaler);

        option.rect = RECT { bounds.left, top, bounds.right, top + height };
        top        += height + optGap;
    }

    top -= options.empty() ? 0 : optGap;

    if (place)
    {
        m_parts.kinds->Layout (RECT { bounds.left, bounds.top, bounds.right, top }, scaler);
        m_parts.kinds->SetOptions (std::move (options));
    }

    if (m_parts.disks->IsVisible())
    {
        top += scaler.ToPx (kSectionGapDip);

        if (place)
        {
            m_parts.label->Layout  (RECT { bounds.left, top, fieldX, top + field }, scaler);
            m_parts.disks->Layout  (RECT { fieldX, top, browseX - gap, top + field }, scaler);
            m_parts.browse->Layout (RECT { browseX, top, bounds.right, top + field }, scaler);
        }

        top += field;
    }

    return top - bounds.top;
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoLinkDiskDialog::OnCreate
//
//  A disabled choice's reason follows its description, on the next line.
//  The first enabled choice is selected.
//
////////////////////////////////////////////////////////////////////////////////

void CassoLinkDiskDialog::OnCreate()
{
    std::vector<DxuiRadioOption>   options;
    CassoLinkDiskPanel::Parts      parts;
    int                            first   = LinkDiskChoices::FindFirstEnabled (m_request.choices);



    for (const LinkDiskChoices::Choice & choice : m_request.choices)
    {
        DxuiRadioOption  option;

        option.label       = choice.label;
        option.description = choice.enabled ? choice.description : choice.description + L"\n" + choice.reason;
        option.enabled     = choice.enabled;
        options.push_back (std::move (option));
    }

    m_kinds.SetOptions  (std::move (options));
    m_kinds.SetSelected (first);
    m_kinds.SetOnChange ([this] (int index) { ChooseKind (index); });

    ExplorerTextStyles::Apply (m_label, ExplorerTextStyles::kFormLabel);
    m_label.SetTextAlign (DxuiTextHAlign::Left, DxuiTextVAlign::Center);

    m_combo.SetPopupHost (GetPopupHost());
    m_combo.SetElide     (DxuiElide::Middle);
    m_combo.SetOnHighlightChange ([this] (int index) { ShowListTip (index); });
    m_browse.SetLabel    (L"Browse...");

    m_tip.SetPopupHost (GetPopupHost());

    if (m_theme != nullptr)
    {
        m_tip.SetTheme (*m_theme);
    }

    parts.kinds  = &m_kinds;
    parts.label  = &m_label;
    parts.disks  = &m_combo;
    parts.browse = &m_browse;

    m_body = CreateDialogContent<CassoLinkDiskPanel>();
    m_body->Init (parts);
    m_body->SetOnMouse ([this] (const DxuiMouseEvent & ev) { ShowTip (ev); });
    SetDialogTickIntervalMs (kTipTickMs);

    m_ok = AddDialogButton (m_request.confirm, IDOK);
    m_ok->SetVariant (m_request.destructive ? DxuiButton::Variant::Danger : DxuiButton::Variant::Default);
    AddDialogButton (L"Cancel", IDCANCEL);

    m_browse.SetOnClick ([this]()
    {
        std::vector<std::wstring>  & history = GetHistory();
        int                          index   = m_combo.GetSelectedIndex();
        std::wstring                 disk    = (index >= 0 && index < (int) history.size()) ? history[(size_t) index] : std::wstring();



        if (m_request.browse && m_request.browse (GetHwnd(), GetKind(), disk) && !disk.empty())
        {
            std::erase_if (history, [&disk] (const std::wstring & listed) { return _wcsicmp (listed.c_str(), disk.c_str()) == 0; });
            history.insert (history.begin(), disk);
            ShowDisks (0);
        }
    });

    m_ok->SetOnClick ([this]()
    {
        std::vector<std::wstring>  & history = GetHistory();
        int                          index   = m_combo.GetSelectedIndex();
        bool                         needs   = LinkDiskChoices::NeedsUsersDisk (GetKind());



        if (needs && index >= 0 && index < (int) history.size())
        {
            m_result.usersDisk = history[(size_t) index];
        }

        if (!needs || !m_result.usersDisk.empty())
        {
            m_result.kind = GetKind();
            m_confirmed   = true;
            EndDialog (IDOK);
        }
    });

    ChooseKind (first);

    SetInitialFocus (first >= 0 ? (IDxuiControl *) m_ok : &m_kinds);
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoLinkDiskDialog::GetKind
//
////////////////////////////////////////////////////////////////////////////////

LinkDiskChoices::Kind CassoLinkDiskDialog::GetKind() const
{
    int  index = m_kinds.GetSelected();



    return (index >= 0 && index < (int) m_request.choices.size()) ? m_request.choices[(size_t) index].kind : LinkDiskChoices::Kind::AppleIIBoot;
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoLinkDiskDialog::GetHistory
//
//  The disks used before for the chosen kind: SOS disks for the Apple ///
//  disk, ProDOS disks otherwise.
//
////////////////////////////////////////////////////////////////////////////////

std::vector<std::wstring> & CassoLinkDiskDialog::GetHistory()
{
    return (GetKind() == LinkDiskChoices::Kind::Apple3Boot) ? m_request.sosHistory : m_request.prodosHistory;
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoLinkDiskDialog::ChooseKind
//
//  The disk row is shown for a disk made from one of the user's, labeled
//  for its system, and the window fitted to it.
//
////////////////////////////////////////////////////////////////////////////////

void CassoLinkDiskDialog::ChooseKind (int index)
{
    bool  needs = index >= 0 && LinkDiskChoices::NeedsUsersDisk (GetKind());



    m_label.SetText    (GetKind() == LinkDiskChoices::Kind::Apple3Boot ? L"SOS disk:" : L"ProDOS disk:");
    m_label.SetVisible (needs);
    m_combo.SetVisible (needs);
    m_browse.SetVisible (needs);

    ShowDisks (GetHistory().empty() ? -1 : 0);
    FitToContent();
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoLinkDiskDialog::ShowDisks
//
//  The dropdown lists the disks by file name. The confirm button is enabled
//  once a choice is made and, for a disk made from one of the user's, a
//  disk is chosen.
//
////////////////////////////////////////////////////////////////////////////////

void CassoLinkDiskDialog::ShowDisks (int selected)
{
    std::vector<std::wstring>  & history = GetHistory();
    std::vector<std::wstring>    files;
    int                          kind    = m_kinds.GetSelected();



    for (const std::wstring & disk : history)
    {
        files.push_back (std::filesystem::path (disk).filename().wstring());
    }

    m_combo.SetItems    (files);
    m_combo.SetSelected (selected);
    m_combo.SetEnabled  (!history.empty());

    if (m_ok != nullptr)
    {
        m_ok->SetEnabled (kind >= 0 && (!LinkDiskChoices::NeedsUsersDisk (GetKind()) || selected >= 0));
    }

    if (GetHwnd() != nullptr)
    {
        Invalidate();
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoLinkDiskDialog::ShowTip
//
//  With the pointer over the closed dropdown, the tip has the chosen disk's
//  full path; anywhere else, the tip is hidden.
//
////////////////////////////////////////////////////////////////////////////////

void CassoLinkDiskDialog::ShowTip (const DxuiMouseEvent & ev)
{
    std::vector<std::wstring>  & history = GetHistory();
    int64_t                      now     = (int64_t) GetTickCount64();
    int                          index   = m_combo.GetSelectedIndex();



    if (ev.kind != DxuiMouseEventKind::Move || m_combo.IsOpen())
    {
        return;
    }

    if (m_combo.IsVisible() && m_combo.HitTest (ev.positionDip.x, ev.positionDip.y) && index >= 0 && index < (int) history.size())
    {
        m_tip.RequestShow (m_combo.GetRect(), history[(size_t) index], now);
    }
    else
    {
        m_tip.RequestHide (now);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoLinkDiskDialog::ShowListTip
//
//  With the list open, the tip under the pointer has the full path of the
//  row the pointer is over.
//
////////////////////////////////////////////////////////////////////////////////

void CassoLinkDiskDialog::ShowListTip (int index)
{
    std::vector<std::wstring>  & history = GetHistory();
    int64_t                      now     = (int64_t) GetTickCount64();
    POINT                        pointer = {};



    if (m_combo.IsOpen() && index >= 0 && index < (int) history.size() && DxuiTooltip::LocatePointer (GetHwnd(), pointer))
    {
        m_tip.RequestShowNowBelowPointer (pointer, history[(size_t) index], now);
        m_listTip = true;
    }
    else
    {
        m_tip.RequestHide (now);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoLinkDiskDialog::FitToContent
//
//  The window grows or shrinks so the buttons, anchored to its bottom, sit
//  just under the content.
//
////////////////////////////////////////////////////////////////////////////////

void CassoLinkDiskDialog::FitToContent()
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
//  CassoLinkDiskDialog::OnDialogTick
//
//  The window is fitted once the content has its first layout. The tip
//  opens and closes on its dwell timers, and is hidden once the list is
//  closed.
//
////////////////////////////////////////////////////////////////////////////////

void CassoLinkDiskDialog::OnDialogTick()
{
    int64_t  now = (int64_t) GetTickCount64();



    if (!m_fitted && m_body != nullptr && m_body->GetBounds().bottom > m_body->GetBounds().top)
    {
        m_fitted = true;
        FitToContent();
    }

    if (m_listTip && !m_combo.IsOpen())
    {
        m_tip.RequestHide (now);
        m_listTip = false;
    }

    m_tip.Tick (now);
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoLinkDiskDialog::Choose
//
////////////////////////////////////////////////////////////////////////////////

bool CassoLinkDiskDialog::Choose (HWND owner, const IDxuiTheme * theme, const Request & request, Result & outResult)
{
    HRESULT                   hr     = S_OK;
    CassoLinkDiskDialog       dialog;
    DxuiWindow::CreateParams  params;



    dialog.m_request = request;
    dialog.m_theme   = theme;

    params.title                    = request.title;
    params.hInstance                = GetModuleHandleW (nullptr);
    params.ownerHwnd                = owner;
    params.initialSizeDip           = { 560, 360 };
    params.minSizeDip               = { 440, 200 };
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
    dialog.ShowModalDialog (IDCANCEL);

    if (dialog.m_confirmed)
    {
        outResult = dialog.m_result;
    }

    return dialog.m_confirmed;
}
