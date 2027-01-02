#include "Pch.h"

#include "MachineKeys.h"

#include "Shell/Input/AppleKeyMapping.h"
#include "Shell/Input/ShortcutText.h"





////////////////////////////////////////////////////////////////////////////////
//
//  AppleKeyRow
//
//  A choice's virtual key, its text on the Keyboard page, and its text in
//  UserPrefs.json.
//
////////////////////////////////////////////////////////////////////////////////

struct AppleKeyRow
{
    AppleKeyChoice    choice;
    int               vk;
    const wchar_t   * label;
    const char      * saved;
};


static constexpr AppleKeyRow  s_kAppleKeyRows[] =
{
    { AppleKeyChoice::LeftAlt,      VK_LMENU, L"Left Alt",      "LeftAlt"      },
    { AppleKeyChoice::RightAlt,     VK_RMENU, L"Right Alt",     "RightAlt"     },
    { AppleKeyChoice::LeftWindows,  VK_LWIN,  L"Left Windows",  "LeftWindows"  },
    { AppleKeyChoice::RightWindows, VK_RWIN,  L"Right Windows", "RightWindows" },
    { AppleKeyChoice::Menu,         VK_APPS,  L"Menu",          "Menu"         },
};





////////////////////////////////////////////////////////////////////////////////
//
//  GetChoices
//
////////////////////////////////////////////////////////////////////////////////

std::vector<AppleKeyChoice> MachineKeys::GetChoices()
{
    std::vector<AppleKeyChoice>  choices;



    for (const AppleKeyRow & row : s_kAppleKeyRows)
    {
        choices.push_back (row.choice);
    }

    return choices;
}





////////////////////////////////////////////////////////////////////////////////
//
//  GetVk
//
////////////////////////////////////////////////////////////////////////////////

int MachineKeys::GetVk (AppleKeyChoice choice)
{
    return s_kAppleKeyRows[(size_t) choice].vk;
}





////////////////////////////////////////////////////////////////////////////////
//
//  GetLabel
//
////////////////////////////////////////////////////////////////////////////////

const wchar_t * MachineKeys::GetLabel (AppleKeyChoice choice)
{
    return s_kAppleKeyRows[(size_t) choice].label;
}





////////////////////////////////////////////////////////////////////////////////
//
//  ToSaved
//
////////////////////////////////////////////////////////////////////////////////

const char * MachineKeys::ToSaved (AppleKeyChoice choice)
{
    return s_kAppleKeyRows[(size_t) choice].saved;
}





////////////////////////////////////////////////////////////////////////////////
//
//  ParseSaved
//
////////////////////////////////////////////////////////////////////////////////

std::optional<AppleKeyChoice> MachineKeys::ParseSaved (std::string_view text)
{
    auto  row = std::ranges::find_if (s_kAppleKeyRows, [text] (const AppleKeyRow & each) { return text == each.saved; });



    return (row != std::end (s_kAppleKeyRows)) ? std::optional (row->choice) : std::nullopt;
}





////////////////////////////////////////////////////////////////////////////////
//
//  GetLayoutKeys
//
////////////////////////////////////////////////////////////////////////////////

AppleKeyPair MachineKeys::GetLayoutKeys (AppleKeyLayout layout)
{
    AppleKeyPair  atLeft = { AppleKeyChoice::LeftWindows, AppleKeyChoice::LeftAlt };



    return (layout == AppleKeyLayout::Apple3Positions) ? atLeft : AppleKeyPair();
}





////////////////////////////////////////////////////////////////////////////////
//
//  FindLayout
//
////////////////////////////////////////////////////////////////////////////////

std::optional<AppleKeyLayout> MachineKeys::FindLayout (const AppleKeyPair & keys)
{
    std::optional<AppleKeyLayout>  found;



    for (AppleKeyLayout layout : { AppleKeyLayout::SameAsAppleII, AppleKeyLayout::Apple3Positions })
    {
        if (keys == GetLayoutKeys (layout))
        {
            found = layout;
        }
    }

    return found;
}





////////////////////////////////////////////////////////////////////////////////
//
//  IsJoystickKeyAllowed
//
//  The arrows are the joystick's directions, F10 opens the menus, and the Apple
//  keys fire the buttons without being chosen here.
//
////////////////////////////////////////////////////////////////////////////////

