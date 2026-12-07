#include "Pch.h"

#include "ExplorerWindowPartsRig.h"
#include "CassoExplorer/IExplorerHelp.h"
#include "CassoExplorer/Model/ExplorerHelpTopics.h"
#include "CassoExplorer/Model/TreeModel.h"
#include "CassoExplorer/Window/Panes/CassoLinkEmptyState.h"
#include "Core/TextEncoding.h"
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


    TEST_METHOD (EveryHelpLink_LeadsToATopic)
    {
        std::vector<FormattedLine>  lines;
        ExplorerHelpTopic           id    = ExplorerHelpTopic::Count;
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
                        Assert::IsTrue (ExplorerHelpTopics::TryParseLink (run.linkUrl, id), TextEncoding::NarrowToWide (run.linkUrl).c_str());
                        links++;
                    }
                }
            }
        }

        Assert::IsTrue (links > 0);
    }


    TEST_METHOD (TryParseLink_TakesOnlyHelpLinksToKnownTopics)
    {
        ExplorerHelpTopic  id = ExplorerHelpTopic::Count;



        Assert::IsTrue  (ExplorerHelpTopics::TryParseLink ("help:search", id));
        Assert::IsTrue  (id == ExplorerHelpTopic::Search);
        Assert::IsTrue  (ExplorerHelpTopics::TryParseLink ("help:adtpro", id));
        Assert::IsTrue  (id == ExplorerHelpTopic::AdtPro);
        Assert::IsFalse (ExplorerHelpTopics::TryParseLink ("help:nothing", id));
        Assert::IsFalse (ExplorerHelpTopics::TryParseLink ("https://adtpro.com", id));
    }
};





////////////////////////////////////////////////////////////////////////////////
//
//  RecordingExplorerHelp
//
//  An IExplorerHelp that appends each ShowHelp topic to a list.
//
////////////////////////////////////////////////////////////////////////////////

class RecordingExplorerHelp : public IExplorerHelp
{
public:
    void  ShowHelp (ExplorerHelpTopic topic, HWND, const IDxuiTheme *) override { shown.push_back (topic); }

    std::vector<ExplorerHelpTopic>  shown;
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
