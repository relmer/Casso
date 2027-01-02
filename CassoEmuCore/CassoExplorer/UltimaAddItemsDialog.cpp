#include "Pch.h"

#include "CassoExplorer/UltimaAddItemsDialog.h"
#include "CassoExplorer/Model/UltimaEditSession.h"
#include "CassoExplorer/Window/ExplorerTextStyles.h"





////////////////////////////////////////////////////////////////////////////////
//
//  UltimaAddItemsPanel::Init
//
////////////////////////////////////////////////////////////////////////////////

void UltimaAddItemsPanel::Init (const Parts & parts)
{
    m_parts = parts;

    Adopt (*parts.search);
    Adopt (*parts.items);
    Adopt (*parts.note);
}





////////////////////////////////////////////////////////////////////////////////
//
//  UltimaAddItemsPanel::Layout
//
////////////////////////////////////////////////////////////////////////////////

void UltimaAddItemsPanel::Layout (const RECT & boundsPx, const DxuiDpiScaler & scaler)
{
    int  searchEnd = boundsPx.top + scaler.ToPx (kSearchDip);
    int  noteAt    = boundsPx.bottom - scaler.ToPx (kNoteDip);
    int  gap       = scaler.ToPx (kGapDip);



    SetBounds (boundsPx);

    m_parts.search->Layout (RECT { boundsPx.left, boundsPx.top, boundsPx.right, searchEnd }, scaler);
    m_parts.items->Layout  (RECT { boundsPx.left, searchEnd + gap, boundsPx.right, noteAt - gap }, scaler);
    m_parts.note->Layout   (RECT { boundsPx.left, noteAt, boundsPx.right, boundsPx.bottom }, scaler);
}





////////////////////////////////////////////////////////////////////////////////
//
//  UltimaAddItemsPanel::OnMouse
//
//  The list has the pointer while it drags, wherever the pointer goes.
//
////////////////////////////////////////////////////////////////////////////////

bool UltimaAddItemsPanel::OnMouse (const DxuiMouseEvent & ev)
{
    RECT   bounds  = m_parts.items->GetBounds();
    POINT  point   = { ev.positionDip.x, ev.positionDip.y };
    bool   isTaken = false;



    if (m_parts.items->IsInteracting() || PtInRect (&bounds, point))
    {
        return m_parts.items->OnMouse (ev);
    }

    m_parts.items->ClearHover();
    isTaken = m_parts.search->OnMouse (ev);

    if (isTaken && ev.kind == DxuiMouseEventKind::Down)
    {
        m_onPressed (m_parts.search);
    }

    return isTaken;
}





////////////////////////////////////////////////////////////////////////////////
//
//  UltimaAddItemsPanel::OnDescendantKey
//
//  Down in the search box moves to the list.
//
////////////////////////////////////////////////////////////////////////////////

bool UltimaAddItemsPanel::OnDescendantKey (const DxuiKeyEvent & ev)
{
    bool  isDown = ev.kind == DxuiKeyEventKind::Down && ev.vk == VK_DOWN && m_parts.search->IsFocused();



    if (isDown)
    {
        m_onPressed (&m_parts.items->GetList());
    }

    return isDown;
}





////////////////////////////////////////////////////////////////////////////////
//
//  UltimaAddItemsDialog::Show
//
////////////////////////////////////////////////////////////////////////////////

