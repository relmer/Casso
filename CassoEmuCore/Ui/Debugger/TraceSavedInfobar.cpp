#include "Pch.h"

#include "Ui/Debugger/TraceSavedInfobar.h"





////////////////////////////////////////////////////////////////////////////////
//
//  TraceSavedInfobar::TraceSavedInfobar
//
//  The controls are made hidden; the close button draws the Cancel glyph.
//
////////////////////////////////////////////////////////////////////////////////

TraceSavedInfobar::TraceSavedInfobar (DxuiPanel & parent, ChangedFn onChanged, FileFn onOpen, FileFn onShowInFolder, CancelFn onCancel) :
    m_onChanged      (std::move (onChanged)),
    m_onOpen         (std::move (onOpen)),
    m_onShowInFolder (std::move (onShowInFolder)),
    m_onCancel       (std::move (onCancel))
{
    m_bar          = parent.CreateChild<DxuiInfoBar>();
    m_openButton   = parent.CreateChild<DxuiButton> (L"Open");
    m_folderButton = parent.CreateChild<DxuiButton> (L"Show in folder");
    m_closeButton  = parent.CreateChild<DxuiButton> (s_kpszMdl2Cancel);
    m_cancelButton = parent.CreateChild<DxuiButton> (L"Cancel");

    m_bar->SetSeverity (DxuiInfoBar::Severity::Info);

    m_closeButton->SetGlyphFont (L"Segoe MDL2 Assets", DxuiToolbar::kCompactIconDip);
    m_closeButton->SetVariant   (DxuiButton::Variant::Toolbar);
    m_closeButton->SetTip       (L"Close");

    m_openButton->SetOnClick   ([this] { OnFileClicked (m_onOpen); });
    m_folderButton->SetOnClick ([this] { OnFileClicked (m_onShowInFolder); });
    m_cancelButton->SetOnClick ([this]
    {
        if (m_onCancel)
        {
            m_onCancel();
        }
    });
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
//  TraceSavedInfobar::GetProgressText
//
////////////////////////////////////////////////////////////////////////////////

std::wstring TraceSavedInfobar::GetProgressText (const std::wstring & path, int percent)
{
    return std::format (L"Saving the trace to {}: {}%", std::filesystem::path (path).filename().wstring(), percent);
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
    SetMode (false);
}





////////////////////////////////////////////////////////////////////////////////
//
//  TraceSavedInfobar::ShowProgress
//
////////////////////////////////////////////////////////////////////////////////

void TraceSavedInfobar::ShowProgress (const std::wstring & path, int percent)
{
    m_path = path;
    m_bar->SetText (GetProgressText (path, percent));
    SetMode (true);
}





////////////////////////////////////////////////////////////////////////////////
//
//  TraceSavedInfobar::SetMode
//
//  The bar, and the buttons for a save in progress or for a saved file.
//
////////////////////////////////////////////////////////////////////////////////

void TraceSavedInfobar::SetMode (bool isSaving)
{
    m_isSaving = isSaving;

    m_bar->SetVisible          (true);
    m_cancelButton->SetVisible (isSaving);

    for (DxuiButton * button : { m_openButton, m_folderButton, m_closeButton })
    {
        button->SetVisible (!isSaving);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  TraceSavedInfobar::Hide
//
////////////////////////////////////////////////////////////////////////////////

void TraceSavedInfobar::Hide()
{
    for (IDxuiControl * control : std::initializer_list<IDxuiControl *> { m_bar, m_openButton, m_folderButton, m_closeButton, m_cancelButton })
    {
        control->SetVisible (false);
    }

    m_isSaving = false;
}





////////////////////////////////////////////////////////////////////////////////
//
//  TraceSavedInfobar::Place
//
//  Lays the infobar out across `area`'s top and returns its height in pixels,
//  zero while it is down. The buttons sit at the trailing edge: Open, then
//  "Show in folder", then the close button; or Cancel alone while a save
//  runs.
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
    int  cancelW = scaler.ToPx ((int) kCancelWidthDip);



    if (!IsShown())
    {
        return 0;
    }

    m_bar->SetTrailingReservePx ((float) (m_isSaving ? edge + cancelW + gap : edge + closeW + gap + folderW + gap + openW + gap));

    height = std::max ((int) std::ceil (m_bar->GetPreferredHeightPx ((float) width, scaler)), buttonH + pad * 2);
    m_bar->Layout (RECT { area.left, area.top, area.right, area.top + height }, scaler);

    buttonY = area.top + (height - buttonH) / 2;
    closeX  = (int) area.right - edge - closeW;
    folderX = closeX - gap - folderW;
    openX   = folderX - gap - openW;

    m_openButton->Layout   (RECT { openX,   buttonY, openX + openW,     buttonY + buttonH }, scaler);
    m_folderButton->Layout (RECT { folderX, buttonY, folderX + folderW, buttonY + buttonH }, scaler);
    m_closeButton->Layout  (RECT { closeX,  buttonY, closeX + closeW,   buttonY + buttonH }, scaler);
    m_cancelButton->Layout (RECT { (int) area.right - edge - cancelW, buttonY, (int) area.right - edge, buttonY + buttonH }, scaler);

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
    return control != nullptr && (control == m_bar || control == m_openButton || control == m_folderButton || control == m_closeButton || control == m_cancelButton);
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

    for (DxuiButton * button : GetShownButtons())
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

    for (DxuiButton * button : GetShownButtons())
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





////////////////////////////////////////////////////////////////////////////////
//
//  TraceSavedInfobar::GetShownButtons
//
////////////////////////////////////////////////////////////////////////////////

std::vector<DxuiButton *> TraceSavedInfobar::GetShownButtons() const
{
    if (m_isSaving)
    {
        return { m_cancelButton };
    }

    return { m_openButton, m_folderButton, m_closeButton };
}
