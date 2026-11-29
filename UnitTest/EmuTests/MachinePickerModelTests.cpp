#include "Pch.h"

#include "Config/MachinePickerModel.h"
#include "Config/StockMachines.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





////////////////////////////////////////////////////////////////////////////////
//
//  MakeRows
//
//  The //e takes the image as it is, the ][+ takes it in a temporary copy,
//  and the ][ can't boot it.
//
////////////////////////////////////////////////////////////////////////////////

static std::vector<MachinePickerModel::Row> MakeRows()
{
    MachinePickerModel::Row  asIs;
    MachinePickerModel::Row  partial;
    MachinePickerModel::Row  cantBoot;



    cantBoot.machine       = StockMachines::Find ("Apple2");
    cantBoot.check.fit     = MachineFit::CantBoot;
    cantBoot.check.warning = L"The Apple ][ can't open image.po: it isn't a disk image Casso can boot.";

    partial.machine       = StockMachines::Find ("Apple2Plus");
    partial.check.fit     = MachineFit::NeedsAdditions;
    partial.check.warning = L"Your Apple ][+ doesn't have a 3.5-inch drive";
    partial.check.added   = { L"a 3.5-inch drive and controller in slot 7" };

    asIs.machine   = StockMachines::Find ("Apple2e");
    asIs.check.fit = MachineFit::AsIs;

    return { cantBoot, partial, asIs };
}





////////////////////////////////////////////////////////////////////////////////
//
//  MachinePickerModelTests
//
////////////////////////////////////////////////////////////////////////////////

TEST_CLASS (MachinePickerModelTests)
{
public:

    TEST_METHOD (SetRows_SelectsTheLastSelectedMachine)
    {
        MachinePickerModel  model;



        model.SetRows (MakeRows(), "apple2plus");

        Assert::AreEqual (std::string ("Apple2Plus"), model.GetSelectedId());
    }

    TEST_METHOD (SetRows_WithoutALastMachine_SelectsTheFirstThatTakesTheImage)
    {
        MachinePickerModel  model;



        model.SetRows (MakeRows(), "");

        Assert::AreEqual (2, model.GetSelected());
    }

    TEST_METHOD (AsIs_OpensWithOrWithoutTheCopy)
    {
        MachinePickerModel  model;



        model.SetRows (MakeRows(), "Apple2e");

        Assert::IsTrue (model.CanOpen());
        model.SetTemporary (true);
        Assert::IsTrue (model.CanOpen());
        Assert::AreEqual (std::wstring (L"Use a temporary copy of your Apple //e"), model.GetCopyLabel());
    }

    TEST_METHOD (NeedsAdditions_OpensOnlyAsACopy)
    {
        MachinePickerModel  model;



        model.SetRows (MakeRows(), "Apple2Plus");

        Assert::IsFalse (model.CanOpen());
        Assert::IsTrue (model.CanCopy());
        model.SetTemporary (true);
        Assert::IsTrue (model.CanOpen());
        Assert::AreEqual (std::wstring (L"Use a temporary copy of your Apple ][+ with a 3.5-inch drive and controller in slot 7 added"), model.GetCopyLabel());
    }

    TEST_METHOD (CantBoot_DoesNotOpen)
    {
        MachinePickerModel  model;



        model.SetRows (MakeRows(), "Apple2");
        model.SetTemporary (true);

        Assert::IsFalse (model.CanOpen());
        Assert::IsFalse (model.CanCopy());
    }

    TEST_METHOD (Select_OutOfRange_KeepsTheSelection)
    {
        MachinePickerModel  model;



        model.SetRows (MakeRows(), "Apple2e");
        model.Select (7);

        Assert::AreEqual (2, model.GetSelected());
    }
};
