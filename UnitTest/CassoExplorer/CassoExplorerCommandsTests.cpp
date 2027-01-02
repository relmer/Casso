#include "Pch.h"
#include "CassoExplorer/CassoExplorerCommands.h"
#include "CassoExplorer/Model/ExplorerWalkthroughTopics.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





////////////////////////////////////////////////////////////////////////////////
//
//  CassoExplorerCommandsTests
//
//  The menu the table builds, the keys that reach commands, and that every
//  command's state and action come from the handlers with its own id.
//
////////////////////////////////////////////////////////////////////////////////

TEST_CLASS (CassoExplorerCommandsTests)
{
public:

    TEST_METHOD (Menu_HasFiveTitlesWithTheirRows)
    {
        CassoExplorerCommands               commands ({});
        std::vector<DxuiMenuBarItem>  items = commands.BuildMenuItems();

        Assert::AreEqual ((size_t) 5, items.size());
        Assert::AreEqual (std::wstring (L"&File"), items[0].label);
        Assert::AreEqual (std::wstring (L"&Edit"), items[1].label);
        Assert::AreEqual (std::wstring (L"&Help"), items[4].label);

        Assert::IsTrue (items[2].submenu[1].kind == DxuiPopupMenuItem::Kind::Separator);
        Assert::AreEqual ((int) CassoExplorerCommands::kTogglePreview, items[2].submenu[2].command->id);
        Assert::AreEqual (std::wstring (L"Alt+P"), items[2].submenu[2].command->accelerator);
    }


    //  Help starts with Walkthroughs: the general walkthrough, a separator,
    //  and every other topic. Each row dispatches its topic's id, and none is
    //  allowed in a picker.
    TEST_METHOD (Help_HasAWalkthroughsSubmenuOfEveryTopic)
    {
        std::vector<int>                                   dispatched;
        CassoExplorerCommands                              commands ({ [&dispatched] (int id) { dispatched.push_back (id); }, {}, {} });
        std::vector<DxuiMenuBarItem>                       items    = commands.BuildMenuItems();
        const DxuiPopupMenuItem                          & help     = items[4].submenu[0];
        std::span<const ExplorerWalkthroughTopics::Topic>  topics   = ExplorerWalkthroughTopics::GetTopics();



        Assert::IsTrue   (help.kind == DxuiPopupMenuItem::Kind::Submenu);
        Assert::AreEqual ((int) CassoExplorerCommands::kWalkthroughs, help.command->id);
        Assert::IsTrue   (items[4].submenu[1].kind == DxuiPopupMenuItem::Kind::Separator);
        Assert::AreEqual (topics.size() + 1, help.children.size());
        Assert::IsTrue   (help.children[1].kind == DxuiPopupMenuItem::Kind::Separator);

        for (size_t i = 0; i < topics.size(); i++)
        {
            const DxuiPopupMenuItem  & row = help.children[(i == 0) ? 0 : i + 1];

            Assert::AreEqual ((int) CassoExplorerCommands::kWalkthroughFirst + (int) topics[i].id, row.command->id);
            Assert::AreEqual (std::wstring (topics[i].menuLabel), row.command->label);
            Assert::IsFalse  (CassoExplorerCommands::IsAllowedInPicker (row.command->id, false));

            row.command->dispatch();
        }

        Assert::AreEqual (topics.size(), dispatched.size());
        Assert::AreEqual ((int) CassoExplorerCommands::kWalkthroughFirst + (int) ExplorerTopic::DriveTest, dispatched.back());
        Assert::IsFalse  (CassoExplorerCommands::IsAllowedInPicker (CassoExplorerCommands::kWalkthroughs, false));
    }


    //  Copy and select all display their keystrokes in the menu but are not in
    //  the key table: DxuiCommandRouter handles them for the focused pane.
    TEST_METHOD (Keys_CopyAndSelectAllAreLeftToTheFocusedPane)
    {
        Assert::AreEqual (0, CassoExplorerCommands::TranslateKey (WPARAM ('C'), true, false, false));
        Assert::AreEqual (0, CassoExplorerCommands::TranslateKey (WPARAM ('A'), true, false, false));
        Assert::AreEqual ((int) CassoExplorerCommands::kGoToOffset,
                          CassoExplorerCommands::TranslateKey (WPARAM ('G'), true, false, false));
    }


    TEST_METHOD (Handlers_ReceiveTheCommandsOwnId)
    {
        std::vector<int>  dispatched;
        CassoExplorerCommands   commands ({
            [&dispatched] (int id) { dispatched.push_back (id); },
            []            (int id) { return id != CassoExplorerCommands::kBack; },
            []            (int id) { return id == CassoExplorerCommands::kThemeDark; } });

        commands.Find (CassoExplorerCommands::kRefresh)->dispatch();

        Assert::AreEqual ((size_t) 1, dispatched.size());
        Assert::AreEqual ((int) CassoExplorerCommands::kRefresh, dispatched[0]);

        Assert::IsFalse (commands.Find (CassoExplorerCommands::kBack)->IsEnabled());
        Assert::IsTrue  (commands.Find (CassoExplorerCommands::kUp)->IsEnabled());
        Assert::IsTrue  (commands.Find (CassoExplorerCommands::kThemeDark)->IsChecked());
        Assert::IsFalse (commands.Find (CassoExplorerCommands::kThemeLight)->IsChecked());
    }


    TEST_METHOD (MissingHandlers_LeaveRowsEnabledAndInert)
    {
        CassoExplorerCommands  commands ({});

        commands.Find (CassoExplorerCommands::kExit)->dispatch();

        Assert::IsTrue  (commands.Find (CassoExplorerCommands::kExit)->IsEnabled());
        Assert::IsFalse (commands.Find (CassoExplorerCommands::kTogglePreview)->IsChecked());
        Assert::IsTrue  (commands.Find (12345) == nullptr);
    }


    TEST_METHOD (TranslateKey_MatchesModifiersExactly)
    {
        Assert::AreEqual ((int) CassoExplorerCommands::kRefresh,       CassoExplorerCommands::TranslateKey (VK_F5,   false, false, false));
        Assert::AreEqual ((int) CassoExplorerCommands::kTogglePreview, CassoExplorerCommands::TranslateKey ('P',     false, true,  false));
        Assert::AreEqual ((int) CassoExplorerCommands::kBack,          CassoExplorerCommands::TranslateKey (VK_LEFT, false, true,  false));
        Assert::AreEqual (0, CassoExplorerCommands::TranslateKey ('P',     false, false, false));
        Assert::AreEqual (0, CassoExplorerCommands::TranslateKey (VK_LEFT, false, false, false));
        Assert::AreEqual (0, CassoExplorerCommands::TranslateKey (VK_F5,   true,  false, false));
    }


    TEST_METHOD (Toolbar_ShowsNavigationAndCommandBarShowsExplorersCommands)
    {
        CassoExplorerCommands                  commands ({});
        std::vector<DxuiToolbar::Entry>  nav      = commands.BuildToolbarEntries();
        std::vector<DxuiToolbar::Entry>  bar      = commands.BuildCommandBarEntries();
        std::vector<int>                 ids;

        //  The address row: Back, Forward, Up and Refresh, one group of icons.
        Assert::AreEqual ((size_t) 4, nav.size());
        Assert::AreEqual ((int) CassoExplorerCommands::kBack, nav[0].command->id);

        for (const DxuiToolbar::Entry & entry : nav)
        {
            Assert::IsTrue   (entry.iconOnly, L"The navigation buttons are icons alone");
            Assert::AreEqual (nav[0].group, entry.group, L"in one evenly spaced group");
        }

        for (const DxuiToolbar::Entry & entry : bar)
        {
            ids.push_back (entry.command->id);

            Assert::IsNotNull (entry.command->glyph);
            Assert::AreNotEqual ((int) CassoExplorerCommands::kNewTab, entry.command->id, L"A new tab opens from the tab strip");
            Assert::IsFalse   (entry.command->tip.empty());
        }

        //  The command bar, in Explorer's order, then the theme and the preview
        //  toggle at the far end.
        Assert::IsTrue (ids == std::vector<int> { CassoExplorerCommands::kNew,
                                                  CassoExplorerCommands::kCutItems, CassoExplorerCommands::kCopyItems, CassoExplorerCommands::kPasteItems,
                                                  CassoExplorerCommands::kRenameItem, CassoExplorerCommands::kShareItems, CassoExplorerCommands::kDeleteItems,
                                                  CassoExplorerCommands::kSort, CassoExplorerCommands::kView, CassoExplorerCommands::kAddLink,
                                                  CassoExplorerCommands::kAbout, CassoExplorerCommands::kOptions, CassoExplorerCommands::kTheme,
                                                  CassoExplorerCommands::kTogglePreview });

        for (size_t i = 1; i < 7; i++)
        {
            Assert::IsTrue   (bar[i].iconOnly, L"The clipboard, Rename, Share and Delete are icons alone");
            Assert::AreEqual (bar[1].group, bar[i].group);
        }

        Assert::IsTrue  (bar[0].kind == DxuiToolbar::Kind::DropDown, L"New opens its choices");
        Assert::IsTrue  (bar[7].kind == DxuiToolbar::Kind::DropDown && bar[8].kind == DxuiToolbar::Kind::DropDown);
        Assert::IsTrue  (bar[9].seeMoreOnly && bar[10].seeMoreOnly && bar[11].seeMoreOnly, L"Add a CassoLink machine, About and Options live in See more");
        Assert::IsTrue  (bar[12].trailing && bar[13].trailing, L"The theme and the preview toggle sit at the far end");
        Assert::IsFalse (bar[8].trailing);

        //  An archive's Extract all follows View, as Explorer's does.
        bar = commands.BuildCommandBarEntries (CassoExplorerCommands::CommandBarExtra::Archive);

        Assert::AreEqual ((int) CassoExplorerCommands::kView,       bar[8].command->id);
        Assert::AreEqual ((int) CassoExplorerCommands::kExtractAll, bar[9].command->id);
        Assert::IsFalse  (bar[9].iconOnly, L"with its label");

        //  A linked Apple's Refresh, then its drive's disk read and written,
        //  after View.
        bar = commands.BuildCommandBarEntries (CassoExplorerCommands::CommandBarExtra::AppleDrive);

        Assert::AreEqual ((int) CassoExplorerCommands::kRefresh,             bar[9].command->id);
        Assert::AreEqual ((int) CassoExplorerCommands::kReadDiskToImage,     bar[10].command->id);
        Assert::AreEqual ((int) CassoExplorerCommands::kWriteImageToDisk,    bar[11].command->id);
        Assert::AreEqual ((int) CassoExplorerCommands::kCancelLinkOperation, bar[12].command->id);

        //  The disk inspector's Inspect after View, and Compare after it for
        //  two images.
        bar = commands.BuildCommandBarEntries (CassoExplorerCommands::CommandBarExtra::DiskImage);

        Assert::AreEqual ((int) CassoExplorerCommands::kInspectDiskImage, bar[9].command->id);
        Assert::IsFalse  (bar[9].iconOnly);
        Assert::IsTrue   (bar[9].vectorIcon != nullptr);
        Assert::IsTrue   (bar[10].seeMoreOnly, L"no Compare for one image");

        bar = commands.BuildCommandBarEntries (CassoExplorerCommands::CommandBarExtra::DiskImagePair);

        Assert::AreEqual ((int) CassoExplorerCommands::kInspectDiskImage,  bar[9].command->id);
        Assert::AreEqual ((int) CassoExplorerCommands::kCompareDiskImages, bar[10].command->id);
        Assert::IsTrue   (bar[10].vectorIcon != nullptr);
    }



    //  The monitor button's icon and tooltip depend on its checked state.
    TEST_METHOD (MonitorButton_IsCheckedInColor)
    {
        CassoExplorerCommands::Handlers  handlers;
        bool                             isColor = false;



        handlers.isChecked = [&isColor] (int id) { return id == CassoExplorerCommands::kPictureMonitor && isColor; };

        CassoExplorerCommands  commands (handlers);

        Assert::IsFalse (commands.Find (CassoExplorerCommands::kPictureMonitor)->IsChecked());

        isColor = true;
        Assert::IsTrue (commands.Find (CassoExplorerCommands::kPictureMonitor)->IsChecked());
    }



    //  Each preview bar has its own commands: a listing's address toggle, the
    //  hex view's Disassemble, Go to and search, or a double hi-res picture's two forms,
    //  which are a choice of one, and Save as PNG, which any other picture has alone.
    TEST_METHOD (PreviewBars_HaveTheirOwnCommands)
    {
        CassoExplorerCommands  commands ({});

        Assert::IsTrue (CassoExplorerCommands::GetPreviewToolbarCommandIds (CassoExplorerCommands::kPreviewBarListing) == std::vector<int> { CassoExplorerCommands::kViewAs, CassoExplorerCommands::kLineAddresses, CassoExplorerCommands::kCrossReference, CassoExplorerCommands::kCopyPreview, CassoExplorerCommands::kSavePreviewAs, CassoExplorerCommands::kExpandPreview });
        Assert::IsTrue (CassoExplorerCommands::GetPreviewToolbarCommandIds (CassoExplorerCommands::kPreviewBarHex)     == std::vector<int> { CassoExplorerCommands::kViewAs, CassoExplorerCommands::kGoToOffset, CassoExplorerCommands::kFind, CassoExplorerCommands::kCopyPreview, CassoExplorerCommands::kSavePreviewAs, CassoExplorerCommands::kExpandPreview });
        Assert::IsTrue (CassoExplorerCommands::GetPreviewToolbarCommandIds (CassoExplorerCommands::kPreviewBarPicture) == std::vector<int> { CassoExplorerCommands::kViewAs, CassoExplorerCommands::kPictureMonitor, CassoExplorerCommands::kPictureCrt, CassoExplorerCommands::kCopyPreview, CassoExplorerCommands::kSavePreviewAs, CassoExplorerCommands::kExpandPreview });
        Assert::IsTrue (CassoExplorerCommands::GetPreviewToolbarCommandIds (CassoExplorerCommands::kPreviewBarSave)    == std::vector<int> { CassoExplorerCommands::kViewAs, CassoExplorerCommands::kPictureCrt, CassoExplorerCommands::kCopyPreview, CassoExplorerCommands::kSavePreviewAs, CassoExplorerCommands::kExpandPreview });
        Assert::IsTrue (CassoExplorerCommands::GetPreviewToolbarCommandIds (CassoExplorerCommands::kPreviewBarText)    == std::vector<int> { CassoExplorerCommands::kViewAs, CassoExplorerCommands::kTextEncoding, CassoExplorerCommands::kCopyPreview, CassoExplorerCommands::kSavePreviewAs, CassoExplorerCommands::kExpandPreview });
        Assert::IsTrue (CassoExplorerCommands::GetPreviewToolbarCommandIds (CassoExplorerCommands::kPreviewBarRecords) == std::vector<int> { CassoExplorerCommands::kViewAs, CassoExplorerCommands::kTextEncoding, CassoExplorerCommands::kRecordLength, CassoExplorerCommands::kCopyPreview, CassoExplorerCommands::kSavePreviewAs, CassoExplorerCommands::kExpandPreview });
        Assert::IsTrue (CassoExplorerCommands::GetPreviewToolbarCommandIds (CassoExplorerCommands::kPreviewBarSheet)   == std::vector<int> { CassoExplorerCommands::kViewAs, CassoExplorerCommands::kSheetValues, CassoExplorerCommands::kSheetFormulas, CassoExplorerCommands::kCopyPreview, CassoExplorerCommands::kSavePreviewAs, CassoExplorerCommands::kExpandPreview });
        Assert::IsTrue (CassoExplorerCommands::GetPreviewToolbarCommandIds (CassoExplorerCommands::kPreviewBarRoster)  == std::vector<int> { CassoExplorerCommands::kViewAs, CassoExplorerCommands::kEditCharacters, CassoExplorerCommands::kCopyPreview, CassoExplorerCommands::kSavePreviewAs, CassoExplorerCommands::kExpandPreview });
        Assert::IsTrue (CassoExplorerCommands::GetPreviewToolbarCommandIds (CassoExplorerCommands::kPreviewBarNone)          == std::vector<int> { CassoExplorerCommands::kViewAs, CassoExplorerCommands::kCopyPreview, CassoExplorerCommands::kSavePreviewAs, CassoExplorerCommands::kExpandPreview });
        Assert::IsTrue (CassoExplorerCommands::GetPreviewToolbarCommandIds (CassoExplorerCommands::kPreviewBarNone, true)    == std::vector<int> { CassoExplorerCommands::kPreviousFile, CassoExplorerCommands::kNextFile, CassoExplorerCommands::kViewAs, CassoExplorerCommands::kCopyPreview, CassoExplorerCommands::kSavePreviewAs, CassoExplorerCommands::kExpandPreview });

        //  A preview with no other views has no View as.
        Assert::IsTrue (CassoExplorerCommands::GetPreviewToolbarCommandIds (CassoExplorerCommands::kPreviewBarRoster, false, false) == std::vector<int> { CassoExplorerCommands::kEditCharacters, CassoExplorerCommands::kCopyPreview, CassoExplorerCommands::kSavePreviewAs, CassoExplorerCommands::kExpandPreview });

        Assert::IsTrue (commands.Find (CassoExplorerCommands::kPictureMonochrome)->radio);
        Assert::IsTrue (commands.Find (CassoExplorerCommands::kPictureColor)->radio);
        Assert::IsFalse (commands.Find (CassoExplorerCommands::kSavePicture)->radio);
        Assert::IsTrue (commands.Find (CassoExplorerCommands::kCharsetMacOsRoman)->radio);
        Assert::IsFalse (commands.Find (CassoExplorerCommands::kRecordLength)->radio);
        Assert::IsTrue (commands.Find (CassoExplorerCommands::kSheetFormulas)->radio);
    }};
