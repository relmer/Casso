#include "Pch.h"

#include "Ui/DiskInspector/Components/EditingPart.h"
#include "Ui/DiskInspector/EditBar.h"
#include "Ui/DiskInspector/Components/InspectorMenus.h"
#include "Ui/DiskInspector/Components/InspectorMetrics.h"
#include "Ui/DiskInspector/Components/InspectorSession.h"
#include "Ui/DiskInspector/Components/InspectorToolbar.h"
#include "Ui/DiskInspector/Components/PlatterCorners.h"
#include "Ui/DiskInspector/Components/TrackColumn.h"
#include "Ui/DiskInspector/PlatterView.h"
#include "FakeDrivelessHost.h"
#include "FakeInspectorHost.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





////////////////////////////////////////////////////////////////////////////////
//
//  InspectorComponentTests
//
//  The disk inspector's components, each created on a fake window (FR-162):
//  the view selector's views and order (FR-160), the overlay chips
//  (FR-031, FR-163), the Go menu's rows (FR-158, FR-164) and the Timing
//  mode on a disk with no flux tracks (FR-023).
//
////////////////////////////////////////////////////////////////////////////////





TEST_CLASS (InspectorComponentTests)
{
public:

    static std::wstring DescribeViews (const vector<TrackColumn::View> & views)
    {
        std::wstring  text;



        for (const TrackColumn::View & view : views)
        {
            text += std::wstring (view.label) + L";";
        }

        return text;
    }



    static InspectorCommands::Command MakeCommand (LPCWSTR label)
    {
        InspectorCommands::Command  command = std::make_shared<DxuiCommand>();



        command->label = label;
        return command;
    }



    TEST_METHOD (TheViewSelectorListsThePresentViewsInOrder)
    {
        InspectorSession   session;
        FakeInspectorHost  host;
        TrackColumn        column (session, host);



        column.Create();

        Assert::AreEqual (std::wstring (L"Files;Sectors;Tracks;Image;Nibbles;"), DescribeViews (column.GetShownViews()),
                          L"no issues, no flux tracks, no comparison and no hits");
        Assert::AreEqual (std::wstring (L"Issues;Files;Sectors;Tracks;Image;Nibbles;Flux;Differences;Find results;"), DescribeViews (TrackColumn::GetAllViews()));
    }



    TEST_METHOD (AViewThatIsNotPresentGivesWayToSectors)
    {
        InspectorSession   session;
        FakeInspectorHost  host;
        TrackColumn        column (session, host);



        column.Create();
        session.context.hasDisk = true;
        session.isDiskGroup     = true;
        session.diskTab         = kTabFindings;

        column.Update();

        Assert::AreEqual (static_cast<size_t> (1), host.trackTabs.size(), L"Issues is not present without issues");
        Assert::AreEqual (static_cast<int> (kTabSectorData), host.trackTabs.back());
    }



    TEST_METHOD (TheScansChipTurnsTheOverlayOnAndIsSaved)
    {
        InspectorSession    session;
        FakeInspectorHost   host;
        PlatterView       * platter = host.panel.CreateChild<PlatterView> (session.context);
        PlatterCorners      corners (session, host, *platter);
        DiskInspectorPrefs  prefs;



        corners.Create();
        corners.SetOverlay (PlatterOverlay::Scans, true);

        Assert::IsTrue  (session.context.isScansOverlay);
        Assert::IsTrue  (corners.IsOverlayOn (PlatterOverlay::Scans));
        Assert::IsFalse (corners.IsOverlayOn (PlatterOverlay::Reads), L"each overlay is its own");

        corners.GetPrefs (prefs);
        Assert::IsTrue (prefs.isScans);

        prefs.isScans = false;
        corners.ApplyPrefs (prefs);
        Assert::IsFalse (session.context.isScansOverlay);
    }



    TEST_METHOD (TheTiltButtonReturnsToSixtyPercentUntilAnotherTiltIsSet)
    {
        InspectorSession    session;
        FakeInspectorHost   host;
        PlatterView       * platter = host.panel.CreateChild<PlatterView> (session.context);
        PlatterCorners      corners (session, host, *platter);



        corners.Create();

        corners.Update();
        Assert::AreEqual (InspectorViewModel::kMaxTilt * 0.6, corners.GetLastTilt(), 1e-9, L"flat, so the default");

        session.model.SetTilt (0.1);
        corners.Update();
        Assert::AreEqual (0.1, corners.GetLastTilt(), 1e-9, L"any tilt set is the one to return to");

        session.model.SetTilt (0.0);
        corners.Update();
        Assert::AreEqual (0.1, corners.GetLastTilt(), 1e-9, L"flat is not a tilt to return to");
    }



    TEST_METHOD (BackAndForwardHeadTheGoMenu)
    {
        InspectorSession   session;
        FakeInspectorHost  host;
        InspectorCommands  commands;
        int                back    = -1;
        int                forward = -1;
        int                goTo    = -1;



        commands.back    = MakeCommand (L"&Back");
        commands.forward = MakeCommand (L"For&ward");
        commands.goTo    = MakeCommand (L"&Go to...");

        InspectorMenus  menus (session, host, commands);

        menus.Create();

        for (const DxuiMenuBarItem & menu : menus.GetMenuBar().GetItems())
        {
            for (int row = 0; row < static_cast<int> (menu.submenu.size()); row++)
            {
                const DxuiPopupMenuItem &  item = menu.submenu[static_cast<size_t> (row)];

                back    = (item.command == commands.back)    ? row : back;
                forward = (item.command == commands.forward) ? row : forward;
                goTo    = (item.command == commands.goTo)    ? row : goTo;
            }
        }

        Assert::AreEqual (0, back);
        Assert::AreEqual (1, forward);
        Assert::AreEqual (3, goTo, L"after a separator");
    }



    TEST_METHOD (AnImageFileHasItsWriteProtectCausesBesideApply)
    {
        InspectorSession           session;
        FakeDrivelessHost          drives;
        std::shared_ptr<DiskCopy>  copy = std::make_shared<DiskCopy>();



        session.host = &drives;
        Assert::AreEqual (std::wstring (L"Only the image this window opened can be changed"), EditingPart::GetApplyBlock (session));

        session.analysis.copy = copy;
        Assert::IsTrue (EditingPart::GetApplyBlock (session).empty(), L"a writable file can be changed");

        copy->writeProtect.readOnlyFile     = true;
        copy->writeProtect.noPermission     = true;
        copy->writeProtect.checksumMismatch = true;
        Assert::AreEqual (std::wstring (L"Write-protected: the file is read-only; Casso Explorer cannot write the file; the image's checksum does not match its contents"),
                          EditingPart::GetApplyBlock (session), L"each cause in FR-102 for Casso Explorer");
    }



    TEST_METHOD (ASecondImageInADriveIsNotEdited)
    {
        struct OneDriveHost : public FakeDrivelessHost
        {
            int  FindDriveOf (const std::wstring & path) const override { return (path == L"C:\\Disks\\Mounted.dsk") ? 0 : -1; }
        };

        OneDriveHost      host;
        DiskCopy          copy;
        ComparisonSource  mounted { ComparisonSourceKind::ImageFile, 0, L"C:\\Disks\\Mounted.dsk" };
        ComparisonSource  other   { ComparisonSourceKind::ImageFile, 0, L"C:\\Disks\\Other.dsk" };



        Assert::IsTrue   (EditingPart::GetBEditBlock (other, &copy, host).empty());
        Assert::AreEqual (std::wstring (L"The second image is in a drive; edit it in that drive's inspector"), EditingPart::GetBEditBlock (mounted, &copy, host));
    }



    TEST_METHOD (ALongNoteHasRowsBelowTheEditControls)
    {
        EditBar        bar;
        EditBarState   state;
        DxuiDpiScaler  scaler;
        int            widthPx = 800;
        int            rowPx   = scaler.ToPx (EditBar::kRowDip);
        int            rows    = 0;



        state.isEditing     = true;
        state.hasSectorEdit = true;
        state.bytes         = 1;
        state.sectors       = 1;
        bar.SetState (state);
        rows = bar.GetRowCount (widthPx, scaler);

        state.note = L"Not saved: the file could not be written. mist.dsk is write-protected. Clear its read-only attribute. Nothing was written.";
        bar.SetState (state);
        bar.Layout ({ 0, 0, widthPx, bar.GetHeightPx (widthPx, scaler) }, scaler);

        Assert::IsTrue   (bar.GetRowCount (widthPx, scaler) > rows, L"the note is placed below the controls");
        Assert::AreEqual (bar.GetRowCount (widthPx, scaler) * rowPx, bar.GetHeightPx (widthPx, scaler));

        state.note = L"Saving...";
        bar.SetState (state);
        Assert::AreEqual (rows, bar.GetRowCount (widthPx, scaler), L"a short note fits beside the controls");
    }



    TEST_METHOD (TheEditRowIsThereWhetherOrNotASectorIsEdited)
    {
        EditBar        bar;
        EditBarState   state;
        DxuiDpiScaler  scaler;
        int            widthPx  = 800;
        int            heightPx = 0;
        RECT           anchor   = {};



        bar.SetState (state);
        heightPx = bar.GetHeightPx (widthPx, scaler);
        Assert::AreEqual (scaler.ToPx (EditBar::kRowDip), heightPx, L"the row is reserved before editing");

        state.isEditing     = true;
        state.hasSectorEdit = true;
        state.bytes         = 1;
        state.sectors       = 1;
        state.canApply      = true;
        bar.SetState (state);
        bar.Layout ({ 0, 0, widthPx, bar.GetHeightPx (widthPx, scaler) }, scaler);

        Assert::AreEqual (heightPx, bar.GetHeightPx (widthPx, scaler), L"the bar's height is constant");
        Assert::AreEqual (std::wstring (L"Write a new data checksum for the sector's new bytes"), bar.GetTip ({ 4, heightPx / 2 }, anchor), L"the checksum option is at the left end");

        for (int x = 0; x < widthPx; x += 4)
        {
            Assert::IsTrue (bar.GetTip ({ x, heightPx / 2 }, anchor).find (L"Save") == std::wstring::npos, L"saving is on the menus");
        }

        state.hasSectorEdit = false;
        bar.SetState (state);
        Assert::AreEqual (std::wstring (L"Available once a byte of the selected sector is changed"), bar.GetTip ({ 4, heightPx / 2 }, anchor), L"a disk image with checksums, before an edit");
    }



    TEST_METHOD (TimingIsDisabledOnADiskWithNoFluxTracks)
    {
        InspectorSession    session;
        FakeInspectorHost   host;
        FakeDrivelessHost   drives;
        InspectorCommands   commands;
        DiskInspectorPrefs  prefs;
        DxuiDpiScaler       scaler;
        RECT                anchor = {};
        int                 margin = scaler.ToPx (InspectorMetrics::kMarginDip);



        commands.goTo = MakeCommand (L"&Go to...");
        commands.find = MakeCommand (L"&Find...");
        session.host  = &drives;

        InspectorToolbar  toolbar (session, host, commands);

        toolbar.Create();
        toolbar.Layout ({ 0, 0, 800, 40 }, scaler);
        session.context.hasDisk = true;

        toolbar.SetTimingMode (true);
        toolbar.Update();
        Assert::IsFalse  (toolbar.HasTiming());
        Assert::IsFalse  (session.context.isTimingMode, L"no flux tracks, so the platter stays in Structure mode");
        Assert::AreEqual (std::wstring (L"Timing is only available for WOZ 2.1 images that include flux data"),
                          toolbar.GetTip ({ margin + 120, 20 }, anchor));

        toolbar.GetPrefs (prefs);
        Assert::IsTrue (prefs.isTimingMode, L"the prefs have Timing");

        session.analysis.summary.fluxTracks = 3;
        toolbar.Update();
        Assert::IsTrue (session.context.isTimingMode, L"Timing mode for a disk with flux tracks");
    }
};
