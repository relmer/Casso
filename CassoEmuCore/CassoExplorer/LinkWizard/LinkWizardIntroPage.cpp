#include "Pch.h"

#include "CassoExplorer/LinkWizard/LinkWizardIntroPage.h"





////////////////////////////////////////////////////////////////////////////////
//
//  LinkWizardIntroPage::LinkWizardIntroPage
//
////////////////////////////////////////////////////////////////////////////////

LinkWizardIntroPage::LinkWizardIntroPage (std::wstring title, CassoLinkWizard & wizard)
    : LinkWizardPageBase (std::move (title), wizard)
{
    AddHeading (kpszHeading);
    AddText    (kpszWhat);
    AddText    (kpszSetup);
    AddText    (kpszResult);
    AddText    (kpszNext);
}





