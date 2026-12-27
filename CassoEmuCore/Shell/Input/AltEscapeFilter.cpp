#include "Pch.h"

#include "Shell/Input/AltEscapeFilter.h"





////////////////////////////////////////////////////////////////////////////////
//
//  AltEscapeFilter::OnKey
//
////////////////////////////////////////////////////////////////////////////////

AltEscapeFilter::Action AltEscapeFilter::OnKey (WPARAM vk, bool isDown, bool isAltDown, bool isCtrlDown)
{
    Action  action = Action::Pass;



    if (vk != VK_ESCAPE)
    {
        return Action::Pass;
    }

    if (isDown && (m_isDown || (isAltDown && !isCtrlDown)))
    {
        action   = m_isDown ? Action::Repeat : Action::Press;
        m_isDown = true;
    }
    else if (!isDown && m_isDown)
    {
        action   = Action::Release;
        m_isDown = false;
    }

    return action;
}
