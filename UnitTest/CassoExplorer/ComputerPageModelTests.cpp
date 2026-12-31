#include "Pch.h"

#include "../UiTests/InMemoryFileSystem.h"
#include "CassoExplorer/Model/ComputerPageModel.h"
#include "CassoLink/Diagnostics/DiagnosticStore.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





////////////////////////////////////////////////////////////////////////////////
//
//  ComputerPageModelTests
//
//  A computer's page as data: its rows, the entries of each position's
//  drop-down and their text, and what each kind of pick changes.
//
////////////////////////////////////////////////////////////////////////////////

TEST_CLASS (ComputerPageModelTests)
{
public:

    static constexpr const wchar_t *  kRoot = L"C:/Profile";



    static DetectedPosition  MakeSlot (Byte slot, Byte driveNumber, DriveKind kind = DriveKind::DiskII)
    {
        DetectedPosition  detected;



        detected.position.kind        = DrivePositionKind::Slot;
        detected.position.slot        = slot;
        detected.position.driveNumber = driveNumber;
        detected.kind                 = kind;

        return detected;
    }



    static DetectedPosition  MakeBuiltIn()
    {
        DetectedPosition  detected;



        detected.position.kind       = DrivePositionKind::BuiltIn;
        detected.position.controller = DriveController::Iwm;
        detected.kind                = DriveKind::BuiltIn525;

        return detected;
    }



    static void  Set (ComputerPageModel & model, DiagnosticStore & store, const std::string & computerId, const std::string & link, const std::vector<DetectedPosition> & detected)
    {
        model.Set (store.GetCatalog(), computerId, link, detected, {});
    }



    TEST_METHOD (Set_UnknownComputer_IsNotValid)
    {
        InMemoryFileSystem  fs;
        DiagnosticStore     store (fs, kRoot);
        ComputerPageModel   model;



        Set (model, store, "c99", "", {});

        Assert::IsFalse (model.IsValid());
        Assert::IsTrue (model.GetRows().empty());
    }



    TEST_METHOD (Set_ShowsLabelModelConnectionAndLastSeen)
    {
        InMemoryFileSystem  fs;
        DiagnosticStore     store    (fs, kRoot);
        std::string         den      = store.AddComputer ("Den", "Apple //e");
        ComputerPageModel   model;



        Set (model, store, den, "", {});

        Assert::IsTrue (model.IsValid());
        Assert::AreEqual (std::string ("Den"), model.GetLabel());
        Assert::AreEqual (std::wstring (L"Apple //e"), model.GetModelText());
        Assert::AreEqual (std::wstring (L"Not connected"), model.GetConnectionText());
        Assert::IsFalse (model.GetHeader().HasLink());
        Assert::AreEqual (std::wstring (L"Den"), model.GetHeader().title);
        Assert::AreEqual (std::wstring (L"Apple //e \u00B7 Not connected"), model.GetHeader().GetSubtitleText());
        Assert::IsFalse (model.IsConnected());

        Set (model, store, den, "Home", {});

        Assert::AreEqual (std::wstring (L"Connected through Home"), model.GetConnectionText());
        Assert::AreEqual (std::wstring (L"Apple //e \u00B7 Connected through Home \u00B7 "), model.GetHeader().GetSubtitleText());
        Assert::AreEqual (std::wstring (L"Not this computer?"), model.GetHeader().linkText);
        Assert::IsTrue (model.IsConnected());

        Set (model, store, den, "Serial (COM3)", {});

        Assert::AreEqual (std::wstring (L"Connected through Serial (COM3)"), model.GetConnectionText());
    }



    TEST_METHOD (GetStatusText_SumsUpGoodAndAttentionDrives)
    {
        Assert::AreEqual (std::wstring (L"No drives tested yet"),          ComputerPageModel::GetStatusText (0, 0));
        Assert::AreEqual (std::wstring (L"1 drive healthy"),               ComputerPageModel::GetStatusText (1, 0));
        Assert::AreEqual (std::wstring (L"2 drives healthy"),              ComputerPageModel::GetStatusText (2, 0));
        Assert::AreEqual (std::wstring (L"1 drive healthy, 1 with problems"), ComputerPageModel::GetStatusText (1, 1));
        Assert::AreEqual (std::wstring (L"2 drives with problems"),        ComputerPageModel::GetStatusText (0, 2));
    }



    TEST_METHOD (GetColumnHeadings_AreInTableOrder)
    {
        std::vector<std::wstring>  headings = ComputerPageModel::GetColumnHeadings();



        Assert::AreEqual<size_t> (4, headings.size());
        Assert::AreEqual (std::wstring (L"Position"),  headings[0]);
        Assert::AreEqual (std::wstring (L"Drive"),     headings[1]);
        Assert::AreEqual (std::wstring (L"Health"),    headings[2]);
        Assert::AreEqual (std::wstring (L"Last test"), headings[3]);
        Assert::AreEqual (std::wstring (L"Drives"),    ComputerPageModel::GetDrivesHeadingText());
    }



    TEST_METHOD (Set_OneRowPerPosition_BuiltInIsFixedTextAndOthersHaveOptions)
    {
        InMemoryFileSystem             fs;
        DiagnosticStore                store (fs, kRoot);
        std::string                    lab   = store.AddComputer ("Lab", "Apple //c");
        ComputerPageModel              model;
        std::vector<DetectedPosition>  detected = { MakeBuiltIn(), MakeSlot (6, 2, DriveKind::Apple525) };



        DriveAssignment::UseComputer (store, lab, "2026-12-12T08:00:00Z", detected, *std::make_unique<ConnectionResult>());

        Set (model, store, lab, "Home", detected);

        Assert::AreEqual<size_t> (2, model.GetRows().size());
        Assert::IsTrue (model.GetRows()[0].isBuiltIn);
        Assert::IsTrue (model.GetRows()[0].options.empty());
        Assert::AreEqual (std::wstring (L"Untested"), model.GetRows()[0].healthText);
        Assert::AreEqual (std::wstring (L"No drives tested yet"), model.GetStatusText());
        Assert::IsFalse (model.GetRows()[1].isBuiltIn);
        Assert::AreEqual (std::wstring (L"Slot 6, drive 2"), model.GetRows()[1].positionText);
        Assert::AreEqual (std::wstring (L"Never"), model.GetRows()[1].lastTestText);
    }



    TEST_METHOD (Set_PositionDropDown_ListsFittingDrivesWithPlaceThenNewDrive)
    {
        InMemoryFileSystem  fs;
        DiagnosticStore     store (fs, kRoot);
        std::string         den   = store.AddComputer ("Den", "Apple //e");
        std::string         lab   = store.AddComputer ("Lab", "Apple //e");
        std::string         here  = store.AddDrive ("Disk ][", DriveKind::DiskII, false);
        std::string         away  = store.AddDrive ("Spare", DriveKind::DiskII, false);
        std::string         other = store.AddDrive ("Doug", DriveKind::DiskII, false);
        ComputerPageModel   model;
        DetectedPosition    slot  = MakeSlot (6, 1);



        Assert::AreEqual (S_OK, DriveAssignment::MoveDrive (store, here, den, slot.position));
        Assert::AreEqual (S_OK, DriveAssignment::MoveDrive (store, other, lab, slot.position));

        Set (model, store, den, "Home", { slot });

        Assert::AreEqual<size_t> (1, model.GetRows().size());

        const ComputerDriveRow & row = model.GetRows()[0];

        Assert::AreEqual<size_t> (4, row.options.size());
        Assert::IsTrue (row.options.back().isNewDrive);
        Assert::AreEqual (std::wstring (L"New drive..."), row.options.back().text);
        Assert::IsTrue (row.selectedIndex >= 0);
        Assert::AreEqual (here, row.options[(size_t) row.selectedIndex].driveId);
        Assert::AreEqual (std::wstring (L"Disk ][ (on Den)"), row.options[(size_t) row.selectedIndex].text);

        bool  hasOther = false;
        bool  hasSpare = false;

        for (const ComputerDriveOption & option : row.options)
        {
            hasOther = hasOther || option.text == L"Doug (on Lab)";
            hasSpare = hasSpare || option.text == L"Spare (not attached)";
        }

        Assert::IsTrue (hasOther);
        Assert::IsTrue (hasSpare);
        (void) away;
    }



    TEST_METHOD (Set_EmptyPosition_HasNoSelection)
    {
        InMemoryFileSystem  fs;
        DiagnosticStore     store (fs, kRoot);
        std::string         den   = store.AddComputer ("Den", "Apple //e");
        ComputerPageModel   model;



        Set (model, store, den, "Home", { MakeSlot (6, 1) });

        Assert::AreEqual (-1, model.GetRows()[0].selectedIndex);
        Assert::AreEqual<size_t> (1, model.GetRows()[0].options.size());
        Assert::IsTrue (model.GetRows()[0].options[0].isNewDrive);
    }



    TEST_METHOD (Set_ComputerPicker_ListsOtherComputersOfTheModelThenNewComputer)
    {
        InMemoryFileSystem  fs;
        DiagnosticStore     store (fs, kRoot);
        std::string         den   = store.AddComputer ("Den", "Apple //e");
        std::string         lab   = store.AddComputer ("Lab", "Apple //e");
        std::string         iic   = store.AddComputer ("Porch", "Apple //c");
        ComputerPageModel   model;



        Set (model, store, den, "Home", {});

        Assert::IsTrue (model.HasComputerPicker());
        Assert::AreEqual<size_t> (2, model.GetComputerOptions().size());
        Assert::AreEqual (lab, model.GetComputerOptions()[0].computerId);
        Assert::AreEqual (std::wstring (L"Lab (Apple //e)"), model.GetComputerOptions()[0].text);
        Assert::IsTrue (model.GetComputerOptions()[1].isNewComputer);
        Assert::AreEqual (std::wstring (L"New computer..."), model.GetComputerOptions()[1].text);
        (void) iic;

        Set (model, store, den, "", {});

        Assert::IsFalse (model.HasComputerPicker());
    }



    TEST_METHOD (PickDrive_ExistingDrive_MovesItHereAndLeavesTheOldOneNotAttached)
    {
        InMemoryFileSystem  fs;
        DiagnosticStore     store    (fs, kRoot);
        std::string         den      = store.AddComputer ("Den", "Apple //e");
        std::string         first    = store.AddDrive ("First", DriveKind::DiskII, false);
        std::string         second   = store.AddDrive ("Second", DriveKind::DiskII, false);
        DrivePosition       position = MakeSlot (6, 1).position;
        ComputerPickResult  result;



        Assert::AreEqual (S_OK, DriveAssignment::MoveDrive (store, first, den, position));
        Assert::AreEqual (S_OK, ComputerPageModel::PickDrive (store, den, position, ComputerDriveOption { second, L"", false }, result));

        Assert::IsTrue (result.isChanged);
        Assert::AreEqual (den, store.FindDrive (second)->computerId);
        Assert::AreEqual (std::string(), store.FindDrive (first)->computerId);
    }



    TEST_METHOD (PickDrive_TheDriveAlreadyThere_ChangesNothing)
    {
        InMemoryFileSystem  fs;
        DiagnosticStore     store    (fs, kRoot);
        std::string         den      = store.AddComputer ("Den", "Apple //e");
        std::string         first    = store.AddDrive ("First", DriveKind::DiskII, false);
        DrivePosition       position = MakeSlot (6, 1).position;
        ComputerPickResult  result;



        Assert::AreEqual (S_OK, DriveAssignment::MoveDrive (store, first, den, position));
        Assert::AreEqual (S_OK, ComputerPageModel::PickDrive (store, den, position, ComputerDriveOption { first, L"", false }, result));

        Assert::IsFalse (result.isChanged);
        Assert::AreEqual (den, store.FindDrive (first)->computerId);
    }



    TEST_METHOD (PickDrive_NewDrive_IsMadeAtThePositionAndSelected)
    {
        InMemoryFileSystem  fs;
        DiagnosticStore     store    (fs, kRoot);
        std::string         den      = store.AddComputer ("Den", "Apple //e");
        DrivePosition       position = MakeSlot (6, 2).position;
        ComputerPickResult  result;
        size_t              before   = store.GetCatalog().drives.size();



        Assert::AreEqual (S_OK, ComputerPageModel::PickDrive (store, den, position, ComputerDriveOption { std::string(), L"", true }, result));

        Assert::IsTrue (result.isChanged);
        Assert::AreEqual (before + 1, store.GetCatalog().drives.size());
        Assert::IsNotNull (store.FindDrive (result.selectDriveId));
        Assert::AreEqual (den, store.FindDrive (result.selectDriveId)->computerId);
        Assert::AreEqual (std::string ("Slot 6, drive 2"), store.FindDrive (result.selectDriveId)->label);
    }



    TEST_METHOD (GetDriveOptionText_NamesThePlace)
    {
        InMemoryFileSystem  fs;
        DiagnosticStore     store  (fs, kRoot);
        std::string         den    = store.AddComputer ("Den", "Apple //e");
        DriveChoice         placed = { "d1", "Doug", den, MakeSlot (6, 1).position };
        DriveChoice         spare  = { "d2", "Spare", std::string(), MakeSlot (6, 1).position };



        Assert::AreEqual (std::wstring (L"Doug (on Den)"), ComputerPageModel::GetDriveOptionText (store.GetCatalog(), placed));
        Assert::AreEqual (std::wstring (L"Spare (not attached)"), ComputerPageModel::GetDriveOptionText (store.GetCatalog(), spare));
    }
};
