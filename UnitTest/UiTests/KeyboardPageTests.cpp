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
        std::vector<IDxuiControl *> Walk()
        {
            std::vector<IDxuiControl *>  walked;



            focus.SetFocused (&page.GetSearchBox());

            while (walked.size() < 40 && (walked.empty() || focus.GetFocusedControl() != walked.front()))
            {
                walked.push_back (focus.GetFocusedControl());
                Tab();
            }

            return walked;
        }
    };


    static std::unique_ptr<Fixture> MakeFixture() { return std::make_unique<Fixture>(); }   // heap: the page overflows the frame (C6262)


    TEST_METHOD (TheList_HasTheStatesRows)
    {
        std::unique_ptr<Fixture>      f       = MakeFixture();
        DxuiListView                & list    = f->page.GetCommandList();
        std::vector<KeyboardPageRow>  rows    = f->state.GetRows();
        int                           listRow = 0;



        Assert::AreEqual ((int) rows.size(), list.GetRowCount());

        for (const KeyboardPageRow & row : rows)
        {
            Assert::AreEqual (row.text,      list.GetCellsOfRow (listRow)[KeyboardPage::kCommandColumn].text);
            Assert::AreEqual (row.name,      list.GetCellsOfRow (listRow)[KeyboardPage::kNameColumn].text);
            Assert::AreEqual (row.shortcuts, list.GetCellsOfRow (listRow)[KeyboardPage::kShortcutColumn].text);
            listRow++;
        }
    }


    TEST_METHOD (TabOrder_IsTheContracts)
    {
        std::unique_ptr<Fixture>  f = MakeFixture();
        KeyboardPage            & p = f->page;



        Assert::IsTrue (f->Walk() == std::vector<IDxuiControl *> { &p.GetSearchBox(), &p.GetSearchKeysButton(), &p.GetCommandList(), &p.GetRemoveButton (0), &p.GetCaptureField() });

        f->focus.SetFocused (&p.GetCaptureField());
        Assert::IsTrue (f->Press (VK_F9, true));
        Assert::IsTrue (f->Walk() == std::vector<IDxuiControl *> { &p.GetSearchBox(), &p.GetSearchKeysButton(), &p.GetCommandList(), &p.GetRemoveButton (0), &p.GetRemoveButton (1),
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

        f->Press (VK_UP);
        Assert::AreEqual (1, list.GetSelectedRow(), L"the title above the first command is passed over");

        for (int i = 0; i < 20; i++)
        {
            f->Press (VK_DOWN);
            Assert::AreNotEqual (0, (int) f->state.GetSelectedCommand());
        }

        Assert::IsTrue   (list.GetSelectedRow() > 21, L"twenty moves from row 1, and the titles between");

        f->Press (VK_END);
        Assert::AreEqual ((int) IDM_MACHINE_RESET_KEY, (int) f->state.GetSelectedCommand());

        list.OnChar (L'z');
        Assert::AreEqual ((int) IDM_VIEW_ZOOM_IN, (int) f->state.GetSelectedCommand());
        Assert::AreEqual ((size_t) 3, f->page.GetRemoveButtonCount());
    }


    TEST_METHOD (SearchByShortcut_ReadsKeysUntilTab)
    {
        std::unique_ptr<Fixture>  f = MakeFixture();



        f->Select (IDM_FILE_EXIT);
        f->page.GetSearchKeysButton().Click();
        Assert::IsTrue   (f->focus.GetFocusedControl() == &f->page.GetSearchKeys());
        Assert::IsFalse  (f->page.GetSearchBox().IsVisible());

        f->Press (VK_F12, true);
        Assert::AreEqual (std::wstring (L"Ctrl+F12"), f->page.GetSearchKeys().GetText());
        Assert::AreEqual (2, f->page.GetCommandList().GetRowCount(), L"a title and the command");
        Assert::AreEqual ((int) IDM_MACHINE_RESET, (int) f->state.GetSelectedCommand());

        f->Tab();
        Assert::IsTrue   (f->page.GetSearchBox().IsVisible());
        Assert::IsFalse  (f->page.GetSearchKeys().IsVisible());
        Assert::IsTrue   (f->focus.GetFocusedControl() == &f->page.GetSearchKeysButton());
        Assert::AreEqual ((int) IDM_MACHINE_RESET, (int) f->state.GetSelectedCommand());
        Assert::IsTrue   (f->page.GetCommandList().GetRowCount() > 2);
    }


    TEST_METHOD (ResetAll_IsEnabledWhileSomethingIsChanged)
    {
        std::unique_ptr<Fixture>  f = MakeFixture();



        Assert::IsFalse (f->page.GetResetAllButton().IsEnabled());

        f->page.GetRemoveButton (0).Click();
        Assert::IsTrue  (f->page.GetResetAllButton().IsEnabled());
        Assert::IsTrue  (f->page.GetResetCommandButton().IsEnabled());

        f->page.GetResetAllButton().Click();
        Assert::IsFalse (f->page.GetResetAllButton().IsEnabled());
        Assert::IsTrue  (f->focus.GetFocusedControl() == &f->page.GetCaptureField());
    }
};
