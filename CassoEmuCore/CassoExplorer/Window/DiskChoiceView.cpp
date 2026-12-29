#include "Pch.h"

#include "CassoExplorer/Window/DiskChoiceView.h"

#include "CassoExplorer/Window/DriveTestServices.h"
#include "CassoExplorer/Window/IDriveTestHost.h"
#include "CassoLink/Diagnostics/DiagnosticStore.h"
#include "CassoLink/Diagnostics/DiskDiagnosisText.h"
#include "CassoLink/Diagnostics/ReadTestData.h"
#include "Core/TextEncoding.h"





////////////////////////////////////////////////////////////////////////////////
//
//  DiskChoiceView::DiskChoiceView
//
////////////////////////////////////////////////////////////////////////////////

DiskChoiceView::DiskChoiceView (IDriveTestHost & host, MeasureFn measure, WidthFn buttonWidth, ChangeFn onChanged)
    : m_host        (host),
      m_measure     (std::move (measure)),
      m_buttonWidth (std::move (buttonWidth)),
      m_onChanged   (std::move (onChanged))
{
}





////////////////////////////////////////////////////////////////////////////////
//
//  DiskChoiceView::Clear
//
////////////////////////////////////////////////////////////////////////////////

void DiskChoiceView::Clear()
{
    m_match      = DiskMatch();
    m_caption    = nullptr;
    m_disk       = nullptr;
    m_suggestion = nullptr;
    m_accept     = nullptr;
    m_choose     = nullptr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DiskChoiceView::GetMatchText
//
//  "This looks like "Boot disk", side B. 541 of 547 sectors match its last read."
//
////////////////////////////////////////////////////////////////////////////////

std::wstring DiskChoiceView::GetMatchText (const TestDisk & disk, const DiskMatch & match)
{
    std::wstring  label = TextEncoding::Utf8ToWide (disk.label);
    std::wstring  side  = TextEncoding::Utf8ToWide (DiskDiagnosisText::GetDiskLabel (disk).substr (disk.label.size()));



    return std::format (L"This looks like \"{}\"{}. {} of {} sectors match its last read.", label, side, match.matched, match.compared);
}





////////////////////////////////////////////////////////////////////////////////
//
//  DiskChoiceView::Create
//
////////////////////////////////////////////////////////////////////////////////

void DiskChoiceView::Create (DxuiScrollPanel & panel, DriveTestServices & services, const std::string & runId)
{
    const DiagnosticRun  * run  = DiskAssignment::FindRun (services.getRuns(), runId);
    const TestDisk       * disk = (run != nullptr) ? services.store->FindDisk (run->diskId) : nullptr;



    Clear();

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

        if (SUCCEEDED (hr))
        {
            m_match = DiskMatch::Find (services.store->GetCatalog(), services.getRuns(), data, runId);
        }
    }

    m_caption = panel.CreateChild<DxuiLabel>();
    m_caption->SetText      (L"Disk");
    m_caption->SetTextRole  (DxuiTextRole::Muted);
    m_caption->SetTextAlign (DxuiTextHAlign::Left, DxuiTextVAlign::Center);

    m_disk = panel.CreateChild<DxuiLabel>();
    m_disk->SetText      (disk != nullptr ? TextEncoding::Utf8ToWide (DiskDiagnosisText::GetDiskLabel (*disk)) : std::wstring (kNoNameText));
    m_disk->SetTextRole  (disk != nullptr ? DxuiTextRole::Body : DxuiTextRole::Muted);
    m_disk->SetTextAlign (DxuiTextHAlign::Left, DxuiTextVAlign::Center);

    if (m_match.IsFound())
    {
        m_suggestion = panel.CreateChild<DxuiLabel>();
        m_suggestion->SetText (GetMatchText (*services.store->FindDisk (m_match.diskId), m_match));

        m_accept = panel.CreateChild<DxuiButton> (kAcceptText);
        m_accept->SetOnClick ([this]() { Accept(); });
    }

    m_choose = panel.CreateChild<DxuiButton> (m_match.IsFound() ? kAnotherText : kChooseText);
    m_choose->SetOnClick ([this]() { Choose(); });
}





////////////////////////////////////////////////////////////////////////////////
//
//  DiskChoiceView::GetStops
//
////////////////////////////////////////////////////////////////////////////////

std::vector<IDxuiControl *> DiskChoiceView::GetStops() const
{
    std::vector<IDxuiControl *>  stops;



    for (DxuiButton * button : { m_accept, m_choose })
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
//  The caption, the disk, and the button are on one row. A suggestion and its two
//  buttons are under the disk.
//
////////////////////////////////////////////////////////////////////////////////

int DiskChoiceView::Place (DxuiScrollPanel & panel, int left, int right, int top)
{
    const DxuiDpiScaler  & scaler  = m_host.GetScaler();
    int                    rowH    = scaler.ToPx (kRowDip);
    int                    gap     = scaler.ToPx (kGapDip);
    int                    nameL   = left + scaler.ToPx (kCaptionDip);
    int                    chooseW = 0;
    int                    x       = nameL;
    int                    height  = 0;



    if (m_caption == nullptr)
    {
        return top;
    }

    chooseW = m_buttonWidth (m_choose->GetAccessibleName());

    panel.PlaceChild (*m_caption, RECT { left, top, nameL, top + rowH });
    panel.PlaceChild (*m_disk,    RECT { nameL, top, m_suggestion != nullptr ? right : (std::max) (nameL, right - chooseW - gap), top + rowH });

    if (m_suggestion == nullptr)
    {
        panel.PlaceChild (*m_choose, RECT { (std::max) (nameL, right - chooseW), top, right, top + rowH });
        return top + rowH;
    }

    top   += rowH;
    height = m_measure (*m_suggestion, right - nameL);

    panel.PlaceChild (*m_suggestion, RECT { nameL, top, right, top + height });
    top += height + gap;

    panel.PlaceChild (*m_accept, RECT { x, top, x + m_buttonWidth (m_accept->GetAccessibleName()), top + rowH });
    x += m_buttonWidth (m_accept->GetAccessibleName()) + gap;

    panel.PlaceChild (*m_choose, RECT { x, top, x + chooseW, top + rowH });

    return top + rowH;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DiskChoiceView::Choose
//
////////////////////////////////////////////////////////////////////////////////

void DiskChoiceView::Choose()
{
    if (m_services->chooseDisk && m_services->chooseDisk (std::vector<std::string> { m_runId }))
    {
        m_onChanged();
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  DiskChoiceView::Accept
//
////////////////////////////////////////////////////////////////////////////////

void DiskChoiceView::Accept()
{
    const TestDisk  * disk = m_services->store->FindDisk (m_match.diskId);



    if (disk != nullptr && m_services->setDisk && m_services->setDisk (std::vector<std::string> { m_runId }, DiskChoice { disk->id, disk->label, disk->side }))
    {
        m_onChanged();
    }
}
