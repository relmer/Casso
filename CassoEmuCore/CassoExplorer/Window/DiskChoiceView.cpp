#include "Pch.h"

#include "CassoExplorer/Window/DiskChoiceView.h"

#include "CassoExplorer/Window/DiskChooser.h"
#include "CassoExplorer/Window/DriveTestServices.h"
#include "CassoExplorer/Window/IDriveTestHost.h"
#include "CassoLink/Diagnostics/DiagnosticStore.h"
#include "CassoLink/Diagnostics/DiskDiagnosisText.h"
#include "CassoLink/Diagnostics/ReadTestData.h"
#include "CassoLink/Diagnostics/DiskRecoveryScan.h"
#include "Core/TextEncoding.h"





////////////////////////////////////////////////////////////////////////////////
//
//  DiskChoiceView::DiskChoiceView
//
////////////////////////////////////////////////////////////////////////////////

DiskChoiceView::DiskChoiceView (IDriveTestHost & host, Callbacks callbacks)
    : m_host      (host),
      m_callbacks (std::move (callbacks))
{
}





////////////////////////////////////////////////////////////////////////////////
//
//  DiskChoiceView::Clear
//
//  Clears the pointers to the controls. The form opened for a run is opened again
//  when the page of the same run is built again.
//
////////////////////////////////////////////////////////////////////////////////

void DiskChoiceView::Clear()
{
    m_match     = DiskMatch();
    m_hasEnough = false;
    m_caption   = nullptr;
    m_title     = nullptr;
    m_reason    = nullptr;
    m_buttons   = {};

    m_form.Clear();
}





////////////////////////////////////////////////////////////////////////////////
//
//  DiskChoiceView::GetQuestionText
//
//  "Is this disk "Boot disk", side B?"
//
////////////////////////////////////////////////////////////////////////////////

std::wstring DiskChoiceView::GetQuestionText (const TestDisk & disk)
{
    std::wstring  label = TextEncoding::Utf8ToWide (disk.label);
    std::wstring  side  = TextEncoding::Utf8ToWide (DiskDiagnosisText::GetDiskLabel (disk).substr (disk.label.size()));



    return std::format (L"Is this disk \"{}\"{}?", label, side);
}





////////////////////////////////////////////////////////////////////////////////
//
//  DiskChoiceView::GetReasonText
//
//  "The volume name is the same, and 541 of 547 sectors match the last read of
//  that disk."
//
////////////////////////////////////////////////////////////////////////////////

