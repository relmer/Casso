#include "Pch.h"

#include "ExplorerWindowPartsRig.h"
#include "CassoExplorer/Window/Panes/ExplorerPickerBar.h"
#include "CassoExplorer/Window/Panes/ExplorerStatusBar.h"
#include "CassoExplorer/Picker/StartupDiskPicker.h"
#include "CassoExplorer/Window/Managers/ExplorerPickerMode.h"
#include "CassoExplorer/Window/Managers/ExplorerInput.h"
#include "CassoExplorer/Model/FocusRing.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





////////////////////////////////////////////////////////////////////////////////
//
//  ExplorerPickerWindowTests
//
//  The window's parts in picker mode: the commands a picker has, what it
//  lists and confirms, its bar, its stock disks and its save form.
//
////////////////////////////////////////////////////////////////////////////////

TEST_CLASS (ExplorerPickerWindowTests)
{
public:

    using Rig = ExplorerWindowPartsRig;




    //  A picker's window runs only the commands on the picker's list, by
    //  whatever route: a file command is disabled with a file selected, and
    //  dispatching one does nothing.
    TEST_METHOD (Picker_BlocksCommandsOffItsList)
    {
        Rig            rig;
        PickerRequest  request;
        size_t         tabs = 0;



        rig.Seed ("CassoExplorer/dos33.dsk", L"C:\\Disks\\dos33.dsk");
        rig.Open();
        rig.browser.GetNavigator().NavigateToAddress (L"C:\\Disks");
        rig.browser.GetSelection().SetSelectedRows ({ 0 });
        tabs = rig.browser.GetBrowserModel().GetTabCount();

        Assert::IsTrue (rig.parts->commandManager.IsEnabled (CassoExplorerCommands::kDeleteItems), L"outside a picker, Delete is enabled for the selection");

        rig.app.picker = &request;

        for (int id : CassoExplorerCommands::GetAllIds())
        {
            if (!CassoExplorerCommands::IsAllowedInPicker (id, false))
            {
                Assert::IsFalse (rig.parts->commandManager.IsEnabled (id), std::format (L"command {}", id).c_str());
            }
        }

        rig.parts->commandManager.Dispatch (CassoExplorerCommands::kNewTab);
        Assert::AreEqual (tabs, rig.browser.GetBrowserModel().GetTabCount(), L"New tab did nothing");

        rig.parts->commandManager.Dispatch (CassoExplorerCommands::kUp);
        Assert::IsFalse (rig.browser.GetLocation() == Location::MakeHostFolder (L"C:\\Disks"), L"Up is on the list and ran");
    }

    //  A picker for a Disk II: only folders and the images the drive takes
    //  are listed, the confirm button follows the selection, and a confirm
    //  puts the file's path in the outcome and closes the window.
    TEST_METHOD (Picker_ListsItsScope_AndConfirmsTheSelectedFile)
    {
        Rig            rig;
        PickerRequest  request;
        PickerOutcome  outcome;
        int            image = -1;



        request.form           = PickerForm::ModalOpen;
        request.filters        = { { L"Disk images", L"*.dsk;*.po" }, { L"All files", L"*.*" } };
        request.receivingDrive = ReceivingDrive { ReceivingDriveKind::Floppy525, 0 };
        request.driveLabel     = L"Disk II, slot 6 drive 1";

        rig.Seed ("CassoExplorer/dos33.dsk", L"C:\\Disks\\dos33.dsk");
        AssertSucceeded (rig.fs.WriteAllText (L"C:\\Disks\\readme.txt", "hello"));
        AssertSucceeded (rig.fs.WriteAllText (L"C:\\Disks\\Games\\note.txt", "x"));

        rig.app.picker        = &request;
        rig.app.outcome = &outcome;
        rig.Open();
        rig.browser.GetNavigator().NavigateToAddress (L"C:\\Disks");
        rig.parts->listPane.FillList();

        Assert::AreEqual ((size_t) 2, rig.browser.GetRows().size(), L"the folder and the image, without the text file");
        Assert::AreEqual (std::wstring (L"Open"), rig.parts->pickerMode.GetConfirmLabel());
        Assert::IsFalse  (rig.parts->pickerBar.IsConfirmEnabled(), L"nothing is selected");

        for (int row = 0; row < (int) rig.browser.GetRows().size(); row++)
        {
            image = rig.browser.GetRows()[(size_t) row].isDirectory ? image : row;
        }

        rig.browser.GetSelection().SetSelectedRows ({ 1 - image });
        rig.parts->statusBar.Fill();
        Assert::IsFalse (rig.parts->pickerBar.IsConfirmEnabled(), L"a folder is selected");

        rig.browser.GetSelection().SetSelectedRows ({ image });
        rig.parts->statusBar.Fill();
        Assert::IsTrue (rig.parts->pickerBar.IsConfirmEnabled(), L"the image is selected");

        rig.parts->pickerMode.Confirm();

        Assert::IsTrue   (outcome.isConfirmed);
        Assert::AreEqual (std::wstring (L"C:\\Disks\\dos33.dsk"), outcome.path);
        Assert::IsTrue   (rig.window.closed);
    }


    //  A picker opens with the cursor in its search box. Tab moves to the box
    //  just before the list, and to the bar's buttons last.
    //  A request that offers Verify has the check box as the bar's first Tab
    //  stop, and its state is in the outcome of a confirm.
    TEST_METHOD (Picker_OffersVerify_AndReturnsItsState)
    {
        Rig            rig;
        PickerRequest  request;
        PickerOutcome  outcome;
        DxuiKeyEvent   space;
        int            image = -1;



        request.form        = PickerForm::ModalOpen;
        request.filters     = { { L"Disk images", L"*.dsk;*.po" } };
        request.offerVerify = true;

        rig.Seed ("CassoExplorer/dos33.dsk", L"C:\\Disks\\dos33.dsk");

        rig.app.picker  = &request;
        rig.app.outcome = &outcome;
        rig.Open();
        rig.browser.GetNavigator().NavigateToAddress (L"C:\\Disks");
        rig.parts->listPane.FillList();

        Assert::IsFalse (rig.parts->pickerBar.IsVerifyChecked(), L"the box starts as the request has it");

        space.kind = DxuiKeyEventKind::Down;
        space.vk   = VK_SPACE;

        Assert::IsTrue (rig.parts->pickerBar.IsButtonEnabled (0));
        Assert::IsTrue (rig.parts->pickerBar.HandleButtonKey (0, space));
        Assert::IsTrue (rig.parts->pickerBar.IsVerifyChecked(), L"Space on the first stop checks the box");

        for (int row = 0; row < (int) rig.browser.GetRows().size(); row++)
        {
            image = rig.browser.GetRows()[(size_t) row].isDirectory ? image : row;
        }

        rig.browser.GetSelection().SetSelectedRows ({ image });
        rig.parts->statusBar.Fill();
        rig.parts->pickerMode.Confirm();

        Assert::IsTrue (outcome.isConfirmed);
        Assert::IsTrue (outcome.verified);
    }


    //  Filter entries with notes make the bar taller for the note line, and
    //  the arrow keys on the filter list pass over a heading.
    TEST_METHOD (Picker_FilterList_HasNotes_AndSkipsHeadings)
    {
        Rig            rig;
        PickerRequest  request;
        PickerOutcome  outcome;
        DxuiKeyEvent   down;
        DxuiKeyEvent   enter;



        request.form    = PickerForm::ModalSave;
        request.filters = { { L"DSK", L"*.dsk", L"Common", L"DOS order" },
                            { L"PO",  L"*.po",  L"",       L"ProDOS order" },
                            { L"NIB", L"*.nib", L"Esoterica", L"Nibbles" } };

        rig.app.picker  = &request;
        rig.app.outcome = &outcome;
        rig.Open();

        Assert::AreEqual (2 * ExplorerPickerBar::kRowPadDip + 3 * ExplorerPickerBar::kButtonDip + 2 * ExplorerPickerBar::kGapDip + ExplorerPickerBar::kNoteDip, rig.parts->pickerBar.GetBandDip(), L"the name, type and button rows, and the note");
        Assert::AreEqual (std::wstring (L"DSK"), rig.parts->pickerBar.GetFilterItemText (1), L"listed by name alone, with no patterns");

        down.kind  = DxuiKeyEventKind::Down;
        down.vk    = VK_DOWN;
        enter.kind = DxuiKeyEventKind::Down;
        enter.vk   = VK_RETURN;

        //  Down opens the list, Down moves to the next entry, Enter chooses it.
        Assert::AreEqual (3, rig.parts->pickerBar.GetButtonCount(), L"the filter list, Save and Cancel");

        rig.parts->pickerBar.SetButtonFocus (0);

        for (int pass = 1; pass <= 2; pass++)
        {
            rig.parts->pickerBar.HandleButtonKey (0, down);
            rig.parts->pickerBar.HandleButtonKey (0, down);
            rig.parts->pickerBar.HandleButtonKey (0, enter);
            Assert::AreEqual ((size_t) pass, rig.parts->pickerMode.GetActiveFilter(), L"the heading before the last entry is passed over");
        }
    }


    TEST_METHOD (Picker_OpensInSearch_AndTabReachesTheBar)
    {
        Rig                     rig;
        PickerRequest           request;
        PickerOutcome           outcome;
        std::vector<FocusStop>  stops;
        auto                    list = stops.end();



        request.form           = PickerForm::ModalOpen;
        request.filters        = { { L"Disk images", L"*.dsk;*.po" }, { L"All files", L"*.*" } };
        request.receivingDrive = ReceivingDrive { ReceivingDriveKind::Floppy525, 0 };

        rig.app.picker  = &request;
        rig.app.outcome = &outcome;
        rig.Open();

        Assert::IsTrue (rig.parts->input.GetFocusPane() == ExplorerPane::PickerSearch, L"the search box has the focus");

        stops = rig.parts->input.BuildFocusStops();
        list  = std::find (stops.begin(), stops.end(), FocusStop { FocusStop::Kind::List });

        Assert::IsTrue (list != stops.begin() && list != stops.end());
        Assert::IsTrue ((list - 1)->kind == FocusStop::Kind::PickerSearch, L"the search box comes just before the list");
        Assert::IsTrue (stops.back().kind == FocusStop::Kind::PickerButton, L"the bar's buttons come last");
        Assert::AreEqual (rig.parts->pickerBar.GetButtonCount() - 1, stops.back().entry, L"Cancel is the last stop");

        rig.parts->input.SetFocusStop (stops.back());
        Assert::IsTrue (rig.parts->input.GetFocusPane() == ExplorerPane::PickerButton);
    }


    //  A picker for a Disk II, open on C:\, with dos33.dsk in C:\Disks.
    static void  OpenDiskPicker (Rig & rig, PickerRequest & request, PickerOutcome & outcome)
    {
        request.form           = PickerForm::ModalOpen;
        request.filters        = { { L"Disk images", L"*.dsk;*.po" }, { L"All files", L"*.*" } };
        request.receivingDrive = ReceivingDrive { ReceivingDriveKind::Floppy525, 0 };

        rig.Seed ("CassoExplorer/dos33.dsk", L"C:\\Disks\\dos33.dsk");

        rig.app.picker  = &request;
        rig.app.outcome = &outcome;
        rig.Open();
    }

    //  Each character of `text` typed into the picker's search box.
    static void  TypeInSearch (Rig & rig, const std::wstring & text)
    {
        DxuiKeyEvent  key;



        key.kind = DxuiKeyEventKind::Char;

        for (wchar_t ch : text)
        {
            key.vk = (WPARAM) ch;
            Assert::IsTrue (rig.parts->pickerSearch.HandleKey (key));
        }
    }

    //  A file's path in a picker's address bar, quoted as Copy as path puts
    //  it, selects the file in its folder instead of opening the image.
    TEST_METHOD (Picker_AddressOfAFile_SelectsTheFile)
    {
        Rig            rig;
        PickerRequest  request;
        PickerOutcome  outcome;
        std::wstring   selected;



        OpenDiskPicker (rig, request, outcome);

        rig.parts->addressBar.SubmitAddress (L"\"C:\\Disks\\dos33.dsk\"");

        Assert::IsTrue   (rig.browser.GetLocation() == Location::MakeHostFolder (L"C:\\Disks"), L"the file's folder is open");
        Assert::IsTrue   (rig.parts->pickerMode.TryGetSelectedFile (selected), L"a file is selected");
        Assert::AreEqual (std::wstring (L"C:\\Disks\\dos33.dsk"), selected);
    }

    //  A path typed in a picker's search box goes there on Enter, and the
    //  box is emptied.
    TEST_METHOD (Picker_PathInSearch_GoesThereOnEnter)
    {
        Rig            rig;
        PickerRequest  request;
        PickerOutcome  outcome;
        std::wstring   selected;
        DxuiKeyEvent   enter;



        OpenDiskPicker (rig, request, outcome);

        TypeInSearch (rig, L"C:\\Disks\\dos33.dsk");

        enter.vk = VK_RETURN;
        Assert::IsTrue (rig.parts->pickerSearch.HandleKey (enter));

        Assert::IsTrue   (rig.parts->pickerMode.TryGetSelectedFile (selected), L"the file is selected");
        Assert::AreEqual (std::wstring (L"C:\\Disks\\dos33.dsk"), selected);
        Assert::IsTrue   (rig.parts->pickerSearch.GetText().empty(), L"the search box is empty");
    }

    //  Going somewhere by the address bar empties a picker's search, so every
    //  file there is listed. A file's path goes to its folder; a folder's
    //  path would add it to File Explorer's typed paths in the registry.
    TEST_METHOD (Picker_AddressBar_EmptiesTheSearch)
    {
        Rig            rig;
        PickerRequest  request;
        PickerOutcome  outcome;



        OpenDiskPicker (rig, request, outcome);

        TypeInSearch (rig, L"zzz");
        rig.parts->addressBar.SubmitAddress (L"C:\\Disks\\dos33.dsk");

        Assert::IsTrue   (rig.parts->pickerSearch.GetText().empty(), L"the search box is empty");
        Assert::AreEqual ((size_t) 1, rig.browser.GetRows().size(), L"dos33.dsk is listed");
    }


    //  Going somewhere else by any route, the tree's among them, empties the
    //  search.
    TEST_METHOD (Picker_LeavingTheFolder_EmptiesTheSearch)
    {
        Rig            rig;
        PickerRequest  request;
        PickerOutcome  outcome;



        OpenDiskPicker (rig, request, outcome);

        rig.parts->addressBar.SubmitAddress (L"C:\\Disks");
        rig.parts->pickerSearch.Focus();
        TypeInSearch (rig, L"zzz");
        Assert::AreEqual (std::wstring (L"zzz"), rig.parts->pickerSearch.GetText(), L"the search is typed");
        rig.browser.GetNavigator().NavigateToLocation (Location::MakeHostFolder (L"C:\\"));
        rig.parts->listPane.FillList();

        Assert::IsTrue (rig.parts->pickerSearch.GetText().empty(), L"the search box is empty");
    }


    //  A path longer than the text box's usual limit goes in whole.
    TEST_METHOD (Picker_Search_TakesALongPath)
    {
        Rig            rig;
        PickerRequest  request;
        PickerOutcome  outcome;
        std::wstring   path = L"C:\\" + std::wstring (100, L'x');



        OpenDiskPicker (rig, request, outcome);

        TypeInSearch (rig, path);

        Assert::AreEqual (path, rig.parts->pickerSearch.GetText());
    }


    //  Esc closes a picker with nothing confirmed, and a double-click on a
    //  file confirms it without opening the image.
    TEST_METHOD (Picker_EscCancels_AndOpeningAFileConfirmsIt)
    {
        Rig            rig;
        PickerRequest  request;
        PickerOutcome  outcome;
        DxuiKeyEvent   escape;
        std::wstring   inserted;



        request.form      = PickerForm::DriveWindow;
        request.onConfirm = [&inserted] (const std::wstring & path) { inserted = path; return true; };

        rig.Seed ("CassoExplorer/dos33.dsk", L"C:\\Disks\\dos33.dsk");
        rig.app.picker        = &request;
        rig.app.outcome = &outcome;
        rig.Open();
        rig.browser.GetNavigator().NavigateToAddress (L"C:\\Disks");

        escape.kind = DxuiKeyEventKind::Down;
        escape.vk   = VK_ESCAPE;

        Assert::IsTrue  (rig.parts->pickerMode.HandleKey (escape));
        Assert::IsTrue  (rig.window.closed);
        Assert::IsFalse (outcome.isConfirmed);

        rig.window.closed = false;

        Assert::IsTrue   (rig.parts->pickerMode.HandleActivateRow (0));
        Assert::AreEqual (std::wstring (L"C:\\Disks\\dos33.dsk"), inserted, L"the request inserted the image");
        Assert::IsTrue   (rig.browser.GetLocation() == Location::MakeHostFolder (L"C:\\Disks"), L"the image was not opened as a folder");
        Assert::IsTrue   (outcome.isConfirmed);
        Assert::IsTrue   (rig.window.closed);
        Assert::AreEqual (std::wstring (L"Insert"), rig.parts->pickerMode.GetConfirmLabel());
    }


    //  A drive's picker stays open when the request does not take the image.
    TEST_METHOD (Picker_StaysOpenWhenTheInsertIsNotTaken)
    {
        Rig            rig;
        PickerRequest  request;
        PickerOutcome  outcome;



        request.form      = PickerForm::DriveWindow;
        request.onConfirm = [] (const std::wstring &) { return false; };

        rig.Seed ("CassoExplorer/dos33.dsk", L"C:\\Disks\\dos33.dsk");
        rig.app.picker        = &request;
        rig.app.outcome = &outcome;
        rig.Open();
        rig.browser.GetNavigator().NavigateToAddress (L"C:\\Disks");

        Assert::IsTrue  (rig.parts->pickerMode.HandleActivateRow (0));
        Assert::IsFalse (outcome.isConfirmed);
        Assert::IsFalse (rig.window.closed);
    }


    //  A picker has no tab strip, and its bar above the status bar; a window
    //  that is not a picker has no such bar.
    TEST_METHOD (Picker_HasItsBarAndNoTabStrip)
    {
        auto           plain = std::make_unique<Rig>();
        auto           rig   = std::make_unique<Rig>();
        PickerRequest  request;
        RECT           band  = {};



        plain->Open();
        band = plain->parts->layout.GetPickerBand().GetBounds();
        Assert::AreEqual (band.top, band.bottom, L"no picker bar in a file manager window");

        rig->app.picker = &request;
        rig->Open();

        band = rig->parts->layout.GetPickerBand().GetBounds();
        Assert::AreEqual ((LONG) rig->scaler.ToPx (ExplorerPickerBar::kBandDip), band.bottom - band.top);
        Assert::AreEqual (rig->parts->layout.GetStatusBand().GetBounds().top, band.bottom, L"above the status bar");

        band = rig->parts->layout.GetTabBand().GetBounds();
        Assert::AreEqual (band.top, band.bottom, L"no tab strip");
    }


    //  Choosing another filter entry lists the folder by its masks.
    TEST_METHOD (Picker_SwitchingTheFilterListsTheFolderAgain)
    {
        Rig            rig;
        PickerRequest  request;



        request.filters = { { L"ProDOS images", L"*.po" }, { L"DOS images", L"*.dsk" } };

        rig.Seed ("CassoExplorer/dos33.dsk", L"C:\\Disks\\dos33.dsk");
        rig.Seed ("CassoExplorer/prodos.po", L"C:\\Disks\\prodos.po");
        rig.app.picker = &request;
        rig.Open();
        rig.browser.GetNavigator().NavigateToAddress (L"C:\\Disks");

        Assert::AreEqual ((size_t) 1, rig.browser.GetRows().size());
        Assert::AreEqual (std::wstring (L"prodos.po"), rig.browser.GetRows()[0].name);
        Assert::AreEqual (std::wstring (L"ProDOS images (*.po)"), rig.parts->pickerMode.GetFilterLabel (0));

        rig.parts->pickerMode.SetActiveFilter (1);

        Assert::AreEqual ((size_t) 1, rig.browser.GetRows().size());
        Assert::AreEqual (std::wstring (L"dos33.dsk"), rig.browser.GetRows()[0].name);
    }


    //  A filter label that already lists its masks is not given them again.
    TEST_METHOD (Picker_FilterLabelWithMasksIsUsedAsWritten)
    {
        Rig            rig;
        PickerRequest  request;



        request.filters = { { L"Disk images (*.dsk, *.do)", L"*.dsk;*.do" }, { L"Notes (final)", L"*.txt" } };

        rig.app.picker = &request;
        rig.Open();

        Assert::AreEqual (std::wstring (L"Disk images (*.dsk, *.do)"), rig.parts->pickerMode.GetFilterLabel (0));
        Assert::AreEqual (std::wstring (L"Notes (final) (*.txt)"),     rig.parts->pickerMode.GetFilterLabel (1));
    }

    //  The count field has how many files the scope left out, and an empty
    //  Casso node's list has where to browse from.
    TEST_METHOD (Picker_StatusCountsTheFilesItsScopeLeftOut)
    {
        Rig            rig;
        PickerRequest  request;



        Assert::AreEqual (std::wstring (L"3 items"),                              ExplorerStatusBar::DescribePickerCount (L"3 items", 3, 0, true, false));
        Assert::AreEqual (std::wstring (L"3 items (12 more hidden because they don't match this drive)"),  ExplorerStatusBar::DescribePickerCount (L"3 items", 3, 12, true, false));
        Assert::AreEqual (std::wstring (L"3 items (2 more hidden because they don't match the filter)"), ExplorerStatusBar::DescribePickerCount (L"3 items", 3, 2, false, false));
        Assert::AreEqual (std::wstring (L"No recent folders. Browse from This PC."), ExplorerStatusBar::DescribePickerCount (L"0 items", 0, 0, true, true));
        Assert::AreEqual (std::wstring (L"0 items (4 more hidden because they don't match this drive)"),   ExplorerStatusBar::DescribePickerCount (L"0 items", 0, 4, true, true));

        request.filters = { { L"ProDOS images", L"*.po" } };

        rig.Seed ("CassoExplorer/dos33.dsk", L"C:\\Disks\\dos33.dsk");
        rig.Seed ("CassoExplorer/prodos.po", L"C:\\Disks\\prodos.po");
        rig.app.picker = &request;
        rig.Open();
        rig.browser.GetNavigator().NavigateToAddress (L"C:\\Disks");

        Assert::AreEqual ((size_t) 1, rig.browser.GetScopedOutCount());
    }

    //  An image in one of the running machine's drives is marked with the
    //  drive, whatever the case of its path.
    TEST_METHOD (Picker_MarksTheImageInADrive)
    {
        Rig            rig;
        PickerRequest  request;



        request.mounted = { { L"c:\\disks\\PRODOS.PO", L"slot 6 drive 1" } };

        rig.Seed ("CassoExplorer/dos33.dsk", L"C:\\Disks\\dos33.dsk");
        rig.Seed ("CassoExplorer/prodos.po", L"C:\\Disks\\prodos.po");
        rig.app.picker = &request;
        rig.Open();
        rig.browser.GetNavigator().NavigateToAddress (L"C:\\Disks");

        Assert::AreEqual ((size_t) 2, rig.browser.GetRows().size());

        for (const CatalogRow & row : rig.browser.GetRows())
        {
            Assert::AreEqual (std::wstring (row.name == L"prodos.po" ? L"slot 6 drive 1" : L""), row.inDrive, row.name.c_str());
        }
    }

    //  A disk drive's picker creates through the New disk image dialog; the
    //  recorder's only through its request's flow; a request without a
    //  drive, and a window that is no picker, not at all.
    TEST_METHOD (Picker_CreatesNewForADrive)
    {
        auto           plain           = std::make_unique<Rig>();
        auto           forDisk         = std::make_unique<Rig>();
        auto           forTape         = std::make_unique<Rig>();
        auto           forTapeWithFlow = std::make_unique<Rig>();
        auto           forFile         = std::make_unique<Rig>();
        PickerRequest  disk;
        PickerRequest  tape;
        PickerRequest  tapeWithFlow;
        PickerRequest  file;



        disk.form                   = PickerForm::DriveWindow;
        disk.receivingDrive         = ReceivingDrive { ReceivingDriveKind::Apple35, 0 };
        tape.form                   = PickerForm::DriveWindow;
        tape.receivingDrive         = ReceivingDrive { ReceivingDriveKind::Recorder, 0 };
        tapeWithFlow                = tape;
        tapeWithFlow.onCreateNew    = [] (std::wstring & outPath) { outPath.clear(); return true; };
        file.form                   = PickerForm::ModalOpen;

        forDisk->app.picker         = &disk;
        forTape->app.picker         = &tape;
        forTapeWithFlow->app.picker = &tapeWithFlow;
        forFile->app.picker         = &file;

        plain->Open();
        forDisk->Open();
        forTape->Open();
        forTapeWithFlow->Open();
        forFile->Open();

        Assert::IsFalse (plain->parts->pickerMode.CanCreateNew());
        Assert::IsTrue  (forDisk->parts->pickerMode.CanCreateNew());
        Assert::IsFalse (forTape->parts->pickerMode.CanCreateNew());
        Assert::IsTrue  (forTapeWithFlow->parts->pickerMode.CanCreateNew());
        Assert::IsFalse (forFile->parts->pickerMode.CanCreateNew());

        //  The flow inserted what it made, so the picker closes.
        forTapeWithFlow->parts->pickerMode.CreateNew();
        Assert::IsTrue (forTapeWithFlow->window.closed);
    }

    //  The "Stock disks" node is the Casso node's first child in a picker
    //  with stock disks. A stock disk not on the disk yet is downloaded by
    //  the request before it is confirmed, and a download that fails
    //  confirms nothing.
    TEST_METHOD (Picker_StockDisk_IsDownloadedBeforeItIsConfirmed)
    {
        auto                       rig         = std::make_unique<Rig>();
        auto                       plain       = std::make_unique<Rig>();
        PickerRequest              request;
        std::vector<TreeNode>      nodes;
        std::vector<std::wstring>  log;
        bool                       fetchResult = false;



        request.form           = PickerForm::DriveWindow;
        request.receivingDrive = ReceivingDrive { ReceivingDriveKind::Floppy525, 0 };
        request.stockDisks     = { { L"ProDOS Users Disk", L"C:\\Stock\\ProDOS Users Disk.dsk", false } };
        request.onFetchStock   = [&] (const std::wstring & path, std::wstring & outError) { log.push_back (L"fetch " + path); outError = L"The server could not be reached."; return fetchResult; };
        request.onConfirm      = [&] (const std::wstring & path) { log.push_back (L"insert " + path); return true; };

        plain->Open();
        AssertSucceeded (plain->browser.GetTreeModel().GetChildren (TreeModel::kCassoRootId, nodes));
        Assert::IsTrue (nodes.empty() || nodes[0].id != TreeModel::kStockDisksId);

        rig->app.picker = &request;
        rig->Open();

        AssertSucceeded (rig->browser.GetTreeModel().GetChildren (TreeModel::kCassoRootId, nodes));
        Assert::IsFalse (nodes.empty());
        Assert::AreEqual (std::wstring (TreeModel::kStockDisksId), nodes[0].id);
        Assert::AreEqual (std::wstring (L"Stock disks"), nodes[0].label);

        rig->browser.GetNavigator().NavigateToLocation (Location::MakeRoot (TreeModel::kStockDisksId));
        Assert::AreEqual ((size_t) 1, rig->browser.GetRows().size());

        rig->browser.GetSelection().SetSelectedRows ({ 0 });
        Assert::IsTrue (rig->parts->pickerMode.CanConfirm());

        rig->parts->pickerMode.Confirm();
        Assert::IsTrue (log == std::vector<std::wstring> { L"fetch C:\\Stock\\ProDOS Users Disk.dsk" });
        Assert::IsFalse (rig->window.closed);
        Assert::IsTrue (rig->window.messages == std::vector<std::wstring> { L"The server could not be reached." }, L"the failure is reported");

        fetchResult = true;
        rig->parts->pickerMode.Confirm();
        Assert::AreEqual (std::wstring (L"insert C:\\Stock\\ProDOS Users Disk.dsk"), log.back());
        Assert::IsTrue (rig->window.closed);
    }

    //  A stock disk has no type, so the status bar has its size alone, and
    //  nothing for one that isn't downloaded.
    TEST_METHOD (Picker_StockDiskStatus_HasNoStrayComma)
    {
        auto           rig = std::make_unique<Rig>();
        PickerRequest  request;



        request.form           = PickerForm::DriveWindow;
        request.receivingDrive = ReceivingDrive { ReceivingDriveKind::Floppy525, 0 };
        request.stockDisks     = { { L"DOS 3.3 System Master", L"C:\\Stock\\DOS 3.3 System Master.dsk", true }, { L"ProDOS 2.4.3", L"C:\\Stock\\ProDOS 2.4.3.po", false } };

        rig->app.picker = &request;
        rig->Open();
        rig->browser.GetNavigator().NavigateToLocation (Location::MakeRoot (TreeModel::kStockDisksId));

        rig->browser.GetSelection().SetSelectedRows ({ 0 });
        Assert::AreEqual (std::wstring (L"140 KB"), rig->browser.GetStatus().detail);

        rig->browser.GetSelection().SetSelectedRows ({ 1 });
        Assert::AreEqual (std::wstring(), rig->browser.GetStatus().detail);
    }

    //  A save form returns the name in its box, in the folder listed. A file
    //  already there is replaced only on a yes.
    TEST_METHOD (PickerSaveForm_ReturnsTheTypedName_AndAsksBeforeReplacing)
    {
        Rig            rig;
        PickerRequest  request;
        PickerOutcome  outcome;
        int            asked  = 0;
        bool           answer = false;



        request.form            = PickerForm::ModalSave;
        request.filters         = { { L"Disk images", L"*.dsk" } };
        request.defaultFileName = L"New disk.dsk";

        rig.Seed ("CassoExplorer/dos33.dsk", L"C:\\Disks\\dos33.dsk");
        rig.app.picker  = &request;
        rig.app.outcome = &outcome;
        rig.Open();
        rig.parts->pickerMode.SetAskToReplace ([&] (const std::wstring &) { asked++; return answer; });

        Assert::AreEqual (std::wstring (L"New disk.dsk"), rig.parts->pickerBar.GetNameText());
        Assert::AreEqual (std::wstring (L"Save"), rig.parts->pickerMode.GetConfirmLabel());

        rig.browser.GetNavigator().NavigateToAddress (L"C:\\Disks");
        Assert::IsTrue (rig.parts->pickerMode.CanConfirm());

        //  Selecting a file puts its name in the box.
        rig.browser.GetSelection().SetSelectedRows ({ 0 });
        rig.parts->statusBar.Fill();
        Assert::AreEqual (std::wstring (L"dos33.dsk"), rig.parts->pickerBar.GetNameText());

        rig.parts->pickerMode.Confirm();
        Assert::AreEqual (1, asked);
        Assert::IsFalse (rig.window.closed, L"No keeps the picker open");

        answer = true;
        rig.parts->pickerMode.Confirm();
        Assert::AreEqual (2, asked);
        Assert::IsTrue (rig.window.closed);
        Assert::IsTrue (outcome.isConfirmed);
        Assert::AreEqual (std::wstring (L"C:\\Disks\\dos33.dsk"), outcome.path);
    }



    //  A name longer than the text box's usual limit goes in whole.
    TEST_METHOD (PickerSaveForm_TakesALongName)
    {
        Rig            rig;
        PickerRequest  request;
        PickerOutcome  outcome;
        DxuiKeyEvent   key;
        std::wstring   name = std::wstring (100, L'x') + L".dsk";



        request.form    = PickerForm::ModalSave;
        request.filters = { { L"Disk images", L"*.dsk" } };

        rig.Seed ("CassoExplorer/dos33.dsk", L"C:\\Disks\\dos33.dsk");
        rig.app.picker  = &request;
        rig.app.outcome = &outcome;
        rig.Open();
        rig.browser.GetNavigator().NavigateToAddress (L"C:\\Disks");

        key.kind = DxuiKeyEventKind::Char;

        for (wchar_t ch : name)
        {
            key.vk = (WPARAM) ch;
            rig.parts->pickerBar.HandleNameKey (key);
        }

        Assert::AreEqual (name, rig.parts->pickerBar.GetNameText());

        rig.parts->pickerMode.Confirm();
        Assert::AreEqual (L"C:\\Disks\\" + name, outcome.path);
    }



    //  From the Casso node, whose list is no folder: a folder's path opens the
    //  folder, a file in a missing folder is reported, and a file's full path
    //  is returned.
    TEST_METHOD (PickerSaveForm_TakesATypedPath)
    {
        Rig            rig;
        PickerRequest  request;
        PickerOutcome  outcome;



        request.form    = PickerForm::ModalSave;
        request.filters = { { L"Disk images", L"*.dsk" } };

        rig.Seed ("CassoExplorer/dos33.dsk", L"C:\\Disks\\dos33.dsk");
        rig.app.picker  = &request;
        rig.app.outcome = &outcome;
        rig.Open();
        rig.browser.GetNavigator().NavigateToLocation (Location::MakeRoot (TreeModel::kCassoRootId));

        rig.parts->pickerBar.SetNameText (L"C:\\Missing\\a.dsk");
        rig.parts->pickerMode.Confirm();
        Assert::AreEqual ((size_t) 1, rig.window.messages.size(), L"the missing folder is reported");
        Assert::IsFalse  (rig.window.closed);

        rig.parts->pickerBar.SetNameText (L"C:\\Missing\\");
        rig.parts->pickerMode.Confirm();
        Assert::AreEqual ((size_t) 2, rig.window.messages.size(), L"so is a missing folder with no file");

        rig.parts->pickerBar.SetNameText (L"C:\\Disks\\");
        Assert::IsTrue   (rig.parts->pickerMode.CanConfirm(), L"a folder can be opened");
        rig.parts->pickerMode.Confirm();
        Assert::IsFalse  (rig.window.closed);
        Assert::IsTrue   (rig.browser.GetLocation() == Location::MakeHostFolder (L"C:\\Disks"), L"the folder is open");
        Assert::AreEqual (std::wstring(), rig.parts->pickerBar.GetNameText());

        rig.browser.GetNavigator().NavigateToLocation (Location::MakeRoot (TreeModel::kCassoRootId));
        rig.parts->pickerBar.SetNameText (L"C:\\Disks\\new.dsk");
        Assert::IsTrue   (rig.parts->pickerMode.CanConfirm());
        rig.parts->pickerMode.Confirm();
        Assert::IsTrue   (rig.window.closed);
        Assert::AreEqual (std::wstring (L"C:\\Disks\\new.dsk"), outcome.path);
    }



    //  A name ending in .woz selects the .woz type, not Automatic, whose masks
    //  include it. A name with no extension doesn't change the type.
    TEST_METHOD (PickerSaveForm_NameWithAnExtension_SelectsTheTypeWithFewestExtensions)
    {
        Rig            rig;
        PickerRequest  request;
        PickerOutcome  outcome;



        request.form            = PickerForm::ModalSave;
        request.filters         = { { L"Automatic", L"*.dsk;*.po;*.woz" }, { L".dsk", L"*.dsk" }, { L".woz", L"*.woz" } };
        request.defaultFileName = L"Slot 6 Drive 2";

        rig.Seed ("CassoExplorer/dos33.dsk", L"C:\\Disks\\dos33.dsk");
        rig.app.picker  = &request;
        rig.app.outcome = &outcome;
        rig.Open();

        Assert::AreEqual ((size_t) 0, rig.parts->pickerMode.GetActiveFilter(), L"no extension, so Automatic stays");

        rig.parts->pickerBar.SetNameText (L"Karateka recapture 6.woz");
        Assert::AreEqual ((size_t) 2, rig.parts->pickerMode.GetActiveFilter(), L".woz, not Automatic");

        rig.parts->pickerBar.SetNameText (L"Karateka recapture 7.dsk");
        Assert::AreEqual ((size_t) 1, rig.parts->pickerMode.GetActiveFilter(), L".dsk");
    }



    //  A name that is not taken is returned without a question, with the
    //  filter's extension when none was typed. The Casso node's list is no
    //  folder to save in. New folder is a save form's command and no other
    //  picker's.
    TEST_METHOD (PickerSaveForm_NewName_NeedsAFolder_AndHasNewFolder)
    {
        auto           rig      = std::make_unique<Rig>();
        auto           openForm = std::make_unique<Rig>();
        PickerRequest  request;
        PickerRequest  open;
        PickerOutcome  outcome;
        int            asked    = 0;



        request.form    = PickerForm::ModalSave;
        request.filters = { { L"Disk images", L"*.dsk" } };
        open.form       = PickerForm::ModalOpen;

        rig->Seed ("CassoExplorer/dos33.dsk", L"C:\\Disks\\dos33.dsk");
        rig->app.picker  = &request;
        rig->app.outcome = &outcome;
        rig->Open();
        rig->parts->pickerMode.SetAskToReplace ([&] (const std::wstring &) { asked++; return false; });

        openForm->app.picker = &open;
        openForm->Open();

        rig->parts->pickerBar.SetNameText (L"blank");

        rig->browser.GetNavigator().NavigateToLocation (Location::MakeRoot (TreeModel::kCassoRootId));
        Assert::IsFalse (rig->parts->pickerMode.CanConfirm());

        rig->browser.GetNavigator().NavigateToAddress (L"C:\\Disks");
        Assert::IsTrue (rig->parts->pickerMode.CanConfirm());

        Assert::IsTrue  (CassoExplorerCommands::IsAllowedInPicker (CassoExplorerCommands::kNewFolder, true));
        Assert::IsFalse (CassoExplorerCommands::IsAllowedInPicker (CassoExplorerCommands::kNewFolder, false));

        rig->parts->pickerMode.Confirm();
        Assert::AreEqual (0, asked);
        Assert::IsTrue (rig->window.closed);
        Assert::AreEqual (std::wstring (L"C:\\Disks\\blank.dsk"), outcome.path);
    }


    //  The startup form opens on the Casso node, which lists the stock disks
    //  with the images in Casso's folders.
    TEST_METHOD (StartupForm_ListsStockDisksUnderCasso)
    {
        auto               empty   = std::make_unique<Rig>();
        auto               listed  = std::make_unique<Rig>();
        PickerRequest      request = StartupDiskPicker::MakeRequest (L"Apple //e", ReceivingDrive { ReceivingDriveKind::Floppy525, 0 }, L"Drive 1", { { L"ProDOS Users Disk", L"C:\\Stock\\ProDOS Users Disk.dsk", false } }, {});
        PickerRequest      copy    = request;
        BrowserModel::Tab  tab;



        //  The host's start location for a drive's picker.
        tab.location = Location::MakeRoot (TreeModel::kCassoRootId);

        empty->app.picker       = &request;
        empty->app.request.tabs = { tab };
        empty->Open();
        Assert::AreEqual (std::wstring (TreeModel::kCassoRootId), empty->browser.GetLocation().path);
        Assert::AreEqual ((size_t) 1, empty->browser.GetRows().size());
        Assert::AreEqual (std::wstring (L"ProDOS Users Disk"), empty->browser.GetRows()[0].name);

        listed->Seed ("CassoExplorer/dos33.dsk", L"C:\\Disks\\dos33.dsk");
        listed->browser.GetTreeModel().SetKnownFolders ({ L"C:\\Disks" });
        listed->browser.GetTreeModel().SetDirectoryProbe ([] (const std::wstring & path) { return _wcsicmp (path.c_str(), L"C:\\Disks") == 0; });
        listed->app.picker       = &copy;
        listed->app.request.tabs = { tab };
        listed->Open();
        Assert::AreEqual (std::wstring (TreeModel::kCassoRootId), listed->browser.GetLocation().path, L"an image the drive can use keeps the Casso list");
    }


    TEST_METHOD (StartupForm_SkipCancelAndEscape_StartWithoutADisk)
    {
        auto           rig     = std::make_unique<Rig>();
        auto           closing = std::make_unique<Rig>();
        PickerRequest  request = StartupDiskPicker::MakeRequest (L"Apple //e", ReceivingDrive { ReceivingDriveKind::Floppy525, 0 }, L"Drive 1", { { L"ProDOS Users Disk", L"C:\\Stock\\ProDOS Users Disk.dsk", false } },
                                                                  { { L"casso-rocks", L"C:\\Demos\\casso-rocks.dsk", true } });
        PickerRequest  copy     = request;
        PickerRequest  other    = request;
        PickerOutcome  outcome;
        PickerOutcome  closed;
        PickerOutcome  escaped;
        DxuiKeyEvent   escape;
        auto           escaping = std::make_unique<Rig>();



        Assert::IsTrue (request.form == PickerForm::ModalOpen);
        Assert::IsTrue (request.receivingDrive.has_value() && request.receivingDrive->kind == ReceivingDriveKind::Floppy525);
        Assert::AreEqual (std::wstring (L"Choose a boot disk: Apple //e, Drive 1"), request.title);
        Assert::AreEqual (std::wstring (StartupDiskPicker::kViewKey), request.viewKey);
        Assert::AreEqual ((size_t) 1, request.stockDisks.size());
        Assert::AreEqual ((size_t) 1, request.demoDisks.size());
        Assert::IsTrue ((bool) request.onFetchStock);

        rig->app.picker  = &request;
        rig->app.outcome = &outcome;
        rig->Open();

        Assert::AreEqual (std::wstring (L"Start"), rig->parts->pickerMode.GetConfirmLabel());
        Assert::IsFalse (rig->parts->pickerMode.CanCreateNew());

        rig->parts->pickerMode.Skip();
        Assert::IsTrue (rig->window.closed);
        Assert::IsTrue (outcome.isConfirmed);
        Assert::IsTrue (outcome.path.empty());

        closing->app.picker  = &copy;
        closing->app.outcome = &closed;
        closing->Open();
        closing->parts->pickerMode.Cancel();

        Assert::IsTrue (closing->window.closed);
        Assert::IsFalse (closed.isConfirmed);
        Assert::IsTrue (StartupDiskPicker::GetPickedPath (closed).empty());

        escaping->app.picker  = &other;
        escaping->app.outcome = &escaped;
        escaping->Open();
        escape.kind = DxuiKeyEventKind::Down;
        escape.vk   = VK_ESCAPE;

        Assert::IsTrue (escaping->parts->pickerMode.HandleKey (escape));
        Assert::IsTrue (escaping->window.closed);
        Assert::IsFalse (escaped.isConfirmed);
        Assert::IsTrue (StartupDiskPicker::GetPickedPath (escaped).empty());

        outcome.isConfirmed = true;
        outcome.path        = L"C:\\Stock\\ProDOS Users Disk.dsk";
        Assert::AreEqual (outcome.path, StartupDiskPicker::GetPickedPath (outcome));
    }


    //  The stock disks and the demo disks are separate nodes, the stock
    //  disks first, and neither lists the other's disks.
    TEST_METHOD (Picker_StockAndDemoDisks_AreSeparateNodes)
    {
        Rig                    rig;
        PickerRequest          request;
        std::vector<TreeNode>  nodes;



        request.form           = PickerForm::DriveWindow;
        request.receivingDrive = ReceivingDrive { ReceivingDriveKind::Floppy525, 0 };
        request.stockDisks     = { { L"DOS 3.3 System Master", L"C:\\Stock\\DOS 3.3 System Master.dsk", false } };
        request.demoDisks      = { { L"casso-rocks", L"C:\\Demos\\casso-rocks.dsk", true }, { L"Sixies", L"C:\\Demos\\Sixies.dsk", true } };

        rig.app.picker = &request;
        rig.Open();

        AssertSucceeded (rig.browser.GetTreeModel().GetChildren (TreeModel::kCassoRootId, nodes));
        Assert::IsTrue (nodes.size() >= 2);
        Assert::AreEqual (std::wstring (L"Stock disks"), nodes[0].label);
        Assert::AreEqual (std::wstring (L"Demo disks"),  nodes[1].label);

        rig.browser.GetNavigator().NavigateToLocation (Location::MakeRoot (TreeModel::kStockDisksId));
        Assert::AreEqual ((size_t) 1, rig.browser.GetRows().size());
        Assert::AreEqual (std::wstring (L"DOS 3.3 System Master"), rig.browser.GetRows()[0].name);

        rig.browser.GetNavigator().NavigateToLocation (Location::MakeRoot (TreeModel::kDemoDisksId));
        Assert::AreEqual ((size_t) 2, rig.browser.GetRows().size());

        rig.browser.GetSelection().SetSelectedRows ({ 0 });
        Assert::IsTrue (rig.parts->pickerMode.CanConfirm(), L"a demo disk is picked as a file");
    }};
