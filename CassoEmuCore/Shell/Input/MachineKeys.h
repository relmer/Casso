#pragma once

#include "Pch.h"





////////////////////////////////////////////////////////////////////////////////
//
//  AppleKeyChoice
//
//  The PC keys that can be an Apple key.
//
////////////////////////////////////////////////////////////////////////////////

enum class AppleKeyChoice
{
    LeftAlt,
    RightAlt,
    LeftWindows,
    RightWindows,
    Menu,
};





////////////////////////////////////////////////////////////////////////////////
//
//  AppleKeyFamily
//
//  The machines that share a pair of Apple keys. The Apple /// has its Apple
//  keys in other positions than the Apple II line, so it has another pair.
//
////////////////////////////////////////////////////////////////////////////////

enum class AppleKeyFamily
{
    AppleII,
    Apple3,
};





////////////////////////////////////////////////////////////////////////////////
//
//  AppleKeyId
//
////////////////////////////////////////////////////////////////////////////////

enum class AppleKeyId
{
    Open,
    Closed,
};





////////////////////////////////////////////////////////////////////////////////
//
//  AppleKeyPair
//
//  The PC keys for Open Apple and Closed Apple.
//
////////////////////////////////////////////////////////////////////////////////

struct AppleKeyPair
{
    AppleKeyChoice  open   = AppleKeyChoice::LeftAlt;
    AppleKeyChoice  closed = AppleKeyChoice::RightAlt;

    bool  Has    (AppleKeyChoice choice) const { return open == choice || closed == choice; }
    bool  HasAlt ()                      const { return Has (AppleKeyChoice::LeftAlt) || Has (AppleKeyChoice::RightAlt); }

    bool  operator== (const AppleKeyPair &) const = default;
};





////////////////////////////////////////////////////////////////////////////////
//
//  AppleKeyLayout
//
//  The pairs the Keyboard page has a choice for on an Apple ///: the Apple II
//  line's keys, or both keys at the left of the Space bar as on the Apple ///'s
//  keyboard.
//
////////////////////////////////////////////////////////////////////////////////

enum class AppleKeyLayout
{
    SameAsAppleII,
    Apple3Positions,
};





////////////////////////////////////////////////////////////////////////////////
//
//  MachineKeyFacts
//
//  The keys a machine has that a PC key can be chosen for.
//
////////////////////////////////////////////////////////////////////////////////

struct MachineKeyFacts
{
    std::wstring    displayName;
    bool            hasAppleKeys = false;
    bool            hasGamePort  = false;
    AppleKeyFamily  family       = AppleKeyFamily::AppleII;
};





////////////////////////////////////////////////////////////////////////////////
//
//  MachineKeys
//
//  The PC keys for the Apple keys and for the two joystick buttons of joystick
//  mode. The two Apple keys of a pair differ, and so do the two buttons:
//  choosing the other one's key swaps them.
//
////////////////////////////////////////////////////////////////////////////////

class MachineKeys
{
public:
    static constexpr size_t  kButtonCount = 2;

    using KeyStateFn = std::function<bool (int vk)>;

    //  The choices in the order they are listed.
    static std::vector<AppleKeyChoice>    GetChoices           ();
    static int                            GetVk                (AppleKeyChoice choice);
    static const wchar_t                * GetLabel             (AppleKeyChoice choice);
    static const char                   * ToSaved              (AppleKeyChoice choice);
    static std::optional<AppleKeyChoice>  ParseSaved           (std::string_view text);

    //  A layout's two keys, and the layout with the two keys of a pair.
    static AppleKeyPair                   GetLayoutKeys        (AppleKeyLayout layout);
    static std::optional<AppleKeyLayout>  FindLayout           (const AppleKeyPair & keys);

    //  Whether a key can be a joystick button.
    static bool                           IsJoystickKeyAllowed (WPARAM vk);

    const AppleKeyPair  & GetAppleKeys   (AppleKeyFamily family) const;
    AppleKeyChoice        GetAppleKey    (AppleKeyFamily family, AppleKeyId key) const;
    void                  SetAppleKey    (AppleKeyFamily family, AppleKeyId key, AppleKeyChoice choice);

    //  Sets the defaults when the two keys are the same.
    void                  SetAppleKeys   (AppleKeyFamily family, const AppleKeyPair & keys);

    //  Whether a key event's virtual key is one of the pair. Windows sends
    //  VK_MENU for either Alt.
    bool                  IsAppleKeyVk   (WPARAM vk, AppleKeyFamily family)                    const;
    bool                  IsAppleKeyDown (const KeyStateFn & isDown, AppleKeyFamily family, AppleKeyId key) const;

    WPARAM                                    GetJoystickButtonVk (size_t button) const { return m_joystickButtons[button]; }
    const std::array<WPARAM, kButtonCount>  & GetJoystickButtons  ()              const { return m_joystickButtons; }
    std::optional<size_t>                     FindJoystickButton  (WPARAM vk)     const;

    //  False when the key can't be a joystick button, and nothing is set.
    bool                                      TrySetJoystickButton (size_t button, WPARAM vk);

    bool  IsDefault () const { return *this == MachineKeys(); }
    void  Reset     ()       { *this = MachineKeys(); }

    bool  operator== (const MachineKeys &) const = default;

private:
    AppleKeyPair  & GetPair (AppleKeyFamily family);

    AppleKeyPair                      m_appleII;
    AppleKeyPair                      m_apple3;
    std::array<WPARAM, kButtonCount>  m_joystickButtons = { 'X', 'Z' };
};
