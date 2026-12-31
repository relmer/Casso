#include "Pch.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





////////////////////////////////////////////////////////////////////////////////
//
//  DxuiAccessKeysTests
//
////////////////////////////////////////////////////////////////////////////////

TEST_CLASS (DxuiAccessKeysTests)
{
public:

    static DxuiPopupMenuItem  MakeRow (const wchar_t * label)
    {
        std::shared_ptr<DxuiCommand>  command = std::make_shared<DxuiCommand>();



        command->label = label;

        return DxuiPopupMenuItem::ForCommand (command);
    }


    static std::wstring  GetLabel (const std::vector<DxuiPopupMenuItem> & rows, size_t index)
    {
        return rows[index].command->GetLabelText();
    }


    TEST_METHOD (MarkedKeysAreKeptAndClashesGetAnotherLetter)
    {
        std::vector<DxuiPopupMenuItem>  rows = { MakeRow (L"Sa&lvage"), DxuiPopupMenuItem::ForSeparator(), MakeRow (L"Show f&loppy drives"), MakeRow (L"&Find") };



        DxuiAccessKeys::MakeUnique (rows);

        Assert::AreEqual (std::wstring (L"Sa&lvage"),            GetLabel (rows, 0));
        Assert::AreEqual (std::wstring (L"&Show floppy drives"), GetLabel (rows, 2), L"the first free letter that starts a word");
        Assert::AreEqual (std::wstring (L"&Find"),               GetLabel (rows, 3), L"a later row's mark is taken first");
    }


    TEST_METHOD (UnmarkedRowsGetAKeyAndHiddenRowsTakeNone)
    {
        std::vector<DxuiPopupMenuItem>  rows   = { MakeRow (L"&Insert"), MakeRow (L"Insert R&&D.dsk") };
        std::shared_ptr<DxuiCommand>    hidden = std::make_shared<DxuiCommand>();



        hidden->label     = L"&Run";
        hidden->isVisible = [] () { return false; };
        rows.push_back (DxuiPopupMenuItem::ForCommand (hidden));

        DxuiAccessKeys::MakeUnique (rows);

        Assert::AreEqual (std::wstring (L"Insert &R&&D.dsk"), GetLabel (rows, 1), L"a literal ampersand stays doubled");
    }


    TEST_METHOD (TheLabelIsReadWhenItIsPainted)
    {
        std::shared_ptr<DxuiCommand>    command = std::make_shared<DxuiCommand>();
        std::vector<DxuiPopupMenuItem>  rows    = { MakeRow (L"&Hide") };
        std::wstring                    text    = L"S&how it";



        command->labelText = [&text] () { return text; };
        rows.push_back (DxuiPopupMenuItem::ForCommand (command));

        DxuiAccessKeys::MakeUnique (rows);
        Assert::AreEqual (std::wstring (L"&Show it"), GetLabel (rows, 1));

        text = L"Close &it, sir";
        Assert::AreEqual (std::wstring (L"Close it, &sir"), GetLabel (rows, 1), L"on the word that starts with it");

        text = L"C&lose it";
        Assert::AreEqual (std::wstring (L"Clo&se it"), GetLabel (rows, 1));

        text = L"&Hug";
        Assert::AreEqual (std::wstring (L"Hug"), GetLabel (rows, 1), L"no mark without the letter");
    }
};
