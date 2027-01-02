#include "Pch.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





////////////////////////////////////////////////////////////////////////////////
//
//  TextInputGroupedTests
//
//  A field in groups, such as a MAC address: the separators are filled in as
//  the text is typed, and Backspace and Delete step over them.
//
////////////////////////////////////////////////////////////////////////////////

TEST_CLASS (TextInputGroupedTests)
{
public:

    static void MakeMacField (DxuiTextInput & input)
    {
        input.SetGroupedFormat (L':', 2, 6, [] (wchar_t ch) { return iswxdigit (ch) != 0; });
        input.SetFocused       (true);
    }


    //  A number of up to five digits, grouped in threes with a comma.
    static void MakeNumberField (DxuiTextInput & input)
    {
        input.SetNumberFormat (L",", [] (const std::wstring & text)
        {
            std::wstring  digits = text;

            std::erase (digits, L',');

            for (size_t at = digits.size(); at > 3; at -= 3)
            {
                digits.insert (at - 3, 1, L',');
            }

            return digits;
        });

        input.SetMaxLength (5);
        input.SetFocused   (true);
    }


    static void Type (DxuiTextInput & input, const wchar_t * text)
    {
        for (const wchar_t * ch = text; *ch != L'\0'; ch++)
        {
            input.OnChar (*ch);
        }
    }


    TEST_METHOD (SeparatorsAreFilledInAndLettersMadeUpperCase)
    {
        DxuiTextInput  input;



        MakeMacField (input);
        Type (input, L"02ca5g5");

        Assert::AreEqual (std::wstring (L"02:CA:55"), input.GetText(), L"g is not a hex digit");
        Assert::AreEqual ((size_t) 8, input.GetCaret());

        Type (input, L"0000421");
        Assert::AreEqual (std::wstring (L"02:CA:55:00:00:42"), input.GetText(), L"no more than six groups");
    }


    TEST_METHOD (ValidatorUndoesARejectedEdit)
    {
        DxuiTextInput  input;
        int            changes = 0;



        input.SetValidator ([] (const std::wstring & text) { return text.size() <= 3 && text.find (L'x') == std::wstring::npos; });
        input.SetOnChange  ([&] (const std::wstring &) { changes++; });
        input.SetFocused   (true);
        Type (input, L"1x23" L"4");

        Assert::AreEqual (std::wstring (L"123"), input.GetText());
        Assert::AreEqual ((size_t) 3, input.GetCaret());
        Assert::AreEqual (3, changes, L"rejected edits fire no change");
    }


    TEST_METHOD (BackspaceAndDeleteStepOverASeparator)
    {
        DxuiTextInput  input;



        MakeMacField (input);
        Type (input, L"02CA55");

        input.SetSelection (3, 3);
        input.OnKey ((WPARAM) VK_BACK);
        Assert::AreEqual (std::wstring (L"0C:A5:5"), input.GetText(), L"Backspace after a colon removes the digit before it");
        Assert::AreEqual ((size_t) 1, input.GetCaret());

        input.SetSelection (2, 2);
        input.OnKey ((WPARAM) VK_DELETE);
        Assert::AreEqual (std::wstring (L"0C:55"), input.GetText(), L"Delete before a colon removes the digit after it");
    }


    TEST_METHOD (PasteIsFormatted)
    {
        DxuiTextInput  input;



        MakeMacField (input);
        Type (input, L"02-ca-55 00.00.42");

        Assert::AreEqual (std::wstring (L"02:CA:55:00:00:42"), input.GetText());
    }


    TEST_METHOD (ANumberIsGroupedAsItIsTyped)
    {
        DxuiTextInput  input;
        std::wstring   reported;



        MakeNumberField (input);
        input.SetOnChange ([&] (const std::wstring & text) { reported = text; });
        Type (input, L"12345");

        Assert::AreEqual (std::wstring (L"12,345"), input.GetText());
        Assert::AreEqual (std::wstring (L"12,345"), reported);
        Assert::AreEqual ((size_t) 6, input.GetCaret());

        Type (input, L"6");
        Assert::AreEqual (std::wstring (L"12,345"), input.GetText(), L"the separator isn't one of the five digits");

        input.SetText (L"9876");
        Assert::AreEqual (std::wstring (L"9,876"), input.GetText());
    }


    TEST_METHOD (TheCaretStaysAtItsDigitWhenANumberIsGrouped)
    {
        DxuiTextInput  input;



        MakeNumberField (input);
        Type (input, L"12345");
        input.OnKey ((WPARAM) VK_LEFT);
        input.OnKey ((WPARAM) VK_LEFT);
        input.OnKey ((WPARAM) VK_LEFT);
        input.OnKey ((WPARAM) VK_BACK);

        Assert::AreEqual (std::wstring (L"1,345"), input.GetText(), L"Backspace after the separator removes the 2");
        Assert::AreEqual ((size_t) 1, input.GetCaret());

        input.OnKey ((WPARAM) VK_DELETE);
        Assert::AreEqual (std::wstring (L"145"), input.GetText(), L"Delete before the separator removes the 3");
    }


    TEST_METHOD (TheSpinnerStepsAGroupedNumber)
    {
        DxuiTextInput  input;



        MakeNumberField (input);
        input.SetSpinRange (0, 99999);
        input.SetText      (L"1999");
        input.OnKey ((WPARAM) VK_UP);

        Assert::AreEqual (std::wstring (L"2,000"), input.GetText());
    }
};
