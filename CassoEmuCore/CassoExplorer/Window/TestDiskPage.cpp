#include "Pch.h"

#include "CassoExplorer/Window/TestDiskPage.h"

#include "CassoExplorer/Window/DiskChoiceForm.h"
#include "CassoExplorer/Model/DriveTestTreeActions.h"
#include "CassoExplorer/Window/DiskFileList.h"
#include "CassoExplorer/Window/DiskPicture.h"
#include "CassoExplorer/Window/DiskPictureLegend.h"
#include "CassoExplorer/Window/DriveTestTile.h"
#include "CassoExplorer/Window/IDriveTestHost.h"
#include "CassoExplorer/Window/ReadTestView.h"
#include "CassoLink/Diagnostics/DiagnosticStore.h"
#include "CassoLink/Diagnostics/ReadTestVerdict.h"
#include "Core/TextEncoding.h"





////////////////////////////////////////////////////////////////////////////////
//
//  TestDiskPage::TestDiskPage
//
////////////////////////////////////////////////////////////////////////////////

TestDiskPage::TestDiskPage (IDriveTestHost & host, DriveTestServices & services)
    : DriveTestFormPane (host),
      m_services        (services)
{
}





////////////////////////////////////////////////////////////////////////////////
//
//  TestDiskPage::GetPictureRect
//
////////////////////////////////////////////////////////////////////////////////

RECT TestDiskPage::GetPictureRect() const
{
    RECT  rect = {};



    if (!m_pictures.empty())
    {
        rect = m_pictures.front()->GetBounds();
        InflateRect (&rect, ToPx (kOutlineGapDip), ToPx (kOutlineGapDip));
    }

    return ClipToPanel (rect);
}





////////////////////////////////////////////////////////////////////////////////
//
//  TestDiskPage::Open
//
////////////////////////////////////////////////////////////////////////////////

void TestDiskPage::Open (const DriveTestSelection & selection)
{
    m_selection = selection;

    Rebuild();
}





////////////////////////////////////////////////////////////////////////////////
//
//  TestDiskPage::Refresh
//
////////////////////////////////////////////////////////////////////////////////

