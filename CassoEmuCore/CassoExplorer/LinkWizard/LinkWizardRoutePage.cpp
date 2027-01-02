#include "Pch.h"

#include "CassoExplorer/LinkWizard/LinkWizardRoutePage.h"
#include "CassoExplorer/CassoLinkWizard.h"
#include "CassoExplorer/ILinkWizardHost.h"
#include "Core/UnicodeSymbols.h"




//  In LinkWizardRoute's order.
static constexpr LinkWizardRoutePage::RouteText  s_kRoutes[] =
{
    { L"Save the disk image for a floppy emulator or storage card",
      L"You'll save the CassoLink disk image on your PC and put it on your floppy emulator or storage card.",
      { L"1. Save the CassoLink disk image on your PC.",
        L"2. Copy it to your Floppy Emu, CFFA3000, BOOTI, A2Pico, or other device.",
        L"3. Boot it on the computer.",
        nullptr } },
    { L"Save the disk image for a disk writer",
      L"You'll save the CassoLink disk image on your PC and write it to a blank disk with your disk writer.",
      { L"1. Save the CassoLink disk image on your PC.",
        L"2. Write it to a blank disk with the software for your Applesauce, Greaseweazle, or other disk writer.",
        L"3. Put the disk in the computer and boot it.",
        nullptr } },
    { L"Receive the disk in ADTPro",
      L"You'll use your ADTPro disk to receive the CassoLink disk and write it to a blank disk.",
      { L"1. Boot your ADTPro disk on the computer.",
        L"2. Choose Receive, type the file name from the next page, and press Return.",
        L"3. Write it to a blank disk.",
        L"4. Boot the disk." } },
    { L"Type a command on the computer (one-time setup)",
      L"You'll type one command on the computer to start CassoLink, then write the CassoLink disk to a blank disk.",
      { L"1. Type a command on the computer to start CassoLink.",
        L"2. Write the CassoLink disk to a blank disk in the computer's drive.",
        L"3. Boot the disk.",
        nullptr } },
};

//  In LinkWizardMissing's order.
static constexpr const wchar_t *  s_kMissing[] =
{
    L"A way to connect the computer to your PC: a null-modem serial cable, a Wi-Fi modem, an audio cable, an Uthernet II, or an Uthernet or LANceGS",
    L"An ADTPro disk that boots on the computer",
    L"A floppy emulator, storage card, or disk writer",
    L"Your Apple /// SOS disk image",
    L"Blank disks the computer reads",
};





////////////////////////////////////////////////////////////////////////////////
//
//  LinkWizardRoutePage::LinkWizardRoutePage
//
////////////////////////////////////////////////////////////////////////////////

LinkWizardRoutePage::LinkWizardRoutePage (std::wstring title, CassoLinkWizard & wizard)
    : LinkWizardPageBase (std::move (title), wizard)
{
    Row  radioRow;



    AddHeading (kpszHeading);

    m_choose = AddText (kpszChoose);
    m_radio  = CreateChild<DxuiRadioGroup>();

    m_radio->SetOnChange ([this] (int index) { ChooseRoute (index); });

    radioRow.control  = m_radio;
    radioRow.spaceDip = kSectionSpaceDip;
    radioRow.measure  =[this] (int widthPx, const DxuiDpiScaler & scaler) { return MeasureRadioPx (widthPx, scaler); };
    AddRow (radioRow);

    m_sentence = AddText (std::wstring());

    for (size_t i = 0; i < kMaxSteps; i++)
    {
        m_steps.push_back (AddText (std::wstring(), kIndentDip));
    }

    m_adtProPort = AddText (kpszAdtProPort1);
    m_noRoute    = AddText (kpszNoRoute);

    for (size_t i = 0; i < kMaxMissing; i++)
    {
        m_missing.push_back (AddText (std::wstring(), kIndentDip));
    }

    m_changeBack = AddText (kpszChangeBack);
    m_help       = AddLink (kpszHelp, [this]() { m_wizard.GetHost().ShowHelp(); });
}





