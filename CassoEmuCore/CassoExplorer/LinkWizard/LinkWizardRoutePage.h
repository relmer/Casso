#pragma once

#include "Pch.h"

#include "CassoExplorer/LinkWizard/LinkWizardPageBase.h"
#include "CassoExplorer/Model/LinkWizardRoutes.h"





////////////////////////////////////////////////////////////////////////////////
//
//  LinkWizardRoutePage
//
//  The way the CassoLink disk gets onto the Apple: the route in a sentence
//  and its steps, with Choose a different way listing the other routes the
//  checklist allows. With no route, what is missing is listed with a link
//  to the CassoLink help, and Next is disabled.
//
////////////////////////////////////////////////////////////////////////////////

class LinkWizardRoutePage : public LinkWizardPageBase
{
public:
    LinkWizardRoutePage (std::wstring title, CassoLinkWizard & wizard);

    void  OnEnter     () override;
    int   GetNextPage () const override;

    //  The routes Choose a different way lists, shown, and one chosen.
    const std::vector<LinkWizardRoute>  & GetOtherRoutes () const { return m_others; }
    void                                  ShowOthers     ();
    void                                  ChooseOther    (size_t index);

    //  The lines listed for what is missing, while no route is allowed.
    std::vector<std::wstring>  GetMissingText () const;

    struct RouteText
    {
        const wchar_t  * choice;
        const wchar_t  * sentence;
        const wchar_t  * steps[4];
    };

    static constexpr size_t  kMaxSteps       = 4;
    static constexpr size_t  kMaxOthers      = 3;
    static constexpr size_t  kMaxMissing     = 5;
    static constexpr int     kChoiceWidthDip = 480;

    static constexpr const wchar_t *  kpszHeading     = L"How you'll get CassoLink onto your Apple";
    static constexpr const wchar_t *  kpszDifferent   = L"Choose a different way";
    static constexpr const wchar_t *  kpszNoRoute     = L"What you checked isn't enough to get CassoLink onto your Apple yet. You need:";
    static constexpr const wchar_t *  kpszChangeBack  = L"Choose Back to change what you checked.";
    static constexpr const wchar_t *  kpszHelp        = L"Read the CassoLink help";

    static const RouteText  & GetRouteText   (LinkWizardRoute route);
    static const wchar_t    * GetMissingLine (LinkWizardMissing missing);


private:
    void  Refresh ();

    DxuiLabel                     * m_sentence   = nullptr;
    std::vector<DxuiLabel *>        m_steps;
    DxuiButton                    * m_different  = nullptr;
    std::vector<DxuiButton *>       m_choices;
    DxuiLabel                     * m_noRoute    = nullptr;
    std::vector<DxuiLabel *>        m_missing;
    DxuiLabel                     * m_changeBack = nullptr;
    DxuiButton                    * m_help       = nullptr;
    std::vector<LinkWizardRoute>    m_others;
    bool                            m_showOthers = false;
};
