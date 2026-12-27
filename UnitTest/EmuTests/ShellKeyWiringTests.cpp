#include "Pch.h"
#include "Shell/Components/ShellChrome.h"
#include "Shell/Components/ShellHistoryOverlays.h"
#include "Shell/Components/ShellNetworkCard.h"
#include "Shell/EmulatorShell.h"
#include "Shell/ShellDebugger.h"
#include "Shell/ShellHistory.h"
#include "Machines/Apple2/Common/AppleKeyboard.h"
#include "Ui/Chrome/EmulatorCommands.h"
#include "Ui/Chrome/PrinterStatusLed.h"
#include "resource.h"
#include "../Dxui/MockDxuiTextRenderer.h"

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
        using EmulatorShell::GetHistoryOverlaysForTest;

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


    //  The next notice's button is focused after the first one's is pressed.
    TEST_METHOD (HoldingEnterPressesOneInfobarButton)
    {
        constexpr LPARAM             kWasDown = 0x40000000;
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
        bar.SetOnAction ([&] (size_t) { presses++; });

        (void) host->OnKeyDown (VK_F10, 0);

        for (int i = 0; i < kMaxTabs && bar.GetFocusStop() < 0; i++)
        {
            (void) host->OnKeyDown (VK_TAB, 0);
        }

        (void) host->OnKeyDown (VK_RETURN, 0);
        (void) host->OnKeyDown (VK_RETURN, kWasDown);
        (void) host->OnKeyDown (VK_SPACE,  kWasDown);
        Assert::AreEqual (1, presses);

        (void) host->OnKeyDown (VK_RETURN, 0);
        Assert::AreEqual (2, presses, L"a new press");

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


    //  The rewind bar is closed until the pointer goes to it or Tab does. It
    //  closes again when Tab or Escape moves the focus away.
    TEST_METHOD (TabOpensTheRewindBarAndEscapeClosesIt)
    {
        constexpr RECT               kScreen  = { 0, 0, 1120, 768 };
        constexpr int                kMaxTabs = 40;
        MockDxuiTextRenderer         text;
        std::unique_ptr<TestShell>   shell    = std::make_unique<TestShell>();
        IDxuiHostClient            * host     = shell.get();
        ShellHistoryOverlays       & overlays = shell->GetHistoryOverlaysForTest();
        RewindBar                  & bar      = overlays.GetRewindBar();
        StubViewport                 viewport;
        AppleKeyboard                keyboard;
        int                          tabs     = 0;



        DxuiInputState::SetKeyReader ([] (int) { return SHORT (0); });

        shell->SetViewport (&viewport);
        shell->GetMachine().GetRefs().keyboard = &keyboard;

        bar.Configure   (shell->GetHistory(), &text);
        overlays.Layout (kScreen);

        (void) host->OnKeyDown (VK_F10, 0);

        for (tabs = 0; tabs < kMaxTabs && !bar.IsOpen(); tabs++)
        {
            (void) host->OnKeyDown (VK_TAB, 0);
        }

        Assert::IsTrue (bar.IsOpen(), L"Tab opens the bar");

        for (tabs = 0; tabs < kMaxTabs && bar.IsOpen(); tabs++)
        {
            (void) host->OnKeyDown (VK_TAB, 0);
        }

        Assert::IsFalse (bar.IsOpen(), L"and closes it on the way to the next control");

        for (tabs = 0; tabs < kMaxTabs && !bar.IsOpen(); tabs++)
        {
            (void) host->OnKeyDown (VK_TAB, 0);
        }

        (void) bar.OfferMouse (DxuiMouseEventKind::Move, 0, 0, false, 0);
        Assert::IsTrue (bar.IsOpen(), L"a move of the pointer somewhere else doesn't close it");

        (void) host->OnKeyDown (VK_ESCAPE, 0);
        Assert::IsFalse  (bar.IsOpen(), L"Escape does");
        Assert::AreEqual (0, viewport.keys, L"the guest has had no key");

        (void) host->OnKeyDown ('A', 0);
        Assert::AreEqual (1, viewport.keys, L"the keyboard is the guest's again");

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
