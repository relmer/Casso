#pragma once

#include "Pch.h"

#include "CassoExplorer/LinkWizard/LinkWizardPageBase.h"
#include "CassoExplorer/Model/LinkWizardRoutes.h"





////////////////////////////////////////////////////////////////////////////////
//
//  LinkWizardRoutePage
//
//  The way the CassoLink disk gets onto the Apple: a radio list of the
//  routes the checklist allows, then the selected route's sentence and its
//  steps. With no route, what is missing is listed with a link to the
//  CassoLink help, and Next is disabled.
//
////////////////////////////////////////////////////////////////////////////////

class LinkWizardRoutePage : public LinkWizardPageBase
{
public:
    LinkWizardRoutePage (std::wstring title, CassoLinkWizard & wizard);

    void  OnEnterPage () override;
    int   GetNextPage () const override;
    void  Layout      (const RECT & boundsPx, const DxuiDpiScaler & scaler) override;

    //  The radio list of allowed routes, and the step lines below it.
    DxuiRadioGroup                      & GetRouteRadio    ()       { return *m_radio; }
    const std::vector<LinkWizardRoute>  & GetAllowedRoutes () const { return m_allowed; }
    std::vector<std::wstring>             GetStepText      () const;

    //  The note about ADTPro on a //c's port 1; empty while it is hidden.
    std::wstring  GetAdtProPortText () const;

    //  The lines listed for what is missing, while no route is allowed.
    std::vector<std::wstring>  GetMissingText () const;

    struct RouteText
    {
        const wchar_t  * choice;
        const wchar_t  * sentence;
        const wchar_t  * steps[4];
    };

    static constexpr size_t  kMaxSteps     = 4;
    static constexpr size_t  kMaxMissing   = 5;
    static constexpr int     kOptionGapDip = 4;

    static constexpr const wchar_t *  kpszHeading     = L"How you'll get CassoLink onto the computer";
    static constexpr const wchar_t *  kpszChoose      = L"Choose how to get the CassoLink disk to the computer:";
    static constexpr const wchar_t *  kpszNoRoute     = L"What you checked isn't enough to get CassoLink onto the computer yet. You need:";
    static constexpr const wchar_t *  kpszChangeBack  = L"Click Back to change what you checked.";
    static constexpr const wchar_t *  kpszHelp        = L"Read the CassoLink help";
    static constexpr const wchar_t *  kpszAdtProPort1 = L"On an Apple //c, ADTPro supports only the modem port (port 2). For port 1, use the one-time setup.";

    static const RouteText  & GetRouteText   (LinkWizardRoute route);
    static const wchar_t    * GetMissingLine (LinkWizardMissing missing);


private:
    void  Refresh        ();
    void  ShowRoute      ();
    void  ChooseRoute    (int index);
    int   MeasureRadioPx (int widthPx, const DxuiDpiScaler & scaler) const;

    DxuiLabel                     * m_choose     = nullptr;
    DxuiRadioGroup                * m_radio      = nullptr;
    DxuiLabel                     * m_sentence   = nullptr;
    std::vector<DxuiLabel *>        m_steps;
    DxuiLabel                     * m_adtProPort = nullptr;
    DxuiLabel                     * m_noRoute    = nullptr;
    std::vector<DxuiLabel *>        m_missing;
    DxuiLabel                     * m_changeBack = nullptr;
    DxuiButton                    * m_help       = nullptr;
    std::vector<LinkWizardRoute>    m_allowed;
};
