#include "Pch.h"

#include "Shell/Input/IKeyboardLayoutInfo.h"
#include "Shell/Input/ShortcutSet.h"
#include "resource.h"
#include "Core/UnicodeSymbols.h"
#include "Machines/Apple3/Apple2EmulationLanguage.h"
#include "Ui/Chrome/EmulatorCommands.h"
#include "Ui/Chrome/PrinterStatusLed.h"
#include "Ui/Chrome/VolumeFlyout.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





////////////////////////////////////////////////////////////////////////////////
//
//  ChromeStatusBarTests
//
//  The emulator's toolbar and status bar as EmulatorCommands fills them,
//  planned at the width of a small window: Retro Terminal at 100% zoom, about
//  560 DIP of client at 96 DPI. Both must fit without See more, and the
//  controller cell's description is drawn whole.
//
////////////////////////////////////////////////////////////////////////////////

TEST_CLASS (ChromeStatusBarTests)
{
public:

    TEST_METHOD (Toolbar_FitsASmallWindow)
    {
        EmulatorCommands  commands;
        PrinterStatusLed  led;
        DxuiToolbar       toolbar;
        int               widthPx = 0;

        commands.BuildToolbar (toolbar, led);
        widthPx = PlanAt (toolbar, kSmallWindowPx);

        Assert::IsTrue (widthPx <= kSmallWindowPx, L"the toolbar fits without See more");
    }


    //  The power button is first. Without Ctrl the hint is its tip.
    TEST_METHOD (Toolbar_PowerCyclesOnlyWithCtrl)
    {
        bool                       isCtrlDown = false;
        std::vector<WORD>          dispatched;
        std::vector<std::wstring>  hints;
        EmulatorCommands           commands;
        PrinterStatusLed           led;
        DxuiToolbar                toolbar;
        DxuiDpiScaler              scaler;
        RECT                       rect       = {};



        DxuiInputState::SetKeyReader ([&isCtrlDown] (int vk) { return (SHORT) (vk == VK_CONTROL && isCtrlDown ? 0x8000 : 0); });

        commands.SetDispatch           ([&dispatched] (WORD id) { dispatched.push_back (id); });
        commands.SetHintFn             ([&hints] (const std::wstring & text) { hints.push_back (text); });
        commands.BuildToolbar          (toolbar, led);
        commands.SetMachineDisplayName (L"Apple //e");

        scaler.SetDpi  (DxuiDpiScaler::kBaseDpi);
        toolbar.Layout (RECT { 0, 0, kWideWindowPx, EmulatorCommands::kToolbarBandDp }, scaler);
        Assert::IsTrue (toolbar.TryGetEntryRect (IDM_MACHINE_POWERCYCLE, rect));
        Assert::AreEqual ((int) IDM_MACHINE_POWERCYCLE, toolbar.GetEntryCommandId (0));

        Click (toolbar, rect);
        toolbar.SetFocusIndex (0);
        toolbar.ActivateFocused();

        Assert::IsTrue   (dispatched.empty(), L"a click and Enter do nothing to the machine");
        Assert::AreEqual ((size_t) 2, hints.size());
        Assert::AreEqual (std::wstring (L"Power-cycle the Apple //e (Ctrl+click)"), hints[0]);

        isCtrlDown = true;
        Click (toolbar, rect);
        toolbar.ActivateFocused();

        Assert::IsTrue   (dispatched == std::vector<WORD> { IDM_MACHINE_POWERCYCLE, IDM_MACHINE_POWERCYCLE });
        Assert::AreEqual ((size_t) 2, hints.size());

        isCtrlDown = false;
        commands.Find (IDM_MACHINE_POWERCYCLE)->dispatch();
        Assert::AreEqual ((size_t) 3, dispatched.size(), L"the menu row needs no Ctrl");

        DxuiInputState::SetKeyReader (nullptr);
    }


    TEST_METHOD (Toolbar_OnePixelShort_PauseLabelDroppedFirst)
    {
        EmulatorCommands  commands;
        PrinterStatusLed  led;
        DxuiToolbar       toolbar;
        int               fullPx  = 0;
        int               widthPx = 0;

        commands.BuildToolbar (toolbar, led);
        fullPx  = PlanAt (toolbar, kWideWindowPx);
        widthPx = PlanAt (toolbar, fullPx - 1);

        Assert::IsTrue  (widthPx < fullPx,                            L"a label was dropped");
        Assert::IsFalse (toolbar.IsLabeled (IDM_MACHINE_PAUSE),       L"pause has the lowest priority");
        Assert::IsTrue  (toolbar.IsLabeled (IDM_MACHINE_POWERCYCLE),  L"power has the highest");
    }


    TEST_METHOD (Toolbar_HasARebootButton_ThatPowerCyclesWithoutAWarning)
    {
        EmulatorCommands                    commands;
        PrinterStatusLed                    led;
        DxuiToolbar                         toolbar;
        std::shared_ptr<const DxuiCommand>  reboot;



        commands.BuildToolbar (toolbar, led);
        PlanAt (toolbar, kWideWindowPx);

        reboot = commands.Find (IDM_MACHINE_REBOOT);

        Assert::IsNotNull (reboot.get(),                    L"the toolbar has a reboot command");
        Assert::IsTrue    (toolbar.IsLabeled (IDM_MACHINE_REBOOT));
        Assert::IsTrue    (reboot->tip.find (L"Reboot") == 0, L"the tip is sentence case and starts with the action");
    }


    TEST_METHOD (Toolbar_Wide_EveryActionLabeled)
    {
        EmulatorCommands  commands;
        PrinterStatusLed  led;
        DxuiToolbar       toolbar;

        commands.BuildToolbar (toolbar, led);
        PlanAt (toolbar, kWideWindowPx);

        for (int id : { IDM_MACHINE_POWERCYCLE, IDM_MACHINE_RESET, IDM_MACHINE_PAUSE, IDM_DISK_OPEN_CASSO_EXPLORER, IDM_EDIT_PASTE,
                        IDM_EDIT_COPY_SCREENSHOT, IDM_VIEW_FULLSCREEN, IDM_PRINTER_PREVIEW })
        {
            Assert::IsTrue (toolbar.IsLabeled (id));
        }

        Assert::IsFalse (toolbar.IsLabeled (IDM_VIEW_SETTINGS), L"the gear is never labeled");
    }


    TEST_METHOD (StatusBar_FitsASmallWindow_ControllerWhole)
    {
        EmulatorCommands         commands;
        VolumeFlyout             volume;
        DxuiToolbar              bar;
        InputModeRules::Picker   picker;
        int                      widthPx = 0;

        picker.label = L"Xbox Wireless Controller";
        commands.SetPicker             (picker);
        commands.SetMachineDisplayName (L"Apple //e Enhanced");
        commands.SetThemeNames         ({ L"RetroTerminal" });
        commands.SetThemeIndex         (0);
        commands.BuildStatusBar        (bar, volume);

        widthPx = PlanAt (bar, kSmallWindowPx);

        Assert::IsTrue  (widthPx <= kSmallWindowPx,                   L"the status bar fits without See more");
        Assert::IsTrue  (bar.IsLabeled (EmulatorCommands::kIdPaddle),  L"the controller's description is whole");
        Assert::IsTrue  (bar.IsLabeled (EmulatorCommands::kIdMachine), L"the machine's display name is drawn");
        Assert::IsFalse (bar.IsLabeled (EmulatorCommands::kIdTheme),   L"the theme's label is dropped first");
    }


    TEST_METHOD (StatusBar_Wide_ControllerCenteredAndSettingsAtTheRight)
    {
        EmulatorCommands  commands;
        VolumeFlyout      volume;
        DxuiToolbar       bar;
        DxuiDpiScaler     scaler;
        RECT              speed  = {};
        RECT              paddle = {};
        RECT              mouse  = {};
        RECT              theme  = {};
        RECT              sound  = {};

        scaler.SetDpi (DxuiDpiScaler::kBaseDpi);
        commands.BuildStatusBar (bar, volume);
        bar.Layout (RECT { 0, 0, kWideWindowPx, 32 }, scaler);

        Assert::IsTrue (bar.TryGetEntryRect (EmulatorCommands::kIdSpeed,  speed));
        Assert::IsTrue (bar.TryGetEntryRect (EmulatorCommands::kIdPaddle, paddle));
        Assert::IsTrue (bar.TryGetEntryRect (EmulatorCommands::kIdMouse,  mouse));
        Assert::IsTrue (bar.TryGetEntryRect (EmulatorCommands::kIdTheme,  theme));
        Assert::IsTrue (bar.TryGetEntryRect (EmulatorCommands::kIdVolume, sound));

        Assert::IsTrue (std::abs ((paddle.left + paddle.right) - kWideWindowPx) <= 1, L"the controller is centered");
        Assert::IsTrue (mouse.left > paddle.right + (paddle.left - speed.right) / 2,  L"the mouse is toward the right");
        Assert::IsTrue (theme.right < sound.left && sound.left - theme.right < 40,    L"the theme is next to the volume");
    }


    //  The button is beside the machine it configures, and next in keyboard
    //  order.
    TEST_METHOD (StatusBar_MachineConfigurationButton_IsNextToTheMachine)
    {
        std::vector<WORD>  dispatched;
        EmulatorCommands   commands;
        VolumeFlyout       volume;
        DxuiToolbar        bar;
        DxuiDpiScaler      scaler;
        RECT               machine    = {};
        RECT               configure  = {};
        RECT               speed      = {};
        RECT               anchor     = {};
        const wchar_t    * tip        = nullptr;



        scaler.SetDpi (DxuiDpiScaler::kBaseDpi);
        commands.SetDispatch ([&dispatched] (WORD id) { dispatched.push_back (id); });
        commands.SetShortcutText (ShortcutSet(), NullKeyboardLayoutInfo());
        commands.BuildStatusBar (bar, volume);
        bar.Layout (RECT { 0, 0, kWideWindowPx, 32 }, scaler);

        Assert::AreEqual ((int) EmulatorCommands::kIdMachine,    bar.GetEntryCommandId (0));
        Assert::AreEqual ((int) IDM_MACHINE_CONFIGURATION, bar.GetEntryCommandId (1));

        Assert::IsTrue  (bar.TryGetEntryRect (EmulatorCommands::kIdMachine,    machine));
        Assert::IsTrue  (bar.TryGetEntryRect (IDM_MACHINE_CONFIGURATION, configure));
        Assert::IsTrue  (bar.TryGetEntryRect (EmulatorCommands::kIdSpeed,      speed));
        Assert::IsTrue  (configure.left >= machine.right && configure.right <= speed.left);
        Assert::IsFalse (bar.IsLabeled (IDM_MACHINE_CONFIGURATION), L"the button is an icon at every width");

        tip = bar.GetTooltipAt ((configure.left + configure.right) / 2, (configure.top + configure.bottom) / 2, anchor);
        Assert::IsNotNull (tip);
        Assert::AreEqual  (std::wstring (L"Machine configuration (Ctrl+Shift+,)"), std::wstring (tip));

        Click (bar, configure);
        bar.SetFocusIndex (1);
        bar.ActivateFocused();
        Assert::IsTrue (dispatched == std::vector<WORD> { IDM_MACHINE_CONFIGURATION, IDM_MACHINE_CONFIGURATION });
    }


    TEST_METHOD (StatusFaces_ShowTheValues)
    {
        EmulatorCommands  commands;

        commands.SetCheckQuery ([] (WORD id) { return id == IDM_MACHINE_SPEED_2X; });
        commands.SetMonitorColorIndex (2);
        commands.SetZoomQuery ([] () { return 150; });

        Assert::AreEqual (std::wstring (L"2 MHz"), commands.Find (EmulatorCommands::kIdSpeed)->GetShortText());
        Assert::AreEqual (std::wstring (L"Amber"), commands.Find (EmulatorCommands::kIdColor)->GetShortText());
        Assert::AreEqual (std::wstring (L"150%"),  commands.Find (EmulatorCommands::kIdZoom)->GetShortText());
    }


    //  The speeds are multiples of the machine's CPU clock, read when drawn,
    //  so a machine switch changes them.
    TEST_METHOD (SpeedRows_FollowTheCpuClock)
    {
        struct ClockCase
        {
            uint32_t         clockHz;
            const wchar_t  * normal;
            const wchar_t  * twice;
        };

        constexpr ClockCase  kCases[] =
        {
            { 1'020'484, L"1 MHz", L"2 MHz" },
            { 4'000'000, L"4 MHz", L"8 MHz" },
            { 2'040'968, L"2 MHz", L"4 MHz" },
        };

        EmulatorCommands  commands;
        WORD              checked = IDM_MACHINE_SPEED_1X;
        uint32_t          clockHz = 0;



        commands.SetCheckQuery    ([&checked] (WORD id) { return id == checked; });
        commands.SetCpuClockQuery ([&clockHz] () { return clockHz; });

        std::vector<DxuiPopupMenuItem>  rows = commands.GetSpeedItems();

        Assert::AreEqual ((size_t) 3, rows.size());

        for (const ClockCase & clock : kCases)
        {
            clockHz = clock.clockHz;

            Assert::AreEqual (std::wstring (clock.normal), rows[0].command->GetLabelText());
            Assert::AreEqual (std::wstring (clock.twice),  rows[1].command->GetLabelText());
            Assert::AreEqual (std::wstring (L"Max"),       rows[2].command->GetLabelText());

            checked = IDM_MACHINE_SPEED_1X;
            Assert::AreEqual (std::wstring (clock.normal), commands.Find (EmulatorCommands::kIdSpeed)->GetShortText());
            checked = IDM_MACHINE_SPEED_2X;
            Assert::AreEqual (std::wstring (clock.twice),  commands.Find (EmulatorCommands::kIdSpeed)->GetShortText());
        }
    }


    TEST_METHOD (SpeedFace_ShowsAFastLoadBesideTheSelectedSpeed)
    {
        EmulatorCommands  commands;
        TurboReason       reason  = TurboReason::None;
        WORD              checked = IDM_MACHINE_SPEED_1X;



        commands.SetCheckQuery ([&checked] (WORD id) { return id == checked; });
        commands.SetTurboQuery ([&reason] () { return reason; });

        std::shared_ptr<const DxuiCommand>  cell = commands.Find (EmulatorCommands::kIdSpeed);

        Assert::AreEqual (std::wstring (L"1 MHz"), cell->GetShortText());

        reason = TurboReason::Floppy;
        Assert::AreEqual (std::wstring (L"1 MHz (\uE74E Max)"), cell->GetShortText());

        reason = TurboReason::Tape;
        Assert::AreEqual (std::wstring (L"1 MHz (\uE8D6 Max)"), cell->GetShortText());

        reason = TurboReason::Install;
        Assert::AreEqual (std::wstring (L"1 MHz (Max)"), cell->GetShortText());

        checked = IDM_MACHINE_SPEED_MAX;
        Assert::AreEqual (std::wstring (L"Max"), cell->GetShortText());

        checked = IDM_MACHINE_SPEED_1X;
        reason  = TurboReason::None;
        Assert::AreEqual (std::wstring (L"1 MHz"), cell->GetShortText(), L"the user's speed once the load ends");
    }


    TEST_METHOD (SpeedFace_ShowsASlowdownAndItsReason)
    {
        EmulatorCommands  commands;
        SlowdownReason    reason  = SlowdownReason::Disk;
        WORD              checked = IDM_MACHINE_SPEED_1X;



        commands.SetCheckQuery        ([&checked] (WORD id) { return id == checked; });
        commands.SetCpuClockQuery     ([] () { return 4'000'000u; });
        commands.SetMachineClockQuery ([] () { return 1'020'484u; });
        commands.SetSlowdownQuery     ([&reason] () { return reason; });

        std::shared_ptr<const DxuiCommand>  cell = commands.Find (EmulatorCommands::kIdSpeed);

        Assert::AreEqual (std::wstring (L"4 MHz (\uE74E 1 MHz)"), cell->GetShortText());
        Assert::AreEqual (std::wstring (L"Slowed for disk access"), cell->tip);

        checked = IDM_MACHINE_SPEED_2X;
        Assert::AreEqual (std::wstring (L"8 MHz (\uE74E 2 MHz)"), cell->GetShortText());

        reason = SlowdownReason::SerialPort1;
        Assert::AreEqual (std::wstring (L"8 MHz (\uE749 2 MHz)"), cell->GetShortText());

        reason = SlowdownReason::SerialPort2;
        Assert::AreEqual (std::wstring (L"8 MHz (\uE717 2 MHz)"), cell->GetShortText());

        reason = SlowdownReason::Slot;
        Assert::AreEqual (std::wstring (L"8 MHz (\uF8F0 2 MHz)"), cell->GetShortText());

        reason = SlowdownReason::Off;
        Assert::AreEqual (std::wstring (L"8 MHz (2 MHz)"), cell->GetShortText());

        checked = IDM_MACHINE_SPEED_MAX;
        Assert::AreEqual (std::wstring (L"Max"), cell->GetShortText());

        checked = IDM_MACHINE_SPEED_1X;
        reason  = SlowdownReason::None;
        Assert::AreEqual (std::wstring (L"4 MHz"), cell->GetShortText());
        Assert::AreEqual (std::wstring (L"Speed"), cell->tip);
    }


    //  The Apple ///'s 1 MHz mode runs the CPU at half the machine's clock.
    TEST_METHOD (SpeedFace_ShowsTheApple3sSlowClock)
    {
        EmulatorCommands  commands;
        SlowdownReason    reason  = SlowdownReason::SlowClock;
        WORD              checked = IDM_MACHINE_SPEED_1X;



        commands.SetCheckQuery        ([&checked] (WORD id) { return id == checked; });
        commands.SetCpuClockQuery     ([] () { return 2'040'968u; });
        commands.SetMachineClockQuery ([] () { return 2'040'968u; });
        commands.SetSlowdownQuery     ([&reason] () { return reason; });

        std::shared_ptr<const DxuiCommand>  cell = commands.Find (EmulatorCommands::kIdSpeed);

        Assert::AreEqual (std::wstring (L"2 MHz (1 MHz software requested)"), cell->GetShortText());
        Assert::AreEqual (std::wstring (L"Speed"), cell->tip);

        checked = IDM_MACHINE_SPEED_2X;
        Assert::AreEqual (std::wstring (L"4 MHz (2 MHz software requested)"), cell->GetShortText());
        Assert::AreEqual (std::wstring (L"4 MHz (2 MHz SW REQ)"), cell->compactLabelText(), L"on a narrow bar");

        checked = IDM_MACHINE_SPEED_MAX;
        Assert::AreEqual (std::wstring (L"Max"), cell->GetShortText());
        Assert::AreEqual (std::wstring (L"Max"), cell->compactLabelText());

        checked = IDM_MACHINE_SPEED_1X;
        reason  = SlowdownReason::None;
        Assert::AreEqual (std::wstring (L"2 MHz"), cell->GetShortText());
        Assert::AreEqual (std::wstring (L"Speed"), cell->tip);
    }


    TEST_METHOD (SpeedFace_AcceleratorOff_UsesTheMachineClock)
    {
        EmulatorCommands  commands;
        SlowdownReason    reason = SlowdownReason::Off;



        commands.SetCheckQuery         ([] (WORD id) { return id == IDM_MACHINE_SPEED_2X; });
        commands.SetCpuClockQuery      ([] () { return 4'000'000u; });
        commands.SetMachineClockQuery  ([] () { return 1'020'484u; });
        commands.SetSlowdownQuery      ([&reason] () { return reason; });
        commands.SetAcceleratorOffQuery ([] () { return true; });

        std::shared_ptr<const DxuiCommand>  cell = commands.Find (EmulatorCommands::kIdSpeed);

        Assert::AreEqual (std::wstring (L"2 MHz"), cell->GetShortText());
        Assert::AreEqual (std::wstring (L"Speed"), cell->tip);
        Assert::AreEqual (std::wstring (L"1 MHz"), commands.GetSpeedItems()[0].command->GetLabelText());

        reason = SlowdownReason::None;
        Assert::AreEqual (std::wstring (L"2 MHz (8 MHz)"), cell->GetShortText());
        Assert::AreEqual (std::wstring (L"Accelerator turned on by software"), cell->tip);
    }


    //  The mode the machine is in, which can differ from the setting: a boot
    //  of the emulation disk turns the mode on with the setting off, and a
    //  machine whose emulation disk is missing starts without it.
    TEST_METHOD (EmulationFace_ShowsTheModeTheMachineIsIn)
    {
        EmulatorCommands         commands;
        Apple2EmulationLanguage  language = Apple2EmulationLanguage::None;
        bool                     isApple2 = false;
        std::wstring             key;



        commands.SetApple2EmulationQuery ([&language] () { return std::optional<Apple2EmulationLanguage> (language); });
        commands.SetApple2ModeQuery      ([&isApple2] () { return isApple2; });

        std::shared_ptr<const DxuiCommand>  cell = commands.Find (EmulatorCommands::kIdEmulation);

        key = commands.GetStatusFaceKey();
        Assert::AreEqual (std::wstring (L"Emulation: Off"), cell->GetShortText());

        isApple2 = true;
        Assert::AreEqual    (std::wstring (L"Emulation: Apple II"), cell->GetShortText());
        Assert::AreNotEqual (key, commands.GetStatusFaceKey(), L"the bar is laid out again for the new width");

        language = Apple2EmulationLanguage::Applesoft;
        Assert::AreEqual (std::wstring (L"Emulation: Applesoft BASIC"), cell->GetShortText());

        language = Apple2EmulationLanguage::IntegerBasic;
        Assert::AreEqual (std::wstring (L"Emulation: Integer BASIC"), cell->GetShortText());

        isApple2 = false;
        Assert::AreEqual (std::wstring (L"Emulation: Off"), cell->GetShortText());
    }


    //  The row for the running state is checked and does nothing. When the
    //  mode differs from the setting no row is checked, so every pick works.
    TEST_METHOD (EmulationRows_ReportAPickThatChangesTheMachine)
    {
        EmulatorCommands                      commands;
        Apple2EmulationLanguage               language = Apple2EmulationLanguage::None;
        bool                                  isApple2 = false;
        std::vector<Apple2EmulationLanguage>  picked;



        commands.SetApple2EmulationQuery    ([&language] () { return std::optional<Apple2EmulationLanguage> (language); });
        commands.SetApple2ModeQuery         ([&isApple2] () { return isApple2; });
        commands.SetApple2EmulationPickedFn ([&picked] (Apple2EmulationLanguage choice) { picked.push_back (choice); });

        std::vector<DxuiPopupMenuItem>  rows = commands.GetEmulationItems();

        Assert::AreEqual ((size_t) 3, rows.size());
        Assert::AreEqual (std::wstring (L"Off"),             rows[0].command->GetLabelText());
        Assert::AreEqual (std::wstring (L"Applesoft BASIC"), rows[1].command->GetLabelText());
        Assert::AreEqual (std::wstring (L"Integer BASIC"),   rows[2].command->GetLabelText());

        Assert::IsTrue  (rows[0].command->isChecked());
        Assert::IsFalse (rows[1].command->isChecked());

        rows[0].command->dispatch();
        Assert::IsTrue (picked.empty(), L"the checked row does nothing");

        rows[1].command->dispatch();
        Assert::IsTrue (picked == std::vector<Apple2EmulationLanguage> { Apple2EmulationLanguage::Applesoft });

        language = Apple2EmulationLanguage::Applesoft;
        isApple2 = true;
        Assert::IsFalse (rows[0].command->isChecked());
        Assert::IsTrue  (rows[1].command->isChecked());

        language = Apple2EmulationLanguage::None;
        Assert::IsFalse (rows[0].command->isChecked(), L"the emulation disk was booted with the setting off");

        rows[0].command->dispatch();
        Assert::AreEqual ((size_t) 2, picked.size(), L"Off restarts the machine as an Apple ///");
    }


    //  The cell is right after the speed on an Apple ///, and on no other
    //  machine. The machine can change with the bar already built.
    TEST_METHOD (StatusBar_HasTheEmulationCellOnAnApple3Only)
    {
        EmulatorCommands                        commands;
        VolumeFlyout                            volume;
        DxuiToolbar                             bar;
        std::optional<Apple2EmulationLanguage>  language;
        DxuiDpiScaler                           scaler;
        RECT                                    speed     = {};
        RECT                                    emulation = {};
        RECT                                    paddle    = {};
        std::wstring                            key;



        scaler.SetDpi (DxuiDpiScaler::kBaseDpi);
        commands.SetApple2EmulationQuery ([&language] () { return language; });
        commands.BuildStatusBar (bar, volume);
        bar.Layout (RECT { 0, 0, kWideWindowPx, 32 }, scaler);

        key = commands.GetStatusFaceKey();
        Assert::IsTrue  (bar.TryGetEntryRect (EmulatorCommands::kIdEmulation, emulation));
        Assert::IsTrue  (IsRectEmpty (&emulation) != FALSE);
        Assert::IsFalse (bar.IsInSeeMore (EmulatorCommands::kIdEmulation), L"absent, not in See more");

        language = Apple2EmulationLanguage::None;
        Assert::AreNotEqual (key, commands.GetStatusFaceKey(), L"a machine switch lays the bar out again");
        bar.Layout (RECT { 0, 0, kWideWindowPx, 32 }, scaler);

        Assert::IsTrue (bar.TryGetEntryRect (EmulatorCommands::kIdSpeed,     speed));
        Assert::IsTrue (bar.TryGetEntryRect (EmulatorCommands::kIdEmulation, emulation));
        Assert::IsTrue (bar.TryGetEntryRect (EmulatorCommands::kIdPaddle,    paddle));
        Assert::IsTrue (emulation.right > emulation.left);
        Assert::IsTrue (emulation.left >= speed.right && emulation.right <= paddle.left);
    }


    TEST_METHOD (Pause_FacesTheActionAClickTakes)
    {
        EmulatorCommands  commands;

        commands.SetPaused (true);
        Assert::AreEqual (std::wstring (L"Resume"), commands.Find (IDM_MACHINE_PAUSE)->GetShortText());

        commands.SetPaused (false);
        Assert::AreEqual (std::wstring (L"Pause"), commands.Find (IDM_MACHINE_PAUSE)->GetShortText());
    }


    TEST_METHOD (VolumeFlyout_WheelStepsTheLevelUnlessMuted)
    {
        VolumeFlyout    volume;
        DxuiMouseEvent  ev    = {};
        float           heard = -1.0f;

        volume.SetSink   ([&heard] (float level, bool) { heard = level; });
        volume.SetVolume (0.5f, false);

        ev.kind       = DxuiMouseEventKind::Wheel;
        ev.wheelDelta = -2.0f;

        Assert::IsTrue   (volume.OnMouse (ev));
        Assert::AreEqual (0.4f, volume.GetVolume(), 0.001f);
        Assert::AreEqual (0.4f, heard, 0.001f);

        volume.ToggleMute();

        Assert::IsFalse  (volume.OnMouse (ev));
        Assert::AreEqual (0.4f, volume.GetVolume(), 0.001f);
    }


private:

    static constexpr int  kSmallWindowPx = 560;
    static constexpr int  kWideWindowPx  = 1600;

    static void Click (DxuiToolbar & bar, const RECT & rect)
    {
        int  x = (rect.left + rect.right) / 2;
        int  y = (rect.top + rect.bottom) / 2;



        bar.OnToolbarMouseMove   (x, y);
        bar.OnToolbarLButtonDown (x, y);
        bar.OnToolbarLButtonUp   (x, y);
    }


    static int PlanAt (DxuiToolbar & bar, int widthPx)
    {
        DxuiDpiScaler  scaler;

        scaler.SetDpi (DxuiDpiScaler::kBaseDpi);
        bar.PlanForWidth (widthPx, scaler);

        return bar.GetPlannedWidthPx();
    }
};
