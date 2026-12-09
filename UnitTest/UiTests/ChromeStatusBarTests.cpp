#include "Pch.h"

#include "resource.h"
#include "Core/UnicodeSymbols.h"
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


    TEST_METHOD (StatusFaces_ShowTheValues)
    {
        EmulatorCommands  commands;

        commands.SetCheckQuery ([] (WORD id) { return id == IDM_MACHINE_SPEED_2X; });
        commands.SetMonitorColorIndex (2);
        commands.SetZoomQuery ([] () { return 150; });

        Assert::AreEqual (std::wstring (L"2 MHz"), commands.Find (EmulatorCommands::kIdSpeed)->GetShortText());
        Assert::AreEqual (std::wstring (L"Monitor"), commands.Find (EmulatorCommands::kIdColor)->GetShortText());
        Assert::AreEqual (std::wstring (L"150%"),  commands.Find (EmulatorCommands::kIdZoom)->GetShortText());
    }


    TEST_METHOD (SpeedFace_ReadsMax_WithTheLoadsIcon)
    {
        EmulatorCommands  commands;
        TurboReason       reason = TurboReason::None;



        commands.SetCheckQuery ([] (WORD id) { return id == IDM_MACHINE_SPEED_1X; });
        commands.SetTurboQuery ([&reason] () { return reason; });

        Assert::AreEqual (std::wstring (L"1 MHz"), commands.Find (EmulatorCommands::kIdSpeed)->GetShortText());
        Assert::IsNull   (commands.Find (EmulatorCommands::kIdSpeed)->glyph);

        reason = TurboReason::Floppy;
        Assert::AreEqual (std::wstring (L"Max"), commands.Find (EmulatorCommands::kIdSpeed)->GetShortText());
        Assert::AreEqual (std::wstring (L"\uE74E"), std::wstring (commands.Find (EmulatorCommands::kIdSpeed)->glyph), L"a floppy icon, not an emoji in the text");

        reason = TurboReason::Tape;
        Assert::AreEqual (std::wstring (L"Max"), commands.Find (EmulatorCommands::kIdSpeed)->GetShortText());
        Assert::AreEqual (std::wstring (L"\uE8D6"), std::wstring (commands.Find (EmulatorCommands::kIdSpeed)->glyph));

        reason = TurboReason::None;
        Assert::AreEqual (std::wstring (L"1 MHz"), commands.Find (EmulatorCommands::kIdSpeed)->GetShortText(), L"the user's speed once the load ends");
        Assert::IsNull   (commands.Find (EmulatorCommands::kIdSpeed)->glyph);
    }


    TEST_METHOD (Pause_FacesTheActionAClickTakes)
    {
        EmulatorCommands  commands;

        commands.SetPaused (true);
        Assert::AreEqual (std::wstring (L"Resume"), commands.Find (IDM_MACHINE_PAUSE)->GetShortText());

        commands.SetPaused (false);
        Assert::AreEqual (std::wstring (L"Pause"), commands.Find (IDM_MACHINE_PAUSE)->GetShortText());
    }


private:

    static constexpr int  kSmallWindowPx = 560;
    static constexpr int  kWideWindowPx  = 1600;

    static int PlanAt (DxuiToolbar & bar, int widthPx)
    {
        DxuiDpiScaler  scaler;

        scaler.SetDpi (DxuiDpiScaler::kBaseDpi);
        bar.PlanForWidth (widthPx, scaler);

        return bar.GetPlannedWidthPx();
    }
};
