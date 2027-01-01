#include "Pch.h"

#include "ExplorerWindowPartsRig.h"
#include "../Dxui/MockDxuiPainter.h"
#include "../Dxui/MockDxuiTheme.h"
#include "CassoExplorer/IExplorerHelp.h"
#include "CassoExplorer/Model/ExplorerHelpTopics.h"
#include "CassoExplorer/Model/TreeModel.h"
#include "CassoExplorer/Window/Panes/CassoLinkConnectPicture.h"
#include "CassoExplorer/Window/Panes/CassoLinkEmptyState.h"
#include "Core/TextEncoding.h"
#include "Ui/Dialogs/ReleaseNotesView.h"
#include "Update/ReleaseNotesFormatter.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





////////////////////////////////////////////////////////////////////////////////
//
//  ExplorerHelpTopicsTests
//
//  Casso Explorer's help pages: one per ExplorerHelpTopic, in order, each
//  with a unique key, a title and a page that starts with a heading, and
//  every link between pages leading to a page.
//
////////////////////////////////////////////////////////////////////////////////

TEST_CLASS (ExplorerHelpTopicsTests)
{
public:

    TEST_METHOD (EveryTopic_HasAKeyATitleAndAHeading)
    {
        std::span<const ExplorerHelpTopics::Topic>  topics = ExplorerHelpTopics::GetTopics();
        std::set<std::string>                       keys;
        std::vector<FormattedLine>                  lines;



        Assert::AreEqual ((size_t) ExplorerHelpTopic::Count, topics.size());

        for (size_t i = 0; i < topics.size(); i++)
        {
            Assert::IsTrue (topics[i].id == static_cast<ExplorerHelpTopic> (i));
            Assert::IsTrue (keys.insert (topics[i].key).second);
            Assert::IsTrue (wcslen (topics[i].title) > 0);

            ReleaseNotesFormatter::Format (topics[i].markdown, lines);

            Assert::IsFalse (lines.empty());
            Assert::IsTrue  (lines[0].kind == FormattedLineKind::Heading);
            Assert::AreEqual (1, lines[0].headingLevel);
        }
    }


    //  The keys of a page's headings.
    static std::set<std::string>  ListSections (ExplorerHelpTopic id)
    {
        std::vector<FormattedLine>  lines;
        std::set<std::string>       sections;



        ReleaseNotesFormatter::Format (ExplorerHelpTopics::GetTopic (id).markdown, lines);

        for (const FormattedLine & line : lines)
        {
            if (line.kind == FormattedLineKind::Heading)
            {
                sections.insert (ReleaseNotesView::GetHeadingKey (line));
            }
        }

        return sections;
    }


    TEST_METHOD (EveryHelpLink_LeadsToATopicAndAHeadingOfIt)
    {
        std::vector<FormattedLine>  lines;
        ExplorerHelpTopic           id    = ExplorerHelpTopic::Count;
        std::string                 section;
        int                         links = 0;



        for (const ExplorerHelpTopics::Topic & topic : ExplorerHelpTopics::GetTopics())
        {
            ReleaseNotesFormatter::Format (topic.markdown, lines);

            for (const FormattedLine & line : lines)
            {
                for (const FormattedRun & run : line.runs)
                {
                    if (run.linkUrl.starts_with (ExplorerHelpTopics::kLinkScheme))
                    {
                        Assert::IsTrue (ExplorerHelpTopics::TryParseLink (run.linkUrl, id, section), TextEncoding::NarrowToWide (run.linkUrl).c_str());
                        Assert::IsTrue (section.empty() || ListSections (id).contains (section), TextEncoding::NarrowToWide (run.linkUrl).c_str());
                        links++;
                    }
                }
            }
        }

        Assert::IsTrue (links > 0);
    }


    TEST_METHOD (TryParseLink_TakesOnlyHelpLinksToKnownTopics)
    {
        ExplorerHelpTopic  id      = ExplorerHelpTopic::Count;
        std::string        section = "old";



        Assert::IsTrue   (ExplorerHelpTopics::TryParseLink ("help:search", id, section));
        Assert::IsTrue   (id == ExplorerHelpTopic::Search);
        Assert::AreEqual (std::string(), section);
        Assert::IsTrue   (ExplorerHelpTopics::TryParseLink ("help:adtpro", id, section));
        Assert::IsTrue   (id == ExplorerHelpTopic::AdtPro);
        Assert::IsFalse  (ExplorerHelpTopics::TryParseLink ("help:nothing", id, section));
        Assert::IsFalse  (ExplorerHelpTopics::TryParseLink ("help:search2#top", id, section));
        Assert::IsFalse  (ExplorerHelpTopics::TryParseLink ("https://adtpro.com", id, section));

        Assert::IsTrue   (ExplorerHelpTopics::TryParseLink ("help:drivetest#read-test", id, section));
        Assert::IsTrue   (id == ExplorerHelpTopic::DriveTest);
        Assert::AreEqual (std::string ("read-test"), section);
    }
};