void TestDiskPage::Refresh()
{
    if (IsShowing())
    {
        RequestRebuild();
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  TestDiskPage::ApplyPending
//
//  The read test's page replaces this one here and not in the button's handler,
//  since the change deletes the button.
//
////////////////////////////////////////////////////////////////////////////////

void TestDiskPage::ApplyPending()
{
    std::string                driveId = std::move (m_pendingId);
    std::optional<CauseTopic>  cause   = m_isCausePending ? m_cause : std::nullopt;



    m_pendingId.clear();

    m_isCausePending = false;

    if (cause.has_value() && m_services.openCause)
    {
        m_services.openCause (*cause);
        return;
    }

    if (!driveId.empty() && m_services.openReadTest)
    {
        m_services.openReadTest (driveId, m_model.GetDiskId());
        return;
    }

    DriveTestFormPane::ApplyPending();
}





////////////////////////////////////////////////////////////////////////////////
//
//  TestDiskPage::CreateControls
//
////////////////////////////////////////////////////////////////////////////////

void TestDiskPage::CreateControls()
{
    m_pictures.clear();
    m_captions.clear();
    m_writes.clear();

    m_legend     = nullptr;
    m_files      = nullptr;
    m_picker     = nullptr;
    m_read       = nullptr;
    m_driveBox   = nullptr;
    m_driveLabel = nullptr;
    m_noDrive    = nullptr;
    m_card       = nullptr;
    m_detail     = nullptr;
    m_next       = nullptr;
    m_older      = nullptr;
    m_otherSide  = nullptr;
    m_writesHead = nullptr;

    m_causeButton    = nullptr;
    m_isCausePending = false;

    m_model.Set (m_services.store->GetCatalog(), m_services.getRuns(), m_selection);

    if (m_model.GetDiskId().empty())
    {
        return;
    }

    CreateHeader (m_model.GetHeader(), [this] (const std::wstring & label) { Rename (label); }, nullptr);

    //  The card is created first, so its text and button are drawn on it.
    m_card = m_panel->CreateChild<DriveTestTile>();
    m_card->Set             (m_model.GetHeading(), std::wstring(), m_model.GetHealth());
    m_card->SetTitleFontDip (kHeadingFontDip);
    m_card->SetDetail       (m_model.GetDetail());

    m_detail = CreateLabel (m_model.GetDetail());
    m_next   = CreateLabel (m_model.GetNextStep());

    m_cause = m_model.GetCause();

    if (m_cause.has_value())
    {
        m_causeButton = m_panel->CreateChild<DxuiButton> (m_model.GetCauseText());
        m_causeButton->SetVariant (DxuiButton::Variant::Primary);
        m_causeButton->SetOnClick ([this]()
        {
            m_isCausePending = true;
            m_host.Invalidate();
        });

        AddStop (*m_causeButton);
    }

    CreatePictures();

    m_older     = CreateLabel   (m_model.GetHistory().HasOlderReads() ? DiskPageModel::kOlderText : L"", DxuiTextRole::Muted);
    m_otherSide = CreateLabel   (m_model.GetOtherSideText());

    if (m_selection.kind != DriveTestNodeKind::DiskDrive)
    {
        CreateActions();
    }

    CreateWrites();
}





////////////////////////////////////////////////////////////////////////////////
//
//  TestDiskPage::CreatePictures
//
//  The files are the newest read's, listed only when it has errors.
//
////////////////////////////////////////////////////////////////////////////////

void TestDiskPage::CreatePictures()
{
    const std::vector<DiskRead>     & reads = m_model.GetHistory().GetReads();
    std::vector<DiskFileList::Row>    rows;



    if (!reads.empty())
    {
        m_picker = ReadTestView::CreatePicker (*m_panel, m_isGrid, [this] (bool isGrid) { ShowGrid (isGrid); });

        AddStop (*m_picker);
    }

    for (size_t index = 0; index < reads.size(); index++)
    {
        m_captions.push_back (CreateLabel (m_model.GetCaptions()[index]));
        m_pictures.push_back (ReadTestView::CreatePicture (m_host, *m_panel, reads[index].data, m_model.GetHistory().GetCommonErrors (index)));

        m_pictures.back()->SetGridShown (m_isGrid);

        AddStop (*m_pictures.back());
    }

    if (reads.empty())
    {
        return;
    }

    m_legend = ReadTestView::CreateLegend (*m_panel);

    if (reads.front().data.GetCounts().HasError())
    {
        for (const ReadTestVerdict::Row & each : ReadTestVerdict::GetRows (reads.front().data))
        {
            rows.push_back (DiskFileList::Row { each.name, each.value });
        }

        m_files = m_panel->CreateChild<DiskFileList>();
        m_files->SetRows (rows);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  TestDiskPage::CanRead
//
//  True when the drive has no test on it, or has a read test.
//
////////////////////////////////////////////////////////////////////////////////

bool TestDiskPage::CanRead (const std::string & driveId) const
{
    DriveRunState  state = m_services.getRunState (driveId);



    return state == DriveRunState::Idle || state == DriveRunState::TestHere;
}





////////////////////////////////////////////////////////////////////////////////
//
//  TestDiskPage::CreateActions
//
////////////////////////////////////////////////////////////////////////////////

void TestDiskPage::CreateActions()
{
    std::vector<std::wstring>  labels;



    m_drives = ReadTestDrives::ListAll (m_services.store->GetCatalog(), *m_services.connections);
    m_drive  = (m_drive < m_drives.size()) ? m_drive : 0;

    for (const ReadTestDrives::DriveRef & each : m_drives)
    {
        const Drive     * drive    = m_services.store->FindDrive (each.id);
        const Computer  * computer = m_services.store->FindComputer (drive->computerId);

        labels.push_back (each.drive.label + (computer != nullptr ? L", " + TextEncoding::Utf8ToWide (computer->label) : std::wstring()));
    }

    if (!labels.empty())
    {
        m_driveLabel = CreateLabel (labels.size() > 1 ? std::wstring (kAgainText) : std::format (L"Read this disk again in {}:", labels.front()));
        m_driveLabel->SetTextAlign (DxuiTextHAlign::Left, DxuiTextVAlign::Center);
    }

    if (labels.size() > 1)
    {
        m_driveBox = m_panel->CreateChild<DxuiComboBox>();
        m_driveBox->SetPopupHost (m_host.GetPopupHost());
        m_driveBox->SetItems     (labels);
        m_driveBox->SetSelected  ((int) m_drive);
        m_driveBox->SetSelect    ([this] (int index)
        {
            m_drive = (size_t) index;
            m_read->SetEnabled (CanRead (m_drives[m_drive].id));
            m_host.Invalidate();
        });

        AddStop (*m_driveBox);
    }

    m_read = m_panel->CreateChild<DxuiButton> (kReadText);
    m_read->SetVariant (DxuiButton::Variant::Primary);
    m_read->SetEnabled (!m_drives.empty() && CanRead (m_drives[m_drive].id));
    m_read->SetOnClick ([this]()
    {
        m_pendingId = m_drives[m_drive].id;
        m_host.Invalidate();
    });

    AddStop (*m_read);

    if (m_drives.empty())
    {
        m_noDrive = CreateLabel (DiskPageModel::kNoDriveText, DxuiTextRole::Muted);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  TestDiskPage::CreateWrites
//
////////////////////////////////////////////////////////////////////////////////

void TestDiskPage::CreateWrites()
{
    if (m_model.GetWrites().empty())
    {
        return;
    }

    m_writesHead = CreateSectionHeading (DiskPageModel::kWritesText);

    for (const DiskPageModel::Write & each : m_model.GetWrites())
    {
        m_writes.push_back (WriteRow { CreateHealthDot (each.health), CreateLabel (each.text) });
        m_writes.back().text->SetTextAlign (DxuiTextHAlign::Left, DxuiTextVAlign::Center);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  TestDiskPage::ShowGrid
//
////////////////////////////////////////////////////////////////////////////////

void TestDiskPage::ShowGrid (bool isGrid)
{
    m_isGrid = isGrid;

    for (DiskPicture * picture : m_pictures)
    {
        picture->SetGridShown (isGrid);
    }

    m_host.Invalidate();
}





////////////////////////////////////////////////////////////////////////////////
//
//  TestDiskPage::PlaceText
//
//  Returns the top of what follows. An empty label has no height.
//
////////////////////////////////////////////////////////////////////////////////

int TestDiskPage::PlaceText (DxuiLabel * label, int left, int right, int top)
{
    int  height = 0;



    if (label == nullptr || label->GetText().empty())
    {
        return top;
    }

    height = GetTextHeightPx (*label, right - left);

    m_panel->PlaceChild (*label, RECT { left, top, right, top + height });

    return top + height + ToPx (kRowGapDip);
}





////////////////////////////////////////////////////////////////////////////////
//
//  TestDiskPage::PlaceVerdict
//
//  The detail, the next step, and the checklist's button are under the heading.
//  Returns the bottom of the card.
//
////////////////////////////////////////////////////////////////////////////////

int TestDiskPage::PlaceVerdict (int left, int right, int top)
{
    int  pad   = ToPx (DriveTestTile::kPadDip);
    int  gap   = ToPx (kRowGapDip);
    int  textL = left + DriveTestTile::GetTextInsetPx (m_host.GetScaler());
    int  textR = right - pad;
    int  at    = top + pad + ToPx (DriveTestTile::kLineDip);



    for (DxuiLabel * label : { m_detail, m_next })
    {
        int  textH = label->GetText().empty() ? 0 : GetTextHeightPx (*label, textR - textL);

        if (textH > 0)
        {
            at += gap;

            m_panel->PlaceChild (*label, RECT { textL, at, textR, at + textH });
            at += textH;
        }
    }

    if (m_causeButton != nullptr)
    {
        at += gap;

        m_panel->PlaceChild (*m_causeButton, RECT { textL, at, textL + GetButtonWidthPx (m_model.GetCauseText()), at + ToPx (kRowHeightDip) });
        at += ToPx (kRowHeightDip);
    }

    m_panel->PlaceChild (*m_card, RECT { left, top, right, at + pad });

    return at + pad;
}





////////////////////////////////////////////////////////////////////////////////
//
//  TestDiskPage::PlacePictures
//
//  Two in a row, each under its caption, then the legend.
//
////////////////////////////////////////////////////////////////////////////////

int TestDiskPage::PlacePictures (int left, int right, int top)
{
    int  gap     = ToPx (kPictureGapDip);
    int  caption = ToPx (kHeadingHeightDip);
    int  side    = (std::min) (ToPx (ReadTestView::kPictureDip), (std::max) (0, (right - left - gap) / kColumns));
    int  rows    = ((int) m_pictures.size() + kColumns - 1) / kColumns;
    int  rowH    = caption + side + ToPx (kRowGapDip);



    if (m_picker != nullptr)
    {
        top = ReadTestView::PlacePicker (*m_panel, *m_picker, m_host.GetScaler(), left, top);
    }

    for (size_t index = 0; index < m_pictures.size(); index++)
    {
        int  x = left + ((int) index % kColumns) * (side + gap);
        int  y = top  + ((int) index / kColumns) * rowH;

        m_panel->PlaceChild (*m_captions[index], RECT { x, y, x + side, y + caption });
        m_panel->PlaceChild (*m_pictures[index], RECT { x, y + caption, x + side, y + caption + side });
    }

    top += rows * rowH;

    if (m_legend != nullptr)
    {
        m_panel->PlaceChild (*m_legend, RECT { left, top, right, top + ToPx (DiskPictureLegend::kHeightDip) });
        top += ToPx (DiskPictureLegend::kHeightDip) + gap;
    }

    return top;
}





////////////////////////////////////////////////////////////////////////////////
//
//  TestDiskPage::PlaceActions
//
//  The label, the drop-down, and the button in one row, or in more when there is
//  no room.
//
////////////////////////////////////////////////////////////////////////////////

int TestDiskPage::PlaceActions (int left, int right, int top)
{
    DiskChoiceForm::Flow  flow = { [this] (IDxuiControl & control, const RECT & rect) { m_panel->PlaceChild (control, rect); }, left, right, top, left, ToPx (kRowHeightDip), ToPx (kButtonGapDip) };



    if (m_driveLabel != nullptr)
    {
        DiskChoiceForm::PlaceNext (flow, *m_driveLabel, GetButtonWidthPx (m_driveLabel->GetText()) - ToPx (kButtonPadDip));
    }

    if (m_driveBox != nullptr)
    {
        DiskChoiceForm::PlaceNext (flow, *m_driveBox, ToPx (kDriveWidthDip));
    }

    DiskChoiceForm::PlaceNext (flow, *m_read, GetButtonWidthPx (m_read->GetAccessibleName()));

    return PlaceText (m_noDrive, left, right, flow.top + flow.rowH + ToPx (kRowGapDip));
}





////////////////////////////////////////////////////////////////////////////////
//
//  TestDiskPage::PlaceControls
//
////////////////////////////////////////////////////////////////////////////////

void TestDiskPage::PlaceControls (int left, int right, int top)
{
    int  rowH = ToPx (kHeadingHeightDip);
    int  dot  = ToPx (kDotDip);
    int  gap  = ToPx (kSectionGapDip) - ToPx (kRowGapDip);



    if (m_card == nullptr)
    {
        return;
    }

    top = PlaceHeader (left, right, top) + ToPx (kSectionGapDip);
    top = PlaceVerdict (left, right, top) + ToPx (kSectionGapDip);
    top = PlacePictures (left, right, top);

    if (m_files != nullptr)
    {
        m_panel->PlaceChild (*m_files, RECT { left, top, right, top + ToPx (m_files->GetHeightDip()) });
        top += ToPx (m_files->GetHeightDip()) + ToPx (kRowGapDip);
    }

    top = PlaceText (m_older, left, right, top);

    if (m_read != nullptr)
    {
        top = PlaceActions (left, right, top + ToPx (kRowGapDip)) + gap;
    }

    top = PlaceText (m_otherSide, left, right, top);

    if (m_writesHead != nullptr)
    {
        m_panel->PlaceChild (*m_writesHead, RECT { left, top, right, top + rowH });
        top += rowH + ToPx (kRowGapDip);
    }

    for (const WriteRow & row : m_writes)
    {
        m_panel->PlaceChild (*row.dot,  RECT { left, top, left + dot, top + rowH });
        m_panel->PlaceChild (*row.text, RECT { left + dot, top, right, top + rowH });
        top += rowH;
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  TestDiskPage::Rename
//
//  On a disk's page, both sides when they have one label, as in the tree.
//  Otherwise the side on the page.
//
////////////////////////////////////////////////////////////////////////////////

void TestDiskPage::Rename (const std::wstring & label)
{
    HRESULT             hr     = S_OK;
    DriveTestSelection  target = m_selection;
    std::wstring        nodeId;



    if (target.kind != DriveTestNodeKind::Disk || !DriveTestTreeActions::CanRename (m_services.store->GetCatalog(), target))
    {
        target.kind   = DriveTestNodeKind::DiskSide;
        target.diskId = m_model.GetDiskId();
    }

    hr = DriveTestTreeActions::Rename (*m_services.store, target, label, nodeId);
    CHR (hr);

    hr = m_services.store->Save();
    CHR (hr);

    m_services.onChanged (std::wstring());

Error:
    return;
}
