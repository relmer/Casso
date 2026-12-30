#include "Pch.h"

#include "Shell/Input/Apple3KeyFilter.h"





////////////////////////////////////////////////////////////////////////////////
//
//  Apple3KeyFilter::GetTakenKeys
//
////////////////////////////////////////////////////////////////////////////////

Apple3KeyFilter::TakenKeys Apple3KeyFilter::GetTakenKeys (const AppleKeyPair & appleKeys, AppleKeyFamily family)
{
    bool       isApple3 = family == AppleKeyFamily::Apple3;
    TakenKeys  taken;



    taken.hasLeftAltEscape  = isApple3 && appleKeys.Has (AppleKeyChoice::LeftAlt);
    taken.hasRightAltEscape = isApple3 && appleKeys.Has (AppleKeyChoice::RightAlt);
    taken.hasLeftWindows    = appleKeys.Has (AppleKeyChoice::LeftWindows);
    taken.hasRightWindows   = appleKeys.Has (AppleKeyChoice::RightWindows);

    return taken;
}





////////////////////////////////////////////////////////////////////////////////
//
//  Apple3KeyFilter::OnKey
//
////////////////////////////////////////////////////////////////////////////////

Apple3KeyFilter::Action Apple3KeyFilter::OnKey (WPARAM vk, bool isDown, const AltKeys & alts, bool isCtrlDown, bool isFront)
{
    bool    isAppleAlt = (alts.isLeftDown && m_taken.hasLeftAltEscape) || (alts.isRightDown && m_taken.hasRightAltEscape);
    Action  action     = Action::Pass;



    if (vk == VK_ESCAPE)
    {
        action = Track (isDown, isFront && isAppleAlt && !isCtrlDown, m_isEscapeDown);
    }
    else if (vk == VK_LWIN)
    {
        action = Track (isDown, isFront && m_taken.hasLeftWindows, m_isLeftWindowsDown);
    }
    else if (vk == VK_RWIN)
    {
        action = Track (isDown, isFront && m_taken.hasRightWindows, m_isRightWindowsDown);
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
