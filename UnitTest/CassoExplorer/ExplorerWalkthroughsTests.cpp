#include "Pch.h"

#include "ExplorerWindowPartsRig.h"
#include "CassoExplorer/Model/ExplorerWalkthroughTopics.h"
#include "CassoExplorer/Window/Managers/ExplorerWalkthroughs.h"
#include "Core/WalkthroughOptOut.h"
#include "Seams/IRegistryReader.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





////////////////////////////////////////////////////////////////////////////////
//
//  ExplorerWalkthroughTopicsTests
//
//  Casso Explorer's walkthrough topics: one per ExplorerTopic, in order, each
//  with a unique prefs key, a menu label and steps.
//
////////////////////////////////////////////////////////////////////////////////

TEST_CLASS (ExplorerWalkthroughTopicsTests)
{
public:

    TEST_METHOD (EveryTopic_HasStepsALabelAndAUniqueKey)
    {
        std::span<const ExplorerWalkthroughTopics::Topic>  topics = ExplorerWalkthroughTopics::GetTopics();
        std::set<std::string>                              keys;



        Assert::AreEqual ((size_t) ExplorerTopic::Count, topics.size());

        for (size_t i = 0; i < topics.size(); i++)
        {
            Assert::IsTrue  (topics[i].id == static_cast<ExplorerTopic> (i));
            Assert::IsTrue  (keys.insert (topics[i].key).second);
            Assert::IsTrue  (wcslen (topics[i].menuLabel) > 0);
            Assert::IsFalse (topics[i].steps.empty());

            for (const ExplorerWalkthroughTopics::Step & step : topics[i].steps)
            {
                Assert::IsTrue (wcslen (step.title) > 0);
                Assert::IsTrue (wcslen (step.body) > 0);
            }
        }
    }


    TEST_METHOD (GetTopic_ReturnsTheTopicForEachId)
    {
        Assert::AreEqual (std::string ("disk-image"),    std::string (ExplorerWalkthroughTopics::GetTopic (ExplorerTopic::DiskImage).key));
        Assert::AreEqual (std::string ("storage-cards"), std::string (ExplorerWalkthroughTopics::GetTopic (ExplorerTopic::StorageCards).key));
    }


    TEST_METHOD (BuildSteps_MapsEachAreaAndNoneToNoArea)
    {
        const ExplorerWalkthroughTopics::Topic  & topic = ExplorerWalkthroughTopics::GetTopic (ExplorerTopic::General);
        std::vector<DxuiWalkthroughStep>          steps = ExplorerWalkthroughTopics::BuildSteps (ExplorerTopic::General);



        Assert::AreEqual (topic.steps.size(), steps.size());

        for (size_t i = 0; i < steps.size(); i++)
        {
            int  expected = (topic.steps[i].area == ExplorerArea::None) ? DxuiWalkthroughStep::kNoArea : static_cast<int> (topic.steps[i].area);

            Assert::AreEqual (expected, steps[i].area);
            Assert::AreEqual (std::wstring (topic.steps[i].title), steps[i].title);
            Assert::AreEqual (std::wstring (topic.steps[i].body),  steps[i].body);
        }
    }


    TEST_METHOD (General_OutlinesEachAreaOfTheWindow)
    {
        std::set<ExplorerArea>  areas;



        for (const ExplorerWalkthroughTopics::Step & step : ExplorerWalkthroughTopics::GetTopic (ExplorerTopic::General).steps)
        {
            areas.insert (step.area);
        }

        for (ExplorerArea area : { ExplorerArea::Tabs, ExplorerArea::AddressBar, ExplorerArea::Search, ExplorerArea::CassoNode,
                                   ExplorerArea::CassoLinkNode, ExplorerArea::PreviewPane, ExplorerArea::StatusBar, ExplorerArea::None })
        {
            Assert::IsTrue (areas.contains (area));
        }
    }
};





