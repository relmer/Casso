#include "Pch.h"

#include "Ui/Debugger/Cc65NoticeInfobar.h"

#include "Core/TextEncoding.h"
#include "Debugger/CDebug/Cc65Notice.h"





////////////////////////////////////////////////////////////////////////////////
//
//  Cc65NoticeInfobar::Cc65NoticeInfobar
//
//  The controls are made hidden; the buttons are flat, as a pane toolbar's are,
//  and the close button draws the Cancel glyph.
//
////////////////////////////////////////////////////////////////////////////////

Cc65NoticeInfobar::Cc65NoticeInfobar (DxuiPanel & parent, ChangedFn onChanged) :
    m_onChanged (std::move (onChanged))
{
    m_bar         = parent.CreateChild<DxuiInfoBar>();
    m_hideButton  = parent.CreateChild<DxuiButton> (L"Don't show again");
    m_closeButton = parent.CreateChild<DxuiButton> (s_kpszMdl2Cancel);

    m_bar->SetSeverity (DxuiInfoBar::Severity::Info);

    m_closeButton->SetGlyphFont (L"Segoe MDL2 Assets", DxuiToolbar::kCompactIconDip);
    m_closeButton->SetVariant   (DxuiButton::Variant::Toolbar);
    m_closeButton->SetTip       (L"Close");

    m_hideButton->SetOnClick  ([this] { OnHideForeverClicked(); });
    m_closeButton->SetOnClick ([this] { OnCloseClicked(); });

    Hide();
}





////////////////////////////////////////////////////////////////////////////////
//
//  Cc65NoticeInfobar::ShouldShow
//
//  Whether a file's infobar is due: not turned off for every file, and not
//  shown for this full path before.
//
////////////////////////////////////////////////////////////////////////////////

bool Cc65NoticeInfobar::ShouldShow (ICc65NoticePrefs & prefs, const std::string & fullPath)
{
    bool  isHidden = prefs.IsCc65NoticeHidden();
    bool  isShown  = prefs.HasCc65NoticeBeenShown (fullPath);



    return !isHidden && !isShown;
}





////////////////////////////////////////////////////////////////////////////////
//
//  Cc65NoticeInfobar::SetNoticeShown
//
////////////////////////////////////////////////////////////////////////////////

