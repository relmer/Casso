#include "Pch.h"

#include "Core/TextEncoding.h"
#include "Shell/Input/EmulatorShortcuts.h"
#include "Shell/Input/IKeyboardLayoutInfo.h"
#include "Shell/Input/ShortcutRules.h"
#include "Shell/Input/ShortcutText.h"
#include "resource.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





////////////////////////////////////////////////////////////////////////////////
//
//  ShortcutRulesTests
//
//  Which keys can be a shortcut, and which need the user to confirm.
//
////////////////////////////////////////////////////////////////////////////////

TEST_CLASS (ShortcutRulesTests)
{
public:

    static void CheckEach (ShortcutVerdict expected, std::initializer_list<DxuiKeyStroke> strokes, const ShortcutContext & context = {})
    {
        for (const DxuiKeyStroke & stroke : strokes)
        {
            Assert::IsTrue (expected == ShortcutRules::Classify (stroke, context), TextEncoding::NarrowToWide (ShortcutText::ToSaved (stroke)).c_str());
        }
    }


    TEST_METHOD (KeysTheMachineDoesNotHave_AreAllowed)
    {
        CheckEach (ShortcutVerdict::Allowed, { { VK_F9 }, { VK_F9, false, false, true }, { VK_F9, true }, { VK_PAUSE }, { VK_INSERT }, { VK_HOME, true }, { VK_NEXT } });
    }


    TEST_METHOD (TypingKeysWithoutCtrlOrAlt_AreRejected)
    {
        CheckEach (ShortcutVerdict::RejectTypingKey, { { 'Z' }, { 'Z', false, false, true }, { '5' }, { VK_SPACE }, { VK_LEFT }, { VK_DOWN }, { VK_RETURN }, { VK_TAB },
                                                       { VK_ESCAPE }, { VK_BACK }, { VK_DELETE }, { VK_OEM_COMMA }, { VK_OEM_1 }, { VK_OEM_7 }, { VK_NUMPAD5 }, { VK_ADD } });
    }


    TEST_METHOD (KeysWindowsOrTheMenusUse_AreRejected)
    {
        CheckEach (ShortcutVerdict::RejectReserved, { { VK_F4, false, true }, { VK_TAB, false, true }, { VK_TAB, false, true, true }, { VK_ESCAPE, false, true }, { VK_SPACE, false, true },
                                                      { VK_ESCAPE, true }, { VK_ESCAPE, true, false, true }, { VK_DELETE, true, true }, { VK_TAB, true }, { VK_TAB, true, false, true },
                                                      { VK_F10 }, { VK_F10, false, false, true }, { VK_CAPITAL }, { VK_NUMLOCK }, { VK_APPS } });
    }


    TEST_METHOD (AltWithEachMenusLetter_IsRejected)
    {
        CheckEach (ShortcutVerdict::RejectReserved, { { 'F', false, true }, { 'E', false, true }, { 'M', false, true }, { 'S', false, true }, { 'V', false, true }, { 'D', false, true }, { 'H', false, true } });
        CheckEach (ShortcutVerdict::WarnAppleKey,   { { 'Q', false, true }, { 'M', true, true } });
    }


    TEST_METHOD (AnythingWithAWindowsKey_IsRejected)
    {
        ShortcutContext  context;



        context.isWindowsKeyDown = true;

        CheckEach (ShortcutVerdict::RejectReserved, { { 'Q' }, { VK_F9 }, { 'Q', true } }, context);
    }


    TEST_METHOD (CtrlWithAMachineKey_IsAWarning)
    {
        CheckEach (ShortcutVerdict::WarnMachineKey, { { 'C', true }, { 'C', true, false, true }, { VK_LEFT, true }, { VK_OEM_COMMA, true }, { VK_RETURN, true } });
    }


    TEST_METHOD (Alt_IsAnAppleKeyWarning_WhileAltIsOne)
    {
        ShortcutContext  menuKey;



        menuKey.isAltAnAppleKey = false;

        CheckEach (ShortcutVerdict::WarnAppleKey,   { { 'Z', false, true }, { VK_F9, false, true }, { 'Z', true, true } });
        CheckEach (ShortcutVerdict::WarnMachineKey, { { 'Z', false, true }, { 'Z', true, true } }, menuKey);
        CheckEach (ShortcutVerdict::Allowed,        { { VK_F9, false, true } },                    menuKey);
    }


    TEST_METHOD (AJoystickButtonsKey_IsAWarning)
    {
        ShortcutContext  context;



        context.joystickButtons[1] = VK_F5;

        CheckEach (ShortcutVerdict::WarnJoystickButton, { { VK_F5 } }, context);
        CheckEach (ShortcutVerdict::Allowed,            { { VK_F6 }, { VK_F5, true } }, context);
        Assert::AreEqual ((size_t) 1, ShortcutRules::FindJoystickButton (VK_F5, context).value());
    }


    TEST_METHOD (AModifierAlone_IsNotAShortcut)
    {
        CheckEach (ShortcutVerdict::NotAShortcut, { { VK_CONTROL, true }, { VK_MENU, false, true }, { VK_SHIFT, false, false, true }, { VK_LWIN }, { 0 } });
    }


    //  Slovak: AltGr+P is the apostrophe. F12 types nothing, so a reset with
    //  Right Alt down is a shortcut.
    TEST_METHOD (AltGrWithAKeyThatTypes_IsTyping)
    {
        class SlovakLayout : public NullKeyboardLayoutInfo
        {
        public:
            bool  HasAltGrCharacter (WPARAM vk) const override { return vk == 'P'; }
        };

        SlovakLayout            slovak;
        NullKeyboardLayoutInfo  english;



        Assert::IsTrue  (ShortcutRules::IsAltGrTyping ('P',    true,  true,  slovak));
        Assert::IsFalse (ShortcutRules::IsAltGrTyping ('P',    true,  false, slovak), L"Ctrl with Left Alt");
        Assert::IsFalse (ShortcutRules::IsAltGrTyping ('P',    false, true,  slovak));
        Assert::IsFalse (ShortcutRules::IsAltGrTyping (VK_F12, true,  true,  slovak));
        Assert::IsFalse (ShortcutRules::IsAltGrTyping ('P',    true,  true,  english));
    }


    TEST_METHOD (OnlyAFixedCommandsDefault_IsRejected)
    {
        for (const ShortcutCommand & command : EmulatorShortcuts::GetCommands())
        {
            Assert::AreEqual (command.commandId == IDM_EDIT_PASTE, command.isFixed, command.label.c_str());

            for (const DxuiKeyStroke & stroke : command.defaults)
            {
                Assert::AreEqual (command.isFixed, ShortcutRules::IsRejected (ShortcutRules::Classify (stroke, ShortcutContext())), command.label.c_str());
            }
        }
    }
};