std::wstring DiskChoiceView::GetReasonText (const DiskMatch & match)
{
    std::wstring  sectors = std::format (L"{} of {} sectors match the last read of that disk.", match.matched, match.compared);



    return match.hasSameName ? L"The volume name is the same, and " + sectors : sectors;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DiskChoiceView::Create
//
////////////////////////////////////////////////////////////////////////////////

void DiskChoiceView::Create (DxuiScrollPanel & panel, DriveTestServices & services, const std::string & runId, bool isLabelShown)
{
    const DiagnosticRun  * run    = DiskAssignment::FindRun (services.getRuns(), runId);
    const TestDisk       * disk   = (run != nullptr) ? services.store->FindDisk (run->diskId) : nullptr;
    bool                   isRead = false;



    Clear();

    if (runId != m_runId)
    {
        m_isFormOpen     = false;
        m_isFocusPending = false;
    }

    m_services = &services;
    m_runId    = runId;

    if (run == nullptr)
    {
        return;
    }

    for (const DiagnosticReport & report : run->reports)
    {
        ReadTestData  data;
        HRESULT       hr = (disk == nullptr && report.testId == ReadTestData::kTestId) ? ReadTestData::Decode (report.results, data) : E_FAIL;

        isRead = isRead || report.testId == ReadTestData::kTestId || report.testId == DiskRecoveryScan::kTestId;

        if (SUCCEEDED (hr))
        {
            m_match     = DiskMatch::Find (services.store->GetCatalog(), services.getRuns(), data, runId);
            m_hasEnough = DiskMatch::HasEnoughData (data);
        }
    }

    if (m_isFormOpen || (disk == nullptr && isRead && !m_match.IsFound()))
    {
        CreateForm (panel, *run, disk, m_isFormOpen);
    }
    else if (m_match.IsFound())
    {
        CreateQuestion (panel, *services.store->FindDisk (m_match.diskId));
    }
    else
    {
        CreateLine (panel, disk, isLabelShown);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  DiskChoiceView::AddButton
//
////////////////////////////////////////////////////////////////////////////////

void DiskChoiceView::AddButton (DxuiScrollPanel & panel, size_t index, const wchar_t * label, bool isPrimary, std::function<void()> onClick)
{
    m_buttons[index] = panel.CreateChild<DxuiButton> (label);
    m_buttons[index]->SetOnClick (std::move (onClick));

    if (isPrimary)
    {
        m_buttons[index]->SetVariant (DxuiButton::Variant::Primary);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  DiskChoiceView::CreateLine
//
////////////////////////////////////////////////////////////////////////////////

void DiskChoiceView::CreateLine (DxuiScrollPanel & panel, const TestDisk * disk, bool isLabelShown)
{
    if (isLabelShown)
    {
        m_caption = panel.CreateChild<DxuiLabel>();
        m_caption->SetText      (L"Disk");
        m_caption->SetTextRole  (DxuiTextRole::Muted);
        m_caption->SetTextAlign (DxuiTextHAlign::Left, DxuiTextVAlign::Center);

        m_title = panel.CreateChild<DxuiLabel>();
        m_title->SetText      (disk != nullptr ? TextEncoding::Utf8ToWide (DiskDiagnosisText::GetDiskLabel (*disk)) : std::wstring (kNoNameText));
        m_title->SetTextRole  (disk != nullptr ? DxuiTextRole::Body : DxuiTextRole::Muted);
        m_title->SetTextAlign (DxuiTextHAlign::Left, DxuiTextVAlign::Center);
    }

    AddButton (panel, 0, kChooseText, false, [this]() { OpenForm (true); });
}





////////////////////////////////////////////////////////////////////////////////
//
//  DiskChoiceView::CreateQuestion
//
////////////////////////////////////////////////////////////////////////////////

void DiskChoiceView::CreateQuestion (DxuiScrollPanel & panel, const TestDisk & disk)
{
    DiskChoice  choice = { disk.id, disk.label, disk.side };



    m_title = panel.CreateChild<DxuiLabel>();
    m_title->SetText       (GetQuestionText (disk));
    m_title->SetFontWeight (DxuiFontWeight::SemiBold);
    m_title->SetTextAlign  (DxuiTextHAlign::Left, DxuiTextVAlign::Center);

    m_reason = panel.CreateChild<DxuiLabel>();
    m_reason->SetText     (GetReasonText (m_match));
    m_reason->SetTextRole (DxuiTextRole::Muted);

    AddButton (panel, 0, kYesText, true,  [this, choice]() { Save (choice); });
    AddButton (panel, 1, kNoText,  false, [this]() { OpenForm (true); });
}





////////////////////////////////////////////////////////////////////////////////
//
//  DiskChoiceView::CreateForm
//
//  The reason is that no disk matches, or which other runs the change applies to.
//
////////////////////////////////////////////////////////////////////////////////

void DiskChoiceView::CreateForm (DxuiScrollPanel & panel, const DiagnosticRun & run, const TestDisk * disk, bool canCancel)
{
    DiskChoiceForm::Setup  setup  = { m_host.GetTheme(), m_host.GetHwnd(), m_host.GetTextRenderer(), m_host.GetPopupHost() };
    bool                   isRead = std::any_of (run.reports.begin(), run.reports.end(), [] (const DiagnosticReport & report) { return report.testId == ReadTestData::kTestId; });
    std::wstring           reason;



    m_hasNote = !DiskAssignment::ListWholeDisks (m_services->store->GetCatalog(), m_services->getRuns(), { run.id }).empty();

    if (!m_hasNote && disk == nullptr && isRead && !m_match.IsFound())
    {
        reason = m_hasEnough ? kNoMatchText : kTooFewText;
    }

    m_title = panel.CreateChild<DxuiLabel>();
    m_title->SetText       (kWhichText);
    m_title->SetFontWeight (DxuiFontWeight::SemiBold);
    m_title->SetTextAlign  (DxuiTextHAlign::Left, DxuiTextVAlign::Center);

    m_form.Create (panel, setup, m_services->store->GetCatalog(), disk != nullptr ? disk->id : std::string(), [this]()
    {
        UpdateForm();
        m_callbacks.onResized();
        m_host.Invalidate();
    });

    AddButton (panel, 0, kSaveText, true, [this]() { SaveForm(); });

    if (canCancel)
    {
        AddButton (panel, 1, kCancelText, false, [this]() { OpenForm (false); });
    }

    if (m_hasNote || !reason.empty())
    {
        m_reason = panel.CreateChild<DxuiLabel>();
        m_reason->SetText     (reason);
        m_reason->SetTextRole (DxuiTextRole::Muted);
    }

    UpdateForm();
}





////////////////////////////////////////////////////////////////////////////////
//
//  DiskChoiceView::GetStops
//
////////////////////////////////////////////////////////////////////////////////

std::vector<IDxuiControl *> DiskChoiceView::GetStops() const
{
    std::vector<IDxuiControl *>  stops = m_form.GetStops();



    for (DxuiButton * button : m_buttons)
    {
        if (button != nullptr)
        {
            stops.push_back (button);
        }
    }

    return stops;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DiskChoiceView::Place
//
//  The disk and its button are in one row, as are the question and its buttons.
//  The drop-down and its buttons are under their title. The reason is last.
//
////////////////////////////////////////////////////////////////////////////////

int DiskChoiceView::Place (DxuiScrollPanel & panel, int left, int right, int top)
{
    const DxuiDpiScaler      & scaler   = m_host.GetScaler();
    DiskChoiceForm::PlaceFn    place    = [&panel] (IDxuiControl & control, const RECT & rect) { panel.PlaceChild (control, rect); };
    int                        rowH     = scaler.ToPx (kRowDip);
    int                        gap      = scaler.ToPx (kGapDip);
    int                        captionW = (m_caption != nullptr) ? scaler.ToPx (kCaptionDip) : 0;
    int                        titleW   = 0;
    int                        buttonsW = 0;
    int                        height   = 0;
    DiskChoiceForm::Flow       flow;



    if (!IsShown())
    {
        return top;
    }

    if (m_form.IsShown())
    {
        panel.PlaceChild (*m_title, RECT { left, top, right, top + rowH });
        top += rowH;
    }

    flow = m_form.Place (place, scaler, left, right, top);

    if (m_caption != nullptr)
    {
        panel.PlaceChild (*m_caption, RECT { left, top, left + captionW, top + rowH });
        flow.x += captionW;
    }

    if (m_title != nullptr && !m_form.IsShown())
    {
        titleW = m_callbacks.buttonWidth (m_title->GetText()) + gap;

        DiskChoiceForm::PlaceNext (flow, *m_title, (std::min) (titleW, right - left - captionW));
    }

    //  The buttons go to the next row together.
    for (DxuiButton * button : m_buttons)
    {
        buttonsW += (button != nullptr) ? m_callbacks.buttonWidth (button->GetAccessibleName()) + gap : 0;
    }

    DiskChoiceForm::MakeRoom (flow, buttonsW - gap);

    for (DxuiButton * button : m_buttons)
    {
        if (button != nullptr)
        {
            DiskChoiceForm::PlaceNext (flow, *button, m_callbacks.buttonWidth (button->GetAccessibleName()));
        }
    }

    top = flow.top + rowH;

    if (m_reason != nullptr && !m_reason->GetText().empty())
    {
        top   += gap;
        height = m_callbacks.measure (*m_reason, right - left);

        panel.PlaceChild (*m_reason, RECT { left, top, right, top + height });
        top += height;
    }

    return top;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DiskChoiceView::HandleKey
//
////////////////////////////////////////////////////////////////////////////////

bool DiskChoiceView::HandleKey (IDxuiControl * focused, const DxuiKeyEvent & ev)
{
    std::vector<IDxuiControl *>  stops   = m_form.GetStops();
    bool                         isStop  = focused != nullptr && std::find (stops.begin(), stops.end(), focused) != stops.end();
    bool                         isEnter = ev.kind == DxuiKeyEventKind::Down && ev.vk == VK_RETURN && !ev.ctrl && !ev.alt;



    if (isStop && isEnter && m_form.IsNameField (focused))
    {
        SaveForm();
        return true;
    }

    return isStop && focused->OnKey (ev);
}





////////////////////////////////////////////////////////////////////////////////
//
//  DiskChoiceView::TakeFocusTarget
//
////////////////////////////////////////////////////////////////////////////////

IDxuiControl * DiskChoiceView::TakeFocusTarget()
{
    bool  isPending = m_isFocusPending;



    m_isFocusPending = false;

    if (!isPending || !IsShown())
    {
        return nullptr;
    }

    return m_form.IsShown() ? (IDxuiControl *) m_form.GetPick() : (IDxuiControl *) m_buttons[0];
}





////////////////////////////////////////////////////////////////////////////////
//
//  DiskChoiceView::OpenForm
//
////////////////////////////////////////////////////////////////////////////////

void DiskChoiceView::OpenForm (bool isOpen)
{
    m_isFormOpen     = isOpen;
    m_isFocusPending = true;

    m_callbacks.onChanged();
}





////////////////////////////////////////////////////////////////////////////////
//
//  DiskChoiceView::UpdateForm
//
////////////////////////////////////////////////////////////////////////////////

void DiskChoiceView::UpdateForm()
{
    DiskChoice  choice;



    m_buttons[0]->SetEnabled (m_form.TryGetChoice (choice));

    if (m_hasNote)
    {
        m_reason->SetText (DiskChooser::GetNote (m_services->store->GetCatalog(), m_services->getRuns(), { m_runId }, choice));
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  DiskChoiceView::SaveForm
//
////////////////////////////////////////////////////////////////////////////////

void DiskChoiceView::SaveForm()
{
    DiskChoice  choice;



    if (m_form.TryGetChoice (choice))
    {
        Save (choice);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  DiskChoiceView::Save
//
////////////////////////////////////////////////////////////////////////////////

void DiskChoiceView::Save (const DiskChoice & choice)
{
    if (m_services->setDisk && m_services->setDisk (std::vector<std::string> { m_runId }, choice))
    {
        OpenForm (false);
    }
}
