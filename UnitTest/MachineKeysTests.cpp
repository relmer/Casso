#include "Pch.h"

#include "Shell/Input/MachineKeys.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





////////////////////////////////////////////////////////////////////////////////
//
//  MachineKeysTests
//
//  The PC keys for the Apple keys and the joystick buttons: the defaults, the
//  swaps, and the keys that can't be used.
//
////////////////////////////////////////////////////////////////////////////////

TEST_CLASS (MachineKeysTests)
{
public:

    static constexpr AppleKeyFamily  kFamily = AppleKeyFamily::AppleII;


    static void AssertPair (const MachineKeys & keys, AppleKeyFamily family, AppleKeyChoice open, AppleKeyChoice closed)
    {
        Assert::IsTrue (keys.GetAppleKeys (family) == AppleKeyPair { open, closed });
        Assert::IsTrue (keys.GetAppleKey  (family, AppleKeyId::Open)   == open);
        Assert::IsTrue (keys.GetAppleKey  (family, AppleKeyId::Closed) == closed);
    }


    TEST_METHOD (Defaults)
    {
        MachineKeys  keys;



        AssertPair (keys, AppleKeyFamily::AppleII, AppleKeyChoice::LeftAlt, AppleKeyChoice::RightAlt);
        AssertPair (keys, AppleKeyFamily::Apple3,  AppleKeyChoice::LeftAlt, AppleKeyChoice::RightAlt);

        Assert::IsTrue (keys.GetJoystickButtons() == std::array<WPARAM, 2> { 'X', 'Z' });
        Assert::IsTrue (keys.IsDefault());
    }


    TEST_METHOD (ChoosingTheOtherAppleKeysKey_SwapsThem)
    {
        MachineKeys  keys;



        keys.SetAppleKey (kFamily, AppleKeyId::Closed, AppleKeyChoice::Menu);
        AssertPair       (keys, kFamily, AppleKeyChoice::LeftAlt, AppleKeyChoice::Menu);

        keys.SetAppleKey (kFamily, AppleKeyId::Closed, AppleKeyChoice::LeftAlt);
        AssertPair       (keys, kFamily, AppleKeyChoice::Menu, AppleKeyChoice::LeftAlt);

        keys.SetAppleKey (kFamily, AppleKeyId::Open, AppleKeyChoice::LeftAlt);
        AssertPair       (keys, kFamily, AppleKeyChoice::LeftAlt, AppleKeyChoice::Menu);

        Assert::IsFalse (keys.IsDefault());
        keys.Reset();
        Assert::IsTrue  (keys.IsDefault());
    }


    TEST_METHOD (EachFamily_HasItsPair)
    {
        MachineKeys  keys;



        keys.SetAppleKey (AppleKeyFamily::Apple3, AppleKeyId::Open, AppleKeyChoice::Menu);

        AssertPair (keys, AppleKeyFamily::AppleII, AppleKeyChoice::LeftAlt, AppleKeyChoice::RightAlt);
        AssertPair (keys, AppleKeyFamily::Apple3,  AppleKeyChoice::Menu,    AppleKeyChoice::RightAlt);
    }


    TEST_METHOD (TheWindowsKeys_CanBeAppleKeys)
    {
        std::vector<AppleKeyChoice>  choices = MachineKeys::GetChoices();
        MachineKeys                  keys;



        Assert::IsTrue (choices == std::vector<AppleKeyChoice> { AppleKeyChoice::LeftAlt, AppleKeyChoice::RightAlt, AppleKeyChoice::LeftWindows, AppleKeyChoice::RightWindows, AppleKeyChoice::Menu });

        keys.SetAppleKey (kFamily, AppleKeyId::Open, AppleKeyChoice::LeftWindows);
        AssertPair       (keys, kFamily, AppleKeyChoice::LeftWindows, AppleKeyChoice::RightAlt);

        keys.SetAppleKeys (kFamily, { AppleKeyChoice::Menu, AppleKeyChoice::RightWindows });
        AssertPair        (keys, kFamily, AppleKeyChoice::Menu, AppleKeyChoice::RightWindows);
    }


    TEST_METHOD (ASavedPairWithOneKeyTwice_IsTheDefaults)
    {
        MachineKeys  keys;



        keys.SetAppleKeys (kFamily, { AppleKeyChoice::Menu, AppleKeyChoice::Menu });
        Assert::IsTrue    (keys.IsDefault());
    }


    TEST_METHOD (ALayout_IsFoundFromItsTwoKeys)
    {
        AppleKeyPair  atLeft = MachineKeys::GetLayoutKeys (AppleKeyLayout::Apple3Positions);



        Assert::IsTrue  (atLeft == AppleKeyPair { AppleKeyChoice::LeftWindows, AppleKeyChoice::LeftAlt });
        Assert::IsTrue  (MachineKeys::GetLayoutKeys (AppleKeyLayout::SameAsAppleII) == AppleKeyPair { AppleKeyChoice::LeftAlt, AppleKeyChoice::RightAlt });
        Assert::IsTrue  (MachineKeys::FindLayout (atLeft)         == AppleKeyLayout::Apple3Positions);
        Assert::IsTrue  (MachineKeys::FindLayout (AppleKeyPair()) == AppleKeyLayout::SameAsAppleII);
        Assert::IsFalse (MachineKeys::FindLayout ({ AppleKeyChoice::LeftAlt, AppleKeyChoice::LeftWindows }).has_value(), L"the two keys the other way around");
    }


    TEST_METHOD (HasAlt_IsForAPairWithAnAltKey)
    {
        Assert::IsTrue  (AppleKeyPair { AppleKeyChoice::LeftAlt,     AppleKeyChoice::Menu }.HasAlt());
        Assert::IsTrue  (AppleKeyPair { AppleKeyChoice::LeftWindows, AppleKeyChoice::RightAlt }.HasAlt());
        Assert::IsFalse (AppleKeyPair { AppleKeyChoice::LeftWindows, AppleKeyChoice::Menu }.HasAlt());
        Assert::IsFalse (AppleKeyPair { AppleKeyChoice::LeftWindows, AppleKeyChoice::RightWindows }.HasAlt());
    }


    TEST_METHOD (EachChoice_ReadsItsVirtualKey)
    {
        for (AppleKeyChoice choice : MachineKeys::GetChoices())
        {
            MachineKeys              keys;
            MachineKeys::KeyStateFn  isDown = [choice] (int vk) { return vk == MachineKeys::GetVk (choice); };



            keys.SetAppleKey (kFamily, AppleKeyId::Closed, choice);

            Assert::IsTrue  (keys.IsAppleKeyDown (isDown, kFamily, AppleKeyId::Closed), MachineKeys::GetLabel (choice));
            Assert::IsFalse (keys.IsAppleKeyDown (isDown, kFamily, AppleKeyId::Open),   MachineKeys::GetLabel (choice));
            Assert::IsTrue  (keys.IsAppleKeyVk   ((WPARAM) MachineKeys::GetVk (choice), kFamily));
        }
    }


    TEST_METHOD (IsAppleKeyVk_IsForTheChosenKeys)
    {
        MachineKeys  keys;



        Assert::IsTrue  (keys.IsAppleKeyVk (VK_MENU,  kFamily), L"Windows sends VK_MENU for either Alt");
        Assert::IsFalse (keys.IsAppleKeyVk (VK_APPS,  kFamily));
        Assert::IsFalse (keys.IsAppleKeyVk (VK_SHIFT, kFamily));

        keys.SetAppleKey (kFamily, AppleKeyId::Open, AppleKeyChoice::Menu);
        Assert::IsTrue  (keys.IsAppleKeyVk (VK_APPS, kFamily));
        Assert::IsTrue  (keys.IsAppleKeyVk (VK_MENU, kFamily));
    }


    TEST_METHOD (SavedText_RoundTrips)
    {
        for (AppleKeyChoice choice : { AppleKeyChoice::LeftAlt, AppleKeyChoice::RightAlt, AppleKeyChoice::LeftWindows, AppleKeyChoice::RightWindows, AppleKeyChoice::Menu })
        {
            Assert::IsTrue (MachineKeys::ParseSaved (MachineKeys::ToSaved (choice)) == choice);
        }

        Assert::IsFalse (MachineKeys::ParseSaved ("Shift").has_value());
    }


    TEST_METHOD (ChoosingTheOtherJoystickButtonsKey_SwapsThem)
    {
        MachineKeys  keys;



        Assert::IsTrue (keys.TrySetJoystickButton (0, VK_F5));
        Assert::IsTrue (keys.GetJoystickButtons() == std::array<WPARAM, 2> { VK_F5, 'Z' });

        Assert::IsTrue (keys.TrySetJoystickButton (0, 'Z'));
        Assert::IsTrue (keys.GetJoystickButtons() == std::array<WPARAM, 2> { 'Z', VK_F5 });

        Assert::IsTrue (keys.TrySetJoystickButton (0, 'Z'), L"the key it has already");
        Assert::IsTrue (keys.GetJoystickButtons() == std::array<WPARAM, 2> { 'Z', VK_F5 });

        Assert::IsTrue  (keys.FindJoystickButton (VK_F5) == (size_t) 1);
        Assert::IsFalse (keys.FindJoystickButton ('X').has_value());
    }


    TEST_METHOD (SomeKeys_CanNotBeAJoystickButton)
    {
        static constexpr WPARAM  s_kKeys[] =
        {
            0, VK_SHIFT, VK_LSHIFT, VK_RSHIFT, VK_CONTROL, VK_LCONTROL, VK_RCONTROL, VK_MENU, VK_LMENU, VK_RMENU, VK_LWIN, VK_RWIN,
            VK_LEFT, VK_RIGHT, VK_UP, VK_DOWN, VK_TAB, VK_RETURN, VK_ESCAPE, VK_APPS, VK_F10,
        };
        MachineKeys  keys;



        for (WPARAM vk : s_kKeys)
        {
            Assert::IsFalse (keys.TrySetJoystickButton (0, vk), std::format (L"virtual key {}", vk).c_str());
            Assert::IsTrue  (keys.IsDefault());
        }

        for (WPARAM vk : { (WPARAM) 'A', (WPARAM) VK_SPACE, (WPARAM) VK_F5, (WPARAM) VK_DELETE, (WPARAM) VK_NUMPAD0 })
        {
            Assert::IsTrue (MachineKeys::IsJoystickKeyAllowed (vk));
        }
    }
};
