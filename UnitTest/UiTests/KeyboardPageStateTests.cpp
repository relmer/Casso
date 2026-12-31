#include "Pch.h"

#include "Shell/Input/EmulatorShortcuts.h"
#include "Shell/Input/IKeyboardLayoutInfo.h"
#include "Ui/Settings/KeyboardPageState.h"
#include "resource.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





////////////////////////////////////////////////////////////////////////////////
//
//  KeyboardPageStateTests
//
//  Settings > Keyboard without its controls: the list, the search, and the
//  questions about conflicts.
//
////////////////////////////////////////////////////////////////////////////////

TEST_CLASS (KeyboardPageStateTests)
{
public:

    static constexpr DxuiKeyStroke  kCtrlF9     = { VK_F9,    true };
    static constexpr DxuiKeyStroke  kCtrlF12    = { VK_F12,   true };
    static constexpr DxuiKeyStroke  kCtrlNumAdd = { VK_ADD,   true };
    static constexpr DxuiKeyStroke  kPause      = { VK_PAUSE };


    static KeyboardPageState MakeState (WORD selected = IDM_MACHINE_RESET)
    {
        static const NullKeyboardLayoutInfo  s_layout;
        KeyboardPageState                    state (s_layout);



        state.Start (ShortcutSet());
        state.SelectCommand (selected);

        return state;
    }


    static std::vector<WORD> GetListedCommands (const KeyboardPageState & state)
    {
        std::vector<WORD>  commands;



        for (const KeyboardPageRow & row : state.GetRows())
        {
            if (!row.isTitle)
            {
                commands.push_back (row.commandId);
            }
        }

        return commands;
    }


    static bool IsListed (const KeyboardPageState & state, WORD commandId)
    {
        std::vector<WORD>  commands = GetListedCommands (state);



        return std::ranges::find (commands, commandId) != commands.end();
    }


    TEST_METHOD (Rows_HaveEveryCommandUnderItsMenu)
    {
        KeyboardPageState             state = MakeState();
        std::vector<KeyboardPageRow>  rows  = state.GetRows();
        std::vector<std::wstring>     titles;



        for (const KeyboardPageRow & row : rows)
        {
            if (row.isTitle)
            {
                titles.push_back (row.text);
            }
        }

        Assert::IsTrue   (titles == std::vector<std::wstring> { L"File", L"Edit", L"Machine", L"Storage", L"View", L"Debug", L"Help", L"Other" });
        Assert::AreEqual (EmulatorShortcuts::GetCommands().size(), GetListedCommands (state).size() + 1, L"every command but Paste");
        Assert::AreEqual (std::wstring (L"Reset key"), rows.back().text);
        Assert::AreEqual (std::wstring (L"F12"),       rows.back().shortcuts);
    }


    TEST_METHOD (Paste_IsNotListedAndCtrlVIsReserved)
    {
        NullKeyboardLayoutInfo  layout;
        KeyboardPageState       state { layout };



        state.Start         (ShortcutSet());
        state.SetFilterText (L"edit.paste");
        Assert::IsTrue   (state.GetRows().empty());

        state.SetFilterStroke ({ 'V', true });
        Assert::IsTrue   (state.GetRows().empty());
        Assert::AreEqual (std::wstring (L"Ctrl+V is reserved by Windows or by the menus."), state.GetNotice().text);

        state.SetFilterText (L"");
        state.SelectCommand (IDM_MACHINE_PAUSE);
        state.AssignStroke  ({ 'V', true });
        Assert::AreEqual (std::wstring (L"Ctrl+V is reserved by Windows or by the menus."), state.GetNotice().text);
        Assert::IsFalse  (state.HasChangedShortcuts());
    }


    TEST_METHOD (Rows_ListEveryShortcutOfACommand)
    {
        KeyboardPageState  state = MakeState();



        for (const KeyboardPageRow & row : state.GetRows())
        {
            if (row.commandId == IDM_VIEW_ZOOM_OUT)
            {
                Assert::AreEqual (std::wstring (L"Ctrl+-, Ctrl+Num -"), row.shortcuts);
                Assert::AreEqual (std::wstring (L"view.zoomOut"),       row.name);
                Assert::IsFalse  (row.isChanged);
            }
        }
    }


    TEST_METHOD (Search_MatchesTheNameAndTheTextInAnyCase)
    {
        KeyboardPageState  state = MakeState();



        for (const wchar_t * text : { L"reset", L"RESET", L"machine.", L"MACHINE.RES", L"ne.re" })
        {
            state.SetFilterText (text);
            Assert::IsTrue (IsListed (state, IDM_MACHINE_RESET), text);
        }

        state.SetFilterText (L"zoom");
        Assert::IsTrue (GetListedCommands (state) == std::vector<WORD> { IDM_VIEW_ZOOM_IN, IDM_VIEW_ZOOM_OUT });
        Assert::AreEqual ((size_t) 3, state.GetRows().size(), L"one menu title and two commands");
    }


    TEST_METHOD (Search_SelectsAListedCommand)
    {
        KeyboardPageState  state = MakeState();



        state.SetFilterText (L"zoom");
        Assert::AreEqual ((int) IDM_VIEW_ZOOM_IN, (int) state.GetSelectedCommand());

        state.SelectCommand (IDM_VIEW_ZOOM_OUT);
        state.SetFilterText (L"zoom o");
        Assert::AreEqual ((int) IDM_VIEW_ZOOM_OUT, (int) state.GetSelectedCommand());

        state.SetFilterText (L"nothing matches this");
        Assert::AreEqual (0, (int) state.GetSelectedCommand());
        Assert::IsTrue   (state.GetRows().empty());
    }


    TEST_METHOD (SearchByShortcut_ListsTheCommandThatHasIt)
    {
        KeyboardPageState  state = MakeState (IDM_FILE_EXIT);



        state.SetFilterStroke (kCtrlF12);
        Assert::IsTrue   (GetListedCommands (state) == std::vector<WORD> { IDM_MACHINE_RESET });
        Assert::AreEqual ((int) IDM_MACHINE_RESET, (int) state.GetSelectedCommand());
        Assert::AreEqual (std::wstring (L"Ctrl+F12"), state.GetFilterStrokeText());
        Assert::IsFalse  (state.GetNotice().IsShown());

        state.SetFilterStroke (kCtrlF9);
        Assert::IsTrue   (state.GetRows().empty());
        Assert::AreEqual (std::wstring (L"No command has Ctrl+F9."), state.GetNotice().text);

        state.SetFilterText (L"");
        Assert::IsFalse  (state.GetRows().empty());
    }


    TEST_METHOD (Assign_FreeKeys_AsksNothing)
    {
        KeyboardPageState  state = MakeState();



        state.AssignStroke (kCtrlF9);

        Assert::IsFalse (state.GetNotice().IsShown());
        Assert::IsTrue  (state.GetSelectedStrokes() == std::vector<DxuiKeyStroke> { kCtrlF12, kCtrlF9 });
        Assert::IsTrue  (state.CanResetCommand());
        Assert::IsTrue  (state.HasChangedShortcuts());
    }


    TEST_METHOD (Assign_KeysAnotherCommandHas_Asks)
    {
        KeyboardPageState  state = MakeState();



        state.AssignStroke (kPause);

        Assert::AreEqual (std::wstring (L"Pause is the shortcut for Pause."), state.GetNotice().text);
        Assert::AreEqual (std::wstring (L"Move to Reset"),                    state.GetNotice().acceptText);
        Assert::IsFalse  (state.HasChangedShortcuts(), L"nothing is staged before the answer");
    }


    TEST_METHOD (Move_TakesOnlyThoseKeys)
    {
        KeyboardPageState  state = MakeState();



        state.AssignStroke (kCtrlNumAdd);
        Assert::AreEqual (std::wstring (L"The emulated machine will no longer receive Ctrl+Num +. It is also the shortcut for Zoom in."), state.GetNotice().text);
        state.AnswerNotice (true);

        Assert::IsFalse  (state.GetNotice().IsShown());
        Assert::IsTrue   (state.GetShortcuts().FindCommand (kCtrlNumAdd) == (WORD) IDM_MACHINE_RESET);
        Assert::AreEqual ((size_t) 2, state.GetShortcuts().GetStrokes (IDM_VIEW_ZOOM_IN).size());
    }


    TEST_METHOD (Cancel_StagesNothing)
    {
        KeyboardPageState  state = MakeState();



        state.AssignStroke (kPause);
        state.AnswerNotice (false);

        Assert::IsFalse (state.GetNotice().IsShown());
        Assert::IsFalse (state.HasChangedShortcuts());
    }


    TEST_METHOD (Assign_KeysTheMachineHas_Asks)
    {
        KeyboardPageState  state = MakeState();



        state.AssignStroke ({ 'C', true });

        Assert::AreEqual (std::wstring (L"The emulated machine will no longer receive Ctrl+C."), state.GetNotice().text);
        Assert::AreEqual (std::wstring (L"Assign anyway"),                                      state.GetNotice().acceptText);

        state.AnswerNotice (true);
        Assert::IsTrue (state.GetShortcuts().FindCommand ({ 'C', true }) == (WORD) IDM_MACHINE_RESET);
    }


    TEST_METHOD (Assign_WithAlt_Asks)
    {
        KeyboardPageState  state = MakeState();



        state.AssignStroke ({ 'Z', false, true });

        Assert::AreEqual (std::wstring (L"Alt+Z includes Alt, which is also an Apple key. The emulated machine will see the Apple key go down too."), state.GetNotice().text);
        Assert::AreEqual (std::wstring (L"Assign anyway"), state.GetNotice().acceptText);
    }


    TEST_METHOD (Assign_ATypingKey_IsRejected)
    {
        KeyboardPageState  state = MakeState();



        state.AssignStroke ({ 'Z' });

        Assert::AreEqual (std::wstring (L"Z is a key the emulated machine uses for typing. Add Ctrl or Alt."), state.GetNotice().text);
        Assert::IsFalse  (state.GetNotice().IsQuestion());
        Assert::IsFalse  (state.HasChangedShortcuts());
    }


    TEST_METHOD (Assign_AReservedKey_IsRejected)
    {
        KeyboardPageState  state = MakeState();



        state.AssignStroke ({ VK_F10 });
        Assert::AreEqual (std::wstring (L"F10 is reserved by Windows or by the menus."), state.GetNotice().text);

        state.AssignStroke (kCtrlF9, true);
        Assert::IsFalse  (state.GetNotice().IsQuestion());
        Assert::IsFalse  (state.HasChangedShortcuts());
    }


    TEST_METHOD (Assign_TheCommandsKeysAgain_DoesNothing)
    {
        KeyboardPageState  state = MakeState();



        state.AssignStroke (kCtrlF12);

        Assert::IsFalse (state.GetNotice().IsShown());
        Assert::IsFalse (state.HasChangedShortcuts());
    }


    TEST_METHOD (Remove_StagesTheRemoval)
    {
        KeyboardPageState  state = MakeState();



        state.RemoveStroke (kCtrlF12);

        Assert::IsTrue (state.GetSelectedStrokes().empty());
        Assert::IsTrue (state.CanResetCommand());
    }


    TEST_METHOD (ResetCommand_AsksBeforeTakingKeysBack)
    {
        KeyboardPageState  state = MakeState (IDM_MACHINE_PAUSE);



        state.AssignStroke (kCtrlF12);
        state.AnswerNotice (true);
        state.SelectCommand (IDM_MACHINE_RESET);
        state.RequestResetCommand();

        Assert::AreEqual (std::wstring (L"Resetting Reset takes Ctrl+F12 back from Pause."), state.GetNotice().text);
        Assert::AreEqual (std::wstring (L"Reset"), state.GetNotice().acceptText);
        Assert::IsTrue   (state.GetSelectedStrokes().empty(), L"nothing changes before the answer");

        state.AnswerNotice (true);
        Assert::IsTrue   (state.GetSelectedStrokes() == std::vector<DxuiKeyStroke> { kCtrlF12 });
        Assert::IsFalse  (state.HasChangedShortcuts());
    }


    TEST_METHOD (ResetCommand_WithNoConflict_LeavesOtherChanges)
    {
        KeyboardPageState  state = MakeState (IDM_MACHINE_PAUSE);



        state.RemoveStroke  (kPause);
        state.SelectCommand (IDM_MACHINE_RESET);
        state.AssignStroke  (kCtrlF9);
        state.RequestResetCommand();

        Assert::IsFalse (state.GetNotice().IsShown());
        Assert::IsFalse (state.CanResetCommand());
        Assert::IsTrue  (state.GetShortcuts().IsChanged (IDM_MACHINE_PAUSE));
    }


    TEST_METHOD (ResetAll_RestoresEveryDefault)
    {
        KeyboardPageState  state = MakeState (IDM_MACHINE_PAUSE);



        state.AssignStroke (kCtrlF12);
        state.AnswerNotice (true);
        state.ResetAllShortcuts();

        Assert::IsTrue  (state.GetShortcuts() == ShortcutSet());
        Assert::IsFalse (state.HasChangedShortcuts());
    }


    TEST_METHOD (SelectingAnotherCommand_ClearsTheQuestion)
    {
        KeyboardPageState  state = MakeState();



        state.AssignStroke  (kPause);
        state.SelectCommand (IDM_FILE_EXIT);
        state.AnswerNotice  (true);

        Assert::IsFalse (state.HasChangedShortcuts());
    }


    //  A keyboard layout where Right Alt is AltGr.
    class AltGrLayoutInfo : public NullKeyboardLayoutInfo
    {
    public:
        bool  HasAltGr() const override { return true; }
    };


    static MachineKeyFacts MakeMachine (bool hasAppleKeys, bool hasGamePort)
    {
        return { .displayName = L"Apple", .hasAppleKeys = hasAppleKeys, .hasGamePort = hasGamePort };
    }


    TEST_METHOD (AJoystickButtonThatIsAShortcut_HasAWarning)
    {
        KeyboardPageState  state = MakeState();



        state.SetMachine (MakeMachine (true, true));
        Assert::IsTrue (state.GetMachineKeysNotice().empty());

        state.SetJoystickButton (0, VK_PAUSE);
        Assert::IsTrue   (state.GetMachineKeys().GetJoystickButtonVk (0) == VK_PAUSE, L"it is set");
        Assert::AreEqual (std::wstring (L"Pause is also the shortcut for Pause. In joystick mode the shortcut runs and the button does not."), state.GetMachineKeysNotice());

        state.ResetMachineKeys();
        Assert::IsTrue (state.GetMachineKeysNotice().empty());
        Assert::IsTrue (state.GetMachineKeys().IsDefault());
    }


    TEST_METHOD (AKeyThatCanNotBeAJoystickButton_HasTheReason)
    {
        KeyboardPageState  state = MakeState();



        state.SetMachine        (MakeMachine (true, true));
        state.SetJoystickButton (1, VK_APPS);

        Assert::IsTrue   (state.GetMachineKeys().IsDefault());
        Assert::AreEqual (std::wstring (L"Use one key that is not Ctrl, Alt, Shift, an arrow, Tab, Enter, Esc, F10, Menu, or a Windows key."), state.GetMachineKeysNotice());

        state.SetJoystickButton (1, VK_F5);
        Assert::AreEqual (std::wstring (L"F5"), state.GetJoystickButtonText (1));
        Assert::IsTrue   (state.GetMachineKeysNotice().find (L"Use one key") == std::wstring::npos);
    }


    TEST_METHOD (AShortcutOnAStagedJoystickButton_HasAWarning)
    {
        KeyboardPageState  state = MakeState();



        state.SetMachine        (MakeMachine (true, true));
        state.SetJoystickButton (1, VK_F7);
        state.AssignStroke      ({ VK_F7 });

        Assert::IsTrue (state.GetNotice().IsQuestion());
        Assert::IsTrue (state.GetNotice().text.starts_with (L"F7 is also joystick button 1."));
    }


    TEST_METHOD (RightAltThatIsAltGr_HasAWarning)
    {
        const AltGrLayoutInfo   altGr;
        NullKeyboardLayoutInfo  plain;
        const std::wstring      warning = L"On this keyboard layout, Right Alt is AltGr and also types characters.";



        for (const IKeyboardLayoutInfo * layout : std::initializer_list<const IKeyboardLayoutInfo *> { &altGr, &plain })
        {
            KeyboardPageState  state (*layout);
            std::wstring       expected = layout->HasAltGr() ? warning : std::wstring();



            state.Start      (ShortcutSet());
            state.SetMachine (MakeMachine (true, true));
            Assert::AreEqual (expected, state.GetMachineKeysNotice(), L"Closed Apple");

            state.SetAppleKey (AppleKeyId::Open, AppleKeyChoice::RightAlt);
            Assert::AreEqual  (expected, state.GetMachineKeysNotice(), L"Open Apple");

            state.SetAppleKey (AppleKeyId::Open, AppleKeyChoice::Menu);
            Assert::IsTrue    (state.GetMachineKeysNotice().empty(), L"Right Alt isn't an Apple key");

            state.ResetMachineKeys();
            state.SetMachine (MakeMachine (false, true));
            Assert::IsTrue   (state.GetMachineKeysNotice().empty(), L"a machine with no Apple keys");
        }
    }


    TEST_METHOD (AnAppleThreeLayout_SetsBothKeysAndIsReadFromThem)
    {
        KeyboardPageState  state = MakeState();
        MachineKeyFacts    three = { .displayName = L"Apple ///", .hasAppleKeys = true, .hasGamePort = true, .family = AppleKeyFamily::Apple3 };



        state.SetMachine (MakeMachine (true, true));
        Assert::IsFalse  (state.HasAppleKeyLayouts(), L"an Apple //e");

        state.SetMachine (three);
        Assert::IsTrue   (state.HasAppleKeyLayouts());
        Assert::IsTrue   (state.GetAppleKeyLayout() == AppleKeyLayout::SameAsAppleII);

        state.SetAppleKeyLayout (AppleKeyLayout::Apple3Positions);
        Assert::IsTrue (state.GetAppleKey (AppleKeyId::Open)   == AppleKeyChoice::LeftWindows);
        Assert::IsTrue (state.GetAppleKey (AppleKeyId::Closed) == AppleKeyChoice::LeftAlt);
        Assert::IsTrue (state.GetAppleKeyLayout() == AppleKeyLayout::Apple3Positions);
        Assert::IsTrue (state.GetMachineKeys().GetAppleKeys (AppleKeyFamily::AppleII) == AppleKeyPair(), L"the Apple II line has its two keys");

        state.SetAppleKey (AppleKeyId::Open, AppleKeyChoice::Menu);
        Assert::IsFalse   (state.GetAppleKeyLayout().has_value(), L"neither layout has Menu");

        state.SetAppleKeyLayout (AppleKeyLayout::SameAsAppleII);
        Assert::IsTrue (state.GetMachineKeys().IsDefault());
    }


    TEST_METHOD (AMachineSwitch_LeavesTheStagedKeys)
    {
        KeyboardPageState  state = MakeState();



        state.SetMachine        (MakeMachine (true, true));
        state.SetJoystickButton (0, VK_F7);
        state.SetMachine        (MakeMachine (false, true));

        Assert::IsFalse (state.GetMachine().hasAppleKeys);
        Assert::IsTrue  (state.GetMachineKeys().GetJoystickButtonVk (0) == VK_F7);
    }
};
