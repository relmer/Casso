#include "Pch.h"
#include "CassoExplorer/Model/PreviewText.h"
#include "Core/UnicodeSymbols.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





////////////////////////////////////////////////////////////////////////////////
//
//  RecordTableRowsTests
//
//  A document's record table as text rows: a table in a wide view, cards in
//  a narrow one, each record's details under it in both.
//
////////////////////////////////////////////////////////////////////////////////

TEST_CLASS (RecordTableRowsTests)
{
public:

    static std::vector<Paragraph> MakeDocument()
    {
        auto                 table = std::make_shared<RecordTable>();
        RecordTable::Record  record;
        Paragraph            card;
        Paragraph            detail;
        Paragraph            title;
        Paragraph            holder;



        table->headings = { L"Name", L"Class" };

        for (const wchar_t * name : { L"ELVE", L"SHADE" })
        {
            record       = RecordTable::Record();
            record.cells = { Run { name, true }, Run { L"Bishop" } };
            card.runs    = { Run { name, true }, Run { L"   Bishop" } };
            detail.runs  = { Run { L"      MACE" }, Run { L"\t" }, Run { L"equipped" } };
            record.card    = { card };
            record.details = { detail };
            table->records.push_back (record);
        }

        title.runs   = { Run { L"Roster" } };
        holder.table = table;

        return { title, holder };
    }


    TEST_METHOD (Wide_IsAHeadingRowAndARowARecord)
    {
        std::vector<int>                outParagraph;
        std::vector<DxuiTextView::Row>  rows = PreviewText::BuildDocumentRows (MakeDocument(), {}, TableForm::Table, &outParagraph);



        Assert::AreEqual ((size_t) 7, rows.size(), L"The title, the headings, and a row and a detail for each record, a blank row between");
        Assert::IsTrue   (rows[4].cells.empty(), L"The blank row between records with details");
        Assert::IsTrue   (rows[5].cells == std::vector<std::wstring> ({ L"SHADE", L"Bishop" }));
        Assert::IsTrue   (rows[1].cells == std::vector<std::wstring> ({ L"Name", L"Class" }));
        Assert::IsTrue   (rows[1].spans[0].bold, L"The headings are bold");
        Assert::IsTrue   (rows[2].cells == std::vector<std::wstring> ({ L"ELVE", L"Bishop" }));
        Assert::IsTrue   (rows[3].cells == std::vector<std::wstring> ({ L"      MACE", L"equipped" }), L"The record's detail is under it, its tab a column");
        Assert::IsTrue   (outParagraph == std::vector<int> ({ 0, 1, 1, 1, 1, 1, 1 }), L"Each row's paragraph");
    }


    TEST_METHOD (Fields_AreTheFirstCellThenHeadingAndValuePairs)
    {
        std::vector<DxuiTextView::Row>  rows = PreviewText::BuildDocumentRows (MakeDocument(), {}, TableForm::TwoFields);



        Assert::AreEqual ((size_t) 10, rows.size(), L"The title, then the name, its fields, and a detail's label and value for each record, a blank line between");
        Assert::AreEqual (std::wstring (L"ELVE"), rows[1].cells[0]);
        Assert::IsTrue   (rows[2].cells == std::vector<std::wstring> ({ L"   Class Bishop" }));
        Assert::AreEqual (std::wstring (L""),      rows[5].cells[0]);
        Assert::AreEqual (std::wstring (L"SHADE"), rows[6].cells[0]);
    }


    TEST_METHOD (Fields_HeadingReplacesTheFirstCellAndItsColumns)
    {
        auto                            table = std::make_shared<RecordTable>();
        RecordTable::Record             record;
        Paragraph                       holder;
        std::vector<DxuiTextView::Row>  rows;



        record.cells     = { Run { L"ELVE" }, Run { L"18" }, Run { L"Bishop" }, Run { L"32" }, Run { L"Good" } };
        record.heading   = { Run { L"ELVE", true }, Run { L", Good Bishop" } };
        table->headings  = { L"Name", L"Age", L"Class", L"Gold", L"Alignment" };
        table->records   = { record };
        table->notInFields = { 2, 4 };
        holder.table     = table;

        rows = PreviewText::BuildDocumentRows ({ holder }, {}, TableForm::TwoFields);

        Assert::AreEqual ((size_t) 2, rows.size());
        Assert::AreEqual (std::wstring (L"ELVE, Good Bishop"), rows[0].cells[0]);
        Assert::IsTrue   (rows[1].cells == std::vector<std::wstring> ({ L"   Age 18   ", L"Gold 32" }));
        Assert::IsTrue   (std::any_of (rows[1].spans.begin(), rows[1].spans.end(), [] (const DxuiTextView::Span & s) { return s.cell == 1 && s.start == 5 && s.bold; }), L"A plain value is bold, as in the details");
    }


    //  A detail's label is at the fields' indent, and its value starts in the
    //  second field's column. In a narrow view, the value is under the label.
    TEST_METHOD (Fields_LineUpWithTheDetailsUnderThem)
    {
        auto                            table = std::make_shared<RecordTable>();
        RecordTable::Record             record;
        Paragraph                       detail;
        Paragraph                       holder;
        std::vector<DxuiTextView::Row>  rows;



        detail.runs     = { Run { L"Items", false, false, false, RunColor::Muted }, Run { L"\t" }, Run { L"MACE, HELM", true } };
        record.cells    = { Run { L"ELVE" }, Run { L"18" }, Run { L"32" } };
        record.details  = { detail };
        table->headings = { L"Name", L"Age", L"Gold" };
        table->records  = { record };
        holder.table    = table;

        rows = PreviewText::BuildDocumentRows ({ holder }, {}, TableForm::ThreeFields);

        Assert::AreEqual ((size_t) 3, rows.size());
        Assert::IsTrue   (rows[1].cells == std::vector<std::wstring> ({ L"   Age 18   ", L"Gold 32" }));
        Assert::IsTrue   (rows[2].cells == std::vector<std::wstring> ({ L"   Items   ", L"MACE, HELM" }));
        Assert::IsTrue   (rows[2].canWrap && !rows[1].canWrap, L"A long list wraps, and the fields don't");
        Assert::AreEqual (0, rows[2].spans.back().start, L"The indent moves only the label's span");

        rows = PreviewText::BuildDocumentRows ({ holder }, {}, TableForm::Table);

        Assert::IsTrue (rows[2].cells == std::vector<std::wstring> ({ L"Items", L"MACE, HELM" }), L"In a table the label is under the name");

        rows = PreviewText::BuildDocumentRows ({ holder }, {}, TableForm::TwoFields);

        Assert::AreEqual ((size_t) 4, rows.size());
        Assert::IsTrue   (rows[2].cells == std::vector<std::wstring> ({ L"   Items" }));
        Assert::IsTrue   (rows[3].cells == std::vector<std::wstring> ({ L"      MACE, HELM" }));
        Assert::AreEqual (6, rows[3].wrapIndent, L"The next lines start under the first item");
        Assert::AreEqual (6, rows[3].spans.back().start);
        Assert::IsTrue   (rows[3].isList && !rows[3].isBalanced);
    }


    TEST_METHOD (Narrow_KeepsALabelWithItsValue)
    {
        auto                            table = std::make_shared<RecordTable>();
        RecordTable::Record             record;
        Paragraph                       card;
        Paragraph                       holder;
        std::vector<DxuiTextView::Row>  rows;



        card.runs      = { Run { L"HP ", false, false, false, RunColor::Muted }, Run { L"8/8" }, Run { L"   Age ", false, false, false, RunColor::Muted }, Run { L"19" } };
        record.cells   = { Run { L"ELVE" } };
        record.card    = { card };
        table->records = { record };
        holder.table   = table;

        rows = PreviewText::BuildDocumentRows ({ holder }, {}, TableForm::Cards);

        Assert::AreEqual (std::wstring (L"HP\u00A08/8   Age\u00A019"), rows.back().cells[0]);
    }


    TEST_METHOD (Wide_OmitsTheRunsThatRepeatTheCells)
    {
        auto                            table = std::make_shared<RecordTable>();
        RecordTable::Record             record;
        Paragraph                       age;
        Paragraph                       mixed;
        Paragraph                       holder;
        std::vector<DxuiTextView::Row>  rows;



        age.runs       = { Run { L"Age " }, Run { L"19" } };
        age.cellRuns   = 2;
        mixed.runs     = { Run { L"Age 19" }, Run { L"Marks 0" } };
        mixed.cellRuns = 1;

        record.cells       = { Run { L"ELVE" }, Run { L"19" } };
        record.details     = { age, mixed };
        table->headings    = { L"Name", L"Age" };
        table->notInFields = { 1 };
        table->records     = { record };
        holder.table       = table;

        rows = PreviewText::BuildDocumentRows ({ holder }, {}, TableForm::Table);

        Assert::AreEqual ((size_t) 3, rows.size(), L"The headings, the record, and the one detail with more than its cells");
        Assert::AreEqual (std::wstring (L"Marks 0"), rows[2].cells[0]);
        Assert::AreEqual (std::wstring (L"Age 19Marks 0"), PreviewText::BuildDocumentRows ({ holder }, {}, TableForm::TwoFields).back().cells[0].substr (3));
    }


    TEST_METHOD (Short_HasTheShortRunsOfADetailInEveryForm)
    {
        auto                 table = std::make_shared<RecordTable>();
        RecordTable::Record  record;
        Paragraph            detail;
        Paragraph            holder;



        detail.runs      = { Run { L"Stats" }, Run { L"\t" }, Run { L"Strength 9" } };
        detail.shortRuns = { Run { L"Stats" }, Run { L"\t" }, Run { L"Str 9" } };
        record.cells     = { Run { L"ELVE" }, Run { L"18" } };
        record.details   = { detail };
        table->headings  = { L"Name", L"Age" };
        table->records   = { record };
        holder.table     = table;

        for (TableForm form : { TableForm::Cards, TableForm::TwoFields, TableForm::Table })
        {
            std::vector<DxuiTextView::Row>  full    = PreviewText::BuildDocumentRows ({ holder }, {}, form);
            std::vector<DxuiTextView::Row>  shorter = PreviewText::BuildDocumentRows ({ holder }, {}, form, nullptr, 0, true);

            Assert::IsTrue   (full.back().hasShort);
            Assert::IsTrue   (full.back().cells.back().ends_with    (L"Strength 9"));
            Assert::IsTrue   (shorter.back().cells.back().ends_with (L"Str 9"));
        }
    }


    TEST_METHOD (Narrow_IsEachRecordsCard)
    {
        std::vector<DxuiTextView::Row>  rows = PreviewText::BuildDocumentRows (MakeDocument(), {}, TableForm::Cards);



        Assert::AreEqual ((size_t) 8, rows.size(), L"The title, then a card, and a detail's label and value for each record, a blank line between");
        Assert::IsTrue   (rows[0].isBalanced && rows[1].isBalanced);
        Assert::AreEqual (std::wstring (L"ELVE   Bishop"),  rows[1].cells[0]);
        Assert::AreEqual (std::wstring (L"      MACE"),     rows[2].cells[0]);
        Assert::AreEqual (std::wstring (L"   equipped"),    rows[3].cells[0]);
        Assert::AreEqual (std::wstring (L""),               rows[4].cells[0]);
        Assert::AreEqual (std::wstring (L"SHADE   Bishop"), rows[5].cells[0]);
    }


    TEST_METHOD (Title_IsBold_WithARuleUnderItAboveTheCards)
    {
        std::vector<Paragraph>          document = MakeDocument();
        auto                            table    = std::make_shared<RecordTable> (*document[1].table);
        std::vector<DxuiTextView::Row>  narrow;
        std::vector<DxuiTextView::Row>  wide;



        table->title       = L"Party";
        document[1].table  = table;
        narrow = PreviewText::BuildDocumentRows (document, {}, TableForm::Cards);
        wide   = PreviewText::BuildDocumentRows (document, {}, TableForm::Table);

        Assert::AreEqual (std::wstring (L"Party"), narrow[1].cells[0]);
        Assert::IsTrue   (narrow[1].spans[0].bold && narrow[1].rule, L"Above the cards, bold with a rule");
        Assert::AreEqual (std::wstring (L"Party"), wide[1].cells[0]);
        Assert::IsFalse  (wide[1].rule, L"Above the table, the heading row is the rule");
        Assert::AreEqual (std::wstring (L"Party"), GetFirstText (FlattenRecordTables (document)[1]), L"and a copy out has the title");
    }


    //  A run with a swatch has a square of its color before its text, and a
    //  hatched swatch has the crosshatched square.
    TEST_METHOD (Swatch_IsASquareOfItsColorBeforeTheText)
    {
        Paragraph                       legend;
        std::vector<DxuiTextView::Row>  rows;



        legend.runs = { Run { L"Water ", false, false, false, RunColor::Text, 0xFF0000FF }, Run { L"Lost", false, false, false, RunColor::Text, kHatchedSwatch } };
        rows        = PreviewText::BuildDocumentRows ({ legend });

        Assert::AreEqual (std::wstring (s_kpszSwatchSquare) + L" Water " + s_kpszHatchedSquare + L" Lost", rows[0].cells[0]);
        Assert::AreEqual (0xFF0000FFu, rows[0].spans[0].argb, L"The square is in the swatch's color");
        Assert::AreEqual (1, rows[0].spans[0].length);
    }

    static std::wstring GetFirstText (const Paragraph & paragraph)
    {
        return paragraph.runs.empty() ? std::wstring() : paragraph.runs[0].text;
    }
};