////////////////////////////////////////////////////////////////////////////////
//
//  LinkWizardRoutePage::GetRouteText
//
////////////////////////////////////////////////////////////////////////////////

const LinkWizardRoutePage::RouteText & LinkWizardRoutePage::GetRouteText (LinkWizardRoute route)
{
    return s_kRoutes[(size_t) route];
}





////////////////////////////////////////////////////////////////////////////////
//
//  LinkWizardRoutePage::GetMissingLine
//
////////////////////////////////////////////////////////////////////////////////

const wchar_t * LinkWizardRoutePage::GetMissingLine (LinkWizardMissing missing)
{
    return s_kMissing[(size_t) missing];
}





////////////////////////////////////////////////////////////////////////////////
//
//  LinkWizardRoutePage::OnEnterPage
//
//  The radio list is rebuilt from the checklist each time the page opens.
//
////////////////////////////////////////////////////////////////////////////////

void LinkWizardRoutePage::OnEnterPage()
{
    Refresh();
}





////////////////////////////////////////////////////////////////////////////////
//
//  LinkWizardRoutePage::GetNextPage
//
////////////////////////////////////////////////////////////////////////////////

int LinkWizardRoutePage::GetNextPage() const
{
    return m_wizard.GetPageAfter (LinkWizardPage::Route);
}





////////////////////////////////////////////////////////////////////////////////
//
//  LinkWizardRoutePage::ChooseRoute
//
//  The route chosen replaces the steps here and in the step list.
//
////////////////////////////////////////////////////////////////////////////////

void LinkWizardRoutePage::ChooseRoute (int index)
{
    if (index < 0 || (size_t) index >= m_allowed.size())
    {
        return;
    }

    m_wizard.SetRoute (m_allowed[(size_t) index]);

    ShowRoute();
}





////////////////////////////////////////////////////////////////////////////////
//
//  LinkWizardRoutePage::MeasureRadioPx
//
//  The options stacked, each as tall as its label's line, with a gap between.
//
////////////////////////////////////////////////////////////////////////////////

int LinkWizardRoutePage::MeasureRadioPx (int widthPx, const DxuiDpiScaler & scaler) const
{
    int  heightPx = 0;
    int  gapPx    = scaler.ToPx (kOptionGapDip);



    for (const DxuiRadioOption & option : m_radio->GetOptions())
    {
        heightPx += DxuiRadioGroup::MeasureOptionHeightPx (option, widthPx, scaler) + gapPx;
    }

    return (heightPx > 0) ? heightPx - gapPx : 0;
}





////////////////////////////////////////////////////////////////////////////////
//
//  LinkWizardRoutePage::Layout
//
//  The radio list's options are placed in the rect the page laid out for the
//  list.
//
////////////////////////////////////////////////////////////////////////////////

void LinkWizardRoutePage::Layout (const RECT & boundsPx, const DxuiDpiScaler & scaler)
{
    RECT                          radioPx = {};
    std::vector<DxuiRadioOption>  options = m_radio->GetOptions();
    int                           top     = 0;
    int                           gapPx   = scaler.ToPx (kOptionGapDip);



    LinkWizardPageBase::Layout (boundsPx, scaler);

    radioPx = m_radio->GetBounds();
    top     = radioPx.top;

    for (DxuiRadioOption & option : options)
    {
        int  height = DxuiRadioGroup::MeasureOptionHeightPx (option, radioPx.right - radioPx.left, scaler);

        option.rect = RECT { radioPx.left, top, radioPx.right, top + height };
        top        += height + gapPx;
    }

    m_radio->SetOptions (std::move (options));
}





////////////////////////////////////////////////////////////////////////////////
//
//  LinkWizardRoutePage::GetStepText
//
////////////////////////////////////////////////////////////////////////////////