bool MachineKeys::IsJoystickKeyAllowed (WPARAM vk)
{
    return vk != 0           &&
           vk != VK_TAB      &&
           vk != VK_RETURN   &&
           vk != VK_ESCAPE   &&
           vk != VK_F10      &&
           vk != VK_APPS     &&
           !ShortcutText::IsModifierKey (vk) &&
           !AppleKeyMapping::IsArrowVk  (vk);
}





////////////////////////////////////////////////////////////////////////////////
//
//  GetPair
//
////////////////////////////////////////////////////////////////////////////////

AppleKeyPair & MachineKeys::GetPair (AppleKeyFamily family)
{
    return (family == AppleKeyFamily::Apple3) ? m_apple3 : m_appleII;
}





////////////////////////////////////////////////////////////////////////////////
//
//  GetAppleKeys
//
////////////////////////////////////////////////////////////////////////////////

const AppleKeyPair & MachineKeys::GetAppleKeys (AppleKeyFamily family) const
{
    return (family == AppleKeyFamily::Apple3) ? m_apple3 : m_appleII;
}





////////////////////////////////////////////////////////////////////////////////
//
//  GetAppleKey
//
////////////////////////////////////////////////////////////////////////////////

AppleKeyChoice MachineKeys::GetAppleKey (AppleKeyFamily family, AppleKeyId key) const
{
    const AppleKeyPair  & pair = GetAppleKeys (family);



    return (key == AppleKeyId::Open) ? pair.open : pair.closed;
}





////////////////////////////////////////////////////////////////////////////////
//
//  SetAppleKey
//
////////////////////////////////////////////////////////////////////////////////

void MachineKeys::SetAppleKey (AppleKeyFamily family, AppleKeyId key, AppleKeyChoice choice)
{
    AppleKeyPair    & pair  = GetPair (family);
    AppleKeyChoice  & set   = (key == AppleKeyId::Open) ? pair.open   : pair.closed;
    AppleKeyChoice  & other = (key == AppleKeyId::Open) ? pair.closed : pair.open;



    if (other == choice)
    {
        other = set;
    }

    set = choice;
}





////////////////////////////////////////////////////////////////////////////////
//
//  SetAppleKeys
//
////////////////////////////////////////////////////////////////////////////////

void MachineKeys::SetAppleKeys (AppleKeyFamily family, const AppleKeyPair & keys)
{
    GetPair (family) = (keys.open != keys.closed) ? keys : AppleKeyPair();
}





////////////////////////////////////////////////////////////////////////////////
//
//  IsAppleKeyVk
//
////////////////////////////////////////////////////////////////////////////////

bool MachineKeys::IsAppleKeyVk (WPARAM vk, AppleKeyFamily family) const
{
    const AppleKeyPair  & pair = GetAppleKeys (family);



    return vk == (WPARAM) GetVk (pair.open) || vk == (WPARAM) GetVk (pair.closed) || (vk == VK_MENU && pair.HasAlt());
}





////////////////////////////////////////////////////////////////////////////////
//
//  IsAppleKeyDown
//
////////////////////////////////////////////////////////////////////////////////

bool MachineKeys::IsAppleKeyDown (const KeyStateFn & isDown, AppleKeyFamily family, AppleKeyId key) const
{
    return isDown (GetVk (GetAppleKey (family, key)));
}





////////////////////////////////////////////////////////////////////////////////
//
//  FindJoystickButton
//
////////////////////////////////////////////////////////////////////////////////

std::optional<size_t> MachineKeys::FindJoystickButton (WPARAM vk) const
{
    auto  found = std::ranges::find (m_joystickButtons, vk);



    return (found != m_joystickButtons.end()) ? std::optional ((size_t) (found - m_joystickButtons.begin())) : std::nullopt;
}





////////////////////////////////////////////////////////////////////////////////
//
//  TrySetJoystickButton
//
////////////////////////////////////////////////////////////////////////////////

bool MachineKeys::TrySetJoystickButton (size_t button, WPARAM vk)
{
    std::optional<size_t>  other     = FindJoystickButton (vk);
    bool                   isAllowed = IsJoystickKeyAllowed (vk);



    if (isAllowed && other.has_value())
    {
        m_joystickButtons[*other] = m_joystickButtons[button];
    }

    if (isAllowed)
    {
        m_joystickButtons[button] = vk;
    }

    return isAllowed;
}
