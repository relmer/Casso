#pragma once

#include "Pch.h"

#include "CassoExplorer/Model/LinkWizardChecklist.h"
#include "CassoExplorer/Model/LinkWizardRoutes.h"
#include "CassoLink/CassoLinkSettings.h"

class ILinkWizardHost;
class LinkWizardPageBase;





////////////////////////////////////////////////////////////////////////////////
//
//  CassoLinkWizard
//
//  Getting started with CassoLink: a modeless wizard whose pages go from
//  what the user has to a CassoLink disk booted on their Apple and a saved
//  connection. The pages are registered in LinkWizardPage's order, so a
//  page's index is its LinkWizardPage value; the pages after Route are the
//  route's, in LinkWizardRoutes::GetPageSequence's order. Every call into
//  CassoLink goes through the ILinkWizardHost.
//
////////////////////////////////////////////////////////////////////////////////

class CassoLinkWizard : public DxuiWizard
{
public:
    static constexpr int      kWidthDip        = 760;
    static constexpr int      kHeightDip       = 560;
    static constexpr int      kMinHeightDip    = 360;
    static constexpr int      kRouteStepCount  = 4;        // the steps every route starts with
    static constexpr int64_t  kAnswerTimeoutMs = 60000;    // the wait for the Apple before what to check is listed

    static constexpr const wchar_t *  kpszTitle = L"Get started with CassoLink";

    //  What the user has done so far, not saved.
    struct Progress
    {
        std::wstring  imagePath;              // where the disk image was saved
        bool          isSent     = false;     // the bootstrap ran on the Apple
        bool          isWritten  = false;     // the disk write finished
        bool          isAnswered = false;     // the Apple answered from the CassoLink disk
    };

    CassoLinkWizard (ILinkWizardHost & host, const LinkWizardChecklist & checklist);
    ~CassoLinkWizard() override;

    //  Creates the window, centered on the owner, and shows it without
    //  blocking the owner.
    HRESULT  Open (HWND owner, const IDxuiTheme * theme);

    ILinkWizardHost             & GetHost      () { return m_host; }
    LinkWizardChecklist         & GetChecklist () { return m_checklist; }
    LinkWizardConnectionFields  & GetFields    () { return m_fields; }
    Progress                    & GetProgress  () { return m_progress; }

    //  The route: the first the checklist allows, or none, and the user's
    //  choice of another. Setting it relabels the step list.
    bool             HasRoute    () const { return m_hasRoute; }
    LinkWizardRoute  GetRoute    () const { return m_route; }
    void             ChooseRoute ();
    void             SetRoute    (LinkWizardRoute route);

    //  The index of the page after `page` on the route, or
    //  DxuiWizardPage::kFinishPage after the last.
    int  GetPageAfter (LinkWizardPage page) const;

    //  The settings of the connection the link uses after the Apple boots
    //  CassoLink, and of the one ADTPro's client uses.
    CassoLinkSettings  MakeSettings       () const;
    CassoLinkSettings  MakeAdtProSettings () const;
    bool               HasAdtProPort      () const;

    //  The wizard's connection: replaced when the settings' name differs from
    //  the one in use, and cleared.
    HRESULT              UseLink     (const CassoLinkSettings & settings);
    void                 ClearLink   ();
    const std::string  & GetLinkName () const { return m_linkName; }

    //  The connection saved, once, and the wizard's connection cleared; and
    //  the same followed by the CassoLink tour, closing the wizard.
    void  SaveConnection ();

    //  The saved connection's name, empty before SaveConnection.
    const std::string  & GetSavedName () const { return m_savedName; }
    void                 TakeTour     ();

    //  The current page's poll.
    void  Poll (int64_t nowMs);

    //  A page of the wizard by its place.
    LinkWizardPageBase *  GetLinkPage (LinkWizardPage page) const;


protected:
    void  OnBuildPages () override;
    void  OnFinish     () override;
    void  OnCancel     () override;
    void  OnDialogTick () override;


private:
    void  SetPageSteps ();

    ILinkWizardHost             & m_host;
    LinkWizardChecklist           m_checklist;
    LinkWizardConnectionFields    m_fields;
    Progress                      m_progress;
    LinkWizardRoute               m_route    = LinkWizardRoute::Bootstrap;
    bool                          m_hasRoute = false;
    std::string                   m_linkName;
    bool                          m_isSaved  = false;
    std::string                   m_savedName;
};
