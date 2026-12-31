#include "Pch.h"
#include "EmuTests/FixtureRomSource.h"
#include "EmuTests/TestMachine.h"
#include "HResultAssert.h"
#include "Machines/Apple3/Apple3System.h"
#include "Shell/Components/ShellChrome.h"
#include "Shell/Components/ShellInput.h"
#include "Shell/Components/ShellNetworkCard.h"
#include "Shell/Components/ShellSettings.h"
#include "Shell/EmulatorShell.h"
#include "Shell/HeadlessMachineFactory.h"
#include "Shell/MachineBuilder.h"
#include "Shell/ShellDebugger.h"
#include "Machines/Apple2/Common/AppleGamePort.h"
#include "Machines/Apple2/Common/AppleKeyboard.h"
#include "Ui/Chrome/EmulatorCommands.h"
#include "Ui/Chrome/PrinterStatusLed.h"
#include "resource.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





////////////////////////////////////////////////////////////////////////////////
//
//  ShellKeyWiringTests
//
//  ShellKeyRoutingTests covers WHICH decision is correct. These cover whether
//  the handlers use it: that OnKeyDown routes through the classifier, that a
//  chrome-owned key arms the swallow, and that OnChar drops the character. A
//  classifier that is correct and never consulted is the same defect over
//  again, and nothing above this file would catch it.
//
//  EmulatorShell is driven here without Initialize -- no HWND, no D3D device,
//  no WASAPI client, because those members construct empty and the work
//  happens in Initialize. The handlers are private overrides, so the tests
//  reach them the way the host does, through IDxuiHostClient.
//
////////////////////////////////////////////////////////////////////////////////

