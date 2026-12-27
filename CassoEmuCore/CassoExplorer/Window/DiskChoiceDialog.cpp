#include "Pch.h"

#include "CassoExplorer/Window/DiskChoiceDialog.h"

#include "CassoExplorer/Model/DiskTreeNodes.h"
#include "CassoExplorer/Model/DriveTestTreeActions.h"
#include "Core/TextEncoding.h"





////////////////////////////////////////////////////////////////////////////////
//
//  DiskChoicePanel::Init
//
////////////////////////////////////////////////////////////////////////////////

void DiskChoicePanel::Init (const Parts & parts, bool hasList, KindFn onPress)
{
    m_parts   = parts;
    m_hasList = hasList;
    m_onPress = std::move (onPress);

    Adopt (*parts.kinds);
    Adopt (*parts.nameLabel);
    Adopt (*parts.required);
    Adopt (*parts.name);
    Adopt (*parts.list);
    Adopt (*parts.sideLabel);
    Adopt (*parts.sides);
    Adopt (*parts.note);

    parts.list->SetVisible (hasList);
    parts.note->SetVisible (!parts.note->GetText().empty());
}





////////////////////////////////////////////////////////////////////////////////
//
//  DiskChoicePanel::Layout
//
//  With no disk in the catalog, there is only the new disk.
//
////////////////////////////////////////////////////////////////////////////////

void DiskChoicePanel::Layout (const RECT & boundsPx, const DxuiDpiScaler & scaler)
{
    int                           rowH   = scaler.ToPx (kRowDip);
    int                           gap    = scaler.ToPx (kGapDip);
    int                           left   = boundsPx.left;
    int                           right  = boundsPx.right;
    int                           inner  = left + scaler.ToPx (kIndentDip);
    int                           field  = inner + scaler.ToPx (kLabelDip + kStarDip);
    int                           sideW  = scaler.ToPx (kSideDip);
    int                           top    = boundsPx.top;
    std::vector<DxuiRadioOption>  kinds  = m_parts.kinds->GetOptions();
    std::vector<DxuiRadioOption>  sides  = m_parts.sides->GetOptions();



    SetBounds (boundsPx);
    m_scaler = scaler;

    kinds[0].rect = RECT { left, top, right, top + rowH };
    top          += rowH + gap;

    m_parts.nameLabel->Layout (RECT { inner, top, inner + scaler.ToPx (kLabelDip), top + rowH }, scaler);
    m_parts.required->Layout  (RECT { inner + scaler.ToPx (kLabelDip), top, field, top + rowH }, scaler);
    m_parts.name->Layout      (RECT { field, top, right, top + rowH }, scaler);
    top += rowH + scaler.ToPx (kSectionDip);

    if (m_hasList)
    {
        kinds[1].rect = RECT { left, top, right, top + rowH };
        top          += rowH + gap;

        m_parts.list->Layout (RECT { inner, top, right, top + scaler.ToPx (kListDip) }, scaler);
        top += scaler.ToPx (kListDip) + scaler.ToPx (kSectionDip);
    }

    m_parts.kinds->SetOptions (std::move (kinds));
    m_parts.kinds->Layout     (RECT { left, boundsPx.top, right, top }, scaler);

    m_parts.sideLabel->Layout (RECT { left, top, inner + scaler.ToPx (kLabelDip), top + rowH }, scaler);

    for (size_t index = 0; index < sides.size(); index++)
    {
        sides[index].rect = RECT { field + (int) index * sideW, top, field + ((int) index + 1) * sideW, top + rowH };
    }

    m_parts.sides->SetOptions (std::move (sides));
    m_parts.sides->Layout     (RECT { field, top, right, top + rowH }, scaler);
    top += rowH + gap;

    m_parts.note->Layout (RECT { left, top, right, top + scaler.ToPx (kNoteDip) }, scaler);
}





////////////////////////////////////////////////////////////////////////////////
//
//  DiskChoicePanel::TryMeasureHeightPx
//
////////////////////////////////////////////////////////////////////////////////