////////////////////////////////////////////////////////////////////////////////
//
//  FakeOptOutRegistry
//
//  A registry with at most one DWORD, the walkthrough opt-out.
//
////////////////////////////////////////////////////////////////////////////////

class FakeOptOutRegistry : public IRegistryReader
{
public:
    HRESULT ReadString (HKEY, const std::wstring &, const wchar_t *, std::wstring & outText) const override
    {
        outText.clear();
        return HRESULT_FROM_WIN32 (ERROR_FILE_NOT_FOUND);
    }

    HRESULT ReadDword (HKEY root, const std::wstring & key, const wchar_t * value, DWORD & outNumber) const override
    {
        bool  has = HasValue (root, key, value);

        outNumber = has ? *number : 0;
        return has ? S_OK : HRESULT_FROM_WIN32 (ERROR_FILE_NOT_FOUND);
    }

    bool HasValue (HKEY root, const std::wstring & key, const wchar_t * value) const override
    {
        return number.has_value() && root == HKEY_CURRENT_USER && key == L"Software\\Casso" && value != nullptr && wcscmp (value, L"NoWalkthroughs") == 0;
    }

    std::optional<DWORD>  number;
};





////////////////////////////////////////////////////////////////////////////////
//
//  WalkthroughOptOutTests
//
//  The registry value that turns off the walkthroughs in every build.
//
////////////////////////////////////////////////////////////////////////////////

TEST_CLASS (WalkthroughOptOutTests)
{
public:

    TEST_METHOD (IsSet_OnlyWithANonzeroValue)
    {
        FakeOptOutRegistry  registry;



        Assert::IsFalse (WalkthroughOptOut::IsSet (registry), L"absent");

        registry.number = 0;
        Assert::IsFalse (WalkthroughOptOut::IsSet (registry), L"0");

        registry.number = 1;
        Assert::IsTrue (WalkthroughOptOut::IsSet (registry), L"1");
    }
};





////////////////////////////////////////////////////////////////////////////////
//
//  ExplorerWalkthroughsTests
//
//  When Casso Explorer's walkthroughs open, the seen topics in the prefs,
//  and the queue of topics the user reaches while one is open or the window
//  is not in front.
//
////////////////////////////////////////////////////////////////////////////////