void Cc65NoticeInfobar::SetNoticeShown (ICc65NoticePrefs & prefs, bool isShown)
{
    bool  isHidden = prefs.IsCc65NoticeHidden();



    if (isShown == !isHidden)
    {
        return;
    }

    prefs.SetCc65NoticeHidden (!isShown);

    if (isShown)
    {
        prefs.ClearCc65NoticeShownPaths();
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  Cc65NoticeInfobar::Apply
//
//  Called with the loaded debug file as each snapshot has it. A change of
//  path takes the infobar down, and shows it for a file with C symbols whose
//  path is due, recording the path as shown. Returns whether the infobar's
//  visibility changed, so the window lays out again.
//
////////////////////////////////////////////////////////////////////////////////

bool Cc65NoticeInfobar::Apply (ICc65NoticePrefs * prefs, const std::wstring & debugFilePath, bool hasCSymbols)
{
    bool         wasShown = IsShown();
    bool         isDue    = false;
    std::string  fullPath;



    m_prefs = prefs;

    if (debugFilePath == m_path)
    {
        return false;
    }

    m_path = debugFilePath;

    Hide();

    if (prefs != nullptr && hasCSymbols && !debugFilePath.empty())
    {
        fullPath = TextEncoding::WideToUtf8 (debugFilePath);
        isDue    = ShouldShow (*prefs, fullPath);
    }

    if (isDue)
    {
        prefs->AddCc65NoticeShownPath (fullPath);
        Show (fs::path (debugFilePath).filename().wstring());
    }

    return wasShown != IsShown();
}





////////////////////////////////////////////////////////////////////////////////
//
//  Cc65NoticeInfobar::Place
//
//  Lays the infobar out across `area`'s top and returns its height in pixels,
//  zero while it is down. The text stops short of the buttons, which sit at
//  the trailing edge, "Don't show again" before the close button.
//
////////////////////////////////////////////////////////////////////////////////

int Cc65NoticeInfobar::Place (const RECT & area, const DxuiDpiScaler & scaler)
{
    int  width    = (int) (area.right - area.left);
    int  buttonH  = scaler.ToPx ((int) kButtonHeightDip);
    int  hideW    = scaler.ToPx ((int) kHideWidthDip);
    int  closeW   = scaler.ToPx ((int) kCloseWidthDip);
    int  gap      = scaler.ToPx ((int) kGapDip);
    int  edge     = scaler.ToPx ((int) kEdgeDip);
    int  pad      = scaler.ToPx ((int) kBandPadDip);
    int  height   = 0;
    int  buttonY  = 0;
    int  closeX   = 0;
    int  hideX    = 0;



    if (!IsShown())
    {
        return 0;
    }

    m_bar->SetTrailingReservePx ((float) (edge + closeW + gap + hideW + gap));

    height = std::max ((int) std::ceil (m_bar->GetPreferredHeightPx ((float) width, scaler)), buttonH + pad * 2);
    m_bar->Layout (RECT { area.left, area.top, area.right, area.top + height }, scaler);

    buttonY = area.top + (height - buttonH) / 2;
    closeX  = (int) area.right - edge - closeW;
    hideX   = closeX - gap - hideW;

    m_closeButton->Layout (RECT { closeX, buttonY, closeX + closeW, buttonY + buttonH }, scaler);
    m_hideButton->Layout  (RECT { hideX,  buttonY, hideX + hideW,   buttonY + buttonH }, scaler);

    return height;
}





////////////////////////////////////////////////////////////////////////////////
//
//  Cc65NoticeInfobar::IsShown
//
////////////////////////////////////////////////////////////////////////////////

bool Cc65NoticeInfobar::IsShown() const
{
    return m_bar->IsVisible();
}





////////////////////////////////////////////////////////////////////////////////
//
//  Cc65NoticeInfobar::OwnsControl
//
////////////////////////////////////////////////////////////////////////////////

bool Cc65NoticeInfobar::OwnsControl (const IDxuiControl * control) const
{
    return control != nullptr && (control == m_bar || control == m_hideButton || control == m_closeButton);
}





////////////////////////////////////////////////////////////////////////////////
//
//  Cc65NoticeInfobar::GetButtonAt
//
////////////////////////////////////////////////////////////////////////////////

DxuiButton * Cc65NoticeInfobar::GetButtonAt (POINT atDip) const
{
    if (!IsShown())
    {
        return nullptr;
    }

    for (DxuiButton * button : { m_hideButton, m_closeButton })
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
//  Cc65NoticeInfobar::RouteMouse
//
//  A press goes to the button under the pointer, and the other events go to
//  both buttons, for their hover and for a release that ends a press. Returns
//  whether a button took the event or a press was over a button.
//
////////////////////////////////////////////////////////////////////////////////

bool Cc65NoticeInfobar::RouteMouse (const DxuiMouseEvent & ev)
{
    bool  isHandled = false;
    bool  isPress   = ev.kind == DxuiMouseEventKind::Down;



    if (!IsShown())
    {
        return false;
    }

    for (DxuiButton * button : { m_hideButton, m_closeButton })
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
//  Cc65NoticeInfobar::Show
//
//  `fileName` is the debug file's name without its folders.
//
////////////////////////////////////////////////////////////////////////////////

void Cc65NoticeInfobar::Show (const std::wstring & fileName)
{
    std::string  name = TextEncoding::WideToUtf8 (fileName);



    m_bar->SetText (TextEncoding::Utf8ToWide (Cc65Notice::GetText (name)));
    m_bar->SetVisible         (true);
    m_hideButton->SetVisible  (true);
    m_closeButton->SetVisible (true);
}





////////////////////////////////////////////////////////////////////////////////
//
//  Cc65NoticeInfobar::Hide
//
////////////////////////////////////////////////////////////////////////////////

void Cc65NoticeInfobar::Hide()
{
    m_bar->SetVisible         (false);
    m_hideButton->SetVisible  (false);
    m_closeButton->SetVisible (false);
}





////////////////////////////////////////////////////////////////////////////////
//
//  Cc65NoticeInfobar::OnHideForeverClicked
//
//  "Don't show again" turns the infobar off for every file.
//
////////////////////////////////////////////////////////////////////////////////

void Cc65NoticeInfobar::OnHideForeverClicked()
{
    if (m_prefs != nullptr)
    {
        m_prefs->SetCc65NoticeHidden (true);
    }

    Hide();
    m_onChanged();
}





////////////////////////////////////////////////////////////////////////////////
//
//  Cc65NoticeInfobar::OnCloseClicked
//
//  The file's path is already in the preference's list of paths, so the
//  infobar stays down for it.
//
////////////////////////////////////////////////////////////////////////////////

void Cc65NoticeInfobar::OnCloseClicked()
{
    Hide();
    m_onChanged();
}
