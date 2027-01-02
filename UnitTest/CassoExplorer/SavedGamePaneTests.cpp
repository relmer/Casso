#include "Pch.h"
#include "ExplorerWindowPartsRig.h"
#include "../Dxui/MockDxuiTheme.h"
#include "../EmuTests/InfocomSaveBuilder.h"
#include "../FileTypes/WizardryScenarioBuilder.h"
#include "FileTypes/WizardryScenario.h"
#include "Machines/Apple2/Common/PascalVolume.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





////////////////////////////////////////////////////////////////////////////////
//
//  SavedGamePaneTests
//
//  The switch between a disk's saved game and the disk in the preview pane,
//  run through ExplorerWindowParts with no window, over disks built in
//  memory on the rig's in-memory host. One rig is opened for every case, as
//  opening it is the slow part.
//
////////////////////////////////////////////////////////////////////////////////

TEST_CLASS (SavedGamePaneTests)
{
public:

    using Rig = ExplorerWindowPartsRig;

    static constexpr const wchar_t *  kDisks     = L"C:\\Disks";
    static constexpr size_t           kDiskBytes = 143360;


    //  A blank Pascal disk with one data file on it: the built scenario, its
    //  character dead at (1, 0) on level 1, so the level has a map.
    static std::vector<Byte> MakePascalDisk (const char * name)
    {
        std::vector<Byte>  disk      (kDiskBytes, 0);
        std::vector<Byte>  next;
        FilePayload        payload;
        size_t             character = WizardryScenarioBuilder::kCharacterBlock * WizardryScenario::kBlockBytes;



        PascalVolume::WriteBlank ("WIZ", PascalVolume::MakeDate (1981, 9, 1), disk);

        payload.bytes = WizardryScenarioBuilder::MakeScenario();
        payload.type  = PascalVolume::kKindData;

        WizardryScenarioBuilder::PutWord (payload.bytes, character + 40,  5);
        WizardryScenarioBuilder::PutWord (payload.bytes, character + 200, 1);
        WizardryScenarioBuilder::PutWord (payload.bytes, character + 202, 0);
        WizardryScenarioBuilder::PutWord (payload.bytes, character + 204, 1);

        AssertSucceeded (PascalVolume (disk).Write (FilePath::Parse (name), payload, next));

        return next;
    }


    static void Select (Rig & rig, const wchar_t * name)
    {
        Assert::IsTrue (rig.parts->listPane.SelectRowNamed (name), name);
        rig.parts->preview.FillPreview();
        rig.parts->layout.RecomputeLayout();
    }


    //  Moves the pointer down the text, a few pixels a step, until the tip of a
    //  map square with something on it is requested, and scrolls a notch of the
    //  wheel at a time to the maps, which are below the roster. False when no
    //  tip is requested by the end of the text.
    static bool HoverOverTheMap (Rig & rig, POINT & outPoint)
    {
        RECT            bounds = rig.parts->preview.GetText().GetControl()->GetBounds();
        DxuiMouseEvent  move;
        DxuiMouseEvent  wheel;
        bool            shown  = false;
        bool            moved  = true;
        int             top    = 0;
        DxuiTextView  * view   = dynamic_cast<DxuiTextView *> (rig.parts->preview.GetText().GetControl());
        MockDxuiTheme   theme;



        //  The rig has no theme, so the text is measured here, as a paint
        //  measures it.
        view->Measure (*rig.window.GetTextRenderer(), theme);
        move.kind         = DxuiMouseEventKind::Move;
        wheel.kind        = DxuiMouseEventKind::Wheel;
        wheel.wheelDelta  = -1.0f;
        wheel.positionDip = POINT { bounds.left + 40, (bounds.top + bounds.bottom) / 2 };

        while (!shown && moved)
        {
            for (LONG y = bounds.top; !shown && y < bounds.bottom; y += 4)
            {
                move.positionDip = POINT { bounds.left + 40, y };
                rig.parts->input.HandleMouse (move);
                shown    = rig.parts->tips.GetOwner() == ExplorerTips::TipOwner::Preview && !rig.parts->tips.GetTooltip().GetSwatches().empty();
                outPoint = move.positionDip;
            }

            if (!shown)
            {
                top = view->GetTopLine();
                rig.parts->input.HandleMouse (wheel);
                moved = view->GetTopLine() != top;
            }
        }

        return shown;
    }


    TEST_METHOD (SavedGameSwitch_ForEachKindOfDisk)
    {
        Rig    rig;
        RECT   disk  = {};
        POINT  onMap = {};



        rig.prefs.previewVisible = true;
        rig.SeedBytes (MakePascalDisk ("SCENARIO.DATA"), L"C:\\Disks\\scenario.dsk");
        rig.SeedBytes (MakePascalDisk ("NOTES.DATA"),    L"C:\\Disks\\notes.dsk");
        rig.SeedBytes (InfocomSaveBuilder::MakeDisk (InfocomSaveBuilder::MakeMemory (0), 2), L"C:\\Disks\\zork-save.dsk");
        rig.browser.GetTreeModel().SetKnownFolders ({ kDisks });
        rig.browser.GetTreeModel().SetDrives ({});
        rig.browser.GetTreeModel().SetDirectoryProbe ([] (const std::wstring & path) { return _wcsicmp (path.c_str(), kDisks) == 0; });
        rig.Open();
        rig.browser.GetNavigator().NavigateToLocation (Location::MakeHostFolder (kDisks));
        rig.parts->listPane.FillList();

        //  A Wizardry scenario disk: the switch on Saved game, the game under
        //  it, and no thumbnail.
        Select (rig, L"scenario.dsk");

        Assert::IsTrue   (rig.parts->preview.GetSections().IsVisible(), L"The switch is shown");
        Assert::AreEqual (0, rig.parts->preview.GetSections().GetSelected(), L"on Saved game");
        Assert::IsFalse  (rig.parts->preview.GetThumbnail().IsShown(), L"with no thumbnail");
        Assert::IsTrue   (rig.parts->preview.GetContentRect().top >= rig.parts->preview.GetSections().GetBounds().bottom, L"and the game below the switch");
        Assert::IsTrue   (rig.browser.GetPreviewer().GetPreview().kind == PreviewContent::Kind::Document);

        //  The disk has no other views, so Edit characters is first on the
        //  toolbar, with no View as.
        Assert::IsTrue   (rig.parts->preview.GetBarCommandIds() == std::vector<int> { CassoExplorerCommands::kEditCharacters, CassoExplorerCommands::kCopyPreview, CassoExplorerCommands::kSavePreviewAs, CassoExplorerCommands::kExpandPreview });
        Assert::AreEqual ((int) CassoExplorerCommands::kEditCharacters, rig.parts->preview.GetToolbar().GetEntryCommandId (0));

        //  It is on the bar at the pane's minimum width, where the others don't
        //  all fit.
        (void) rig.parts->preview.GetToolbar().PlanForWidth (ExplorerLayout::kMinPreviewWidthDip, DxuiDpiScaler());
        Assert::IsFalse  (rig.parts->preview.GetToolbar().IsInSeeMore (CassoExplorerCommands::kEditCharacters), L"Edit characters is on the bar");
        Assert::IsFalse  (rig.parts->preview.GetToolbar().IsInSeeMore (CassoExplorerCommands::kExpandPreview),  L"with Expand");
        rig.parts->layout.RecomputeLayout();

        //  The map: a tip for the square under the pointer, and
        //  the four-way arrow over it, as a drag pans it.
        Assert::IsTrue   (HoverOverTheMap (rig, onMap), L"A tip over the map");
        Assert::IsFalse  (rig.parts->tips.GetTooltip().IsPending(), L"put up at once, with no delay to wait out");
        Assert::IsFalse  (rig.parts->tips.GetTooltip().GetSwatches().empty(), L"with a color sample beside its lines");
        Assert::IsTrue   (rig.parts->preview.GetText().GetCursorForPoint (onMap) == IDC_SIZEALL, L"The four-way arrow over the map");

        //  A click on Disk: the catalog, and the switch above it.
        disk      = rig.parts->preview.GetSections().GetBounds();
        disk.left = (disk.left + disk.right) / 2;
        rig.Click (disk);

        Assert::AreEqual (1, rig.parts->preview.GetSections().GetSelected(), L"Disk is selected");
        Assert::IsTrue   (rig.browser.GetPreviewer().GetPreview().kind == PreviewContent::Kind::Catalog, L"and the disk's catalog shown");
        Assert::IsTrue   (rig.parts->preview.GetSections().IsVisible(), L"and the switch above it");

        //  Disk is selected for the next disk with a saved game too: the Infocom
        //  save disk's details.
        Select (rig, L"zork-save.dsk");

        Assert::IsTrue   (rig.parts->preview.GetSections().IsVisible(), L"An Infocom save disk has the switch");
        Assert::AreEqual (1, rig.parts->preview.GetSections().GetSelected());
        Assert::IsTrue   (rig.browser.GetPreviewer().GetPreview().kind == PreviewContent::Kind::Details);

        //  A disk with no saved game has no switch.
        Select (rig, L"notes.dsk");

        Assert::IsFalse  (rig.parts->preview.GetSections().IsVisible(), L"No switch without a saved game");
    }


    //  Casso Explorer opens its saved tabs before its first layout, so a
    //  preview with tables is laid out before its text has any lines.
    TEST_METHOD (Open_WithASavedGameSelectedInASavedTab_FillsTheText)
    {
        Rig                rig;
        BrowserModel::Tab  tab;
        DxuiTextView     * view = nullptr;



        tab.location  = Location::MakeHostFolder (kDisks);
        tab.selection = { L"0:scenario.dsk" };

        rig.prefs.previewVisible = true;
        rig.app.request.tabs     = { tab };
        rig.SeedBytes (MakePascalDisk ("SCENARIO.DATA"), L"C:\\Disks\\scenario.dsk");
        rig.browser.GetTreeModel().SetKnownFolders ({ kDisks });
        rig.browser.GetTreeModel().SetDrives ({});
        rig.browser.GetTreeModel().SetDirectoryProbe ([] (const std::wstring & path) { return _wcsicmp (path.c_str(), kDisks) == 0; });
        rig.Open();

        view = dynamic_cast<DxuiTextView *> (rig.parts->preview.GetText().GetControl());

        Assert::IsTrue  (rig.browser.GetPreviewer().GetPreview().kind == PreviewContent::Kind::Document, L"The saved game is in the preview");
        Assert::IsFalse (view->GetRows().empty(), L"and its rows in the text");
    }
};