TEST_CLASS (ExplorerWalkthroughsTests)
{
public:

    TEST_METHOD (OnWindowShown_FirstLaunch_OpensTheWelcomeCard_ThenTheGeneralWalkthrough)
    {
        ExplorerWindowPartsRig  rig;



        rig.Open();
        rig.parts->walkthroughs.OnWindowShown();

        Assert::IsTrue   (rig.parts->walkthroughs.IsOpen());
        Assert::AreEqual (StepCount (ExplorerTopic::General) + 1, rig.parts->walkthroughs.GetWalkthrough().GetCount(), L"the welcome card and the tour");
    }


    TEST_METHOD (Close_MarksTheTopicSeen_AndSavesTheSession)
    {
        ExplorerWindowPartsRig  rig;
        int                     saved = 0;



        rig.Open();
        rig.parts->walkthroughs.OnWindowShown();
        saved = rig.window.sessionsSaved;

        rig.parts->walkthroughs.HandleKey (KeyDown (VK_ESCAPE));

        Assert::IsFalse (rig.parts->walkthroughs.IsOpen());
        Assert::IsTrue  (rig.prefs.walkthroughsSeen.contains ("general"));
        Assert::IsTrue  (rig.window.sessionsSaved > saved);

        rig.parts->walkthroughs.OnWindowShown();

        Assert::IsFalse (rig.parts->walkthroughs.IsOpen());
    }


    TEST_METHOD (Later_LeavesTheTopicUnseen_AndOpensItOnlyInTheNextWindow)
    {
        ExplorerWindowPartsRig  rig;



        rig.Open();
        rig.parts->walkthroughs.OnWindowShown();
        rig.parts->walkthroughs.NoteReached (ExplorerTopic::Search);
        rig.parts->walkthroughs.GetWalkthrough().Later();

        Assert::IsTrue  (rig.prefs.walkthroughsSeen.empty());
        Assert::IsTrue  (rig.parts->walkthroughs.IsOpen(), L"a topic queued behind the general one opens");
        Assert::AreEqual (StepCount (ExplorerTopic::Search), rig.parts->walkthroughs.GetWalkthrough().GetCount());

        rig.parts->walkthroughs.GetWalkthrough().Later();
        rig.parts->walkthroughs.OnWindowShown();
        rig.parts->walkthroughs.NoteReached (ExplorerTopic::Search);

        Assert::IsFalse (rig.parts->walkthroughs.IsOpen(), L"a topic put off doesn't open again in this window");
        Assert::IsTrue  (rig.prefs.walkthroughsSeen.empty());

        rig.parts->walkthroughs.Start (ExplorerTopic::Search);

        Assert::IsTrue (rig.parts->walkthroughs.IsOpen(), L"Help > Walkthroughs opens it");
    }


    TEST_METHOD (NoteReached_SeenTopic_OpensNothing)
    {
        ExplorerWindowPartsRig  rig;



        rig.prefs.walkthroughsSeen = { "disk-image" };
        rig.Open();
        rig.parts->walkthroughs.NoteReached (ExplorerTopic::DiskImage);

        Assert::IsFalse (rig.parts->walkthroughs.IsOpen());
    }


    TEST_METHOD (NoteReached_TurnedOff_OpensOnlyTheGeneral_AndStartOpensAny)
    {
        ExplorerWindowPartsRig  rig;



        rig.prefs.autoWalkthroughs = false;
        rig.Open();
        rig.parts->walkthroughs.OnWindowShown();

        Assert::IsTrue (rig.parts->walkthroughs.IsOpen());

        rig.parts->walkthroughs.GetWalkthrough().Close();
        rig.parts->walkthroughs.NoteReached (ExplorerTopic::Search);

        Assert::IsFalse (rig.parts->walkthroughs.IsOpen());
        Assert::IsFalse (rig.parts->walkthroughs.IsQueued (ExplorerTopic::Search));

        rig.parts->walkthroughs.Start (ExplorerTopic::Search);

        Assert::IsTrue   (rig.parts->walkthroughs.IsOpen());
        Assert::AreEqual (StepCount (ExplorerTopic::Search), rig.parts->walkthroughs.GetWalkthrough().GetCount());
    }


    TEST_METHOD (OptedOut_OpensNothingByItself_AndStartOpensAny)
    {
        ExplorerWindowPartsRig  rig;



        rig.app.walkthroughsOff = true;
        rig.Open();
        rig.parts->walkthroughs.OnWindowShown();
        rig.parts->walkthroughs.NoteReached (ExplorerTopic::Search);

        Assert::IsFalse (rig.parts->walkthroughs.IsOpen());
        Assert::IsFalse (rig.parts->walkthroughs.IsQueued (ExplorerTopic::Search));
        Assert::IsTrue  (rig.prefs.walkthroughsSeen.empty());

        rig.parts->walkthroughs.Start (ExplorerTopic::Search);

        Assert::IsTrue (rig.parts->walkthroughs.IsOpen());
    }


    TEST_METHOD (NoteReached_Picker_OpensNothing)
    {
        ExplorerWindowPartsRig  rig;
        PickerRequest           request;



        rig.app.picker = &request;
        rig.parts->walkthroughs.NoteReached (ExplorerTopic::General);

        Assert::IsFalse (rig.parts->walkthroughs.IsOpen());
        Assert::IsFalse (rig.parts->walkthroughs.IsQueued (ExplorerTopic::General));
    }


    TEST_METHOD (NoteReached_NotInFront_WaitsUntilTheWindowIsInFront)
    {
        ExplorerWindowPartsRig  rig;



        rig.prefs.walkthroughsSeen = { "general" };
        rig.Open();
        rig.window.inFront = false;
        rig.parts->walkthroughs.NoteReached (ExplorerTopic::DiskImage);

        Assert::IsFalse (rig.parts->walkthroughs.IsOpen());
        Assert::IsTrue  (rig.parts->walkthroughs.IsQueued (ExplorerTopic::DiskImage));

        rig.window.inFront = true;
        rig.parts->walkthroughs.OpenQueued();

        Assert::IsTrue   (rig.parts->walkthroughs.IsOpen());
        Assert::AreEqual (StepCount (ExplorerTopic::DiskImage), rig.parts->walkthroughs.GetWalkthrough().GetCount());
        Assert::IsFalse  (rig.parts->walkthroughs.IsQueued (ExplorerTopic::DiskImage));
    }


    TEST_METHOD (NoteReached_WhileOpen_OpensOnceTheOpenOneCloses)
    {
        ExplorerWindowPartsRig  rig;



        rig.Open();
        rig.parts->walkthroughs.OnWindowShown();
        rig.parts->walkthroughs.NoteReached (ExplorerTopic::Search);
        rig.parts->walkthroughs.NoteReached (ExplorerTopic::Search);

        Assert::AreEqual (StepCount (ExplorerTopic::General) + 1, rig.parts->walkthroughs.GetWalkthrough().GetCount());

        rig.parts->walkthroughs.GetWalkthrough().Next();
        rig.parts->walkthroughs.GetWalkthrough().Close();

        Assert::IsTrue   (rig.parts->walkthroughs.IsOpen());
        Assert::AreEqual (StepCount (ExplorerTopic::Search), rig.parts->walkthroughs.GetWalkthrough().GetCount());

        rig.parts->walkthroughs.GetWalkthrough().Close();

        Assert::IsFalse (rig.parts->walkthroughs.IsOpen());
        Assert::IsTrue  (rig.prefs.walkthroughsSeen == std::set<std::string> { "general", "search" });
    }


    TEST_METHOD (NoteReached_BeforeTheGeneral_OpensAfterIt)
    {
        ExplorerWindowPartsRig  rig;



        rig.Open();
        rig.parts->walkthroughs.NoteReached (ExplorerTopic::DiskImage);

        Assert::IsFalse (rig.parts->walkthroughs.IsOpen());
        Assert::IsTrue  (rig.parts->walkthroughs.IsQueued (ExplorerTopic::DiskImage));

        rig.parts->walkthroughs.OnWindowShown();

        Assert::AreEqual (StepCount (ExplorerTopic::General) + 1, rig.parts->walkthroughs.GetWalkthrough().GetCount());

        rig.parts->walkthroughs.GetWalkthrough().Next();
        rig.parts->walkthroughs.GetWalkthrough().Close();

        Assert::AreEqual (StepCount (ExplorerTopic::DiskImage), rig.parts->walkthroughs.GetWalkthrough().GetCount());
    }


    TEST_METHOD (NoThanks_TurnsOffEveryWalkthroughThatOpensByItself)
    {
        ExplorerWindowPartsRig  rig;



        rig.Open();
        rig.parts->walkthroughs.NoteReached (ExplorerTopic::DiskImage);
        rig.parts->walkthroughs.OnWindowShown();
        rig.parts->walkthroughs.GetWalkthrough().Close();

        Assert::IsFalse (rig.parts->walkthroughs.IsOpen());
        Assert::IsFalse (rig.prefs.autoWalkthroughs);
        Assert::IsFalse (rig.parts->walkthroughs.IsQueued (ExplorerTopic::DiskImage));

        rig.parts->walkthroughs.NoteReached (ExplorerTopic::Search);

        Assert::IsFalse (rig.parts->walkthroughs.IsOpen());
    }


    TEST_METHOD (NoteReached_QueuedTopicSeenMeanwhile_IsDropped)
    {
        ExplorerWindowPartsRig  rig;



        rig.prefs.walkthroughsSeen = { "general" };
        rig.Open();
        rig.window.inFront = false;
        rig.parts->walkthroughs.NoteReached (ExplorerTopic::Preview);
        rig.prefs.walkthroughsSeen.insert ("preview");
        rig.window.inFront = true;
        rig.parts->walkthroughs.OpenQueued();

        Assert::IsFalse (rig.parts->walkthroughs.IsOpen());
        Assert::IsFalse (rig.parts->walkthroughs.IsQueued (ExplorerTopic::Preview));
    }


    TEST_METHOD (Start_SeenTopic_ReplacesTheOpenOne_AndMarksItSeen)
    {
        ExplorerWindowPartsRig  rig;



        rig.prefs.walkthroughsSeen = { "cassolink" };
        rig.Open();
        rig.parts->walkthroughs.OnWindowShown();
        rig.parts->walkthroughs.GetWalkthrough().Next();
        rig.parts->walkthroughs.Start (ExplorerTopic::CassoLink);

        Assert::IsTrue   (rig.prefs.walkthroughsSeen.contains ("general"));
        Assert::AreEqual (0, rig.parts->walkthroughs.GetWalkthrough().GetStep());
        Assert::AreEqual (StepCount (ExplorerTopic::CassoLink), rig.parts->walkthroughs.GetWalkthrough().GetCount());
    }


    TEST_METHOD (OpeningADiskImage_OpensItsTopic)
    {
        ExplorerWindowPartsRig  rig;



        rig.prefs.walkthroughsSeen = { "general" };
        rig.Seed ("CassoExplorer/dos33.dsk", L"C:\\Disks\\dos33.dsk");
        rig.Open();

        Assert::IsTrue (rig.browser.GetNavigator().NavigateToAddress (L"C:\\Disks\\dos33.dsk"));
        rig.parts->listPane.FillList();

        Assert::IsTrue   (rig.parts->walkthroughs.IsOpen());
        Assert::AreEqual (StepCount (ExplorerTopic::DiskImage), rig.parts->walkthroughs.GetWalkthrough().GetCount());
    }


    TEST_METHOD (OpeningADiskImage_WithWalkthroughsOff_OpensNothing)
    {
        ExplorerWindowPartsRig  rig;



        rig.prefs.walkthroughsSeen = { "general" };
        rig.prefs.autoWalkthroughs = false;
        rig.Seed ("CassoExplorer/dos33.dsk", L"C:\\Disks\\dos33.dsk");
        rig.Open();

        Assert::IsTrue (rig.browser.GetNavigator().NavigateToAddress (L"C:\\Disks\\dos33.dsk"));
        rig.parts->listPane.FillList();

        Assert::IsFalse (rig.parts->walkthroughs.IsOpen());
    }


    TEST_METHOD (HelpCommand_StartsItsTopic)
    {
        ExplorerWindowPartsRig  rig;



        rig.prefs.walkthroughsSeen = { "general", "full-send" };
        rig.Open();
        rig.parts->commandManager.Dispatch (CassoExplorerCommands::kWalkthroughFirst + (int) ExplorerTopic::FullSend);

        Assert::IsTrue   (rig.parts->walkthroughs.IsOpen());
        Assert::AreEqual (StepCount (ExplorerTopic::FullSend), rig.parts->walkthroughs.GetWalkthrough().GetCount());
    }


    TEST_METHOD (OnWindowClosing_MarksTheOpenTopicSeen)
    {
        ExplorerWindowPartsRig  rig;



        rig.Open();
        rig.parts->walkthroughs.OnWindowClosing();

        Assert::IsTrue (rig.prefs.walkthroughsSeen.empty());

        rig.parts->walkthroughs.OnWindowShown();
        rig.parts->walkthroughs.OnWindowClosing();

        Assert::IsTrue (rig.prefs.walkthroughsSeen.contains ("general"));
    }


    TEST_METHOD (ResetTopics_KeepsTheGeneral_AndOpensTheOthersAgain)
    {
        ExplorerWindowPartsRig  rig;



        rig.prefs.walkthroughsSeen = { "general", "preview", "search" };
        rig.Open();
        rig.parts->walkthroughs.ResetTopics();

        Assert::IsTrue (rig.prefs.walkthroughsSeen == std::set<std::string> { "general" });

        rig.parts->walkthroughs.NoteReached (ExplorerTopic::Preview);

        Assert::AreEqual (StepCount (ExplorerTopic::Preview), rig.parts->walkthroughs.GetWalkthrough().GetCount());
    }


    TEST_METHOD (HandleMouse_WhileOpen_TakesEveryEvent)
    {
        ExplorerWindowPartsRig  rig;
        DxuiMouseEvent          mouse;



        mouse.kind        = DxuiMouseEventKind::Down;
        mouse.button      = DxuiMouseButton::Left;
        mouse.positionDip = { 5, 5 };

        rig.Open();

        Assert::IsFalse (rig.parts->walkthroughs.HandleMouse (mouse));

        rig.parts->walkthroughs.OnWindowShown();

        Assert::IsTrue (rig.parts->walkthroughs.HandleMouse (mouse));
    }


    TEST_METHOD (GetAreaRect_OutlinesThePartsOfTheWindow)
    {
        ExplorerWindowPartsRig  rig;
        RECT                    tree   = {};
        RECT                    node   = {};
        RECT                    button = {};



        rig.Open();
        tree = rig.parts->treePane.GetBounds();

        Assert::IsTrue (IsSame (rig.parts->walkthroughs.GetAreaRect ((int) ExplorerArea::Tabs), rig.parts->layout.GetTabBand().GetBounds()));
        Assert::IsTrue (IsSame (rig.parts->walkthroughs.GetAreaRect ((int) ExplorerArea::StatusBar), rig.parts->layout.GetStatusBand().GetBounds()));
        Assert::IsTrue (IsSame (rig.parts->walkthroughs.GetAreaRect ((int) ExplorerArea::Search), rig.parts->addressBar.GetSearchBounds()));

        //  With nothing selected the preview pane is hidden, and its step
        //  outlines the Preview button.
        Assert::IsTrue (rig.parts->toolbars.GetCommandBar().TryGetEntryRect (CassoExplorerCommands::kTogglePreview, button));
        Assert::IsTrue (IsSame (rig.parts->walkthroughs.GetAreaRect ((int) ExplorerArea::PreviewPane), button));

        //  Each node's outline covers only that node's rows, not the whole navigation pane.
        rig.parts->treePane.RefreshTree();

        for (ExplorerArea area : { ExplorerArea::CassoNode, ExplorerArea::CassoLinkNode })
        {
            node = rig.parts->walkthroughs.GetAreaRect ((int) area);

            Assert::IsFalse (IsRectEmpty (&node));
            Assert::IsTrue  (node.left == tree.left && node.right == tree.right && node.top >= tree.top && node.bottom <= tree.bottom);
            Assert::IsTrue  (node.bottom - node.top < tree.bottom - tree.top);
        }

        //  The CassoLink node at the top of the pane, not the one after This PC.
        node = rig.parts->walkthroughs.GetAreaRect ((int) ExplorerArea::CassoLinkNode);
        Assert::AreEqual (tree.top, node.top);
    }

private:

    static bool  IsSame (const RECT & a, const RECT & b)
    {
        return EqualRect (&a, &b) != FALSE;
    }

    static int  StepCount (ExplorerTopic topic)
    {
        return static_cast<int> (ExplorerWalkthroughTopics::GetTopic (topic).steps.size());
    }

    static DxuiKeyEvent  KeyDown (WPARAM vk)
    {
        DxuiKeyEvent  ev;



        ev.kind = DxuiKeyEventKind::Down;
        ev.vk   = vk;

        return ev;
    }
};
