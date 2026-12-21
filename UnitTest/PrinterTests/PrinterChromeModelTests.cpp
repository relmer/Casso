#include "Pch.h"

#include "Devices/Printer/PrinterChromeModel.h"
#include "Devices/Printer/PrinterTypes.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





////////////////////////////////////////////////////////////////////////////////
//
//  PrinterChromeModelTests
//
//  The text and enabled states of the printer window's toolbar and status bar:
//  which commands are enabled, each command's tip, the state text and the
//  page readout.
//
////////////////////////////////////////////////////////////////////////////////

TEST_CLASS (PrinterChromeModelTests)
{
public:

    static constexpr PrinterCommandId  kDeliveryCommands[] =
    {
        PrinterCommandId::Print,
        PrinterCommandId::SaveAs,
        PrinterCommandId::Copy,
        PrinterCommandId::Discard
    };

    static constexpr PrinterCommandId  kAllCommands[] =
    {
        PrinterCommandId::Print,
        PrinterCommandId::SaveAs,
        PrinterCommandId::Copy,
        PrinterCommandId::FormFeed,
        PrinterCommandId::Discard
    };


    TEST_METHOD (DeliveryCommands_AreDisabledWithNothingPrinted)
    {
        for (PrinterCommandId id : kDeliveryCommands)
        {
            Assert::IsFalse (PrinterChromeModel::IsCommandEnabled (id, 0, false));
        }
    }


    TEST_METHOD (DeliveryCommands_AreEnabledOnceARowHasPrinted)
    {
        for (PrinterCommandId id : kDeliveryCommands)
        {
            Assert::IsTrue (PrinterChromeModel::IsCommandEnabled (id, 1, false));
        }
    }


    TEST_METHOD (DeliveryCommands_StayEnabledWhilePrinting)
    {
        for (PrinterCommandId id : kDeliveryCommands)
        {
            Assert::IsTrue (PrinterChromeModel::IsCommandEnabled (id, 500, true));
        }
    }


    TEST_METHOD (FormFeed_IsEnabledWhenIdleEvenOnBlankPaper)
    {
        Assert::IsTrue (PrinterChromeModel::IsCommandEnabled (PrinterCommandId::FormFeed, 0, false));
    }


    TEST_METHOD (FormFeed_IsDisabledWhilePrinting)
    {
        Assert::IsFalse (PrinterChromeModel::IsCommandEnabled (PrinterCommandId::FormFeed, 500, true));
    }


    TEST_METHOD (DisabledTips_GiveTheReason)
    {
        Assert::AreEqual (L"Print (nothing has been printed yet)",
                          PrinterChromeModel::GetCommandTip (PrinterCommandId::Print, false));
        Assert::AreEqual (L"Save (nothing has been printed yet)",
                          PrinterChromeModel::GetCommandTip (PrinterCommandId::SaveAs, false));
        Assert::AreEqual (L"Copy to clipboard (nothing has been printed yet)",
                          PrinterChromeModel::GetCommandTip (PrinterCommandId::Copy, false));
        Assert::AreEqual (L"Discard (nothing has been printed yet)",
                          PrinterChromeModel::GetCommandTip (PrinterCommandId::Discard, false));
        Assert::AreEqual (L"Form feed (waiting for the current print to finish)",
                          PrinterChromeModel::GetCommandTip (PrinterCommandId::FormFeed, false));
    }


    TEST_METHOD (EnabledTips_DescribeTheAction)
    {
        for (PrinterCommandId id : kAllCommands)
        {
            std::wstring  enabled  = PrinterChromeModel::GetCommandTip (id, true);
            std::wstring  disabled = PrinterChromeModel::GetCommandTip (id, false);

            Assert::IsFalse (enabled.empty());
            Assert::IsTrue  (enabled != disabled);
        }
    }


    TEST_METHOD (Labels_HaveAnEllipsisOnlyWhereADialogFollows)
    {
        Assert::AreEqual (L"Print\x2026", PrinterChromeModel::GetCommandLabel (PrinterCommandId::Print).c_str());
        Assert::AreEqual (L"Save\x2026",  PrinterChromeModel::GetCommandLabel (PrinterCommandId::SaveAs).c_str());
        Assert::AreEqual (L"Copy",        PrinterChromeModel::GetCommandLabel (PrinterCommandId::Copy).c_str());
        Assert::AreEqual (L"Form feed",   PrinterChromeModel::GetCommandLabel (PrinterCommandId::FormFeed).c_str());
        Assert::AreEqual (L"Discard",     PrinterChromeModel::GetCommandLabel (PrinterCommandId::Discard).c_str());
    }


    TEST_METHOD (StatusText_HasOneStringPerState)
    {
        Assert::AreEqual (L"Idle",           PrinterChromeModel::GetStatusText (PrinterStatus::Idle));
        Assert::AreEqual (L"Receiving",      PrinterChromeModel::GetStatusText (PrinterStatus::Receiving));
        Assert::AreEqual (L"Output pending", PrinterChromeModel::GetStatusText (PrinterStatus::Pending));
        Assert::AreEqual (L"Error",          PrinterChromeModel::GetStatusText (PrinterStatus::Error));
    }


    TEST_METHOD (PageNumber_IsOneOnABlankSheetAndThroughTheFirstPage)
    {
        Assert::AreEqual (1, PrinterChromeModel::GetPageNumber (0));
        Assert::AreEqual (1, PrinterChromeModel::GetPageNumber (1));
        Assert::AreEqual (1, PrinterChromeModel::GetPageNumber (PrinterGrid::kPageRows));
    }


    TEST_METHOD (PageNumber_AdvancesAtTheRowAfterEachPage)
    {
        Assert::AreEqual (2, PrinterChromeModel::GetPageNumber (PrinterGrid::kPageRows + 1));
        Assert::AreEqual (2, PrinterChromeModel::GetPageNumber (2 * PrinterGrid::kPageRows));
        Assert::AreEqual (3, PrinterChromeModel::GetPageNumber (2 * PrinterGrid::kPageRows + 1));
    }


    TEST_METHOD (PageText_ReadsPageAndTheNumber)
    {
        Assert::AreEqual (L"Page 1", PrinterChromeModel::GetPageText (0).c_str());
        Assert::AreEqual (L"Page 2", PrinterChromeModel::GetPageText (PrinterGrid::kPageRows + 1).c_str());
    }


    TEST_METHOD (Hint_IsOneSentenceCaseLine)
    {
        std::wstring  hint = PrinterChromeModel::kpszHint;

        Assert::AreEqual (L"Scroll to review earlier pages. The view returns to a live print when idle.", hint.c_str());
        Assert::IsTrue   (hint.find (L'\x2022') == std::wstring::npos);
    }
};
