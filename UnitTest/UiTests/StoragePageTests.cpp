#include "Pch.h"

#include "Ui/Settings/DiskPage.h"
#include "../Dxui/MockDxuiTextRenderer.h"
#include "Ui/Settings/SettingsPanelState.h"
#include "Core/JsonParser.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





////////////////////////////////////////////////////////////////////////////////
//
//  StoragePageTests
//
//  The Storage page's two sections: disk drives first, then a rule running
//  margin to margin, then cassette tape.
//
////////////////////////////////////////////////////////////////////////////////

TEST_CLASS (StoragePageTests)
{
public:

    static constexpr UINT  kDpi    = 96;
    static constexpr int   kTop    = 10;
    static constexpr int   kBottom = 900;


    template <typename T>
    static const T * FindChild (const DiskPage & page, const wchar_t * pszText = nullptr)
    {
        for (size_t i = 0; i < page.GetChildCount(); ++i)
        {
            const T  * child = dynamic_cast<const T *> (page.GetChild (i));

            if (child == nullptr)
            {
                continue;
            }

            if constexpr (std::is_same_v<T, DxuiLabel>)
            {
                if (child->GetText() != pszText)
                {
                    continue;
                }
            }

            return child;
        }

        return nullptr;
    }


    template <typename T>
    static const T * FindOnRow (const DiskPage & page, const RECT & row)
    {
        for (size_t i = 0; i < page.GetChildCount(); ++i)
        {
            const T  * child   = dynamic_cast<const T *> (page.GetChild (i));
            int        centerY = 0;

            if (child == nullptr)
            {
                continue;
            }

            centerY = (child->GetBounds().top + child->GetBounds().bottom) / 2;

            if (centerY >= row.top && centerY < row.bottom)
            {
                return child;
            }
        }

        return nullptr;
    }


    // The tip's glyph starts just past the end of its label's text, on the
    // label's line, and ends before the controls start.
    static void AssertTipFollowsItsText (const DiskPage & page, const wchar_t * pszLabel, int textWidthPx)
    {
        constexpr int        kGlyphPx    = 14;
        constexpr int        kNearPx     = 8;
        constexpr int        kLinePx     = 3;
        const DxuiLabel    * label       = FindChild<DxuiLabel> (page, pszLabel);
        const DxuiInfoTip  * tip         = nullptr;
        RECT                 row         = {};
        RECT                 tipBounds   = {};
        int                  textEnd     = 0;
        int                  glyphLeft   = 0;
        int                  controlsX   = page.GetFastTapeToggle().GetRect().left;



        Assert::IsNotNull (label);

        row       = label->GetRect();
        tip       = FindOnRow<DxuiInfoTip> (page, row);
        Assert::IsNotNull (tip);

        tipBounds = tip->GetBounds();
        textEnd   = row.left + textWidthPx;
        glyphLeft = (tipBounds.left + tipBounds.right) / 2 - kGlyphPx / 2;

        Assert::IsTrue (glyphLeft >= textEnd,                      L"the tip follows the label's text");
        Assert::IsTrue (glyphLeft - textEnd <= kNearPx,            L"right after it, not at the column's edge");
        Assert::IsTrue (glyphLeft + kGlyphPx <= controlsX,         L"and ends before the controls start");
        Assert::IsTrue (std::abs ((tipBounds.top + tipBounds.bottom) / 2 - (row.top + row.bottom) / 2) <= kLinePx,
                        L"on the label's line");
    }

    static void LayOut (DiskPage & page, int left, int right)
    {
        DxuiDpiScaler  scaler;



        scaler.SetDpi (kDpi);
        page.Layout (RECT { left, kTop, right, kBottom }, scaler);
    }


    TEST_METHOD (RuleRunsMarginToMarginAndFollowsAResize)
    {
        constexpr int                kLeft     = 20;
        constexpr int                kNarrow   = 500;
        constexpr int                kWide     = 900;
        std::unique_ptr<DiskPage>    pageOwner = std::make_unique<DiskPage> (L"Storage");   // heap: the page overflows the frame (C6262)
        DiskPage                   & page      = *pageOwner;
        const DxuiDivider          * rule      = nullptr;
        int                          margin    = 0;



        LayOut (page, kLeft, kNarrow);
        rule = FindChild<DxuiDivider> (page);
        Assert::IsNotNull (rule);

        margin = rule->GetBounds().left - kLeft;
        Assert::IsTrue   (margin > 0, L"the rule starts at the page margin, not the edge");
        Assert::AreEqual (kNarrow - margin, (int) rule->GetBounds().right, L"and ends at the opposite margin");

        LayOut (page, kLeft, kWide);
        Assert::AreEqual (kLeft + margin, (int) rule->GetBounds().left);
        Assert::AreEqual (kWide - margin, (int) rule->GetBounds().right, L"a wider page carries the rule to its new margin");
    }


    TEST_METHOD (DisksComeFirstThenTheRuleThenTape)
    {
        std::unique_ptr<DiskPage>    pageOwner = std::make_unique<DiskPage> (L"Storage");   // heap: the page overflows the frame (C6262)
        DiskPage                   & page      = *pageOwner;
        const DxuiLabel            * disks     = nullptr;
        const DxuiLabel            * writeMode = nullptr;
        const DxuiLabel            * defaults  = nullptr;
        const DxuiDivider          * rule      = nullptr;
        const DxuiLabel            * tape      = nullptr;
        const DxuiLabel            * fastTape  = nullptr;



        LayOut (page, 0, 600);
        disks    = FindChild<DxuiLabel> (page, L"Disk drives");
        writeMode = FindChild<DxuiLabel> (page, L"Write mode:");
        defaults = FindChild<DxuiLabel> (page, L"Drive 2 pan:");
        rule     = FindChild<DxuiDivider> (page);
        tape     = FindChild<DxuiLabel> (page, L"Cassette tape");
        fastTape = FindChild<DxuiLabel> (page, L"Fast tape loading:");

        Assert::IsNotNull (disks);
        Assert::IsNotNull (writeMode);
        Assert::IsNotNull (defaults);
        Assert::IsNotNull (rule);
        Assert::IsNotNull (tape);
        Assert::IsNotNull (fastTape);

        Assert::IsTrue (disks->GetRect().bottom    <= writeMode->GetRect().top);
        Assert::IsTrue (defaults->GetRect().bottom <= rule->GetBounds().top, L"every disk row sits above the rule");
        Assert::IsTrue (rule->GetBounds().bottom   <= tape->GetRect().top);
        Assert::IsTrue (tape->GetRect().bottom     <= fastTape->GetRect().top);
    }


    TEST_METHOD (ControlsClearTheWidestLabelAndTipsFollowTheirText)
    {
        constexpr int                kWidestPx  = 220;
        constexpr int                kWavTextPx = 130;
        constexpr int                kLinePx    = 16;
        std::unique_ptr<DiskPage>    pageOwner  = std::make_unique<DiskPage> (L"Storage");   // heap: the page overflows the frame (C6262)
        DiskPage                   & page       = *pageOwner;
        MockDxuiTextRenderer         text;
        const DxuiLabel            * idleStop   = nullptr;



        text.SetCannedMetrics (L"Stop when loading ends:", SIZE { kWidestPx,  kLinePx });
        text.SetCannedMetrics (L"New tape WAV format:",    SIZE { kWavTextPx, kLinePx });
        page.SetTextRenderer  (&text);

        LayOut (page, 0, 800);
        idleStop = FindChild<DxuiLabel> (page, L"Stop when loading ends:");

        Assert::IsNotNull (idleStop);
        Assert::IsTrue    (idleStop->GetRect().left + kWidestPx < page.GetFastTapeToggle().GetRect().left,
                           L"every control starts past the widest label, so none wraps");

        AssertTipFollowsItsText (page, L"New tape WAV format:", kWavTextPx);
    }


    TEST_METHOD (RestoreDefaultsResetsTheWholePageTapeIncluded)
    {
        std::unique_ptr<DiskPage>    pageOwner = std::make_unique<DiskPage> (L"Storage");   // heap: the page overflows the frame (C6262)
        DiskPage                   & page      = *pageOwner;
        SettingsPanelState           state;
        const SettingsUiPrefs        defaults;



        page.SetState (&state);
        state.SetFastTapeLoading  (!defaults.fastTapeLoading);
        state.SetTapeVolume       (0.25f);
        state.SetTapeAutoStop     (!defaults.tapeAutoStop);
        state.SetFloppySound      (!defaults.floppySoundEnabled);
        state.SetDriveMotorVolume (0.1f);

        LayOut (page, 0, 600);
        page.GetRestoreDefaultsButton().Click();

        Assert::AreEqual (defaults.fastTapeLoading,    state.GetPrefs().fastTapeLoading);
        Assert::AreEqual (defaults.tapeVolume,         state.GetPrefs().tapeVolume);
        Assert::AreEqual (defaults.tapeAutoStop,       state.GetPrefs().tapeAutoStop);
        Assert::AreEqual (defaults.floppySoundEnabled, state.GetPrefs().floppySoundEnabled);
        Assert::AreEqual (defaults.driveMotorVolume,   state.GetPrefs().driveMotorVolume);
        Assert::AreEqual (defaults.fastTapeLoading,    page.GetFastTapeToggle().IsChecked(), L"and the widgets show it");
    }


    // The disk rows are removed from the page and the Tab order, and the tape
    // rows start where the disk rows did. Making the section visible again
    // restores both.
    TEST_METHOD (HidingTheDiskSectionMovesTheTapeSectionUp)
    {
        std::unique_ptr<DiskPage>    pageOwner  = std::make_unique<DiskPage> (L"Storage");   // heap: the page overflows the frame (C6262)
        DiskPage                   & page       = *pageOwner;
        DxuiFocusManager             focus;
        const DxuiLabel            * disks      = nullptr;
        const DxuiLabel            * tape       = nullptr;
        const DxuiDivider          * rule       = nullptr;
        int                          diskTop    = 0;
        int                          tapeTop    = 0;
        int                          fullHeight = 0;



        LayOut (page, 0, 600);
        disks      = FindChild<DxuiLabel> (page, L"Disk drives");
        tape       = FindChild<DxuiLabel> (page, L"Cassette tape");
        rule       = FindChild<DxuiDivider> (page);
        diskTop    = disks->GetRect().top;
        tapeTop    = tape->GetRect().top;
        fullHeight = page.GetContentHeightPx();

        page.SetVisibleSections (false, true);

        Assert::IsFalse  (disks->IsVisible());
        Assert::IsFalse  (rule->IsVisible());
        Assert::IsTrue   (tape->IsVisible());
        Assert::AreEqual (diskTop, (int) tape->GetRect().top);
        Assert::IsTrue   (page.GetContentHeightPx() < fullHeight);

        for (size_t i = 0; i < page.GetChildCount(); ++i)
        {
            const IDxuiControl  * child = page.GetChild (i);

            Assert::IsTrue (!child->IsVisible() || child->GetBounds().top >= diskTop);
            Assert::IsTrue (dynamic_cast<const DxuiIconButton *> (child) == nullptr || !child->IsVisible(), L"every icon button is hidden");
        }

        focus.Attach (&page);
        focus.Rebuild();
        Assert::IsTrue (focus.GetTabOrderAt (0) == &page.GetFastTapeToggle(), L"Tab starts at the first tape setting");

        page.SetVisibleSections (true, true);

        Assert::IsTrue   (disks->IsVisible());
        Assert::AreEqual (tapeTop,    (int) tape->GetRect().top);
        Assert::AreEqual (fullHeight, page.GetContentHeightPx());

        focus.Rebuild();
        Assert::IsTrue (focus.GetTabOrderAt (0) == &page.WriteModeDropdown(), L"and at the first disk setting again");
    }


    // The //c has no cassette port: the page ends with Restore defaults right
    // below the disk rows, and the rule is hidden.
    TEST_METHOD (HidingTheTapeSectionEndsThePageAfterTheDiskSection)
    {
        std::unique_ptr<DiskPage>    pageOwner  = std::make_unique<DiskPage> (L"Storage");   // heap: the page overflows the frame (C6262)
        DiskPage                   & page       = *pageOwner;
        DxuiFocusManager             focus;
        const DxuiLabel            * lastDisk   = nullptr;
        const DxuiLabel            * tape       = nullptr;
        const DxuiDivider          * rule       = nullptr;
        int                          resetTop   = 0;
        int                          tapeTop    = 0;



        LayOut (page, 0, 600);
        lastDisk = FindChild<DxuiLabel> (page, L"Drive 2 pan:");
        tape     = FindChild<DxuiLabel> (page, L"Cassette tape");
        rule     = FindChild<DxuiDivider> (page);
        tapeTop  = tape->GetRect().top;

        page.SetVisibleSections (true, false);
        resetTop = page.GetRestoreDefaultsButton().GetBounds().top;

        Assert::IsTrue  (lastDisk->IsVisible());
        Assert::IsFalse (rule->IsVisible());
        Assert::IsFalse (tape->IsVisible());
        Assert::IsTrue  (resetTop >= lastDisk->GetRect().bottom);
        Assert::IsTrue  (resetTop < tapeTop, L"no gap is left for the tape section");

        for (size_t i = 0; i < page.GetChildCount(); ++i)
        {
            const IDxuiControl  * child = page.GetChild (i);

            Assert::IsTrue (!child->IsVisible() || child->GetBounds().top <= resetTop, L"nothing is visible below Restore defaults");
        }

        focus.Attach (&page);
        focus.Rebuild();
        Assert::IsTrue (focus.GetTabOrderCount() > 0);
        Assert::IsTrue (focus.GetTabOrderAt (focus.GetTabOrderCount() - 1) == &page.GetRestoreDefaultsButton());

        for (size_t i = 0; i < focus.GetTabOrderCount(); ++i)
        {
            Assert::IsTrue (focus.GetTabOrderAt (i) != &page.GetFastTapeToggle(), L"Tab skips the tape settings");
        }
    }


    TEST_METHOD (RestoreDefaultsSkipsHiddenTapeSettings)
    {
        std::unique_ptr<DiskPage>    pageOwner = std::make_unique<DiskPage> (L"Storage");   // heap: the page overflows the frame (C6262)
        DiskPage                   & page      = *pageOwner;
        SettingsPanelState           state;
        const SettingsUiPrefs        defaults;



        page.SetState (&state);
        state.SetFastTapeLoading (!defaults.fastTapeLoading);
        state.SetFloppySound     (!defaults.floppySoundEnabled);

        LayOut (page, 0, 600);
        page.SetVisibleSections (true, false);
        page.GetRestoreDefaultsButton().Click();

        Assert::AreEqual (!defaults.fastTapeLoading,   state.GetPrefs().fastTapeLoading);
        Assert::AreEqual (defaults.floppySoundEnabled, state.GetPrefs().floppySoundEnabled);
    }


    TEST_METHOD (RestoreDefaultsSkipsHiddenDiskSettings)
    {
        std::unique_ptr<DiskPage>    pageOwner = std::make_unique<DiskPage> (L"Storage");   // heap: the page overflows the frame (C6262)
        DiskPage                   & page      = *pageOwner;
        SettingsPanelState           state;
        const SettingsUiPrefs        defaults;



        page.SetState (&state);
        state.SetFastTapeLoading (!defaults.fastTapeLoading);
        state.SetFloppySound     (!defaults.floppySoundEnabled);

        LayOut (page, 0, 600);
        page.SetVisibleSections (false, true);
        page.GetRestoreDefaultsButton().Click();

        Assert::AreEqual (defaults.fastTapeLoading,     state.GetPrefs().fastTapeLoading);
        Assert::AreEqual (!defaults.floppySoundEnabled, state.GetPrefs().floppySoundEnabled);
    }


    TEST_METHOD (RestoreDefaultsSitsBelowTheTapeSection)
    {
        std::unique_ptr<DiskPage>    pageOwner = std::make_unique<DiskPage> (L"Storage");   // heap: the page overflows the frame (C6262)
        DiskPage                   & page      = *pageOwner;
        const DxuiLabel            * autoStop  = nullptr;



        LayOut (page, 0, 600);
        autoStop = FindChild<DxuiLabel> (page, L"Stop at end of tape:");

        Assert::IsNotNull (autoStop);
        Assert::IsTrue    (autoStop->GetRect().bottom <= page.GetRestoreDefaultsButton().GetBounds().top,
                           L"it restores the whole page, so it follows both sections");
    }


    //  Built on a //e and rebuilt after the state takes a //c's stage, the
    //  page has the //c's drive settings, and Tab goes through them as it
    //  does on a page built on the //c.
    TEST_METHOD (RebuiltAfterAPickShowsThePickedMachinesDrives)
    {
        std::unique_ptr<DiskPage>    pageOwner = std::make_unique<DiskPage> (L"Storage");   // heap: the page overflows the frame (C6262)
        DiskPage                   & page      = *pageOwner;
        std::unique_ptr<DiskPage>    iicOwner  = std::make_unique<DiskPage> (L"Storage");
        DiskPage                   & iicPage   = *iicOwner;
        SettingsPanelState           state;
        SettingsPanelState           iic;
        DxuiFocusManager             focus;
        DxuiFocusManager             iicFocus;
        RECT                         actual    = {};
        RECT                         want      = {};



        Load (state, kApple2eJson);
        Load (iic,   kApple2cJson);

        page.SetState (&state);
        LayOut (page, 0, 600);
        page.Rebuild();
        Assert::AreEqual (0, page.GetMechanismDropdown().GetSelectedIndex(), L"the //e's drives are Shugart");

        state.ImportStage (iic.ExportStage());
        page.Rebuild();
        LayOut (page, 0, 600);

        iicPage.SetState (&iic);
        LayOut (iicPage, 0, 600);
        iicPage.Rebuild();

        Assert::AreEqual (1, page.GetMechanismDropdown().GetSelectedIndex(), L"the //c's drives are Alps");

        focus.Attach (&page);
        focus.Rebuild();
        iicFocus.Attach (&iicPage);
        iicFocus.Rebuild();

        Assert::IsTrue   (iicFocus.GetTabOrderCount() > 0);
        Assert::AreEqual (iicFocus.GetTabOrderCount(), focus.GetTabOrderCount());

        for (size_t i = 0; i < focus.GetTabOrderCount(); i++)
        {
            actual = focus.GetTabOrderAt (i)->GetBounds();
            want   = iicFocus.GetTabOrderAt (i)->GetBounds();
            Assert::IsTrue (EqualRect (&actual, &want) != FALSE);
        }
    }


private:

    static constexpr const char *  kApple2eJson = R"JSON({
        "$cassoMachineVersion": 1,
        "name": "Apple2e",
        "internalDevices": [ { "type": "keyboard" } ],
        "slots": [ { "slot": 6, "device": "disk-ii" } ]
    })JSON";

    static constexpr const char *  kApple2cJson = R"JSON({
        "$cassoMachineVersion": 1,
        "name": "Apple2c",
        "internalDevices": [ { "type": "keyboard" } ],
        "ports": [ { "name": "disk", "device": "" } ],
        "$cassoUiPrefs": { "floppyMechanism": "alps" }
    })JSON";


    static void Load (SettingsPanelState & state, const char * text)
    {
        JsonValue       json;
        JsonParseError  error;
        HRESULT         hr = JsonParser::Parse (text, json, error);



        Assert::IsTrue (SUCCEEDED (hr));

        hr = state.LoadFromMachine ("X", json, json);
        Assert::IsTrue (SUCCEEDED (hr));
    }
};