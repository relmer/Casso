#include "Pch.h"

#include "Devices/Serial/SerialLinkReports.h"
#include "Machines/Apple2/Common/SuperSerialCard.h"
#include "Shell/Components/ShellSerialCard.h"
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
