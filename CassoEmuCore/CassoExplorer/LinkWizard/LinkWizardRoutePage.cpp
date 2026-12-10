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
        L"3. Boot it on your Apple.",
        nullptr } },
    { L"Save the disk image for a disk writer",
      L"You'll save the CassoLink disk image on your PC and write it to a blank disk with your disk writer.",
      { L"1. Save the CassoLink disk image on your PC.",
        L"2. Write it to a blank disk with the software for your Applesauce, Greaseweazle, or other disk writer.",
        L"3. Put the disk in your Apple and boot it.",
        nullptr } },
    { L"Receive the disk in ADTPro",
      L"You'll use your ADTPro disk to receive the CassoLink disk and write it to a blank disk.",
      { L"1. Boot your ADTPro disk on your Apple.",
        L"2. Choose Receive, and pick the CassoLink disk at the top of the list.",
        L"3. Write it to a blank disk.",
        L"4. Boot the disk." } },
    { L"Type a command on your Apple (one-time setup)",
      L"You'll type one command on your Apple to start CassoLink, then write the CassoLink disk to a blank disk.",
      { L"1. Type a command on your Apple to start CassoLink.",
        L"2. Write the CassoLink disk to a blank disk in your Apple's drive.",
        L"3. Boot the disk.",
        nullptr } },
};

//  In LinkWizardMissing's order.
static constexpr const wchar_t *  s_kMissing[] =
{
    L"A way to connect your Apple to your PC: a null-modem serial cable, a Wi-Fi modem, an audio cable, an Uthernet II, or an Uthernet or LANceGS",
    L"An ADTPro disk that boots on your Apple",
    L"A floppy emulator, storage card, or disk writer",
    L"Your Apple /// SOS disk image",
    L"Blank disks your Apple reads",
};





////////////////////////////////////////////////////////////////////////////////
//
//  LinkWizardRoutePage::LinkWizardRoutePage
//
////////////////////////////////////////////////////////////////////////////////

LinkWizardRoutePage::LinkWizardRoutePage (std::wstring title, CassoLinkWizard & wizard)
    : LinkWizardPageBase (std::move (title), wizard)
{
    AddHeading (kpszHeading);

    m_sentence = AddText (std::wstring());

    for (size_t i = 0; i < kMaxSteps; i++)
    {
        m_steps.push_back (AddText (std::wstring(), kIndentDip));
    }

    m_different = AddLink (kpszDifferent, [this]() { ShowOthers(); });

    for (size_t i = 0; i < kMaxOthers; i++)
    {
        m_choices.push_back (AddLink (L" ", [this, i]() { ChooseOther (i); }, kIndentDip, kChoiceWidthDip));
    }

    m_noRoute = AddText (kpszNoRoute);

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
//  LinkWizardRoutePage::OnEnter
//
//  The list of other routes is closed each time the page opens.
//
////////////////////////////////////////////////////////////////////////////////

void LinkWizardRoutePage::OnEnter()
{
    m_showOthers = false;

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
//  LinkWizardRoutePage::ShowOthers
//
////////////////////////////////////////////////////////////////////////////////

void LinkWizardRoutePage::ShowOthers()
{
    m_showOthers = true;

    Refresh();
}





////////////////////////////////////////////////////////////////////////////////
//
//  LinkWizardRoutePage::ChooseOther
//
//  The route chosen replaces the steps here and in the step list.
//
////////////////////////////////////////////////////////////////////////////////

void LinkWizardRoutePage::ChooseOther (size_t index)
{
    if (index >= m_others.size())
    {
        return;
    }

    m_wizard.SetRoute (m_others[index]);
    m_showOthers = false;

    Refresh();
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
//  The route's sentence, steps and the other routes, or with no route, what
//  is missing.
//
////////////////////////////////////////////////////////////////////////////////

void LinkWizardRoutePage::Refresh()
{
    bool                            hasRoute = m_wizard.HasRoute();
    std::vector<LinkWizardRoute>    routes   = LinkWizardRoutes::GetRoutes (m_wizard.GetChecklist());
    std::vector<LinkWizardMissing>  missing  = LinkWizardRoutes::GetMissing (m_wizard.GetChecklist());
    const RouteText               & text     = GetRouteText (m_wizard.GetRoute());



    m_others.clear();

    for (LinkWizardRoute route : routes)
    {
        if (route != m_wizard.GetRoute() && m_others.size() < kMaxOthers)
        {
            m_others.push_back (route);
        }
    }

    m_sentence->SetVisible (hasRoute);
    m_sentence->SetText    (text.sentence);

    for (size_t i = 0; i < kMaxSteps; i++)
    {
        m_steps[i]->SetVisible (hasRoute && text.steps[i] != nullptr);
        m_steps[i]->SetText    ((text.steps[i] != nullptr) ? text.steps[i] : L"");
    }

    m_different->SetVisible (hasRoute && !m_others.empty() && !m_showOthers);

    for (size_t i = 0; i < kMaxOthers; i++)
    {
        m_choices[i]->SetVisible (hasRoute && m_showOthers && i < m_others.size());
        m_choices[i]->SetLabel   ((i < m_others.size()) ? GetRouteText (m_others[i]).choice : L" ");
    }

    m_noRoute->SetVisible    (!hasRoute);
    m_changeBack->SetVisible (!hasRoute);
    m_help->SetVisible       (!hasRoute);

    for (size_t i = 0; i < kMaxMissing; i++)
    {
        m_missing[i]->SetVisible (!hasRoute && i < missing.size());
        m_missing[i]->SetText    ((i < missing.size()) ? std::wstring (s_kpszBullet) + L" " + GetMissingLine (missing[i]) : std::wstring());
    }

    SetNextEnabled (hasRoute);
    Relayout();
}