bool DiskChoicePanel::TryMeasureHeightPx (IDxuiTextRenderer &, const IDxuiTheme &, int, int & heightPx)
{
    int  height = 3 * kRowDip + 2 * kGapDip + kSectionDip;



    height  += m_hasList ? kRowDip + kGapDip + kListDip + kSectionDip : 0;
    height  += m_parts.note->IsVisible() ? kNoteDip : 0;
    heightPx = m_scaler.ToPx (height);

    return true;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DiskChoicePanel::OnMouse
//
//  A press on the name's field or on the list also picks its radio button. The
//  field and the list are within the bounds of the group, which has the press only
//  on a button.
//
////////////////////////////////////////////////////////////////////////////////

bool DiskChoicePanel::OnMouse (const DxuiMouseEvent & ev)
{
    POINT  point     = ev.positionDip;
    RECT   name      = m_parts.name->GetBounds();
    RECT   list      = m_parts.list->GetBounds();
    bool   isDown    = ev.kind == DxuiMouseEventKind::Down;
    bool   isOnName  = PtInRect (&name, point) != FALSE;
    bool   isOnList  = m_hasList && PtInRect (&list, point) != FALSE;
    bool   isHandled = false;



    if (isDown && (isOnName || isOnList))
    {
        m_onPress (isOnName ? DiskChoiceDialog::kNew : DiskChoiceDialog::kListed);
    }

    isHandled = m_parts.list->IsVisible() && (isOnList || m_parts.list->IsInteracting()) && m_parts.list->AsControl().OnMouse (ev);
    isHandled = isHandled || m_parts.name->OnMouse (ev);
    isHandled = isHandled || m_parts.sides->OnMouse (ev);
    isHandled = isHandled || m_parts.kinds->OnMouse (ev);

    return isHandled;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DiskChoiceDialog::Configure
//
//  A disk with two sides is in the list once.
//
////////////////////////////////////////////////////////////////////////////////

void DiskChoiceDialog::Configure (const IDxuiTheme * theme, const DiagnosticCatalogData & catalog, const std::wstring & note)
{
    m_theme    = theme;
    m_noteText = note;

    for (const TestDisk & disk : catalog.disks)
    {
        if (disk.IsFirstSide())
        {
            m_disks.push_back ({ disk.id, DiskTreeNodes::GetDiskText (catalog, disk.id) });
        }
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  DiskChoiceDialog::OnCreate
//
////////////////////////////////////////////////////////////////////////////////

void DiskChoiceDialog::OnCreate()
{
    std::vector<std::vector<DxuiListView::Cell>>  rows;
    std::vector<DxuiRadioOption>                  kinds = { { {}, L"A new disk" } };



    if (!m_disks.empty())
    {
        kinds.push_back ({ {}, L"A disk in the list" });
    }

    m_kinds.SetOptions  (std::move (kinds));
    m_kinds.SetOnChange ([this] (int kind) { SetKind (kind); });

    m_nameLabel.SetText      (L"Name");
    m_nameLabel.SetTextAlign (DxuiTextHAlign::Left, DxuiTextVAlign::Center);
    m_required.SetText       (L"*");
    m_required.SetTextRole   (DxuiTextRole::Error);
    m_required.SetTextAlign  (DxuiTextHAlign::Left, DxuiTextVAlign::Center);

    m_name.SetTheme        (m_theme);
    m_name.SetHwnd         (GetHwnd());
    m_name.SetTextRenderer (GetTextRenderer());
    m_name.SetMaxLength    (kMaxNameLength);
    m_name.SetOnChange     ([this] (const std::wstring &) { Update(); });

    for (const auto & [id, label] : m_disks)
    {
        DxuiListView::Cell  cell;

        cell.text = label;
        rows.push_back ({ cell });
    }

    m_list.SetTheme               (m_theme);
    m_list.SetOwnerWindow         (GetHwnd());
    m_list.SetShowHeader          (false);
    m_list.SetColumns             ({ DxuiListView::Column { L"", 0, true } });
    m_list.SetKeyboardColumnNav   (true);
    m_list.SetAlwaysShowSelection (true);
    m_list.SetRows                (std::move (rows));
    m_list.SetOnSelectionChanged  ([this] (int) { Update(); });

    m_sideLabel.SetText      (L"Side");
    m_sideLabel.SetTextAlign (DxuiTextHAlign::Left, DxuiTextVAlign::Center);
    m_sides.SetOptions       ({ { {}, L"A" }, { {}, L"B" } });
    m_sides.SetSelected      (0);

    m_note.SetText (m_noteText);

    m_body = CreateDialogContent<DiskChoicePanel>();
    m_body->Init (DiskChoicePanel::Parts { &m_kinds, &m_nameLabel, &m_required, &m_name, &m_list, &m_sideLabel, &m_sides, &m_note }, !m_disks.empty(),
                  [this] (int kind)
    {
        m_kinds.SetSelected (kind);
        SetKind (kind);
        FocusControl (kind == kNew ? (IDxuiControl *) &m_name : (IDxuiControl *) &m_list);
    });

    m_ok = AddDialogButton (L"OK", IDOK);
    AddDialogButton (L"Cancel", IDCANCEL);
    m_ok->SetOnClick ([this]() { Accept(); });

    m_kinds.SetSelected (kNew);
    SetKind (kNew);

    SetInitialFocus (&m_name);
}





////////////////////////////////////////////////////////////////////////////////
//
//  DiskChoiceDialog::SetKind
//
//  The first disk in the list is selected when the list is first used.
//
////////////////////////////////////////////////////////////////////////////////

void DiskChoiceDialog::SetKind (int kind)
{
    m_name.SetEnabled (kind == kNew);
    m_list.SetEnabled (kind == kListed);

    if (kind == kListed && m_list.GetSelectedRow() < 0)
    {
        m_list.SetSelectedRow (0);
    }

    Update();
}





////////////////////////////////////////////////////////////////////////////////
//
//  DiskChoiceDialog::CanAccept
//
////////////////////////////////////////////////////////////////////////////////

bool DiskChoiceDialog::CanAccept() const
{
    std::string  label;
    int          row   = m_list.GetSelectedRow();



    return (m_kinds.GetSelected() == kNew) ? DriveTestTreeActions::TryNormalizeLabel (m_name.GetText(), label) : row >= 0 && (size_t) row < m_disks.size();
}





////////////////////////////////////////////////////////////////////////////////
//
//  DiskChoiceDialog::Update
//
////////////////////////////////////////////////////////////////////////////////

void DiskChoiceDialog::Update()
{
    if (m_ok != nullptr)
    {
        m_ok->SetEnabled (CanAccept());
        Invalidate();
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  DiskChoiceDialog::Accept
//
////////////////////////////////////////////////////////////////////////////////

void DiskChoiceDialog::Accept()
{
    if (!CanAccept())
    {
        return;
    }

    m_choice.side = (m_sides.GetSelected() == 1) ? DiskSide::B : DiskSide::A;

    if (m_kinds.GetSelected() == kNew)
    {
        (void) DriveTestTreeActions::TryNormalizeLabel (m_name.GetText(), m_choice.label);
    }
    else
    {
        m_choice.diskId = m_disks[(size_t) m_list.GetSelectedRow()].first;
    }

    m_isConfirmed = true;

    EndDialog (IDOK);
}





////////////////////////////////////////////////////////////////////////////////
//
//  DiskChoiceDialog::Ask
//
////////////////////////////////////////////////////////////////////////////////

bool DiskChoiceDialog::Ask (HWND owner, const IDxuiTheme * theme, const DiagnosticCatalogData & catalog, const std::wstring & note, DiskChoice & outChoice)
{
    HRESULT                   hr = S_OK;
    DiskChoiceDialog          dialog;
    DxuiWindow::CreateParams  params;



    dialog.Configure (theme, catalog, note);

    params.title                    = L"Which disk is this?";
    params.hInstance                = GetModuleHandleW (nullptr);
    params.ownerHwnd                = owner;
    params.initialSizeDip           = { 420, 400 };
    params.minSizeDip               = { 360, 200 };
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

    outChoice = dialog.GetChoice();

    return dialog.IsConfirmed();
}
