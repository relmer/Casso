#include "Pch.h"

#include "CassoExplorer/Window/CauseChecklistPage.h"
#include "CassoExplorer/Model/ReadTestDrives.h"
#include "CassoExplorer/Window/DriveTestTile.h"
#include "CassoLink/Diagnostics/DiagnosticStore.h"





////////////////////////////////////////////////////////////////////////////////
//
//  CauseChecklistPage::CauseChecklistPage
//
////////////////////////////////////////////////////////////////////////////////

CauseChecklistPage::CauseChecklistPage (IDriveTestHost & host, DriveTestServices & services)
    : DriveTestFormPane (host),
      m_services        (services)
{
}





////////////////////////////////////////////////////////////////////////////////
//
//  CauseChecklistPage::Open
//
////////////////////////////////////////////////////////////////////////////////

void CauseChecklistPage::Open (const CauseTopic & topic)
{
    m_topic   = topic;
    m_pending = nullptr;

    Rebuild();
}





////////////////////////////////////////////////////////////////////////////////
//
//  CauseChecklistPage::Refresh
//
////////////////////////////////////////////////////////////////////////////////

void CauseChecklistPage::Refresh()
{
    if (IsShowing())
    {
        RequestRebuild();
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  CauseChecklistPage::ApplyPending
//
//  A test's page replaces this one here and not in the button's handler, since
//  the change deletes the button.
//
////////////////////////////////////////////////////////////////////////////////

void CauseChecklistPage::ApplyPending()
{
    std::function<void()>  pending = std::move (m_pending);



    m_pending = nullptr;

    if (pending)
    {
        pending();
        return;
    }

    DriveTestFormPane::ApplyPending();
}





////////////////////////////////////////////////////////////////////////////////
//
//  CauseChecklistPage::RunLater
//
////////////////////////////////////////////////////////////////////////////////

void CauseChecklistPage::RunLater (std::function<void()> fn)
{
    m_pending = std::move (fn);

    m_host.Invalidate();
}





////////////////////////////////////////////////////////////////////////////////
//
//  CauseChecklistPage::ListDrives
//
////////////////////////////////////////////////////////////////////////////////

std::vector<CauseDrive> CauseChecklistPage::ListDrives() const
{
    std::vector<ReadTestDrives::DriveRef>  all = ReadTestDrives::ListAll (m_services.store->GetCatalog(), *m_services.connections);
    std::vector<CauseDrive>                drives;



    for (const ReadTestDrives::DriveRef & each : all)
    {
        drives.push_back ({ each.id, each.link, m_services.getRunState (each.id) == DriveRunState::Idle });
    }

    return drives;
}





////////////////////////////////////////////////////////////////////////////////
//
//  CauseChecklistPage::CreateControls
//
//  The card is created first, so its text is drawn on it.
//
////////////////////////////////////////////////////////////////////////////////

void CauseChecklistPage::CreateControls()
{
    m_rows.clear();

    m_blocked = nullptr;
    m_other   = nullptr;

    m_model.Set (m_topic, m_services.store->GetCatalog(), m_services.getRuns(), ListDrives());

    m_card = m_panel->CreateChild<DriveTestTile>();
    m_card->Set             (m_model.GetHeading(), std::wstring(), m_model.GetHealth());
    m_card->SetTitleFontDip (kHeadingFontDip);
    m_card->SetDetail       (m_model.GetDetail());

    m_detail  = CreateLabel (m_model.GetDetail());
    m_heading = CreateSectionHeading (m_model.GetSteps().empty() ? L"" : CauseChecklist::kStepsText);

    for (const CauseStep & step : m_model.GetSteps())
    {
        Row  row;



        row.dot  = CreateHealthDot ((step.state == CauseStepState::Passed) ? DriveHealth::Good : (step.state == CauseStepState::Failed) ? DriveHealth::Bad : DriveHealth::Untested);
        row.text = CreateLabel (step.text, (step.state == CauseStepState::Later) ? DxuiTextRole::Muted : DxuiTextRole::Body);
        row.text->SetTextAlign (DxuiTextHAlign::Left, DxuiTextVAlign::Center);

        if (!step.IsDone() && !step.driveId.empty())
        {
            row.button = m_panel->CreateChild<DxuiButton> (CauseChecklist::kStartText);
            row.button->SetEnabled (step.canStart);
            row.button->SetVariant ((step.state == CauseStepState::Next) ? DxuiButton::Variant::Primary : DxuiButton::Variant::Default);
            row.button->SetOnClick ([this, step]()
            {
                RunLater ([this, step]() { if (m_onStart) { m_onStart (m_topic, step); } });
            });

            AddStop (*row.button);
        }

        m_rows.push_back (row);
    }

    if (!m_model.GetBlockedText().empty())
    {
        m_blocked = CreateLabel (m_model.GetBlockedText(), DxuiTextRole::Muted);
    }

    if (m_model.GetOther().has_value())
    {
        m_other = m_panel->CreateChild<DxuiButton> (m_model.GetOtherText());
        m_other->SetVariant (DxuiButton::Variant::Primary);
        m_other->SetOnClick ([this, other = *m_model.GetOther()]()
        {
            RunLater ([this, other]() { if (m_services.openCause) { m_services.openCause (other); } });
        });

        AddStop (*m_other);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  CauseChecklistPage::PlaceRow
//
//  The button is at the right, and the text wraps before it. Returns the top of
//  the next row.
//
////////////////////////////////////////////////////////////////////////////////

int CauseChecklistPage::PlaceRow (const Row & row, int left, int right, int top)
{
    int  gap     = ToPx (kRowGapDip);
    int  dot     = (int) std::ceil (DxuiStatusDot::GetDiameterPx (m_host.GetScaler()));
    int  textL   = left + dot + gap;
    int  buttonL = (row.button != nullptr) ? right - GetButtonWidthPx (CauseChecklist::kStartText) : right;
    int  textR   = (row.button != nullptr) ? buttonL - gap : right;
    int  rowH    = (std::max) (ToPx (kRowHeightDip), GetTextHeightPx (*row.text, textR - textL));



    m_panel->PlaceChild (*row.dot,  RECT { left, top + (rowH - dot) / 2, left + dot, top + (rowH - dot) / 2 + dot });
    m_panel->PlaceChild (*row.text, RECT { textL, top, textR, top + rowH });

    if (row.button != nullptr)
    {
        m_panel->PlaceChild (*row.button, RECT { buttonL, top, right, top + ToPx (kRowHeightDip) });
    }

    return top + rowH + gap;
}





////////////////////////////////////////////////////////////////////////////////
//
//  CauseChecklistPage::PlaceControls
//
////////////////////////////////////////////////////////////////////////////////

void CauseChecklistPage::PlaceControls (int left, int right, int top)
{
    int  gap   = ToPx (kRowGapDip);
    int  pad   = ToPx (DriveTestTile::kPadDip);
    int  textL = left + DriveTestTile::GetTextInsetPx (m_host.GetScaler());
    int  at    = top + pad + ToPx (DriveTestTile::kLineDip);
    int  textH = 0;



    if (m_card == nullptr)
    {
        return;
    }

    if (!m_detail->GetText().empty())
    {
        textH = GetTextHeightPx (*m_detail, right - pad - textL);
        at   += gap;

        m_panel->PlaceChild (*m_detail, RECT { textL, at, right - pad, at + textH });
        at += textH;
    }

    m_panel->PlaceChild (*m_card, RECT { left, top, right, at + pad });
    top = at + pad + ToPx (kSectionGapDip);

    m_panel->PlaceChild (*m_heading, RECT { left, top, right, top + ToPx (kHeadingHeightDip) });
    top += ToPx (kHeadingHeightDip) + gap;

    for (const Row & row : m_rows)
    {
        top = PlaceRow (row, left, right, top);
    }

    if (m_blocked != nullptr)
    {
        textH = GetTextHeightPx (*m_blocked, right - left);

        m_panel->PlaceChild (*m_blocked, RECT { left, top, right, top + textH });
        top += textH + gap;
    }

    if (m_other != nullptr)
    {
        top += gap;

        m_panel->PlaceChild (*m_other, RECT { left, top, (std::min) (right, left + GetButtonWidthPx (m_model.GetOtherText())), top + ToPx (kRowHeightDip) });
    }
}