TEST_CLASS (ShellKeyWiringTests)
{
public:

    //  Records what the guest was handed. The real viewport forwards to the
    //  machine; this one only counts, so delivery is visible without one.
    class StubViewport : public DxuiViewport
    {
    public:
        int     keys     = 0;
        int     chars    = 0;
        WPARAM  lastChar = 0;

        bool  OnKey (const DxuiKeyEvent & ev) override
        {
            if (ev.kind == DxuiKeyEventKind::Char)
            {
                chars++;
                lastChar = ev.vk;
            }
            else
            {
                keys++;
            }

            return true;
        }
    };


    //  Exposes the protected keystroke state, the way TestCpu exposes Cpu's.
    class TestShell : public EmulatorShell
    {
    public:
        bool  IsSwallowArmed() const            { return m_swallowMetaChar; }
        void  ArmSwallow     (bool armed)       { m_swallowMetaChar = armed; }
        void  SetViewport    (DxuiViewport * v) { m_viewport = v; }
    };


    //  A classifier that returns what the test told it to, and records the
    //  call so the test can tell a consulted one from an ignored one.
    struct Recorder
    {
        int                     calls    = 0;
        WPARAM                  lastVk   = 0;
        ShellKeyRouting::State  lastState;
        ShellKeyOwner           verdict  = ShellKeyOwner::Guest;
    };

    static EmulatorShell::KeyOwnerFn  MakeResolver (Recorder & rec)
    {
        return [&rec] (const ShellKeyRouting::State & state, WPARAM vk)
        {
            rec.calls++;
            rec.lastVk    = vk;
            rec.lastState = state;
            return rec.verdict;
        };
    }


    TEST_METHOD (OnKeyDownRoutesThroughTheClassifier_WithTheKeyPressed)
    {
        std::unique_ptr<TestShell>  shell = std::make_unique<TestShell>();
        IDxuiHostClient *           host  = shell.get();
        Recorder                    rec;


        rec.verdict = ShellKeyOwner::Guest;
        shell->SetKeyOwnerFn (MakeResolver (rec));

        (void) host->OnKeyDown ('A', 0);

        Assert::AreEqual (1, rec.calls, L"OnKeyDown must route through the classifier");
        Assert::AreEqual<WPARAM> ('A', rec.lastVk);
    }


    TEST_METHOD (AltF4IsLeftForWindowsToCloseTheWindow)
    {
        constexpr LPARAM            kAltContext = 0x20000000;
        std::unique_ptr<TestShell>  shell       = std::make_unique<TestShell>();
        IDxuiHostClient *           host        = shell.get();
        Recorder                    rec;



        shell->SetKeyOwnerFn (MakeResolver (rec));

        Assert::IsTrue (host->OnKeyDown (VK_F4, kAltContext) == DxuiMessageResult::NotHandled,
                        L"Alt+F4 must reach DefWindowProc so it becomes SC_CLOSE");
        Assert::AreEqual (0, rec.calls, L"Alt+F4 must not be offered to the guest or the chrome");

        // Plain F4 is still an ordinary key.
        Assert::IsTrue (host->OnKeyDown (VK_F4, 0) == DxuiMessageResult::Handled);
    }


    TEST_METHOD (AChromeOwnedKeyArmsTheSwallow_AGuestKeyDoesNot)
    {
        std::unique_ptr<TestShell>  shell = std::make_unique<TestShell>();
        IDxuiHostClient *           host  = shell.get();
        Recorder                    rec;


        shell->SetKeyOwnerFn (MakeResolver (rec));

        // A key the chrome took. Which owner does not matter here -- that the
        // arming follows from the verdict is ShellKeyRoutingTests' business;
        // this is that OnKeyDown does the arming at all.
        rec.verdict = ShellKeyOwner::Toolbar;
        (void) host->OnKeyDown ('A', 0);
        Assert::IsTrue (shell->IsSwallowArmed(), L"a chrome-owned key must drop its character");

        // And a key that was never the chrome's leaves it disarmed, so the
        // guest's own typing is not eaten.
        rec.verdict = ShellKeyOwner::Guest;
        (void) host->OnKeyDown ('A', 0);
        Assert::IsFalse (shell->IsSwallowArmed());
    }


    TEST_METHOD (AnArmedSwallowKeepsTheCharacterFromTheGuest)
    {
        std::unique_ptr<TestShell>  shell    = std::make_unique<TestShell>();
        IDxuiHostClient *           host     = shell.get();
        StubViewport                viewport;
        AppleKeyboard               keyboard;


        shell->SetViewport (&viewport);
        shell->GetMachine().GetRefs().keyboard = &keyboard;

        shell->ArmSwallow (true);
        (void) host->OnChar (L'A', 0);

        Assert::AreEqual (0, viewport.chars, L"the swallowed character must not reach the guest");
        Assert::IsFalse (shell->IsSwallowArmed(), L"and the swallow is one shot");
    }


    TEST_METHOD (AGuestCharacterStillReachesTheGuest)
    {
        std::unique_ptr<TestShell>  shell    = std::make_unique<TestShell>();
        IDxuiHostClient *           host     = shell.get();
        StubViewport                viewport;
        AppleKeyboard               keyboard;


        shell->SetViewport (&viewport);
        shell->GetMachine().GetRefs().keyboard = &keyboard;

        shell->ArmSwallow (false);
        (void) host->OnChar (L'A', 0);

        // The other half of the pair. Without this, a handler that swallowed
        // EVERY character would pass the test above and type nothing at all.
        Assert::AreEqual (1, viewport.chars);
        Assert::AreEqual<WPARAM> (L'A', viewport.lastChar);
    }


    //  Open Apple+Space is a space with Open Apple down. The character of an
    //  Alt+letter that opens a menu goes to neither the guest nor Windows.
    TEST_METHOD (AnAltCharacterReachesTheGuest_UnlessItOpenedAMenu)
    {
        std::unique_ptr<TestShell>  shell    = std::make_unique<TestShell>();
        IDxuiHostClient           * host     = shell.get();
        StubViewport                viewport;
        AppleKeyboard               keyboard;



        DxuiInputState::SetKeyReader ([] (int vk) { return (SHORT) ((vk == VK_MENU || vk == VK_LMENU) ? 0x8000 : 0); });

        shell->SetViewport (&viewport);
        shell->GetMachine().GetRefs().keyboard = &keyboard;

        (void) host->OnKeyDown (VK_SPACE, 0);
        Assert::IsTrue (host->OnSysChar (L' ', 0) == DxuiMessageResult::Handled);
        Assert::AreEqual (1, viewport.chars);
        Assert::AreEqual<WPARAM> (L' ', viewport.lastChar);

        (void) host->OnKeyDown ('F', 0);
        (void) host->OnSysChar (L'f', 0);
        Assert::IsTrue   (shell->GetChrome().GetMainMenu().IsOpen(), L"Alt+F opens the File menu");
        Assert::AreEqual (1, viewport.chars, L"and its f isn't typed");

        DxuiInputState::SetKeyReader (nullptr);
    }


    //  With both Apple keys to the left of the Space bar, the left Windows key
    //  is Open Apple while it is down. In the default layout it does nothing.
    //  The Apple II line's keys aren't an Apple ///'s.
    TEST_METHOD (TheLeftWindowsKeyIsOpenAppleInTheAppleThreeLayout)
    {
        std::unique_ptr<TestShell>  shell    = std::make_unique<TestShell>();
        MachineBuildServices        services;
        MachineBuilder              builder  { shell->GetMachine(), services };
        FixtureRomSource            source;
        std::string                 error;
        DxuiKeyEvent                down;
        DxuiKeyEvent                up;
        MachineKeys                 keys;
        HRESULT                     hr       = HeadlessMachineFactory::Build (shell->GetMachine(), builder, source, "Apple3", TestMachine::Slots::Empty, TestMachine::kSeed, error);



        AssertSucceeded (hr, L"the shell's machine builds");
        DxuiInputState::SetKeyReader ([] (int) { return (SHORT) 0; });

        down.kind = DxuiKeyEventKind::Down;
        down.vk   = VK_LWIN;
        up.kind   = DxuiKeyEventKind::Up;
        up.vk     = VK_LWIN;

        (void) shell->GetInput().HandleViewportKey (down);
        Assert::IsFalse (IsOpenAppleDown (*shell), L"not in the default layout");
        (void) shell->GetInput().HandleViewportKey (up);

        keys.SetAppleKey (AppleKeyFamily::AppleII, AppleKeyId::Open, AppleKeyChoice::LeftWindows);
        shell->GetInput().SetMachineKeys (keys);
        (void) shell->GetInput().HandleViewportKey (down);
        Assert::IsFalse (IsOpenAppleDown (*shell), L"an Apple //e's Open Apple");
        (void) shell->GetInput().HandleViewportKey (up);

        keys.SetAppleKeys (AppleKeyFamily::Apple3, MachineKeys::GetLayoutKeys (AppleKeyLayout::Apple3Positions));
        shell->GetInput().SetMachineKeys (keys);

        (void) shell->GetInput().HandleViewportKey (down);
        Assert::IsTrue  (IsOpenAppleDown (*shell));
        (void) shell->GetInput().HandleViewportKey (up);
        Assert::IsFalse (IsOpenAppleDown (*shell), L"up again");

        (void) shell->GetInput().HandleViewportKey (down);
        shell->GetInput().ReleaseGuestKeys();
        Assert::IsFalse (IsOpenAppleDown (*shell), L"released when the window loses the focus");

        DxuiInputState::SetKeyReader (nullptr);
    }


    //  The keyboard port's bit for a modifier reads 0 while the key is down.
    static bool IsOpenAppleDown (EmulatorShell & shell)
    {
        constexpr Byte  kOpenApple = 0x10;



        return (shell.GetMachine().GetApple3()->GetKeyboard().GetKbPort() & kOpenApple) == 0;
    }


    //  A key set as a joystick button doesn't type in joystick mode, and X
    //  types again once it isn't one. Ctrl with the key is a control character.
    TEST_METHOD (AJoystickButtonsKeyDoesNotType)
    {
        std::unique_ptr<TestShell>  shell      = std::make_unique<TestShell>();
        IDxuiHostClient *           host       = shell.get();
        bool                        isCtrlDown = false;
        StubViewport                viewport;
        AppleKeyboard               keyboard;
        AppleGamePort               gamePort;
        MachineKeys                 keys;



        DxuiInputState::SetKeyReader ([&isCtrlDown] (int vk) { return (SHORT) (vk == VK_CONTROL && isCtrlDown ? 0x8000 : 0); });

        shell->SetViewport (&viewport);
        shell->GetMachine().GetRefs().keyboard = &keyboard;
        shell->GetMachine().GetRefs().gamePort = &gamePort;
        shell->GetInput().SetStandIns (true, InputMappingMode::Off);

        (void) host->OnKeyDown ('X', 0);
        Assert::IsTrue  (shell->IsSwallowArmed(), L"X is button 0");

        Assert::IsTrue (keys.TrySetJoystickButton (0, 'C'));
        shell->GetInput().SetMachineKeys (keys);

        (void) host->OnKeyDown ('X', 0);
        Assert::IsFalse (shell->IsSwallowArmed(), L"X isn't a button now");

        (void) host->OnKeyDown ('C', 0);
        Assert::IsTrue  (shell->IsSwallowArmed(), L"C is button 0");

        isCtrlDown = true;
        (void) host->OnKeyDown ('C', 0);
        Assert::IsFalse (shell->IsSwallowArmed(), L"Ctrl+C is for the guest");
        isCtrlDown = false;

        shell->GetInput().SetStandIns (false, InputMappingMode::Off);
        (void) host->OnKeyDown ('C', 0);
        Assert::IsFalse (shell->IsSwallowArmed(), L"not in joystick mode");

        DxuiInputState::SetKeyReader (nullptr);
    }


    //  The keys a reset and the joystick buttons read.
    TEST_METHOD (TheShellReadsTheChosenMachineKeys)
    {
        std::unique_ptr<TestShell>  shell = std::make_unique<TestShell>();
        ShellInput                & input = shell->GetInput();
        int                         down  = VK_APPS;
        MachineKeys                 keys;



        DxuiInputState::SetKeyReader      ([&down] (int vk) { return (SHORT) (vk == down ? 0x8000 : 0); });
        DxuiInputState::SetAsyncKeyReader ([&down] (int vk) { return (SHORT) (vk == down ? 0x8000 : 0); });

        Assert::IsFalse (input.IsAppleKeyDown (AppleKeyId::Closed));

        keys.SetAppleKey (AppleKeyFamily::AppleII, AppleKeyId::Closed, AppleKeyChoice::Menu);
        Assert::IsTrue   (keys.TrySetJoystickButton (1, VK_F7));
        input.SetMachineKeys (keys);

        Assert::IsTrue  (input.IsAppleKeyDown (AppleKeyId::Closed), L"Menu");
        Assert::IsFalse (input.IsAppleKeyDown (AppleKeyId::Open));

        down = VK_RMENU;
        Assert::IsFalse (input.IsAppleKeyDown (AppleKeyId::Closed), L"Right Alt");

        down = VK_F7;
        Assert::IsTrue  (input.IsJoystickButtonDown (1), L"F7");
        Assert::IsFalse (input.IsJoystickButtonDown (0));

        down = 'Z';
        Assert::IsFalse (input.IsJoystickButtonDown (1), L"Z");

        DxuiInputState::SetKeyReader      (nullptr);
        DxuiInputState::SetAsyncKeyReader (nullptr);
    }


    //  With the guest at the keyboard, the Menu key goes to the guest and F10
    //  moves the keyboard to the menu bar, so neither opens a context menu.
    TEST_METHOD (MenuKeyReachesTheGuest_F10MovesToTheMenuBar)
    {
        std::unique_ptr<TestShell>  shell = std::make_unique<TestShell>();
        IDxuiHostClient *           host  = shell.get();
        StubViewport                viewport;
        AppleKeyboard               keyboard;


        shell->SetViewport (&viewport);
        shell->GetMachine().GetRefs().keyboard = &keyboard;

        (void) host->OnKeyDown (VK_APPS, 0);
        Assert::AreEqual (1, viewport.keys, L"the Menu key is the guest's");

        (void) host->OnKeyDown (VK_F10, 0);
        Assert::AreEqual (1, viewport.keys, L"F10 is not");

        (void) host->OnKeyDown (VK_APPS, 0);
        Assert::AreEqual (1, viewport.keys, L"and with a menu title focused, the Menu key is not either");
    }


    TEST_METHOD (AChromeOwnedKeyDoesNotReachTheGuestAsAKeyEither)
    {
        std::unique_ptr<TestShell>  shell = std::make_unique<TestShell>();
        IDxuiHostClient *           host  = shell.get();
        StubViewport                viewport;
        AppleKeyboard               keyboard;
        Recorder                    rec;


        shell->SetViewport (&viewport);
        shell->GetMachine().GetRefs().keyboard = &keyboard;
        shell->SetKeyOwnerFn (MakeResolver (rec));

        rec.verdict = ShellKeyOwner::Toolbar;
        (void) host->OnKeyDown ('A', 0);

        Assert::AreEqual (0, viewport.keys, L"a chrome-owned keydown bails before the viewport");

        rec.verdict = ShellKeyOwner::Guest;
        (void) host->OnKeyDown ('A', 0);

        Assert::AreEqual (1, viewport.keys, L"and a guest keydown goes through");
    }


    //  F10 starts the ring at the first menu title. Tab stops on a visible
    //  infobar's button, Enter presses it, and the guest has the keyboard once
    //  the infobar is hidden.
    TEST_METHOD (TabFromTheMenuReachesAnInfobarsButtonAndEnterPressesIt)
    {
        constexpr int                kMaxTabs = 40;
        std::unique_ptr<TestShell>   shell    = std::make_unique<TestShell>();
        IDxuiHostClient            * host     = shell.get();
        DxuiInfoBar                & bar      = shell->GetNetworkCard().GetBanner();
        StubViewport                 viewport;
        AppleKeyboard                keyboard;
        int                          presses  = 0;



        DxuiInputState::SetKeyReader ([] (int) { return SHORT (0); });

        shell->SetViewport (&viewport);
        shell->GetMachine().GetRefs().keyboard = &keyboard;

        bar.SetText     (L"A port is blocked.");
        bar.SetActions  ({ L"Allow" });
        bar.SetVisible  (true);
        bar.SetOnAction ([&] (size_t) { presses++; bar.SetVisible (false); });

        (void) host->OnKeyDown (VK_F10, 0);

        for (int i = 0; i < kMaxTabs && bar.GetFocusStop() < 0; i++)
        {
            (void) host->OnKeyDown (VK_TAB, 0);
        }

        Assert::AreEqual (0, bar.GetFocusStop(), L"Tab stops on the button");

        (void) host->OnKeyDown (VK_RETURN, 0);
        Assert::AreEqual (1, presses);
        Assert::AreEqual (0, viewport.keys, L"the guest has had no key");

        (void) host->OnKeyDown ('A', 0);
        Assert::AreEqual (1, viewport.keys, L"the keyboard is the guest's again");

        DxuiInputState::SetKeyReader (nullptr);
    }


    //  Tab from the menu stops on the toolbar's power button. Pressing Ctrl
    //  doesn't move the focus, and the button's command runs only with it down.
    TEST_METHOD (TheFocusedPowerButtonNeedsCtrl)
    {
        constexpr int                kMaxTabs   = 40;
        bool                         isCtrlDown = false;
        int                          commands   = 0;
        PrinterStatusLed             led;
        std::unique_ptr<TestShell>   shell      = std::make_unique<TestShell>();
        IDxuiHostClient            * host       = shell.get();
        StubViewport                 viewport;
        AppleKeyboard                keyboard;
        DxuiToolbar                & toolbar    = shell->GetChrome().GetToolbar();
        EmulatorCommands           & chrome     = shell->GetChrome().GetMainMenu().GetCommands();



        DxuiInputState::SetKeyReader ([&isCtrlDown] (int vk) { return (SHORT) (vk == VK_CONTROL && isCtrlDown ? 0x8000 : 0); });

        shell->SetViewport (&viewport);
        shell->GetMachine().GetRefs().keyboard = &keyboard;

        chrome.BuildToolbar (toolbar, led);
        chrome.SetDispatch  ([&commands] (WORD id) { commands += (id == IDM_MACHINE_POWERCYCLE) ? 1 : 0; });

        (void) host->OnKeyDown (VK_F10, 0);

        for (int i = 0; i < kMaxTabs && toolbar.GetFocusIndex() < 0; i++)
        {
            (void) host->OnKeyDown (VK_TAB, 0);
        }

        Assert::AreEqual ((int) IDM_MACHINE_POWERCYCLE, toolbar.GetEntryCommandId (toolbar.GetFocusIndex()));

        (void) host->OnKeyDown (VK_RETURN, 0);
        (void) host->OnKeyDown (VK_SPACE, 0);
        Assert::AreEqual (0, commands);

        isCtrlDown = true;
        (void) host->OnKeyDown (VK_CONTROL, 0);
        (void) host->OnKeyDown (VK_RETURN, 0);
        Assert::AreEqual (1, commands, L"Ctrl+Enter");

        (void) host->OnKeyDown (VK_SPACE, 0);
        Assert::AreEqual (2, commands, L"Ctrl+Space");
        Assert::AreEqual (0, viewport.keys, L"the guest has had no key");

        DxuiInputState::SetKeyReader (nullptr);
    }
};