bool UltimaAddItemsDialog::Show (HWND owner, const IDxuiTheme * theme, UltimaEditSession & session, size_t entry, const std::wstring & name)
{
    HRESULT                   hr      = S_OK;
    UltimaAddItemsDialog      dialog (UltimaItemPicker (session, entry));
    DxuiWindow::CreateParams  params;
    bool                      isAdded = false;



    dialog.m_theme = theme;

    params.title                    = std::format (L"Add items to {}", name);
    params.hInstance                = GetModuleHandleW (nullptr);
    params.ownerHwnd                = owner;
    params.initialSizeDip           = { s_kWidthDip, s_kHeightDip };
    params.minSizeDip               = { s_kWidthDip, s_kHeightDip };
    params.resizable                = true;
    params.insetContentBelowCaption = true;
    params.captionStyle             = DxuiCaptionStyle::CloseOnly;
    params.placement                = DxuiWindowPlacement::CenteredOnOwner;

    hr = dialog.Create (params);
    CHRA (hr);

    dialog.SetTheme (theme);

    isAdded = dialog.ShowModalDialog (IDOK) == IDOK;

    if (isAdded)
    {
        dialog.m_picker.Apply (session);
    }

Error:
    return isAdded;
}





////////////////////////////////////////////////////////////////////////////////
//
//  UltimaAddItemsDialog::OnCreate
//
////////////////////////////////////////////////////////////////////////////////

void UltimaAddItemsDialog::OnCreate()
{
    UltimaAddItemsPanel  * body = CreateDialogContent<UltimaAddItemsPanel>();
    int                    tab  = 0;



    m_search.SetTheme        (m_theme);
    m_search.SetHwnd         (GetHwnd());
    m_search.SetTextRenderer (GetTextRenderer());
    m_search.SetPlaceholder  (L"Search items");
    m_search.SetOnChange     ([this] (const std::wstring &) { Refresh(); });

    SetDialogTickIntervalMs (s_kSlideTickMs);

    m_items.Init        ({ m_theme, GetHwnd(), GetTextRenderer(), [this] (IDxuiControl * control) { FocusControl (control); } });
    m_items.SetOnCount  ([this] (const UltimaField & field, const std::wstring & text) { m_picker.SetCount (field, text); Refresh(); });

    ExplorerTextStyles::Apply (m_note, ExplorerTextStyles::kFormNote);
    m_note.SetTextAlign (DxuiTextHAlign::Left, DxuiTextVAlign::Center);

    body->Init ({ &m_search, &m_items, &m_note });
    body->SetOnChildPressed ([this] (IDxuiControl * child) { FocusControl (child); });

    for (IDxuiControl * control : std::initializer_list<IDxuiControl *> { &m_search, &m_items.GetList(), &m_items.GetCount() })
    {
        control->SetTabIndex (tab++);
    }

    SetAccessKeys ({ { 'S', &m_search }, { 'I', &m_items.GetList() } });

    m_add = AddDialogButton (L"Add", IDOK);
    AddDialogButton (L"Cancel", IDCANCEL);

    Refresh();
    m_items.SelectFirst();
    SetInitialFocus (&m_search);
}





////////////////////////////////////////////////////////////////////////////////
//
//  UltimaAddItemsDialog::Refresh
//
////////////////////////////////////////////////////////////////////////////////

void UltimaAddItemsDialog::Refresh()
{
    std::vector<UltimaItemRow>  rows    = m_picker.GetRows (m_search.GetText());
    std::wstring                message = m_picker.GetMessage();
    bool                        isEmpty = rows.empty() && message.empty();



    m_items.SetRows    (std::move (rows));
    m_note.SetText     (isEmpty ? L"No items match." : message);
    m_note.SetTextRole (isEmpty ? DxuiTextRole::Muted : DxuiTextRole::Error);
    m_add->SetEnabled  (m_picker.CanApply());
    Invalidate();
}





////////////////////////////////////////////////////////////////////////////////
//
//  UltimaAddItemsDialog::Paint
//
////////////////////////////////////////////////////////////////////////////////

void UltimaAddItemsDialog::Paint (IDxuiPainter & painter, IDxuiTextRenderer & text, const IDxuiTheme & theme)
{
    RECT  bounds = GetBounds();



    painter.FillRect ((float) bounds.left, (float) bounds.top, (float) (bounds.right - bounds.left), (float) (bounds.bottom - bounds.top), theme.Background());

    DxuiDialogWindow::Paint (painter, text, theme);
}