std::vector<std::wstring> LinkWizardRoutePage::GetStepText() const
{
    std::vector<std::wstring>  lines;



    for (const DxuiLabel * label : m_steps)
    {
        if (label->IsVisible())
        {
            lines.push_back (label->GetText());
        }
    }

    return lines;
}





////////////////////////////////////////////////////////////////////////////////
//
//  LinkWizardRoutePage::GetAdtProPortText
//
////////////////////////////////////////////////////////////////////////////////

std::wstring LinkWizardRoutePage::GetAdtProPortText() const
{
    return m_adtProPort->IsVisible() ? m_adtProPort->GetText() : std::wstring();
}





////////////////////////////////////////////////////////////////////////////////
//
//  LinkWizardRoutePage::GetMissingText
//
////////////////////////////////////////////////////////////////////////////////

std::vector<std::wstring> LinkWizardRoutePage::GetMissingText() const
{
    std::vector<std::wstring>  lines;



    for (const DxuiLabel * label : m_missing)
    {
        if (label->IsVisible())
        {
            lines.push_back (label->GetText());
        }
    }

    return lines;
}





////////////////////////////////////////////////////////////////////////////////
//
//  LinkWizardRoutePage::Refresh
//
//  The radio list has every route the checklist allows, with the current
//  route selected.
//
////////////////////////////////////////////////////////////////////////////////

void LinkWizardRoutePage::Refresh()
{
    std::vector<DxuiRadioOption>                  options;
    std::vector<LinkWizardRoute>::const_iterator  current;



    m_allowed = LinkWizardRoutes::GetRoutes (m_wizard.GetChecklist());

    for (LinkWizardRoute route : m_allowed)
    {
        DxuiRadioOption  option;

        option.label = Named (GetRouteText (route).choice);
        options.push_back (option);
    }

    current = std::find (m_allowed.begin(), m_allowed.end(), m_wizard.GetRoute());

    m_radio->SetOptions  (std::move (options));
    m_radio->SetSelected ((current != m_allowed.end()) ? (int) (current - m_allowed.begin()) : -1);

    ShowRoute();
}





////////////////////////////////////////////////////////////////////////////////
//
//  LinkWizardRoutePage::ShowRoute
//
//  The route's sentence and steps, or with no route, what is missing.
//
////////////////////////////////////////////////////////////////////////////////

void LinkWizardRoutePage::ShowRoute()
{
    const LinkWizardChecklist     & checklist = m_wizard.GetChecklist();
    bool                            hasRoute  = m_wizard.HasRoute();
    bool                            hasAdtPro = std::find (m_allowed.begin(), m_allowed.end(), LinkWizardRoute::AdtPro) != m_allowed.end();
    std::vector<LinkWizardMissing>  missing   = LinkWizardRoutes::GetMissing (checklist);
    const RouteText               & text      = GetRouteText (m_wizard.GetRoute());



    m_choose->SetVisible (hasRoute);
    m_radio->SetVisible  (hasRoute);

    m_sentence->SetVisible (hasRoute);
    m_sentence->SetText    (Named (text.sentence));

    for (size_t i = 0; i < kMaxSteps; i++)
    {
        m_steps[i]->SetVisible (hasRoute && text.steps[i] != nullptr);
        m_steps[i]->SetText    (Named ((text.steps[i] != nullptr) ? text.steps[i] : L""));
    }

    m_adtProPort->SetVisible (hasRoute && hasAdtPro && LinkWizardRoutes::PrefersSetupOverAdtPro (checklist));

    m_noRoute->SetVisible    (!hasRoute);
    m_changeBack->SetVisible (!hasRoute);
    m_help->SetVisible       (!hasRoute);

    for (size_t i = 0; i < kMaxMissing; i++)
    {
        m_missing[i]->SetVisible (!hasRoute && i < missing.size());
        m_missing[i]->SetText    ((i < missing.size()) ? std::wstring (s_kpszBullet) + L" " + Named (GetMissingLine (missing[i])) : std::wstring());
    }

    SetNextEnabled (hasRoute);
    Relayout();
}





