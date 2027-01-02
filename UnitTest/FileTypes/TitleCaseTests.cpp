#include "Pch.h"

#include "FileTypes/TitleCase.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





////////////////////////////////////////////////////////////////////////////////
//
//  TitleCaseTests
//
////////////////////////////////////////////////////////////////////////////////

TEST_CLASS (TitleCaseTests)
{
public:

    static void AssertCased (LPCWSTR expected, LPCWSTR text)
    {
        Assert::AreEqual (std::wstring (expected), TitleCase::FromCapitals (text));
    }


    TEST_METHOD (EachWordHasACapital)
    {
        AssertCased (L"Human",           L"HUMAN");
        AssertCased (L"Sir Rob",         L"SIR ROB");
        AssertCased (L"Chain Mail +1",   L"CHAIN MAIL +1");
        AssertCased (L"Anti-Magic Ring", L"ANTI-MAGIC RING");
        AssertCased (L"One-On-One",      L"ONE-ON-ONE");
        AssertCased (L"Blade Cusinart'", L"BLADE CUSINART'");
        AssertCased (L"Werdna's Amulet", L"WERDNA'S AMULET");
        AssertCased (L"",                L"");
    }


    TEST_METHOD (ASmallWordIsLowercaseUnlessFirstOrLast)
    {
        AssertCased (L"Sword of Fire",     L"SWORD OF FIRE");
        AssertCased (L"Lord of the Rings", L"LORD OF THE RINGS");
        AssertCased (L"The Witness",       L"THE WITNESS");
        AssertCased (L"Rob A",             L"ROB A");
    }


    TEST_METHOD (AWordAfterOneLetterAndAHyphenIsLowercase)
    {
        AssertCased (L"P-lyze",      L"P-LYZE");
        AssertCased (L"The X-ray",   L"THE X-RAY");
        AssertCased (L"Jean-Luc",    L"JEAN-LUC");
    }


    TEST_METHOD (ARomanNumeralIsInCapitals)
    {
        AssertCased (L"Lokil II",               L"LOKIL II");
        AssertCased (L"Casso XIV",              L"CASSO XIV");
        AssertCased (L"Ultima IV: The Avatar",  L"ULTIMA IV: THE AVATAR");
        AssertCased (L"Vix",                    L"VIX");
        AssertCased (L"Mix",                    L"MIX");
        AssertCased (L"Lokil Iiii",             L"LOKIL IIII");
    }


    TEST_METHOD (RomanNumeralsAreFromOneToThirtyNine)
    {
        for (LPCWSTR numeral : { L"I", L"III", L"IV", L"V", L"VIII", L"IX", L"X", L"XIX", L"XXIV", L"XXXIX" })
        {
            Assert::IsTrue (TitleCase::IsRomanNumeral (numeral), numeral);
        }

        for (LPCWSTR word : { L"", L"IIII", L"VV", L"IVI", L"IXI", L"XXXX", L"iv", L"L" })
        {
            Assert::IsFalse (TitleCase::IsRomanNumeral (word), word);
        }
    }


    TEST_METHOD (DosAndOkAreInCapitals)
    {
        AssertCased (L"DOS 3.3 System Master", L"DOS 3.3 SYSTEM MASTER");
        AssertCased (L"OK",                    L"OK");
    }


    TEST_METHOD (TextWithALowercaseLetterIsReturnedAsItIs)
    {
        AssertCased (L"McROB",  L"McROB");
        AssertCased (L"Item 9", L"Item 9");
    }
};