////////////////////////////////////////////////////////////////////////////////
//
//  RecordingExplorerHelp
//
//  An IExplorerHelp that appends each ShowHelp topic and section to lists.
//
////////////////////////////////////////////////////////////////////////////////

class RecordingExplorerHelp : public IExplorerHelp
{
public:
    void  ShowHelp (ExplorerHelpTopic topic, const std::string & section, HWND, const IDxuiTheme *) override
    {
        shown.push_back    (topic);
        sections.push_back (section);
    }

    std::vector<ExplorerHelpTopic>  shown;
    std::vector<std::string>        sections;
};





////////////////////////////////////////////////////////////////////////////////
//
//  ExplorerHelpMenuTests
//
//  The CassoLink folder's menu opens its help page and saves the CassoLink
//  disk with no connection.
//
////////////////////////////////////////////////////////////////////////////////

TEST_CLASS (ExplorerHelpMenuTests)
{
public:

    static const DxuiCommand * FindCommand (const std::vector<DxuiPopupMenuItem> & items, const wchar_t * label)
    {
        for (const DxuiPopupMenuItem & item : items)
        {
            if (item.command != nullptr && item.command->label == label)
            {
                return item.command.get();
            }
        }

        return nullptr;
    }


    TEST_METHOD (CassoLinkMenu_HasLearnMoreAndSave)
    {
        ExplorerWindowPartsRig          rig;
        RecordingExplorerHelp           help;
        std::vector<DxuiPopupMenuItem>  items;
        Location                        root;
        const DxuiCommand             * learn = nullptr;



        rig.app.help = &help;
        root.kind    = Location::Kind::Root;
        root.path    = TreeModel::kCassoLinkRootId;

        rig.parts->cassoLinkManager.AddConnectionRows (items, true, root);

        Assert::IsNotNull (FindCommand (items, L"&Save CassoLink disk image..."));

        learn = FindCommand (items, L"&Learn more about CassoLink");
        Assert::IsNotNull (learn);

        learn->dispatch();
        Assert::AreEqual ((size_t) 1, help.shown.size());
        Assert::IsTrue (help.shown[0] == ExplorerHelpTopic::CassoLink);
    }


    TEST_METHOD (DriveTestMenu_HasOpenAndHowTheTestsWork)
    {
        ExplorerWindowPartsRig          rig;
        RecordingExplorerHelp           help;
        std::vector<DxuiPopupMenuItem>  items;
        const DxuiCommand             * learn = nullptr;



        rig.app.help = &help;
        rig.parts->cassoLinkManager.AddConnectionRows (items, true, Location::MakeRoot (TreeModel::kDriveTestId));

        Assert::IsNotNull (FindCommand (items, L"Open Casso Drive &Test"));

        learn = FindCommand (items, L"&How the tests work");
        Assert::IsNotNull (learn);

        learn->dispatch();
        Assert::AreEqual ((size_t) 1, help.shown.size());
        Assert::IsTrue (help.shown[0] == ExplorerHelpTopic::DriveTest);
    }
};





////////////////////////////////////////////////////////////////////////////////
//
//  CassoLinkEmptyStateTests
//
//  With no connections, the CassoLink folder has its help and buttons in
//  the list's place.
//
////////////////////////////////////////////////////////////////////////////////

