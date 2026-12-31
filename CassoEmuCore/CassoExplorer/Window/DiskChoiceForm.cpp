#include "Pch.h"

#include "CassoExplorer/Window/DiskChoiceForm.h"

#include "CassoExplorer/Model/DiskTreeNodes.h"
#include "CassoExplorer/Model/DriveTestTreeActions.h"





////////////////////////////////////////////////////////////////////////////////
//
//  DiskChoiceForm::Clear
//
////////////////////////////////////////////////////////////////////////////////

void DiskChoiceForm::Clear()
{
    m_disks.clear();

    m_pick      = nullptr;
    m_nameLabel = nullptr;
    m_star      = nullptr;
    m_name      = nullptr;
    m_side      = nullptr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DiskChoiceForm::Create
//
//  The disks are in order of name. A disk with two sides is in the
//  drop-down once.
//
////////////////////////////////////////////////////////////////////////////////

void DiskChoiceForm::Create (DxuiPanel & panel, const Setup & setup, const DiagnosticCatalogData & catalog, const std::string & diskId, ChangeFn onChange)
{
    std::vector<std::wstring>  labels   = { kNewText };
    int                        selected = 0;
    DiskSide                   side     = DiskSide::A;



    Clear();

    m_onChange = std::move (onChange);

    for (const TestDisk & disk : catalog.disks)
    {
        if (disk.id == diskId)
        {
            side = disk.side;
        }

        if (!disk.IsFirstSide())
        {
            continue;
        }

        m_disks.push_back (disk);
    }

    std::stable_sort (m_disks.begin(), m_disks.end(), [&catalog] (const TestDisk & a, const TestDisk & b)
    {
        return StrCmpLogicalW (DiskTreeNodes::GetDiskText (catalog, a.id).c_str(), DiskTreeNodes::GetDiskText (catalog, b.id).c_str()) < 0;
    });

    for (const TestDisk & disk : m_disks)
    {
        labels.push_back (DiskTreeNodes::GetDiskText (catalog, disk.id));

        if (!diskId.empty() && (disk.id == diskId || disk.otherSideId == diskId))
        {
            selected = (int) labels.size() - 1;
        }
    }

    m_pick = panel.CreateChild<DxuiComboBox>();
    m_pick->SetPopupHost (setup.popupHost);
    m_pick->SetItems     (labels);
    m_pick->SetSelected  (selected);
    m_pick->SetSelect    ([this] (int index) { OnPicked (index); });

    m_nameLabel = panel.CreateChild<DxuiLabel>();
    m_nameLabel->SetText      (L"Name");
    m_nameLabel->SetTextAlign (DxuiTextHAlign::Left, DxuiTextVAlign::Center);

    m_star = panel.CreateChild<DxuiLabel>();
    m_star->SetText      (L"*");
    m_star->SetTextRole  (DxuiTextRole::Error);
    m_star->SetTextAlign (DxuiTextHAlign::Left, DxuiTextVAlign::Center);

    m_name = panel.CreateChild<DxuiTextInput>();
    m_name->SetTheme        (setup.theme);
    m_name->SetHwnd         (setup.hwnd);
    m_name->SetTextRenderer (setup.renderer);
    m_name->SetMaxLength    (kMaxNameLength);
    m_name->SetOnChange     ([this] (const std::wstring &) { m_onChange(); });

    m_side = panel.CreateChild<DxuiSegmentedControl>();
    m_side->SetSegments ({ L"Side A", L"Side B" });
    m_side->SetSelected (side == DiskSide::B ? 1 : 0);
    m_side->SetOnChange ([this] (int) { m_onChange(); });

    ShowNameField();
}





////////////////////////////////////////////////////////////////////////////////
//
//  DiskChoiceForm::ShowNameField
//
//  Only a new disk has a name to type.
//
////////////////////////////////////////////////////////////////////////////////

void DiskChoiceForm::ShowNameField()
{
    bool  isNew = m_pick->GetSelectedIndex() <= 0;



    m_nameLabel->SetVisible (isNew);
    m_star->SetVisible      (isNew);
    m_name->SetVisible      (isNew);
}





////////////////////////////////////////////////////////////////////////////////
//
//  DiskChoiceForm::OnPicked
//
//  The side is set to the one that the disk has been tested on.
//
////////////////////////////////////////////////////////////////////////////////

void DiskChoiceForm::OnPicked (int index)
{
    if (index > 0 && (size_t) index <= m_disks.size())
    {
        m_side->SetSelected (m_disks[(size_t) index - 1].side == DiskSide::B ? 1 : 0);
    }

    ShowNameField();
    m_onChange();
}





////////////////////////////////////////////////////////////////////////////////
//
//  DiskChoiceForm::TryGetChoice
//
//  False for a new disk with no name.
//
////////////////////////////////////////////////////////////////////////////////

bool DiskChoiceForm::TryGetChoice (DiskChoice & outChoice) const
{
    int   index   = (m_pick != nullptr) ? m_pick->GetSelectedIndex() : -1;
    bool  isValid = false;



    outChoice = DiskChoice();

    if (m_pick == nullptr)
    {
        return false;
    }

    outChoice.side = (m_side->GetSelected() == 1) ? DiskSide::B : DiskSide::A;

    if (index > 0 && (size_t) index <= m_disks.size())
    {
        outChoice.diskId = m_disks[(size_t) index - 1].id;
        outChoice.label  = m_disks[(size_t) index - 1].label;
        isValid          = true;
    }
    else
    {
        isValid = DriveTestTreeActions::TryNormalizeLabel (m_name->GetText(), outChoice.label);
    }

    return isValid;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DiskChoiceForm::GetStops
//
////////////////////////////////////////////////////////////////////////////////

std::vector<IDxuiControl *> DiskChoiceForm::GetStops() const
{
    return IsShown() ? std::vector<IDxuiControl *> { m_pick, m_name, m_side } : std::vector<IDxuiControl *>();
}





////////////////////////////////////////////////////////////////////////////////
//
//  DiskChoiceForm::MakeRoom
//
////////////////////////////////////////////////////////////////////////////////

void DiskChoiceForm::MakeRoom (Flow & flow, int widthPx)
{
    if (flow.x > flow.left && flow.x + widthPx > flow.right)
    {
        flow.x    = flow.left;
        flow.top += flow.rowH + flow.gap;
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  DiskChoiceForm::PlaceNext
//
////////////////////////////////////////////////////////////////////////////////

void DiskChoiceForm::PlaceNext (Flow & flow, IDxuiControl & control, int widthPx)
{
    int  width = (std::min) (widthPx, (std::max) (0, flow.right - flow.left));



    MakeRoom (flow, width);

    flow.place (control, RECT { flow.x, flow.top, flow.x + width, flow.top + flow.rowH });

    flow.x += width + flow.gap;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DiskChoiceForm::Place
//
//  The label, its star, and the name's field are never in different rows.
//
////////////////////////////////////////////////////////////////////////////////

DiskChoiceForm::Flow DiskChoiceForm::Place (const PlaceFn & place, const DxuiDpiScaler & scaler, int left, int right, int top) const
{
    int   labelW = scaler.ToPx (kNameLabelDip);
    int   starW  = scaler.ToPx (kStarDip);
    int   nameW  = labelW + starW + scaler.ToPx (kNameDip);
    Flow  flow;
    RECT  name   = {};



    flow.place = place;
    flow.left  = left;
    flow.right = right;
    flow.top   = top;
    flow.x     = left;
    flow.rowH  = scaler.ToPx (kRowDip);
    flow.gap   = scaler.ToPx (kGapDip);

    if (!IsShown())
    {
        return flow;
    }

    PlaceNext (flow, *m_pick, scaler.ToPx (kPickDip));

    if (m_name->IsVisible())
    {
        PlaceNext (flow, *m_name, nameW);

        name = RECT { flow.x - flow.gap - (std::min) (nameW, right - left), flow.top, flow.x - flow.gap, flow.top + flow.rowH };

        place (*m_nameLabel, RECT { name.left, name.top, name.left + labelW, name.bottom });
        place (*m_star,      RECT { name.left + labelW, name.top, name.left + labelW + starW, name.bottom });
        place (*m_name,      RECT { (std::min) (name.right, name.left + labelW + starW), name.top, name.right, name.bottom });
    }

    PlaceNext (flow, *m_side, m_side->GetMinWidthPx (scaler));

    return flow;
}
