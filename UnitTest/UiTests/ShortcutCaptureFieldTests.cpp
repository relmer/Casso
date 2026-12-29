#include "Pch.h"

#include "Ui/Settings/ShortcutCaptureField.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





////////////////////////////////////////////////////////////////////////////////
//
//  ShortcutCaptureFieldTests
//
////////////////////////////////////////////////////////////////////////////////

TEST_CLASS (ShortcutCaptureFieldTests)
{
public:

    struct Fixture
    {
        ShortcutCaptureField        field;
        std::vector<DxuiKeyStroke>  strokes;
        std::vector<bool>           windowsKeys;

        Fixture()
        {
            SetKeysDown ({});
            field.SetPlaceholder (L"Press the new shortcut");
            field.SetOnStroke    ([this] (const DxuiKeyStroke & stroke, bool isWindowsKeyDown) { strokes.push_back (stroke); windowsKeys.push_back (isWindowsKeyDown); });
            field.OnFocusChanged (true);
        }

        ~Fixture()
        {
            DxuiInputState::SetKeyReader (nullptr);
        }

        static void SetKeysDown (std::vector<int> down)
        {
            DxuiInputState::SetKeyReader ([down] (int vk) { return (SHORT) (std::ranges::find (down, vk) != down.end() ? 0x8000 : 0); });
        }

        bool Press (WPARAM vk, bool ctrl = false, bool alt = false, bool shift = false)
        {
            return field.OnKey ({ DxuiKeyEventKind::Down, vk, false, shift, ctrl, alt });
        }
    };


    TEST_METHOD (AKeyWithModifiers_IsAStroke)
    {
        Fixture  f;



        Assert::IsTrue (f.Press ('R', true, true));
        Assert::IsTrue (f.Press (VK_F9));
        Assert::IsTrue (f.Press (VK_LEFT, false, false, true));

        Assert::IsTrue (f.strokes == std::vector<DxuiKeyStroke> { { 'R', true, true }, { VK_F9 }, { VK_LEFT, false, false, true } });
    }


    TEST_METHOD (AModifierAlone_IsNotAStroke)
    {
        Fixture  f;



        f.Press (VK_CONTROL, true);
        f.Press (VK_MENU, false, true);
        f.Press (VK_LWIN);

        Assert::IsTrue (f.strokes.empty());
    }


    TEST_METHOD (AWindowsKeyThatIsDown_IsReported)
    {
        Fixture  f;



        f.SetKeysDown ({ VK_RWIN });
        f.Press       ('Q');

        Assert::AreEqual ((size_t) 1, f.windowsKeys.size());
        Assert::IsTrue   (f.windowsKeys[0]);
    }


    TEST_METHOD (TabEnterAndEsc_ArePassedOn)
    {
        Fixture  f;



        Assert::IsFalse (f.Press (VK_TAB));
        Assert::IsFalse (f.Press (VK_TAB, false, false, true));
        Assert::IsFalse (f.Press (VK_RETURN));
        Assert::IsFalse (f.Press (VK_ESCAPE));
        Assert::IsTrue  (f.strokes.empty());

        Assert::IsTrue  (f.Press (VK_RETURN, true), L"with Ctrl, Enter is a stroke");
    }


    TEST_METHOD (OneKey_HasNoModifiers)
    {
        Fixture  f;



        f.field.SetOneKey (true);
        f.Press ('N', false, false, true);
        f.Press (VK_CONTROL, true);

        Assert::IsTrue (f.strokes == std::vector<DxuiKeyStroke> { { 'N' }, { VK_CONTROL } });
    }


    //  Shift+Tab and Alt+Tab begin with Shift or Alt.
    TEST_METHOD (OneKey_ShiftOrAltAlone_IsNotAStroke)
    {
        Fixture  f;



        f.field.SetOneKey (true);

        Assert::IsTrue  (f.Press (VK_SHIFT, false, false, true));
        Assert::IsTrue  (f.Press (VK_MENU, false, true));
        Assert::IsFalse (f.Press (VK_TAB, false, false, true));
        Assert::IsTrue  (f.strokes.empty());
    }


    TEST_METHOD (WithoutTheFocus_NothingIsRead)
    {
        Fixture  f;



        f.field.OnFocusChanged (false);

        Assert::IsFalse (f.Press (VK_F9));
        Assert::IsFalse (f.field.OnChar (L'a'));
        Assert::IsTrue  (f.strokes.empty());
    }


    TEST_METHOD (TheModifiersThatAreDown_AreShown)
    {
        Fixture  f;



        Assert::AreEqual (std::wstring (L"Press the new shortcut"), f.field.GetShownText());

        f.SetKeysDown ({ VK_CONTROL, VK_SHIFT });
        f.field.Tick  (0);
        Assert::AreEqual (std::wstring (L"Ctrl+Shift+"), f.field.GetShownText());

        f.field.OnFocusChanged (false);
        f.field.Tick           (0);
        Assert::AreEqual (std::wstring (L"Press the new shortcut"), f.field.GetShownText());
    }
};
