#include "Pch.h"

#include "Shell/Input/Apple3KeyFilter.h"





////////////////////////////////////////////////////////////////////////////////
//
//  Apple3KeyFilter::OnKey
//
////////////////////////////////////////////////////////////////////////////////

Apple3KeyFilter::Action Apple3KeyFilter::OnKey (WPARAM vk, bool isDown, bool isAltDown, bool isCtrlDown, bool isFront)
{
    Action  action = Action::Pass;



    if (vk == VK_ESCAPE)
    {
        action = Track (isDown, isFront && isAltDown && !isCtrlDown, m_isEscapeDown);
    }
    else if (vk == VK_LWIN)
    {
        action = Track (isDown, isFront && m_isLeftWindowsTaken, m_isLeftWindowsDown);
    }

    return action;
}





////////////////////////////////////////////////////////////////////////////////
//
//  Apple3KeyFilter::Track
//
//  Follows one key from a press that counts to its release.
//
////////////////////////////////////////////////////////////////////////////////

Apple3KeyFilter::Action Apple3KeyFilter::Track (bool isDown, bool canStart, bool & isTracked)
{
    Action  action = Action::Pass;



    if (isDown && (isTracked || canStart))
    {
        action    = isTracked ? Action::Repeat : Action::Press;
        isTracked = true;
    }
    else if (!isDown && isTracked)
    {
        action    = Action::Release;
        isTracked = false;
    }

    return action;
}
