#include "Pch.h"
#include "../EhmTestHelper.h"
#include "../CaptureTests/FakeHostDialogs.h"
#include "Ui/DiskInspector/InspectorImagePicker.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





////////////////////////////////////////////////////////////////////////////////
//
//  InspectorImagePickerTests
//
//  "Compare with..." in the disk and block inspectors: the request goes to
//  the app's dialogs as a disk image, which opens Casso's disk image
//  picker, in the folder of the image being inspected.
//
////////////////////////////////////////////////////////////////////////////////

TEST_CLASS (InspectorImagePickerTests)
{
public:

    TEST_METHOD (PickImageToCompare_AsksForADiskImageInTheImagesFolder)
    {
        FakeHostDialogs  dialogs;
        std::wstring     path;
        bool             isPicked = false;



        dialogs.path = L"C:\\Disks\\B.po";

        AssertSucceeded (InspectorImagePicker::PickImageToCompare (&dialogs, nullptr, L"C:\\Disks\\A.po", true, path, isPicked));

        Assert::AreEqual (1, dialogs.opens);
        Assert::IsTrue (dialogs.lastSpec.content == FileDialogContent::Images);
        Assert::AreEqual (std::wstring (L"Compare with"), dialogs.lastSpec.title);
        Assert::AreEqual (std::wstring (L"C:\\Disks"), dialogs.lastSpec.initialFolder.wstring());
        Assert::IsTrue (isPicked);
        Assert::AreEqual (std::wstring (L"C:\\Disks\\B.po"), path);
    }


    TEST_METHOD (PickImageToCompare_ListsBlockImagesOrDiskImages)
    {
        FakeHostDialogs  dialogs;
        std::wstring     path;
        bool             isPicked = false;



        AssertSucceeded (InspectorImagePicker::PickImageToCompare (&dialogs, nullptr, L"A.hdv", true, path, isPicked));
        Assert::IsTrue (dialogs.lastSpec.filters.front().pattern.find (L"*.hdv") != std::wstring::npos);
        Assert::IsTrue (dialogs.lastSpec.filters.front().pattern.find (L"*.sider") != std::wstring::npos);

        AssertSucceeded (InspectorImagePicker::PickImageToCompare (&dialogs, nullptr, L"A.woz", false, path, isPicked));
        Assert::IsTrue (dialogs.lastSpec.filters.front().pattern.find (L"*.woz") != std::wstring::npos);
    }


    TEST_METHOD (PickImageToCompare_CanceledReturnsNoPath)
    {
        FakeHostDialogs  dialogs;
        std::wstring     path     = L"old";
        bool             isPicked = true;



        dialogs.picks = false;

        AssertSucceeded (InspectorImagePicker::PickImageToCompare (&dialogs, nullptr, L"A.po", true, path, isPicked));

        Assert::IsFalse (isPicked);
        Assert::IsTrue (path.empty());
    }
};