////////////////////////////////////////////////////////////////////////////////
//
//  DebuggerAcceleratorTests
//
//  The emulator's accelerators leave alone every key sent to the debugger
//  window or to one of its floating panes, which are owned by it.
//
////////////////////////////////////////////////////////////////////////////////

TEST_CLASS (DebuggerAcceleratorTests)
{
public:

    TEST_METHOD (TheDebuggerAndItsFloatsKeepTheirKeys)
    {
        HWND  emulator = reinterpret_cast<HWND> (0x100);
        HWND  debugger = reinterpret_cast<HWND> (0x200);
        HWND  floating = reinterpret_cast<HWND> (0x300);



        Assert::IsTrue  (ShellDebugger::IsDebuggerMessageRoot (debugger, emulator, debugger), L"the debugger window");
        Assert::IsTrue  (ShellDebugger::IsDebuggerMessageRoot (floating, debugger, debugger), L"a floating pane");
        Assert::IsFalse (ShellDebugger::IsDebuggerMessageRoot (emulator, nullptr,  debugger), L"the emulator window");
        Assert::IsFalse (ShellDebugger::IsDebuggerMessageRoot (emulator, nullptr,  nullptr),  L"no debugger open");
        Assert::IsFalse (ShellDebugger::IsDebuggerMessageRoot (nullptr,  nullptr,  nullptr),  L"no window at all");
    }
};
