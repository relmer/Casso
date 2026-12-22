#include "Pch.h"
#include "../EhmTestHelper.h"
#include "CassoExplorer/Model/PreviewSaveChoices.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





////////////////////////////////////////////////////////////////////////////////
//
//  PreviewSaveChoicesTests
//
//  Save as's file types for each kind of view, the type read back from the
//  name picked, and the text of each kind of view.
//
////////////////////////////////////////////////////////////////////////////////

TEST_CLASS (PreviewSaveChoicesTests)
{
public:

    using Kind = PreviewSaveChoices::Kind;

    static std::vector<Kind> GetKinds (const std::vector<PreviewSaveChoices::Choice> & choices)
    {
        std::vector<Kind>  kinds;



        for (const PreviewSaveChoices::Choice & choice : choices)
        {
            kinds.push_back (choice.kind);
        }

        return kinds;
    }


    TEST_METHOD (Picture_PngFirstThenGetsConversionAndTheBytes)
    {
        PreviewContent                           preview;
        std::vector<PreviewSaveChoices::Choice>  choices;



        preview.kind = PreviewContent::Kind::Picture;
        preview.bgra.assign (4, 0);

        PreviewSaveChoices::Build (preview, L"PICTURE.png", choices);

        Assert::IsTrue (GetKinds (choices) == std::vector<Kind> { Kind::ViewPicture, Kind::Original, Kind::AppleSingle },
                        L"Get's PNG is the view's PNG, listed once");
        Assert::AreEqual (std::wstring (L"png"), choices[0].extension);
    }


    TEST_METHOD (Document_TextAsDisplayedThenGetsRtf)
    {
        PreviewContent                           preview;
        std::vector<PreviewSaveChoices::Choice>  choices;



        preview.kind = PreviewContent::Kind::Document;

        PreviewSaveChoices::Build (preview, L"LETTER.rtf", choices);

        Assert::IsTrue (GetKinds (choices) == std::vector<Kind> { Kind::ViewText, Kind::Converted, Kind::Original, Kind::AppleSingle });
        Assert::AreEqual (std::wstring (L"rtf"), choices[1].extension);
    }


    TEST_METHOD (Match_ReadsTheTypeFromTheExtension)
    {
        PreviewContent                           preview;
        std::vector<PreviewSaveChoices::Choice>  choices;



        preview.kind = PreviewContent::Kind::Document;
        PreviewSaveChoices::Build (preview, L"LETTER.RTF", choices);

        Assert::IsTrue (PreviewSaveChoices::Match (choices, L"C:\\Out\\letter.TXT") == Kind::ViewText);
        Assert::IsTrue (PreviewSaveChoices::Match (choices, L"C:\\Out\\letter.rtf") == Kind::Converted);
        Assert::IsTrue (PreviewSaveChoices::Match (choices, L"C:\\Out\\letter.as")  == Kind::AppleSingle);
        Assert::IsTrue (PreviewSaveChoices::Match (choices, L"C:\\Out\\letter.dat") == Kind::Original, L"Any other extension is the original bytes");
    }


    TEST_METHOD (GetViewText_OfEachKind)
    {
        PreviewContent  preview;
        Paragraph       paragraph;



        preview.kind  = PreviewContent::Kind::Listing;
        preview.lines = { L"10 PRINT", L"20 END" };
        Assert::AreEqual (std::wstring (L"10 PRINT\r\n20 END\r\n"), PreviewSaveChoices::GetViewText (preview));

        preview       = PreviewContent();
        preview.kind  = PreviewContent::Kind::Grid;
        preview.grid  = Grid { { L"A", L"B" }, { { L"1", L"2" } } };
        Assert::AreEqual (std::wstring (L"A\tB\r\n1\t2\r\n"), PreviewSaveChoices::GetViewText (preview));

        preview        = PreviewContent();
        preview.kind   = PreviewContent::Kind::Hex;
        preview.bytes  = { 0xC1, 0x42, 0x00 };
        preview.origin = 0x0800;
        Assert::AreEqual (std::wstring (L"0800  C1 42 00" + std::wstring (13 * 3, L' ') + L"  AB.\r\n"), PreviewSaveChoices::GetViewText (preview));

        preview          = PreviewContent();
        preview.kind     = PreviewContent::Kind::Document;
        paragraph.runs   = { Run { L"Dear " }, Run { L"Sir", true } };
        preview.paragraphs = { paragraph };
        Assert::AreEqual (std::wstring (L"Dear Sir\r\n"), PreviewSaveChoices::GetViewText (preview));
    }


    //  Assert that HasViewText matches whether GetViewText returns any text.
    static void AssertHasViewText (const PreviewContent & preview, bool expected, const wchar_t * message)
    {
        Assert::AreEqual (expected, PreviewSaveChoices::HasViewText (preview), message);
        Assert::AreEqual (!PreviewSaveChoices::GetViewText (preview).empty(), PreviewSaveChoices::HasViewText (preview), message);
    }


    TEST_METHOD (HasViewText_Document)
    {
        PreviewContent  preview;
        Paragraph       paragraph;



        preview.kind = PreviewContent::Kind::Document;
        AssertHasViewText (preview, false, L"A document with no paragraphs has no text");

        preview.paragraphs = { Paragraph() };
        AssertHasViewText (preview, true, L"An empty paragraph is a line of its own");

        paragraph.runs     = { Run { L"" }, Run { L"" } };
        preview.paragraphs = { paragraph, paragraph };
        AssertHasViewText (preview, true, L"Paragraphs of empty runs are lines");

        paragraph.runs     = { Run { L"Dear Sir" } };
        preview.paragraphs = { paragraph };
        AssertHasViewText (preview, true, L"A paragraph with text");
    }


    TEST_METHOD (HasViewText_RecordTables)
    {
        PreviewContent               preview;
        Paragraph                    paragraph;
        std::shared_ptr<RecordTable> table = std::make_shared<RecordTable>();
        RecordTable::Record          record;



        preview.kind       = PreviewContent::Kind::Document;
        paragraph.table    = table;
        preview.paragraphs = { paragraph };
        AssertHasViewText (preview, false, L"A table with no title and no records flattens to nothing");

        table->records = { RecordTable::Record() };
        AssertHasViewText (preview, false, L"One record with no card or details flattens to nothing");

        table->records = { RecordTable::Record(), RecordTable::Record() };
        AssertHasViewText (preview, true, L"A second record adds the blank line between records");

        record.card.push_back (Paragraph());
        table->records = { record };
        AssertHasViewText (preview, true, L"A record's card is a paragraph");

        table->records.clear();
        table->title = L"Customers";
        AssertHasViewText (preview, true, L"The title is a paragraph");
    }


    TEST_METHOD (HasViewText_OtherKinds)
    {
        PreviewContent  preview;



        preview.kind = PreviewContent::Kind::Listing;
        AssertHasViewText (preview, false, L"A listing with no lines");

        preview.lines = { L"10 PRINT" };
        AssertHasViewText (preview, true, L"A listing with a line");

        preview      = PreviewContent();
        preview.kind = PreviewContent::Kind::Grid;
        AssertHasViewText (preview, true, L"A grid always has its heading line");

        preview      = PreviewContent();
        preview.kind = PreviewContent::Kind::Variables;
        AssertHasViewText (preview, false, L"No variables");

        preview.variables = { VariableRow { L"A", L"Real", L"1" } };
        AssertHasViewText (preview, true, L"A variable");

        preview      = PreviewContent();
        preview.kind = PreviewContent::Kind::Hex;
        AssertHasViewText (preview, false, L"No bytes");

        preview.bytes = { 0x41 };
        AssertHasViewText (preview, true, L"A byte is a dump line");

        preview       = PreviewContent();
        preview.kind  = PreviewContent::Kind::Hex;
        preview.lines = { L"0800: 41" };
        AssertHasViewText (preview, true, L"A hex view's lines");

        preview      = PreviewContent();
        preview.kind = PreviewContent::Kind::Picture;
        AssertHasViewText (preview, false, L"A picture has no lines of text");
    }
};
