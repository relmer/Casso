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
};