TEST_CLASS (CassoLinkEmptyStateTests)
{
public:

    static CatalogRow MakeRow (CatalogRow::CassoLinkItem item, const std::wstring & hostPath = std::wstring())
    {
        CatalogRow  row;

        row.cassoLinkItem = item;
        row.hostPath      = hostPath;
        return row;
    }


    TEST_METHOD (IsEmptyCassoLink_OnlyForTheCassoLinkFolderWithNoConnection)
    {
        Location                 root    = Location::MakeRoot (TreeModel::kCassoLinkRootId);
        std::vector<CatalogRow>  addOnly = { MakeRow (CatalogRow::CassoLinkItem::AddMachine), MakeRow (CatalogRow::CassoLinkItem::None, L"C:\\Full Send") };
        std::vector<CatalogRow>  linked  = { MakeRow (CatalogRow::CassoLinkItem::None, L"link:My //c"), MakeRow (CatalogRow::CassoLinkItem::AddMachine) };



        Assert::IsTrue  (CassoLinkEmptyState::IsEmptyCassoLink (root, {}));
        Assert::IsTrue  (CassoLinkEmptyState::IsEmptyCassoLink (root, addOnly));
        Assert::IsFalse (CassoLinkEmptyState::IsEmptyCassoLink (root, linked));
        Assert::IsFalse (CassoLinkEmptyState::IsEmptyCassoLink (Location::MakeHostFolder (L"C:\\Disks"), addOnly));
    }


    TEST_METHOD (CassoLinkFolder_WithNoConnections_ShowsTheEmptyState)
    {
        ExplorerWindowPartsRig  rig;



        rig.prefs.links.clear();
        rig.SeedBytes ({ 1, 2, 3 }, L"C:\\Disks\\a.txt");
        rig.Open();

        rig.browser.GetNavigator().NavigateToLocation (Location::MakeRoot (TreeModel::kCassoLinkRootId));
        rig.parts->listPane.FillList();

        Assert::IsTrue  (rig.parts->listPane.GetLinkEmptyState().IsVisible());
        Assert::IsFalse (rig.parts->listPane.IsVisible());

        rig.browser.GetNavigator().NavigateToLocation (Location::MakeHostFolder (L"C:\\Disks"));
        rig.parts->listPane.FillList();

        Assert::IsFalse (rig.parts->listPane.GetLinkEmptyState().IsVisible());
    }

    TEST_METHOD (CassoLinkFolder_WithAConnection_ShowsTheList)
    {
        ExplorerWindowPartsRig  rig;



        rig.Open();

        rig.browser.GetNavigator().NavigateToLocation (Location::MakeRoot (TreeModel::kCassoLinkRootId));
        rig.parts->listPane.FillList();

        Assert::IsFalse (rig.parts->listPane.GetLinkEmptyState().IsVisible());
        Assert::IsTrue  (rig.parts->listPane.IsVisible());
    }
};





////////////////////////////////////////////////////////////////////////////////
//
//  CassoLinkConnectPictureTests
//
//  The dots light and clear left to right, then light and clear right to
//  left, one dot per step. Get started pulses between its normal fill and a
//  lighter one.
//
////////////////////////////////////////////////////////////////////////////////

