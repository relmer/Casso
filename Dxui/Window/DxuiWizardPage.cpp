#include "Pch.h"

#include "Window/DxuiWizardPage.h"





////////////////////////////////////////////////////////////////////////////////
//
//  DxuiWizardPage::SetNextEnabled
//
//  Updates the flag and notifies the wizard when it changes, so the Next
//  button follows the current page.
//
////////////////////////////////////////////////////////////////////////////////

void DxuiWizardPage::SetNextEnabled (bool enabled)
{
    if (enabled == m_nextEnabled)
    {
        return;
    }

    m_nextEnabled = enabled;

    if (m_onNextEnabledChanged)
    {
        m_onNextEnabledChanged();
    }
}
