#include "Pch.h"

#include "Ui/Debugger/TraceSavedInfobar.h"





////////////////////////////////////////////////////////////////////////////////
//
//  TraceSavedInfobar::TraceSavedInfobar
//
//  The controls are made hidden; the close button draws the Cancel glyph.
//
////////////////////////////////////////////////////////////////////////////////

TraceSavedInfobar::TraceSavedInfobar (DxuiPanel & parent, ChangedFn onChanged, FileFn onOpen, FileFn onShowInFolder) :
    m_onChanged      (std::move (onChanged)),
    m_onOpen         (std::move (onOpen)),
    m_onShowInFolder (std::move (onShowInFolder))
{
    m_bar          = parent.CreateChild<DxuiInfoBar>();
    m_openButton   = parent.CreateChild<DxuiButton> (L"Open");
    m_folderButton = parent.CreateChild<DxuiButton> (L"Show in folder");
    m_closeButton  = parent.CreateChild<DxuiButton> (s_kpszMdl2Cancel);

    m_bar->SetSeverity (DxuiInfoBar::Severity::Info);

    m_closeButton->SetGlyphFont (L"Segoe MDL2 Assets", DxuiToolbar::kCompactIconDip);
    m_closeButton->SetVariant   (DxuiButton::Variant::Toolbar);
    m_closeButton->SetTip       (L"Close");

    m_openButton->SetOnClick   ([this] { OnFileClicked (m_onOpen); });
    m_folderButton->SetOnClick ([this] { OnFileClicked (m_onShowInFolder); });
    m_closeButton->SetOnClick  ([this]
    {
        Hide();

        if (m_onChanged)
        {
            m_onChanged();
        }
    });

    Hide();
}





////////////////////////////////////////////////////////////////////////////////
//
//  TraceSavedInfobar::GetText
//
////////////////////////////////////////////////////////////////////////////////

std::wstring TraceSavedInfobar::GetText (const std::wstring & path)
{
    return std::format (L"Saved the trace to {}.", std::filesystem::path (path).filename().wstring());
}





////////////////////////////////////////////////////////////////////////////////
//
//  TraceSavedInfobar::Show
//
////////////////////////////////////////////////////////////////////////////////

void TraceSavedInfobar::Show (const std::wstring & path)
{
    m_path = path;
    m_bar->SetText (GetText (path));

    for (IDxuiControl * control : std::initializer_list<IDxuiControl *> { m_bar, m_openButton, m_folderButton, m_closeButton })
    {
        control->SetVisible (true);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  TraceSavedInfobar::Hide
//
////////////////////////////////////////////////////////////////////////////////

void TraceSavedInfobar::Hide()
{
    for (IDxuiControl * control : std::initializer_list<IDxuiControl *> { m_bar, m_openButton, m_folderButton, m_closeButton })
    {
        control->SetVisible (false);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  TraceSavedInfobar::Place
//
//  Lays the infobar out across `area`'s top and returns its height in pixels,
//  zero while it is down. The buttons sit at the trailing edge: Open, then
//  "Show in folder", then the close button.
//
////////////////////////////////////////////////////////////////////////////////

int TraceSavedInfobar::Place (const RECT & area, const DxuiDpiScaler & scaler)
{
    int  width   = (int) (area.right - area.left);
    int  buttonH = scaler.ToPx ((int) kButtonHeightDip);
    int  openW   = scaler.ToPx ((int) kOpenWidthDip);
    int  folderW = scaler.ToPx ((int) kFolderWidthDip);
    int  closeW  = scaler.ToPx ((int) kCloseWidthDip);
    int  gap     = scaler.ToPx ((int) kGapDip);
    int  edge    = scaler.ToPx ((int) kEdgeDip);
    int  pad     = scaler.ToPx ((int) kBandPadDip);
    int  height  = 0;
    int  buttonY = 0;
    int  closeX  = 0;
    int  folderX = 0;
    int  openX   = 0;



    if (!IsShown())
    {
        return 0;
    }

    m_bar->SetTrailingReservePx ((float) (edge + closeW + gap + folderW + gap + openW + gap));

    height = std::max ((int) std::ceil (m_bar->GetPreferredHeightPx ((float) width, scaler)), buttonH + pad * 2);
    m_bar->Layout (RECT { area.left, area.top, area.right, area.top + height }, scaler);

    buttonY = area.top + (height - buttonH) / 2;
    closeX  = (int) area.right - edge - closeW;
    folderX = closeX - gap - folderW;
    openX   = folderX - gap - openW;

    m_openButton->Layout   (RECT { openX,   buttonY, openX + openW,     buttonY + buttonH }, scaler);
    m_folderButton->Layout (RECT { folderX, buttonY, folderX + folderW, buttonY + buttonH }, scaler);
    m_closeButton->Layout  (RECT { closeX,  buttonY, closeX + closeW,   buttonY + buttonH }, scaler);

    return height;
}





////////////////////////////////////////////////////////////////////////////////
//
//  TraceSavedInfobar::IsShown
//
////////////////////////////////////////////////////////////////////////////////

bool TraceSavedInfobar::IsShown() const
{
    return m_bar->IsVisible();
}





////////////////////////////////////////////////////////////////////////////////
//
//  TraceSavedInfobar::OwnsControl
//
////////////////////////////////////////////////////////////////////////////////

bool TraceSavedInfobar::OwnsControl (const IDxuiControl * control) const
{
    return control != nullptr && (control == m_bar || control == m_openButton || control == m_folderButton || control == m_closeButton);
}





////////////////////////////////////////////////////////////////////////////////
//
//  TraceSavedInfobar::GetButtonAt
//
////////////////////////////////////////////////////////////////////////////////

DxuiButton * TraceSavedInfobar::GetButtonAt (POINT atDip) const
{
    if (!IsShown())
    {
        return nullptr;
    }

    for (DxuiButton * button : { m_openButton, m_folderButton, m_closeButton })
    {
        if (button->HitTest (atDip.x, atDip.y))
        {
            return button;
        }
    }

    return nullptr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  TraceSavedInfobar::RouteMouse
//
//  A press goes to the button under the pointer, and the other events go to
//  every button, for their hover and for a release that ends a press. Returns
//  whether a button took the event or a press was over a button.
//
////////////////////////////////////////////////////////////////////////////////

bool TraceSavedInfobar::RouteMouse (const DxuiMouseEvent & ev)
{
    bool  isHandled = false;
    bool  isPress   = ev.kind == DxuiMouseEventKind::Down;



    if (!IsShown())
    {
        return false;
    }

    for (DxuiButton * button : { m_openButton, m_folderButton, m_closeButton })
    {
        bool  isOver = button->HitTest (ev.positionDip.x, ev.positionDip.y);



        if (!isHandled && (isOver || !isPress))
        {
            isHandled = button->OnMouse (ev) || (isPress && isOver);
        }
    }

    return isHandled;
}





////////////////////////////////////////////////////////////////////////////////
//
//  TraceSavedInfobar::OnFileClicked
//
////////////////////////////////////////////////////////////////////////////////

void TraceSavedInfobar::OnFileClicked (const FileFn & action)
{
    std::wstring  path = m_path;



    Hide();

    if (m_onChanged)
    {
        m_onChanged();
    }

    if (action)
    {
        action (path);
    }
}
