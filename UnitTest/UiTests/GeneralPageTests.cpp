#include "Pch.h"

#include "Ui/Settings/GeneralPage.h"
#include "../Dxui/MockDxuiPainter.h"
#include "../Dxui/MockDxuiTextRenderer.h"
#include "../Dxui/MockDxuiTheme.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





////////////////////////////////////////////////////////////////////////////////
//
//  GeneralPageTests
//
//  The General page's one option: its label, the callback a toggle reaches,
//  and the content height the sheet scrolls by.
//
////////////////////////////////////////////////////////////////////////////////

TEST_CLASS (GeneralPageTests)
{
public:

    TEST_METHOD (AutoUpdateCheckbox_HasSentenceCaseLabel)
    {
        GeneralPage  page;

        Assert::AreEqual (L"Check for updates automatically", page.GetAutoUpdateCheckbox().GetLabel().c_str());
    }


    TEST_METHOD (AutoUpdateCheckbox_ToggleReachesCallback)
    {
        GeneralPage  page;
        int          calls    = 0;
        bool         received = true;

        page.SetAutoUpdateChecked   (true);
        page.SetOnAutoUpdateToggled ([&] (bool enabled)
        {
            ++calls;
            received = enabled;
        });

        page.GetAutoUpdateCheckbox().SetFocused (true);
        page.GetAutoUpdateCheckbox().OnKey      ((WPARAM) VK_SPACE);

        Assert::AreEqual (1, calls);
        Assert::IsFalse  (received, L"unchecking reports false");
        Assert::IsFalse  (page.GetAutoUpdateCheckbox().IsChecked());
    }


    TEST_METHOD (Layout_MachineStateAndFolderComeFirstAndContentEndsInsideThePad)
    {
        constexpr int  kPadDip = 16;

        GeneralPage    page;
        DxuiDpiScaler  scaler;
        RECT           rect   = { 10, 20, 730, 520 };
        RECT           state  = {};
        RECT           folder = {};
        RECT           update = {};
        RECT           last   = {};

        scaler.SetDpi (96);
        page.Layout   (rect, scaler);
        state  = page.GetAutoStateCheckbox().GetBounds();
        folder = page.GetFolderLink().GetBounds();
        update = page.GetAutoUpdateCheckbox().GetBounds();
        last   = page.GetCheckDownloadsButton().GetBounds();

        Assert::AreEqual ((LONG) (rect.left + kPadDip), state.left);
        Assert::IsTrue   (state.top > rect.top + kPadDip, L"the Machine state heading is above the checkbox");
        Assert::IsTrue   (folder.top > state.bottom,      L"the folder link is below the machine state checkbox");
        Assert::IsTrue   (update.top > folder.bottom,     L"the Updates group is below the folder link");
        Assert::AreEqual ((int) (last.bottom + kPadDip - rect.top), page.GetContentHeightPx());
    }


    TEST_METHOD (SkippedRow_HiddenUntilSetAndAddsARow)
    {
        constexpr int  kRowStepDip = 34;

        GeneralPage    page;
        DxuiDpiScaler  scaler;
        RECT           rect   = { 0, 0, 720, 600 };
        int            before = 0;

        scaler.SetDpi (96);
        page.Layout   (rect, scaler);
        before = page.GetContentHeightPx();

        Assert::IsFalse (page.GetSkippedLabel().IsVisible());
        Assert::IsFalse (page.GetStopSkippingButton().IsVisible());

        // No Layout call here: setting the text lays the page out again.
        page.SetSkippedText (L"Skipped version: 1.31.91");

        Assert::IsTrue   (page.GetSkippedLabel().IsVisible());
        Assert::IsTrue   (page.GetStopSkippingButton().IsVisible());
        Assert::AreEqual (before + kRowStepDip, page.GetContentHeightPx());

        page.SetSkippedText (L"");

        Assert::IsFalse (page.GetSkippedLabel().IsVisible());
    }


    TEST_METHOD (Labels_AreSentenceCase)
    {
        GeneralPage  page;

        Assert::AreEqual (L"Disk drive sounds", page.GetAudioOfferCheckbox().GetLabel().c_str());
        Assert::AreEqual (L"Updated ROMs",      page.GetRomOfferCheckbox().GetLabel().c_str());
        Assert::AreEqual (L"Never checked.",    page.GetLastCheckedLabel().GetText().c_str());
    }


    TEST_METHOD (Buttons_ReachTheirCallbacks)
    {
        GeneralPage  page;
        int          checks  = 0;
        int          unskips = 0;
        int          folders = 0;

        page.SetOnCheckNow     ([&] () { ++checks;  });
        page.SetOnStopSkipping ([&] () { ++unskips; });
        page.SetOnOpenFolder   ([&] () { ++folders; });
        page.SetSkippedText    (L"Skipped version: 1.31.91");

        page.GetCheckNowButton().Click();
        page.GetStopSkippingButton().Click();
        page.GetFolderLink().Click();

        Assert::AreEqual (1, checks);
        Assert::AreEqual (1, unskips);
        Assert::AreEqual (1, folders);
    }

    TEST_METHOD (FolderLink_ShowsThePathGiven)
    {
        GeneralPage  page;

        page.SetFolderPath (L"C:\\Users\\someone\\AppData\\Local\\Casso");

        Assert::AreEqual (L"C:\\Users\\someone\\AppData\\Local\\Casso", page.GetFolderLink().GetAccessibleName().c_str());
    }


    TEST_METHOD (FolderLink_PaintSizesItToTheMeasuredPath)
    {
        constexpr LONG  kPathWidthDip = 200;
        constexpr LONG  kWideDip      = 5000;
        constexpr LONG  kHeightDip    = 16;

        GeneralPage           page;
        DxuiDpiScaler         scaler;
        MockDxuiPainter       painter;
        MockDxuiTextRenderer  text;
        MockDxuiTheme         theme;
        RECT                  rect   = { 0, 0, 720, 600 };
        RECT                  folder = {};

        scaler.SetDpi         (96);
        page.SetFolderPath    (L"short");
        page.Layout           (rect, scaler);
        text.SetCannedMetrics (L"short", SIZE { kPathWidthDip, kHeightDip });
        page.Paint            (painter, text, theme);
        folder = page.GetFolderLink().GetBounds();

        Assert::AreEqual (kPathWidthDip, folder.right - folder.left, L"the link is as wide as its text");

        page.SetFolderPath    (L"long");
        text.SetCannedMetrics (L"long", SIZE { kWideDip, kHeightDip });
        page.Layout           (rect, scaler);
        page.Paint            (painter, text, theme);
        folder = page.GetFolderLink().GetBounds();

        Assert::IsTrue (folder.right <= rect.right, L"a path wider than the page stays inside it");
    }


    TEST_METHOD (OfferCheckboxes_ReachTheirCallbacks)
    {
        GeneralPage  page;
        int          audioCalls = 0;
        bool         romValue   = false;

        page.SetAudioOfferChecked   (true);
        page.SetRomOfferChecked     (false);
        page.SetOnAudioOfferToggled ([&] (bool) { ++audioCalls; });
        page.SetOnRomOfferToggled   ([&] (bool checked) { romValue = checked; });

        page.GetAudioOfferCheckbox().SetFocused (true);
        page.GetAudioOfferCheckbox().OnKey      ((WPARAM) VK_SPACE);
        page.GetRomOfferCheckbox().SetFocused   (true);
        page.GetRomOfferCheckbox().OnKey        ((WPARAM) VK_SPACE);

        Assert::AreEqual (1, audioCalls);
        Assert::IsTrue   (romValue, L"checking the ROM offer reports true");
    }
};
