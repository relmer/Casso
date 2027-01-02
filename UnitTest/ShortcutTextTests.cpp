#include "Pch.h"

#include "Core/TextEncoding.h"
#include "Shell/Input/EmulatorShortcuts.h"
#include "Shell/Input/IKeyboardLayoutInfo.h"
#include "Shell/Input/ShortcutText.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





////////////////////////////////////////////////////////////////////////////////
//
//  ShortcutTextTests
//
//  A stroke as menu text and as saved text.
//
////////////////////////////////////////////////////////////////////////////////

TEST_CLASS (ShortcutTextTests)
{
public:

    //  A layout with an O with two dots on the key right of L, as German has.
    class FakeLayout : public IKeyboardLayoutInfo
    {
    public:
        std::wstring  GetKeyText (WPARAM vk) const override { return (vk == VK_OEM_1) ? L"\x00D6" : L""; }
        bool          HasAltGr   ()          const override { return false; }
        bool          HasAltGrCharacter (WPARAM) const override { return false; }
    };


    TEST_METHOD (Format_WritesCtrlAltShiftInOrder)
    {
        FakeLayout  layout;



        Assert::AreEqual (std::wstring (L"F12"),              ShortcutText::Format ({ VK_F12 },                    layout));
        Assert::AreEqual (std::wstring (L"Ctrl+F12"),         ShortcutText::Format ({ VK_F12, true },              layout));
        Assert::AreEqual (std::wstring (L"Alt+Enter"),        ShortcutText::Format ({ VK_RETURN, false, true },    layout));
        Assert::AreEqual (std::wstring (L"Ctrl+Alt+Shift+P"), ShortcutText::Format ({ 'P', true, true, true },     layout));
    }


    TEST_METHOD (Format_KeyTheLayoutDefines_HasTheLayoutsCharacter)
    {
        FakeLayout  layout;



        Assert::AreEqual (std::wstring (L"Ctrl+\x00D6"), ShortcutText::Format ({ VK_OEM_1, true }, layout));
        Assert::AreEqual (std::wstring (L"Ctrl+Oem2"),   ShortcutText::Format ({ VK_OEM_2, true }, layout), L"a key with no character");
    }


    TEST_METHOD (Format_KeysTheSameOnEveryLayout)
    {
        FakeLayout  layout;



        Assert::AreEqual (std::wstring (L"Ctrl++"),       ShortcutText::Format ({ VK_OEM_PLUS,  true }, layout));
        Assert::AreEqual (std::wstring (L"Ctrl+-"),       ShortcutText::Format ({ VK_OEM_MINUS, true }, layout));
        Assert::AreEqual (std::wstring (L"Ctrl+,"),       ShortcutText::Format ({ VK_OEM_COMMA, true }, layout));
        Assert::AreEqual (std::wstring (L"Ctrl+Num +"),   ShortcutText::Format ({ VK_ADD,       true }, layout));
        Assert::AreEqual (std::wstring (L"Ctrl+Num 5"),   ShortcutText::Format ({ VK_NUMPAD5,   true }, layout));
        Assert::AreEqual (std::wstring (L"Ctrl+Alt+Break"), ShortcutText::Format ({ VK_CANCEL, true, true }, layout));
    }


    TEST_METHOD (FormatList_SeparatesWithCommas)
    {
        FakeLayout     layout;
        DxuiKeyStroke  strokes[] = { { VK_F9 }, { 'R', true, true } };



        Assert::AreEqual (std::wstring (L"F9, Ctrl+Alt+R"), ShortcutText::FormatList (strokes, layout));
        Assert::AreEqual (std::wstring(),                   ShortcutText::FormatList ({},      layout));
    }


    TEST_METHOD (SavedText_IsFixed)
    {
        Assert::AreEqual (std::string ("Ctrl+F12"),            ShortcutText::ToSaved ({ VK_F12, true }));
        Assert::AreEqual (std::string ("Ctrl+Alt+P"),          ShortcutText::ToSaved ({ 'P', true, true }));
        Assert::AreEqual (std::string ("Ctrl+Shift+OemComma"), ShortcutText::ToSaved ({ VK_OEM_COMMA, true, false, true }));
        Assert::AreEqual (std::string ("Pause"),               ShortcutText::ToSaved ({ VK_PAUSE }));
    }


    TEST_METHOD (EveryDefault_RoundTrips)
    {
        int  checked = 0;



        for (const ShortcutCommand & command : EmulatorShortcuts::GetCommands())
        {
            for (const DxuiKeyStroke & stroke : command.defaults)
            {
                DxuiKeyStroke  parsed;

                Assert::IsTrue (ShortcutText::TryParseSaved (ShortcutText::ToSaved (stroke), parsed), command.label.c_str());
                Assert::IsTrue (parsed == stroke, command.label.c_str());
                checked++;
            }
        }

        Assert::IsTrue (checked > 0);
    }


    TEST_METHOD (EveryKey_RoundTrips)
    {
        for (WPARAM vk = VK_BACK; vk < VK_OEM_CLEAR; vk++)
        {
            WPARAM  parsed = 0;

            if (ShortcutText::IsModifierKey (vk))
            {
                continue;
            }

            Assert::IsTrue   (ShortcutText::TryParseKey (ShortcutText::KeyToSaved (vk), parsed));
            Assert::AreEqual ((int) vk, (int) parsed);
        }
    }


    TEST_METHOD (TryParseSaved_FailsForTextThatIsNotAStroke)
    {
        DxuiKeyStroke  stroke;



        for (const char * text : { "", "Ctrl", "Ctrl+", "Nothing", "Ctrl+Nothing", "Ctrl+Ctrl+P", "P+Ctrl", "Shift" })
        {
            Assert::IsFalse (ShortcutText::TryParseSaved (text, stroke), TextEncoding::NarrowToWide (text).c_str());
        }
    }


    TEST_METHOD (TryParseSaved_AcceptsAnyCaseAndOrder)
    {
        DxuiKeyStroke  stroke;



        Assert::IsTrue (ShortcutText::TryParseSaved ("shift+CTRL+f9", stroke));
        Assert::IsTrue (stroke == DxuiKeyStroke { VK_F9, true, false, true });
    }
};
