#include "Pch.h"

#include "CppUnitTest.h"
#include "Shell/StateSaveProgress.h"
#include "Ui/StateSaveProgressDialog.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





////////////////////////////////////////////////////////////////////////////////
//
//  StateSaveProgressTests
//
//  When the progress dialog for saving the state is due, and what is in it.
//
////////////////////////////////////////////////////////////////////////////////

TEST_CLASS (StateSaveProgressTests)
{
public:

    TEST_METHOD (TheDialogIsDueAfterHalfASecond)
    {
        constexpr uint64_t  kStart = 1000;

        StateSaveProgress  progress;



        Assert::IsFalse (progress.IsDue (kStart), L"no save");

        progress.Begin (kStart);

        Assert::IsFalse (progress.IsDue (kStart + 499), L"a short save");
        Assert::IsTrue  (progress.IsDue (kStart + 500));

        progress.End();

        Assert::IsFalse (progress.IsDue (kStart + 500), L"a save that ended");
    }


    TEST_METHOD (EachImageIsAStep)
    {
        StateSaveProgress  progress;
        uint32_t           first = 0;



        progress.Begin (0);
        first = progress.GetSaveId();

        Assert::AreEqual (0.0f, progress.GetFraction());

        progress.SetImages (3);
        progress.AddImage();

        Assert::AreEqual (std::wstring (L"Saving the machine's state: 25%"), StateSaveProgressDialog::GetText (progress.GetFraction()));

        progress.Begin (0);

        Assert::AreEqual    (0.0f, progress.GetFraction(), L"a new save starts over");
        Assert::AreNotEqual (first, progress.GetSaveId());
    }
};
