#include "Pch.h"

#include "Shell/Input/EmulatorShortcuts.h"
#include "Shell/Input/IKeyboardLayoutInfo.h"
#include "Ui/Settings/KeyboardPage.h"
#include "resource.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





////////////////////////////////////////////////////////////////////////////////
//
//  KeyboardPageTests
//
//  The controls of Settings > Keyboard, laid out without a window: their contents
//  for a KeyboardPageState, and the Tab order.
//
////////////////////////////////////////////////////////////////////////////////

TEST_CLASS (KeyboardPageTests)
{
public:

    static constexpr int  kWidth  = 780;
    static constexpr int  kHeight = 800;


    //  The page on a window's root, with the focus calls the Settings window
    //  makes for it.
    struct Fixture
    {
        NullKeyboardLayoutInfo  layout;
        KeyboardPageState       state { layout };
        DxuiPanel               root;
        DxuiFocusManager        focus;
        KeyboardPage            page;

        Fixture()
        {
            DxuiDpiScaler  scaler;



            root.Adopt   (page);
            focus.Attach (&root);

            page.SetOnLayoutChanged ([this] ()                       { focus.Rebuild(); });
            page.SetOnFocusRequest  ([this] (IDxuiControl * control) { focus.SetFocused (control); });

            state.Start         (ShortcutSet());
            state.SelectCommand (IDM_MACHINE_RESET);
            page.Layout         ({ 0, 0, kWidth, kHeight }, scaler);
            page.SetState       (&state);
        }

        //  hasAppleKeys is false for an Apple ][+.
        void SetMachine (bool hasAppleKeys)
        {
            state.SetMachine ({ .displayName = L"Apple //e", .hasAppleKeys = hasAppleKeys, .hasGamePort = true });
            page.Rebuild();
        }

        void SetAppleThree()
        {
            state.SetMachine ({ .displayName = L"Apple ///", .hasAppleKeys = true, .hasGamePort = true, .family = AppleKeyFamily::Apple3 });
            page.Rebuild();
        }

        void Select (WORD commandId)
        {
            state.SelectCommand (commandId);
            page.Rebuild();
        }

        bool Press (WPARAM vk, bool ctrl = false, bool shift = false)
        {
            DxuiKeyEvent    ev      = { DxuiKeyEventKind::Down, vk, false, shift, ctrl };
            IDxuiControl  * focused = focus.GetFocusedControl();



            return focused != nullptr && (focused->OnKey (ev) || page.OnDescendantKey (ev));
        }

        void Tab (bool isBack = false)
        {
            if (!Press (VK_TAB, false, isBack))
            {
                focus.HandleKey (isBack ? DxuiFocusKey::ShiftTab : DxuiFocusKey::Tab);
            }

            page.Tick (0);
        }

        //  Every control Tab visits, from the search box on.
        std::vector<IDxuiControl *> Walk (bool isBack = false)
        {
            std::vector<IDxuiControl *>  walked;



            focus.SetFocused (&page.GetSearchBox());

            while (walked.size() < 40 && (walked.empty() || focus.GetFocusedControl() != walked.front()))
            {
                walked.push_back (focus.GetFocusedControl());
                Tab (isBack);
            }

            return walked;
        }
    };


    static std::unique_ptr<Fixture> MakeFixture() { return std::make_unique<Fixture>(); }   // heap: the page overflows the frame (C6262)


    TEST_METHOD (TheList_HasAGroupForEachMenu)
    {
        std::unique_ptr<Fixture>  f        = MakeFixture();
        DxuiListView            & list     = f->page.GetCommandList();
        int                       listRow  = 0;
        size_t                    group    = 0;



        for (const KeyboardPageRow & row : f->state.GetRows())
        {
            if (row.isTitle)
            {
                Assert::AreEqual (row.text, list.GetGroups().at (group).label);
                Assert::AreEqual (listRow,  list.GetGroups().at (group).firstRow);
                group++;
                continue;
            }

            Assert::AreEqual (row.text,      list.GetCellsOfRow (listRow)[KeyboardPage::kCommandColumn].text);
            Assert::AreEqual (row.name,      list.GetCellsOfRow (listRow)[KeyboardPage::kNameColumn].text);
            Assert::AreEqual (row.shortcuts, list.GetCellsOfRow (listRow)[KeyboardPage::kShortcutColumn].text);
            listRow++;
        }

        Assert::AreEqual (listRow, list.GetRowCount());
        Assert::AreEqual (group,   list.GetGroups().size());
    }


    TEST_METHOD (TabOrder_IsTheContracts)
    {
        std::unique_ptr<Fixture>     f = MakeFixture();
        KeyboardPage               & p = f->page;
        std::vector<IDxuiControl *>  walked;



        Assert::IsTrue (f->Walk() == std::vector<IDxuiControl *> { &p.GetSearchBox(), &p.GetSearchKeys(), &p.GetCommandList(), &p.GetRemoveButton (0), &p.GetCaptureField() });

        walked = f->Walk();
        std::reverse (walked.begin() + 1, walked.end());
        Assert::IsTrue (f->Walk (true) == walked, L"Shift+Tab has the same stops");

        f->focus.SetFocused (&p.GetCaptureField());
        Assert::IsTrue (f->Press (VK_F9, true));
        Assert::IsTrue (f->Walk() == std::vector<IDxuiControl *> { &p.GetSearchBox(), &p.GetSearchKeys(), &p.GetCommandList(), &p.GetRemoveButton (0), &p.GetRemoveButton (1),
                                                                   &p.GetCaptureField(), &p.GetResetCommandButton(), &p.GetResetAllButton() });
    }


    TEST_METHOD (EachShortcut_HasARemoveButton)
    {
        std::unique_ptr<Fixture>  f = MakeFixture();



        Assert::AreEqual ((size_t) 1, f->page.GetRemoveButtonCount());

        f->Select (IDM_VIEW_ZOOM_OUT);
        Assert::AreEqual ((size_t) 2, f->page.GetRemoveButtonCount());
        Assert::IsTrue   (f->page.GetRemoveButton (1).IsVisible());

        f->page.GetRemoveButton (0).Click();
        Assert::AreEqual ((size_t) 1, f->page.GetRemoveButtonCount());
        Assert::AreEqual ((size_t) 1, f->state.GetSelectedStrokes().size());
        Assert::IsTrue   (f->focus.GetFocusedControl() == &f->page.GetRemoveButton (0));

        f->Press (VK_DELETE);
        Assert::AreEqual ((size_t) 0, f->page.GetRemoveButtonCount());
        Assert::IsTrue   (f->focus.GetFocusedControl() == &f->page.GetCaptureField());
    }


    TEST_METHOD (AQuestion_TakesTheFocusAndIsInTheTabOrder)
    {
        std::unique_ptr<Fixture>     f = MakeFixture();
        std::vector<IDxuiControl *>  walked;



        walked = f->Walk();
        Assert::IsTrue (std::ranges::find (walked, &f->page.GetNoticeBar()) == walked.end());

        f->focus.SetFocused (&f->page.GetCaptureField());
        f->Press (VK_PAUSE);

        Assert::IsTrue   (f->page.GetNoticeBar().IsVisible());
        Assert::IsTrue   (f->focus.GetFocusedControl() == &f->page.GetNoticeBar());
        Assert::AreEqual (std::wstring (L"Move to Reset"), f->page.GetNoticeBar().GetAction (0)->GetAccessibleName());

        walked = f->Walk();
        Assert::IsTrue (walked.back() == &f->page.GetNoticeBar());

        f->focus.SetFocused (&f->page.GetNoticeBar());
        Assert::IsTrue   (f->Press (VK_RETURN));
        Assert::IsFalse  (f->page.GetNoticeBar().IsVisible());
        Assert::IsTrue   (f->focus.GetFocusedControl() == &f->page.GetCaptureField());
        Assert::AreEqual ((size_t) 2, f->page.GetRemoveButtonCount());
    }


    TEST_METHOD (Esc_AnswersAQuestionWithCancel)
    {
        std::unique_ptr<Fixture>  f = MakeFixture();



        f->focus.SetFocused (&f->page.GetCaptureField());
        Assert::IsFalse (f->Press (VK_ESCAPE), L"with no question, Esc closes the window");

        f->Press (VK_PAUSE);
        Assert::IsTrue  (f->Press (VK_ESCAPE));
        Assert::IsFalse (f->page.GetNoticeBar().IsVisible());
        Assert::IsFalse (f->state.HasChangedShortcuts());
    }


    TEST_METHOD (TheArrowsAndTyping_SelectACommand)
    {
        std::unique_ptr<Fixture>  f    = MakeFixture();
        DxuiListView            & list = f->page.GetCommandList();



        f->focus.SetFocused (&list);
        f->Press (VK_HOME);
        Assert::AreEqual ((int) EmulatorShortcuts::GetCommands().front().commandId, (int) f->state.GetSelectedCommand());

        f->Press (VK_DOWN);
        Assert::AreEqual ((int) IDM_FILE_LOAD_STATE, (int) f->state.GetSelectedCommand());

        f->Press (VK_NEXT);
        Assert::AreEqual (list.GetSelectedRow() >= 0, f->state.GetSelectedCommand() != 0);
        Assert::AreNotEqual ((int) IDM_FILE_LOAD_STATE, (int) f->state.GetSelectedCommand(), L"Page Down selects a command too");

        f->Press (VK_END);
        Assert::AreEqual ((int) IDM_MACHINE_RESET_KEY, (int) f->state.GetSelectedCommand());

        list.OnChar (L'z');
        Assert::AreEqual ((int) IDM_VIEW_ZOOM_IN, (int) f->state.GetSelectedCommand());
        Assert::AreEqual ((size_t) 3, f->page.GetRemoveButtonCount());
    }


    TEST_METHOD (AMenusTitle_SelectsNoCommandAndCollapses)
    {
        std::unique_ptr<Fixture>  f    = MakeFixture();
        DxuiListView            & list = f->page.GetCommandList();



        f->focus.SetFocused (&list);
        f->Press (VK_HOME);
        f->Press (VK_UP);
        Assert::AreEqual (0, list.GetFocusedGroup());
        Assert::AreEqual (0, (int) f->state.GetSelectedCommand());
        Assert::IsFalse  (f->page.GetCaptureField().IsEnabled());

        f->Press (VK_LEFT);
        Assert::IsTrue   (list.IsGroupCollapsed (0));

        f->Press (VK_DOWN);
        Assert::AreEqual (1, list.GetFocusedGroup(), L"past the hidden commands to the next menu");

        f->Press (VK_DOWN);
        Assert::AreNotEqual (0, (int) f->state.GetSelectedCommand());
        Assert::IsTrue   (f->page.GetCaptureField().IsEnabled());

        list.OnChar (L'l');
        list.OnChar (L'o');
        Assert::AreEqual ((int) IDM_FILE_LOAD_STATE, (int) f->state.GetSelectedCommand());
        Assert::IsFalse  (list.IsGroupCollapsed (0), L"opened for the command that was typed");
    }


    TEST_METHOD (Search_OpensEveryMenuUntilItEnds)
    {
        std::unique_ptr<Fixture>  f    = MakeFixture();
        DxuiListView            & list = f->page.GetCommandList();



        list.SetGroupCollapsed (0, true);
        f->focus.SetFocused (&f->page.GetSearchBox());
        f->page.GetSearchBox().OnChar (L'e');
        Assert::AreEqual (std::wstring (L"e"), f->state.GetFilterText());

        for (size_t i = 0; i < list.GetGroups().size(); i++)
        {
            Assert::IsFalse (list.IsGroupCollapsed ((int) i));
        }

        f->page.GetSearchBox().Clear();
        Assert::IsTrue  (list.IsGroupCollapsed (0));
        Assert::IsFalse (list.IsGroupCollapsed (1));
    }


    TEST_METHOD (SearchByShortcut_ListsTheCommandWhileFocused)
    {
        std::unique_ptr<Fixture>  f = MakeFixture();



        f->Select (IDM_FILE_EXIT);
        f->focus.SetFocused (&f->page.GetSearchBox());
        f->page.GetSearchBox().OnChar (L'e');
        f->Tab();
        Assert::IsTrue   (f->focus.GetFocusedControl() == &f->page.GetSearchKeys());

        f->Press (VK_F12, true);
        Assert::AreEqual (std::wstring (L"Ctrl+F12"), f->page.GetSearchKeys().GetText());
        Assert::AreEqual (std::wstring(),             f->page.GetSearchBox().GetText());
        Assert::AreEqual (1, f->page.GetCommandList().GetRowCount());
        Assert::AreEqual ((int) IDM_MACHINE_RESET, (int) f->state.GetSelectedCommand());

        f->Tab();
        Assert::IsTrue   (f->focus.GetFocusedControl() == &f->page.GetCommandList());
        Assert::AreEqual (std::wstring(), f->page.GetSearchKeys().GetText());
        Assert::AreEqual ((int) IDM_MACHINE_RESET, (int) f->state.GetSelectedCommand());
        Assert::IsTrue   (f->page.GetCommandList().GetRowCount() > 1);
    }


    TEST_METHOD (ResetAll_IsEnabledWhileSomethingIsChanged)
    {
        std::unique_ptr<Fixture>  f = MakeFixture();



        Assert::IsFalse (f->page.GetResetAllButton().IsEnabled());

        f->page.GetRemoveButton (0).Click();
        Assert::IsTrue  (f->page.GetResetAllButton().IsEnabled());
        Assert::IsTrue  (f->page.GetResetCommandButton().IsEnabled());

        f->focus.SetFocused (&f->page.GetResetAllButton());
        f->page.GetResetAllButton().Click();
        Assert::IsFalse (f->page.GetResetAllButton().IsEnabled());
        Assert::IsFalse (f->page.GetResetAllButton().IsFocused());
        Assert::IsTrue  (f->focus.GetFocusedControl() == &f->page.GetCaptureField());
    }


    TEST_METHOD (MachineKeys_AreForTheRunningMachine)
    {
        std::unique_ptr<Fixture>  f = MakeFixture();



        f->SetMachine (true);
        Assert::AreEqual (std::wstring (L"Keys for the Apple //e"), f->page.GetMachineHeading().GetText());
        Assert::IsTrue   (f->page.GetAppleKeyBox (AppleKeyId::Open).IsVisible());
        Assert::IsTrue   (f->page.GetJoystickField (0).IsVisible());
        Assert::AreEqual (std::wstring (L"X"), f->page.GetJoystickField (0).GetText());
        Assert::AreEqual (3, f->page.GetFixedKeysList().GetRowCount());
        Assert::AreEqual (0, f->page.GetFixedKeysList().GetMaxTopRow(), L"every row fits");

        f->SetMachine (false);
        Assert::IsFalse  (f->page.GetAppleKeyBox (AppleKeyId::Open).IsVisible());
        Assert::IsFalse  (f->page.GetAppleKeyBox (AppleKeyId::Closed).IsVisible());
        Assert::IsTrue   (f->page.GetJoystickField (1).IsVisible());
    }


    TEST_METHOD (MachineKeys_AreInTheTabOrder)
    {
        std::unique_ptr<Fixture>     f = MakeFixture();
        KeyboardPage               & p = f->page;
        std::vector<IDxuiControl *>  walked;



        f->SetMachine (true);
        f->focus.SetFocused (&p.GetJoystickField (0));
        Assert::IsTrue (f->Press (VK_F7));
        Assert::IsTrue (f->state.GetMachineKeys().GetJoystickButtonVk (0) == VK_F7);
        Assert::AreEqual (std::wstring (L"F7"), p.GetJoystickField (0).GetText());

        walked = f->Walk();
        Assert::IsTrue (std::vector<IDxuiControl *> (walked.end() - 6, walked.end()) == std::vector<IDxuiControl *> { &p.GetCaptureField(), &p.GetAppleKeyBox (AppleKeyId::Open),
                        &p.GetAppleKeyBox (AppleKeyId::Closed), &p.GetJoystickField (0), &p.GetJoystickField (1), &p.GetResetMachineButton() });

        f->focus.SetFocused (&p.GetResetMachineButton());
        p.GetResetMachineButton().Click();
        Assert::IsTrue  (f->state.GetMachineKeys().IsDefault());
        Assert::IsFalse (p.GetResetMachineButton().IsEnabled());
        Assert::IsFalse (p.GetResetMachineButton().IsFocused());
        Assert::IsTrue  (f->focus.GetFocusedControl() == &p.GetAppleKeyBox (AppleKeyId::Open));

        f->SetMachine (false);
        Assert::IsFalse (p.GetAppleKeyBox (AppleKeyId::Open).IsFocused());
        Assert::IsTrue  (f->focus.GetFocusedControl() == &p.GetJoystickField (0));
        Assert::IsTrue (f->Walk().back() == &p.GetJoystickField (1));
    }


    TEST_METHOD (ChoosingTheOtherAppleKeysKey_ShowsTheSwap)
    {
        std::unique_ptr<Fixture>  f = MakeFixture();
        KeyboardPage            & p = f->page;



        f->SetMachine       (true);
        f->focus.SetFocused (&p.GetAppleKeyBox (AppleKeyId::Closed));
        f->state.SetAppleKey (AppleKeyId::Closed, AppleKeyChoice::LeftAlt);
        p.Rebuild();

        Assert::AreEqual (1, p.GetAppleKeyBox (AppleKeyId::Open).GetSelectedIndex(),   L"Right Alt");
        Assert::AreEqual (0, p.GetAppleKeyBox (AppleKeyId::Closed).GetSelectedIndex(), L"Left Alt");
    }


    TEST_METHOD (TheAppleKeyLayouts_AreOnlyForAnAppleThree)
    {
        std::unique_ptr<Fixture>     f = MakeFixture();
        KeyboardPage               & p = f->page;
        std::vector<IDxuiControl *>  walked;
        std::vector<IDxuiControl *>  back;



        f->SetMachine (true);
        Assert::IsFalse (p.GetAppleKeyLayouts().IsVisible());

        f->SetAppleThree();
        p.ShowMachineKeys();
        Assert::IsTrue   (p.GetAppleKeyLayouts().IsVisible());
        Assert::AreEqual (0, p.GetAppleKeyLayouts().GetSelected());
        Assert::IsTrue   (f->focus.GetFocusedControl() == &p.GetAppleKeyLayouts());
        Assert::AreEqual (0, p.GetFixedKeysList().GetMaxTopRow(), L"every row fits");

        Assert::IsTrue   (f->Press (VK_DOWN));
        Assert::AreEqual (1, p.GetAppleKeyLayouts().GetSelected());
        Assert::AreEqual (2, p.GetAppleKeyBox (AppleKeyId::Open).GetSelectedIndex(),   L"Left Windows");
        Assert::AreEqual (0, p.GetAppleKeyBox (AppleKeyId::Closed).GetSelectedIndex(), L"Left Alt");

        f->state.SetAppleKey (AppleKeyId::Open, AppleKeyChoice::Menu);
        p.Rebuild();
        Assert::AreEqual (-1, p.GetAppleKeyLayouts().GetSelected());
        Assert::IsTrue   (f->Press (VK_SPACE));
        Assert::AreEqual (0, p.GetAppleKeyLayouts().GetSelected());

        walked = f->Walk();
        back   = f->Walk (true);
        Assert::IsTrue (*(std::ranges::find (walked, &p.GetAppleKeyLayouts()) + 1) == &p.GetAppleKeyBox (AppleKeyId::Open));
        std::reverse   (back.begin() + 1, back.end());
        Assert::IsTrue (walked == back, L"Shift+Tab visits the controls in the reverse order");

        f->focus.SetFocused (&p.GetAppleKeyLayouts());
        f->SetMachine       (true);
        Assert::IsTrue (f->focus.GetFocusedControl() == &p.GetAppleKeyBox (AppleKeyId::Open), L"the focus moves off the hidden choices");
    }


    TEST_METHOD (ShowMachineKeys_ScrollsToTheHeadingAndFocusesTheFirstControl)
    {
        std::unique_ptr<Fixture>  f        = MakeFixture();
        RECT                      revealed = {};



        f->page.SetOnRevealRequested ([&revealed] (const RECT & rect) { revealed = rect; });

        f->SetMachine (true);
        f->page.ShowMachineKeys();
        Assert::AreEqual (f->page.GetMachineHeading().GetBounds().top, revealed.top);
        Assert::AreEqual (kHeight, (int) (revealed.bottom - revealed.top), L"as tall as the page, so the heading goes to the top");
        Assert::IsTrue   (f->focus.GetFocusedControl() == &f->page.GetAppleKeyBox (AppleKeyId::Open));

        f->SetMachine (false);
        f->page.ShowMachineKeys();
        Assert::IsTrue   (f->focus.GetFocusedControl() == &f->page.GetJoystickField (0));
    }
};
