#include "Pch.h"

#include "Core/JsonParser.h"
#include "Core/JsonWriter.h"
#include "Core/MachineCards.h"
#include "Core/MachineConfig.h"
#include "Devices/Serial/SerialLinkReports.h"
#include "EmuTests/TestMachine.h"
#include "HResultAssert.h"
#include "resource.h"
#include "Machines/Apple2/Common/SuperSerialCard.h"
#include "Shell/Components/ShellSerialCard.h"
#include "Shell/CpuManager.h"
#include "Shell/EmulatorShell.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





////////////////////////////////////////////////////////////////////////////////
//
//  ShellSerialCardTests
//
//  The serial infobar, which has room for one problem: the card's firmware
//  notice, then the newest problem a serial attachment reported.
//
////////////////////////////////////////////////////////////////////////////////

TEST_CLASS (ShellSerialCardTests)
{
public:

    static constexpr const char *  kPortTitle   = "Slot 2";
    static constexpr const char *  kProblemText = "COM3 is in use by another program.";


    //  A machine with a Super Serial Card whose firmware file is missing.
    static void SetMissingFirmware (EmulatorShell & shell)
    {
        SlotConfig  slot;



        slot.slot           = 2;
        slot.device         = kpszSuperSerialCardDevice;
        slot.firmwareStatus = SlotFirmwareStatus::Missing;

        shell.GetMachine().GetConfig().slots = { slot };
        shell.GetSerialCard().NoteMachineBuilt();
    }


    static void Dismiss (ShellSerialCard & card)
    {
        constexpr RECT  kBand = { 0, 0, 800, 60 };
        RECT            close = {};
        int             x     = 0;
        int             y     = 0;



        card.LayoutBanner (kBand);

        close = card.GetBanner().GetDismissBounds();
        x     = (close.left + close.right) / 2;
        y     = (close.top + close.bottom) / 2;

        card.OfferMouseToBanner (DxuiMouseEventKind::Down, x, y);
        card.OfferMouseToBanner (DxuiMouseEventKind::Up,   x, y);
    }


    static bool IsProblemVisible (ShellSerialCard & card)
    {
        return card.GetBanner().IsVisible() && card.GetBanner().GetText().find (L"COM3") != std::wstring::npos;
    }


    //  A machine's shipped config with other cards, loaded as settings are.
    static void LoadCards (const char * machineId, const std::string & cards, MachineConfig & outConfig)
    {
        JsonValue       root;
        JsonParseError  error;



        AssertSucceeded (JsonParser::Parse (TestMachine::GetShippedJson (machineId), root, error), L"Parse");
        AssertSucceeded (MachineCards::Splice (cards, root), L"Splice");

        TestMachine::LoadConfigJson (machineId, JsonWriter::Write (root), outConfig);
    }


    //  A command as Settings queues it when OK is pressed.
    static void Send (EmulatorShell & shell, WORD id, const std::string & payload)
    {
        EmulatorCommand  command;



        command.id      = id;
        command.payload = payload;

        shell.DispatchCpuCommand (command);
    }


    //  The running machine has the cards in `before`. After `change`, it has
    //  the ones in `settings`, so Settings doesn't display the notice.
    static void AssertMatchesSettings (
        const char                                     * machineId,
        const std::string                              & before,
        const std::string                              & settings,
        const std::function<void (EmulatorShell &)>    & change)
    {
        std::unique_ptr<EmulatorShell>   shell = std::make_unique<EmulatorShell>();
        std::unique_ptr<MachineConfig>   saved = std::make_unique<MachineConfig>();



        LoadCards (machineId, before,   shell->GetMachine().GetConfig());
        LoadCards (machineId, settings, *saved);

        Assert::AreNotEqual (MachineCards::Write (*saved), MachineCards::Write (shell->GetMachine().GetConfig()));

        change (*shell);

        Assert::AreEqual (MachineCards::Write (*saved), MachineCards::Write (shell->GetMachine().GetConfig()));
    }


    TEST_METHOD (ASerialCardChangeWithNoPowerCycleMatchesSettings)
    {
        AssertMatchesSettings ("Apple2eEnhanced",
                               R"({"slots":[{"slot":2,"device":"super-serial-card"}]})",
                               R"({"slots":[{"slot":2,"device":"super-serial-card","ports":["tcp:1977"],"switches":{"sw1":"off off off on on on on","sw2":"on on off on off on off"}}]})",
                               [] (EmulatorShell & shell)
        {
            Send (shell, IDM_SERIAL_CONNECT, "2:tcp:1977");
            Send (shell, IDM_SSC_SWITCHES,   "2|off off off on on on on|on on off on off on off");
        });
    }


    TEST_METHOD (AnEmptiedSerialCardMatchesSettings)
    {
        AssertMatchesSettings ("Apple2eEnhanced",
                               R"({"slots":[{"slot":2,"device":"super-serial-card","ports":[{"device":"serial-file-out","path":"C:\\out.txt"}]}]})",
                               R"({"slots":[{"slot":2,"device":"super-serial-card","ports":[""]}]})",
                               [] (EmulatorShell & shell)
        {
            Send (shell, IDM_SERIAL_CONNECT, "2:");
        });
    }


    TEST_METHOD (APrinterTakenOffItsCardMatchesSettings)
    {
        AssertMatchesSettings ("Apple2eEnhanced",
                               R"({"slots":[{"slot":1,"device":"parallel-printer"}]})",
                               R"({"slots":[{"slot":1,"device":"parallel-printer","ports":[""]}]})",
                               [] (EmulatorShell & shell)
        {
            Send (shell, IDM_PRINTER_PARALLEL, "1:0");
        });
    }


    TEST_METHOD (ABuiltInPortChangeWithNoPowerCycleMatchesSettings)
    {
        AssertMatchesSettings ("Apple2c",
                               R"({"slots":[],"ports":[{"name":"serial1","device":"imagewriter"},{"name":"serial2","device":""}]})",
                               R"({"slots":[],"ports":[{"name":"serial1","device":"imagewriter"},{"name":"serial2","device":"com:COM3"}]})",
                               [] (EmulatorShell & shell)
        {
            Send (shell, IDM_SERIAL_CONNECT, "2:com:COM3");
        });
    }


    TEST_METHOD (AReportPostedDuringTheFirmwareNoticeFollowsIt)
    {
        std::unique_ptr<EmulatorShell>   shell = std::make_unique<EmulatorShell>();
        ShellSerialCard                & card  = shell->GetSerialCard();



        SetMissingFirmware (*shell);
        shell->GetMachine().GetSerialLinkReports().Post (kPortTitle, kProblemText);
        card.Tick();
        card.Tick();

        Assert::IsTrue  (card.GetBanner().IsVisible());
        Assert::IsFalse (IsProblemVisible (card), L"the firmware notice is first");

        Dismiss (card);
        card.Tick();
        Assert::IsTrue (IsProblemVisible (card), L"the COM port's problem is next");

        Dismiss (card);
        card.Tick();
        Assert::IsFalse (card.GetBanner().IsVisible(), L"a dismissed problem stays dismissed");
    }


    TEST_METHOD (AReportReplacedByTheFirmwareNoticeFollowsIt)
    {
        std::unique_ptr<EmulatorShell>   shell = std::make_unique<EmulatorShell>();
        ShellSerialCard                & card  = shell->GetSerialCard();



        shell->GetMachine().GetSerialLinkReports().Post (kPortTitle, kProblemText);
        card.Tick();
        Assert::IsTrue (IsProblemVisible (card));

        SetMissingFirmware (*shell);
        card.Tick();
        Assert::IsFalse (IsProblemVisible (card));

        Dismiss (card);
        card.Tick();
        Assert::IsTrue (IsProblemVisible (card));
    }
};