TEST_CLASS (CassoLinkConnectPictureTests)
{
public:

    static bool IsExpectedLit (int dot, int step)
    {
        int  phase   = step / CassoLinkConnectPicture::kDotCount;
        int  changed = step % CassoLinkConnectPicture::kDotCount + 1;
        int  count   = CassoLinkConnectPicture::kDotCount;



        return (phase == 0) ? dot <  changed
             : (phase == 1) ? dot >= changed
             : (phase == 2) ? dot >= count - changed
                            : dot <  count - changed;
    }


    TEST_METHOD (IsDotLit_FollowsEachPhaseAndRepeats)
    {
        int  steps = CassoLinkConnectPicture::kDotCount * CassoLinkConnectPicture::kPhaseCount;



        for (int step = 0; step < steps; step++)
        {
            for (int dot = 0; dot < CassoLinkConnectPicture::kDotCount; dot++)
            {
                int64_t  midStep = step * CassoLinkConnectPicture::kDotStepMs + CassoLinkConnectPicture::kDotStepMs / 2;

                Assert::AreEqual (IsExpectedLit (dot, step), CassoLinkConnectPicture::IsDotLit (dot, midStep));
                Assert::AreEqual (IsExpectedLit (dot, step), CassoLinkConnectPicture::IsDotLit (dot, midStep + CassoLinkConnectPicture::kCycleMs));
            }
        }
    }


    TEST_METHOD (IsDotLit_SamplePoints)
    {
        int64_t  step = CassoLinkConnectPicture::kDotStepMs;



        Assert::IsTrue  (CassoLinkConnectPicture::IsDotLit (0, 0));
        Assert::IsFalse (CassoLinkConnectPicture::IsDotLit (1, 0));
        Assert::IsTrue  (CassoLinkConnectPicture::IsDotLit (5, step * 5));
        Assert::IsFalse (CassoLinkConnectPicture::IsDotLit (0, step * 6));
        Assert::IsTrue  (CassoLinkConnectPicture::IsDotLit (1, step * 6));
        Assert::IsTrue  (CassoLinkConnectPicture::IsDotLit (5, step * 12));
        Assert::IsFalse (CassoLinkConnectPicture::IsDotLit (4, step * 12));
        Assert::IsFalse (CassoLinkConnectPicture::IsDotLit (5, step * 18));
        Assert::IsTrue  (CassoLinkConnectPicture::IsDotLit (4, step * 18));
        Assert::IsFalse (CassoLinkConnectPicture::IsDotLit (0, step * 23));
    }


    TEST_METHOD (GetStartLighten_StaysInRangeAndRepeats)
    {
        int64_t  period = CassoLinkEmptyState::kPulsePeriodMs;



        Assert::AreEqual (0.0f, CassoLinkEmptyState::GetStartLighten (0), 0.0001f);
        Assert::AreEqual (CassoLinkEmptyState::kPulseLighten, CassoLinkEmptyState::GetStartLighten (period / 2), 0.0001f);

        for (int64_t ms = 0; ms < period; ms += period / 36)
        {
            float  lighten = CassoLinkEmptyState::GetStartLighten (ms);

            Assert::IsTrue   (lighten >= 0.0f && lighten <= CassoLinkEmptyState::kPulseLighten);
            Assert::AreEqual (lighten, CassoLinkEmptyState::GetStartLighten (ms + period * 3), 0.0001f);
        }
    }


    TEST_METHOD (GetTabButton_StepsThroughTheButtons_ThenLeavesThePane)
    {
        Assert::AreEqual (1,  CassoLinkEmptyState::GetTabButton (0, false));
        Assert::AreEqual (2,  CassoLinkEmptyState::GetTabButton (1, false));
        Assert::AreEqual (-1, CassoLinkEmptyState::GetTabButton (2, false));
        Assert::AreEqual (1,  CassoLinkEmptyState::GetTabButton (2, true));
        Assert::AreEqual (-1, CassoLinkEmptyState::GetTabButton (0, true));
    }


    TEST_METHOD (DxuiButton_FillLighten_LightensThePrimaryFill)
    {
        DxuiButton            button (L"Go");
        MockDxuiPainter       normal;
        MockDxuiPainter       lighter;
        MockDxuiTextRenderer  text;
        MockDxuiTheme         theme;



        button.SetVariant (DxuiButton::Variant::Primary);
        button.Layout     (RECT { 0, 0, 100, 30 }, DxuiDpiScaler());
        button.Paint      (normal, text, theme);

        button.SetFillLighten (CassoLinkEmptyState::kPulseLighten);
        button.Paint          (lighter, text, theme);

        Assert::IsFalse  (normal.Calls().empty());
        Assert::AreEqual ((int) RecordedPaintKind::FillRoundedRect, (int) normal.Calls()[0].kind);
        Assert::AreEqual (DxuiColor::Lighten (normal.Calls()[0].argb, CassoLinkEmptyState::kPulseLighten), lighter.Calls()[0].argb);
    }
};
