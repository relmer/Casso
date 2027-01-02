#include "Pch.h"
#include "CassoExplorer/Model/EditSessionTools.h"
#include "Core/NumberFormat.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





////////////////////////////////////////////////////////////////////////////////
//
//  EditSessionToolsTests
//
//  The write goes to a fake target.
//
////////////////////////////////////////////////////////////////////////////////

TEST_CLASS (EditSessionToolsTests)
{
public:

    struct FakeTarget : IRosterWriteTarget
    {
        bool               isSame  = true;
        bool               fails   = false;
        int                writes  = 0;
        std::vector<Byte>  written;

        bool  IsSameFile (std::span<const Byte>) override { return isSame; }

        Outcome  Write (std::span<const Byte> bytes) override
        {
            Outcome  outcome;

            writes++;
            written.assign (bytes.begin(), bytes.end());

            outcome.succeeded = !fails;
            outcome.message   = fails ? L"The disk is full." : L"";

            return outcome;
        }
    };


    TEST_METHOD (DigitsWithSpacesAroundThemAreANumber)
    {
        uint64_t  value = 0;

        Assert::IsTrue   (EditSessionTools::TryParseNumber (L" 5000 ", value));
        Assert::AreEqual ((uint64_t) 5000, value);
        Assert::IsTrue   (EditSessionTools::TryParseNumber (NumberFormat::FormatInteger (1234567), value));
        Assert::AreEqual ((uint64_t) 1234567, value);
    }


    TEST_METHOD (OtherTextIsNotANumber)
    {
        uint64_t  value = 7;

        for (const wchar_t * text : { L"", L"  ", L"-1", L"12x", L"1 2x", L"99999999999999999999" })
        {
            Assert::IsFalse (EditSessionTools::TryParseNumber (text, value), text);
        }

        Assert::AreEqual ((uint64_t) 7, value);
    }


    TEST_METHOD (TheBytesAreWrittenToTheTarget)
    {
        FakeTarget                   target;
        std::vector<Byte>            before  = { 1, 2, 3 };
        std::vector<Byte>            after   = { 1, 9, 3 };
        IRosterWriteTarget::Outcome  outcome = EditSessionTools::WriteFile (target, before, after, L"SCENARIO.DATA");

        Assert::IsTrue   (outcome.succeeded);
        Assert::IsTrue   (outcome.message.empty());
        Assert::AreEqual (1, target.writes);
        Assert::IsTrue   (target.written == after);
    }


    TEST_METHOD (AChangedFileIsNotWritten)
    {
        FakeTarget                   target;
        std::vector<Byte>            bytes = { 1, 2, 3 };
        IRosterWriteTarget::Outcome  outcome;

        target.isSame = false;
        outcome       = EditSessionTools::WriteFile (target, bytes, bytes, L"SCENARIO.DATA");

        Assert::IsFalse  (outcome.succeeded);
        Assert::AreEqual (0, target.writes);
        Assert::AreEqual (std::wstring (L"SCENARIO.DATA changed on the disk since the editor opened. Nothing was written."), outcome.message);
    }


    TEST_METHOD (AFailedWriteIsReported)
    {
        FakeTarget                   target;
        std::vector<Byte>            bytes = { 1, 2, 3 };
        IRosterWriteTarget::Outcome  outcome;

        target.fails = true;
        outcome      = EditSessionTools::WriteFile (target, bytes, bytes, L"SCENARIO.DATA");

        Assert::IsFalse  (outcome.succeeded);
        Assert::AreEqual (std::wstring (L"The disk is full.\n\nThe disk wasn't changed."), outcome.message);
    }


    TEST_METHOD (TheEditIsBlockedOffAWritableImage)
    {
        Assert::AreEqual (std::wstring (L"Characters can be edited only on a disk image."), EditSessionTools::GetEditBlockReason (false, false, false, 3));
        Assert::AreEqual (std::wstring (L"Characters can be edited only on a disk image."), EditSessionTools::GetEditBlockReason (true,  false, true,  3));
        Assert::AreEqual (std::wstring (L"The disk is write-protected."),                    EditSessionTools::GetEditBlockReason (true,  true,  false, 3));
        Assert::AreEqual (std::wstring (L"The disk has no characters."),                     EditSessionTools::GetEditBlockReason (true,  false, false, 0));
        Assert::AreEqual (std::wstring (L"The disk has no saved games."),                    EditSessionTools::GetEditBlockReason (true,  false, false, 0, true));
        Assert::AreEqual (std::wstring (L"The disk image can't be written."),                EditSessionTools::GetEditBlockReason (true,  false, false, 3, false, false));
        Assert::AreEqual (std::wstring (L"The disk is write-protected."),                    EditSessionTools::GetEditBlockReason (true,  true,  false, 3, false, false));
        Assert::IsTrue   (EditSessionTools::GetEditBlockReason (true, false, false, 3).empty());
    }


    TEST_METHOD (TheDiscardQuestionHasTheCountAndTheNoun)
    {
        Assert::AreEqual (std::wstring (L"Discard changes to 1 character?"),   EditSessionTools::GetDiscardQuestion (1, L"character"));
        Assert::AreEqual (std::wstring (L"Discard changes to 3 characters?"),  EditSessionTools::GetDiscardQuestion (3, L"character"));
        Assert::AreEqual (std::wstring (L"Discard changes to 1 saved game?"),  EditSessionTools::GetDiscardQuestion (1, L"saved game"));
        Assert::AreEqual (std::wstring (L"Discard changes to 3 saved games?"), EditSessionTools::GetDiscardQuestion (3, L"saved game"));
    }


    TEST_METHOD (NoChangeHasNoDiscardQuestion)
    {
        Assert::IsTrue (EditSessionTools::GetDiscardQuestion (0, L"character").empty());
    }
};
