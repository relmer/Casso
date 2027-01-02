#include "Pch.h"

#include "CassoExplorer/Model/PreviewText.h"
#include "CassoExplorer/Model/LanguageSyntax.h"
#include "Core/UnicodeSymbols.h"
#include "CassoExplorer/CassoExplorerBrowser.h"
#include "Core/TextEncoding.h"
#include "ApplesoftTokenizer.h"
#include "BasicCrossReference.h"
#include "IntegerBasicDetokenizer.h"
#include "FileTypes/BusinessBasic.h"





////////////////////////////////////////////////////////////////////////////////
//
//  PreviewText::GetSourceColors
//
//  The background is dark when its luminance is under half. An address and
//  bytes, a listing's columns, are drawn in the muted text color.
//
////////////////////////////////////////////////////////////////////////////////

SourceSyntax::Colors PreviewText::GetSourceColors (const IDxuiTheme * theme)
{
    SourceSyntax::Colors  colors;
    uint32_t              page   = (theme != nullptr) ? theme->ContentBackground() : 0u;
    uint32_t              luma   = ((page >> 16) & 0xFF) * 299 + ((page >> 8) & 0xFF) * 587 + (page & 0xFF) * 114;
    bool                  dark   = luma < s_kDarkLumaLimit;



    if (theme == nullptr)
    {
        return colors;
    }

    colors.mnemonic  = dark ? 0xFF8CBCF0 : 0xFF0000FF;
    colors.directive = dark ? 0xFFC586C0 : 0xFFAF00DB;
    colors.symbol    = dark ? 0xFF4EC9B0 : 0xFF2B91AF;
    colors.number    = dark ? 0xFFB5CEA8 : 0xFF098658;
    colors.string    = dark ? 0xFFD69D85 : 0xFFA31515;
    colors.comment   = dark ? 0xFF57A64A : 0xFF008000;
    colors.address   = theme->ForegroundMuted();
    colors.bytes     = theme->ForegroundMuted();

    return colors;
}





////////////////////////////////////////////////////////////////////////////////
//
//  PreviewText::BuildDetailRows
//
//  A label and its value a row. A section's heading is a row of one cell,
//  under a blank row unless it starts the text.
//
////////////////////////////////////////////////////////////////////////////////

std::vector<DxuiTextView::Row> PreviewText::BuildDetailRows (const std::vector<std::pair<std::wstring, std::wstring>> & details)
{
    std::vector<DxuiTextView::Row>  rows;



    for (const std::pair<std::wstring, std::wstring> & field : details)
    {
        if (field.second.empty())
        {
            if (!rows.empty())
            {
                rows.push_back (DxuiTextView::Row { { std::wstring() } });
            }

            rows.push_back (DxuiTextView::Row { { field.first } });
            rows.back().heading = true;
            continue;
        }

        rows.push_back (DxuiTextView::Row { { field.first, field.second } });
    }

    return rows;
}





////////////////////////////////////////////////////////////////////////////////
//
//  PreviewText::GetRunColor
//
////////////////////////////////////////////////////////////////////////////////

uint32_t PreviewText::GetRunColor (RunColor color, const SourceSyntax::Colors & colors)
{
    return (color == RunColor::Good || color == RunColor::Comment) ? colors.comment
         : (color == RunColor::Bad  || color == RunColor::String)  ? colors.string
         : (color == RunColor::Muted)                              ? colors.address
         : (color == RunColor::Keyword)                            ? colors.mnemonic
         : (color == RunColor::Number)                             ? colors.number
         : (color == RunColor::Label)                              ? colors.symbol
                                                                   : 0u;
}





////////////////////////////////////////////////////////////////////////////////
//
//  PreviewText::AddLegendRows
//
//  A legend's entries, a run each, `columns` to a row with a cell each, so
//  an entry's swatch and name stay together and the entries line up in
//  columns from row to row. The rows are a column group of their own, so
//  their columns don't widen a table's or follow it. Zero columns is all of
//  the entries in one row. Each entry's trailing spaces, a separator for a
//  legend written as one run of text, are dropped.
//
////////////////////////////////////////////////////////////////////////////////

void PreviewText::AddLegendRows (const std::vector<Run> & entries, const SourceSyntax::Colors & colors, int columns, std::vector<DxuiTextView::Row> & ioRows)
{
    constexpr int  kLegendGroup = 1;
    size_t         perRow       = (columns > 0) ? (size_t) columns : entries.size();



    for (size_t first = 0; first < entries.size(); first += perRow)
    {
        DxuiTextView::Row  row { {} };

        row.columnGroup = kLegendGroup;

        for (size_t i = first; i < entries.size() && i < first + perRow; i++)
        {
            const Run &   entry = entries[i];
            std::wstring  text  = entry.text;

            while (!text.empty() && text.back() == L' ')
            {
                text.pop_back();
            }

            row.cells.push_back (std::wstring());
            AddRunText (row, entry, GetRunColor (entry.color, colors), text);
        }

        ioRows.push_back (std::move (row));
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  PreviewText::BuildDocumentRows
//
//  A row for each paragraph, aligned as it is, a span for each styled or
//  colored run, and a paragraph with a picture, or the space for one, a row of
//  the picture. A tab in a run starts the row's next cell, so the cells line up in columns,
//  and a paragraph with a rule has a line under its row.
//
////////////////////////////////////////////////////////////////////////////////

std::vector<DxuiTextView::Row> PreviewText::BuildDocumentRows (const std::vector<Paragraph> & paragraphs, const SourceSyntax::Colors & colors,
                                                               TableForm form, std::vector<int> * outRowParagraph, int legendColumns, bool isShort)
{
    std::vector<DxuiTextView::Row>  rows;
    size_t                          lastMap  = paragraphs.size();
    bool                            hasTable = std::ranges::any_of (paragraphs, [] (const Paragraph & paragraph) { return paragraph.table != nullptr; });



    for (size_t index = 0; index < paragraphs.size(); index++)
    {
        lastMap = (paragraphs[index].canZoom && HasPictureRow (paragraphs[index])) ? index : lastMap;
    }

    for (size_t index = 0; index < paragraphs.size(); index++)
    {
        const Paragraph &  paragraph = paragraphs[index];
        DxuiTextView::Row  row       { { std::wstring() } };

        if (paragraph.isLegend && !paragraph.runs.empty())
        {
            AddLegendRows (paragraph.runs, colors, legendColumns, rows);

            if (outRowParagraph != nullptr)
            {
                outRowParagraph->resize (rows.size(), (int) index);
            }

            continue;
        }

        if (paragraph.table != nullptr)
        {
            AddTableRows (*paragraph.table, colors, form, isShort, rows);

            if (outRowParagraph != nullptr)
            {
                outRowParagraph->resize (rows.size(), (int) index);
            }

            continue;
        }

        row.alignment = (paragraph.alignment == Alignment::Center) ? DxuiTextHAlign::Center
                      : (paragraph.alignment == Alignment::Right)  ? DxuiTextHAlign::Right
                                                                   : DxuiTextHAlign::Left;
        row.rule      = paragraph.hasRule;
        row.picture   = MakePicture (paragraph);
        row.hasShort  = !paragraph.shortRuns.empty();

        //  Of a saved game, such as the line with the party's place.
        row.isBalanced = hasTable;

        for (const Run & run : (isShort && row.hasShort) ? paragraph.shortRuns : paragraph.runs)
        {
            uint32_t      argb = GetRunColor (run.color, colors);
            std::wstring  text = run.text;
            size_t        tab  = text.find (L'\t');

            while (tab != std::wstring::npos)
            {
                AddRunText (row, run, argb, text.substr (0, tab));
                row.cells.push_back (std::wstring());
                text = text.substr (tab + 1);
                tab  = text.find (L'\t');
            }

            AddRunText (row, run, argb, text);
        }

        rows.push_back (std::move (row));

        //  A map zooms only with Ctrl, so the wheel alone scrolls past it.
        //  A hint is drawn once, under the last map.
        if (index == lastMap)
        {
            Run                hint { L"Use Ctrl+scroll to zoom", false, false, false, RunColor::Muted };
            DxuiTextView::Row  hintRow { { std::wstring() } };

            AddRunText (hintRow, hint, GetRunColor (hint.color, colors), hint.text);
            rows.push_back (std::move (hintRow));
        }

        if (outRowParagraph != nullptr)
        {
            outRowParagraph->resize (rows.size(), (int) index);
        }
    }

    return rows;
}





////////////////////////////////////////////////////////////////////////////////
//
//  PreviewText::MakePicture
//
////////////////////////////////////////////////////////////////////////////////

std::shared_ptr<const DxuiTextView::Picture> PreviewText::MakePicture (const Paragraph & paragraph)
{
    std::shared_ptr<DxuiTextView::Picture>  picture;



    if (HasPictureRow (paragraph))
    {
        picture = std::make_shared<DxuiTextView::Picture>();

        picture->bgra   = paragraph.picture;
        picture->width  = paragraph.width;
        picture->height = paragraph.height;
        picture->pingX  = paragraph.pingX;
        picture->pingY  = paragraph.pingY;
        picture->zoom   = paragraph.canZoom;
    }

    return picture;
}





////////////////////////////////////////////////////////////////////////////////
//
//  PreviewText::AddTableRows
//
//  The title in bold first. As a table, a heading row in bold and a row a
//  record, their cells in columns, each record's details under its row and,
//  when any record has details, a blank line between them. In
//  the other forms, a rule under the title, then each record's fields or
//  card and its details, a blank line between records.
//
////////////////////////////////////////////////////////////////////////////////

void PreviewText::AddTableRows (const RecordTable & table, const SourceSyntax::Colors & colors, TableForm form, bool isShort, std::vector<DxuiTextView::Row> & ioRows)
{
    auto  untitled = std::make_shared<RecordTable> (table);
    bool  wide     = form == TableForm::Table;



    untitled->title.clear();

    if (!table.title.empty())
    {
        DxuiTextView::Row   title { { table.title } };
        DxuiTextView::Span  span;

        span.length = (int) table.title.size();
        span.bold   = true;
        title.spans = { span };
        title.rule  = !wide;
        ioRows.push_back (std::move (title));
    }

    if (form == TableForm::TwoFields || form == TableForm::ThreeFields || form == TableForm::FourFields)
    {
        AddFieldRows (table, colors, (int) form - (int) TableForm::TwoFields + 2, isShort, ioRows);
        return;
    }

    if (!wide)
    {
        std::vector<Paragraph>          cards = FlattenRecordTables ({ Paragraph { .table = untitled } });
        std::vector<DxuiTextView::Row>  rows;

        //  A no-break space after each label, so a line never ends between a
        //  label and its value.
        for (Paragraph & card : cards)
        {
            for (size_t r = 0; r + 1 < card.runs.size(); r++)
            {
                Run &  label = card.runs[r];

                if (label.color == RunColor::Muted && !label.italic && label.text.ends_with (L' '))
                {
                    label.text.back() = s_kchNoBreakSpace;
                }
            }
        }

        rows = StackValues (BuildDocumentRows (cards, colors, TableForm::Cards, nullptr, 0, isShort), L"");

        for (DxuiTextView::Row & row : rows)
        {
            row.isBalanced = row.isBalanced || !row.isList;
        }

        ioRows.insert (ioRows.end(), rows.begin(), rows.end());
        return;
    }

    {
        DxuiTextView::Row  heading;

        for (const std::wstring & title : table.headings)
        {
            DxuiTextView::Span  span;

            span.cell   = (int) heading.cells.size();
            span.length = (int) title.size();
            span.bold   = true;
            span.argb   = GetRunColor (RunColor::Muted, colors);
            heading.cells.push_back (title);
            heading.spans.push_back (span);
        }

        ioRows.push_back (std::move (heading));
    }

    bool  hasDetails = std::any_of (table.records.begin(), table.records.end(), [] (const RecordTable::Record & record) { return !record.details.empty(); });

    for (size_t i = 0; i < table.records.size(); i++)
    {
        RecordTable::Record             record  = table.records[i];
        DxuiTextView::Row               row;
        std::vector<DxuiTextView::Row>  details;

        for (Paragraph & detail : record.details)
        {
            detail.runs.erase (detail.runs.begin(), detail.runs.begin() + (std::min) ((size_t) detail.cellRuns, detail.runs.size()));
        }

        std::erase_if (record.details, [] (const Paragraph & detail) { return detail.cellRuns > 0 && detail.runs.empty(); });

        details = BuildRecordDetailRows (record, colors, L"", isShort);

        if (i > 0 && hasDetails)
        {
            ioRows.push_back (DxuiTextView::Row());
        }

        for (const Run & run : record.cells)
        {
            row.cells.push_back (std::wstring());
            AddRunText (row, run, GetRunColor (run.color, colors), run.text);
        }

        ioRows.push_back (std::move (row));
        ioRows.insert (ioRows.end(), details.begin(), details.end());
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  PreviewText::BuildRecordDetailRows
//
//  A detail's label has the indent before it and after it, as a field in
//  AddFieldRows has. A long value wraps under its first character, so it
//  doesn't make the table too wide for the view.
//
////////////////////////////////////////////////////////////////////////////////

std::vector<DxuiTextView::Row> PreviewText::BuildRecordDetailRows (const RecordTable::Record & record, const SourceSyntax::Colors & colors, const std::wstring & indent, bool isShort)
{
    std::vector<DxuiTextView::Row>  rows = BuildDocumentRows (record.details, colors, TableForm::Cards, nullptr, 0, isShort);



    for (DxuiTextView::Row & row : rows)
    {
        row.canWrap    = true;
        row.isList     = row.cells.back().contains (L", ");
        row.isBalanced = !row.isList;

        for (DxuiTextView::Span & span : row.spans)
        {
            span.start += (span.cell == 0) ? (int) indent.size() : 0;
        }

        row.wrapIndent = (row.cells.size() == 1) ? (int) indent.size() : row.wrapIndent;
        row.cells[0]   = indent + row.cells[0] + ((row.cells.size() > 1) ? indent : std::wstring());
    }

    return rows;
}





////////////////////////////////////////////////////////////////////////////////
//
//  PreviewText::StackValues
//
//  For a narrow view, where the width after the first column is too small
//  for a long list.
//
////////////////////////////////////////////////////////////////////////////////

std::vector<DxuiTextView::Row> PreviewText::StackValues (std::vector<DxuiTextView::Row> rows, const std::wstring & indent)
{
    static constexpr const wchar_t  * kpszStop = L"   ";
    std::vector<DxuiTextView::Row>    stacked;
    std::wstring                      start    = indent + kpszStop;



    for (DxuiTextView::Row & row : rows)
    {
        DxuiTextView::Row  value = row;

        if (row.cells.size() != 2)
        {
            stacked.push_back (std::move (row));
            continue;
        }

        value.cells      = { start + row.cells[1] };
        value.wrapIndent = (int) start.size();
        value.isList     = row.cells[1].contains (L", ");
        value.isBalanced = !value.isList;
        std::erase_if (value.spans, [] (const DxuiTextView::Span & span) { return span.cell != 1; });

        for (DxuiTextView::Span & span : value.spans)
        {
            span.cell   = 0;
            span.start += (int) start.size();
        }

        row.cells.pop_back();
        row.cells[0].resize (row.cells[0].find_last_not_of (L' ') + 1);
        row.hasShort = false;
        std::erase_if (row.spans, [] (const DxuiTextView::Span & span) { return span.cell != 0; });

        stacked.push_back (std::move (row));
        stacked.push_back (std::move (value));
    }

    return stacked;
}





////////////////////////////////////////////////////////////////////////////////
//
//  PreviewText::AddFieldRows
//
//  Each record's heading, or without one its first cell, on a line. Then its
//  other cells that aren't in notInFields as fields, a heading in the muted
//  color and the cell after it, perLine to a line in columns, then its
//  details, with a blank line before the next record. The spaces between two
//  fields end the first, so the second starts its column and a detail's value
//  lines up with it. With two to a line, the view is narrow, so a detail's
//  value is under its label.
//
////////////////////////////////////////////////////////////////////////////////

void PreviewText::AddFieldRows (const RecordTable & table, const SourceSyntax::Colors & colors, int perLine, bool isShort, std::vector<DxuiTextView::Row> & ioRows)
{
    static constexpr const wchar_t  * kpszIndent    = L"   ";
    static constexpr int              kNarrowFields = 2;
    uint32_t                          muted         = GetRunColor (RunColor::Muted, colors);



    for (size_t i = 0; i < table.records.size(); i++)
    {
        const RecordTable::Record &     record  = table.records[i];
        DxuiTextView::Row               first   { { std::wstring() } };
        DxuiTextView::Row               fields;
        std::vector<DxuiTextView::Row>  details = BuildRecordDetailRows (record, colors, kpszIndent, isShort);
        std::vector<size_t>             columns;

        if (record.cells.empty())
        {
            continue;
        }

        if (perLine == kNarrowFields)
        {
            details = StackValues (std::move (details), kpszIndent);
        }

        if (i > 0)
        {
            ioRows.push_back (DxuiTextView::Row { { std::wstring() } });
        }

        for (const Run & run : record.heading.empty() ? std::vector<Run> { record.cells[0] } : record.heading)
        {
            AddRunText (first, run, GetRunColor (run.color, colors), run.text);
        }

        first.isList     = true;
        first.isBalanced = true;
        ioRows.push_back (std::move (first));

        for (size_t c = 1; c < record.cells.size(); c++)
        {
            if (record.heading.empty() || !table.notInFields.contains (c))
            {
                columns.push_back (c);
            }
        }

        for (size_t c : columns)
        {
            Run           cell  = record.cells[c];
            std::wstring  label = (fields.cells.empty() ? kpszIndent : L"") + ((c < table.headings.size()) ? table.headings[c] : std::wstring()) + L" ";

            fields.cells.push_back (std::wstring());

            //  Under a heading, a plain value has the style of the details' values.
            if (!record.heading.empty() && !cell.bold && !cell.italic && cell.color == RunColor::Text)
            {
                cell.bold  = true;
                cell.color = RunColor::Keyword;
            }

            AddRunText (fields, Run { label, false, false, false, RunColor::Muted }, muted, label);
            AddRunText (fields, cell, GetRunColor (cell.color, colors), cell.text);

            if ((int) fields.cells.size() == perLine || c == columns.back())
            {
                ioRows.push_back (std::move (fields));
                fields = DxuiTextView::Row();
            }
            else
            {
                fields.cells.back() += kpszIndent;
            }
        }

        ioRows.insert (ioRows.end(), details.begin(), details.end());
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  PreviewText::AddRunText
//
//  Text of a run at the end of the row's last cell, with a span when the
//  run is styled or colored, or has a tip.
//
////////////////////////////////////////////////////////////////////////////////

void PreviewText::AddRunText (DxuiTextView::Row & ioRow, const Run & run, uint32_t argb, const std::wstring & text)
{
    //  A swatch is a square in its color, a glyph of the text.
    if (run.swatch != 0 && !text.empty())
    {
        DxuiTextView::Span  square;

        square.cell   = (int) ioRow.cells.size() - 1;
        square.start  = (int) ioRow.cells.back().size();
        square.length = 1;
        square.argb   = (run.swatch == kHatchedSwatch) ? DxuiTooltipSwatch::kHatchLight : run.swatch;
        ioRow.spans.push_back (square);
        ioRow.cells.back() += std::wstring ((run.swatch == kHatchedSwatch) ? s_kpszHatchedSquare : s_kpszSwatchSquare) + L" ";
    }

    if (!text.empty() && (run.bold || run.italic || run.underline || argb != 0 || !run.tip.empty()))
    {
        DxuiTextView::Span  span;

        span.cell      = (int) ioRow.cells.size() - 1;
        span.start     = (int) ioRow.cells.back().size();
        span.length    = (int) text.size();
        span.argb      = argb;
        span.bold      = run.bold;
        span.italic    = run.italic;
        span.underline = run.underline;
        span.tip       = run.tip;
        ioRow.spans.push_back (span);
    }

    ioRow.cells.back() += text;
}





////////////////////////////////////////////////////////////////////////////////
//
//  PreviewText::BuildCrossReferenceRows
//
////////////////////////////////////////////////////////////////////////////////

std::vector<DxuiTextView::Row> PreviewText::BuildCrossReferenceRows (const PreviewContent & preview, bool lineAddresses, const SourceSyntax::Colors & colors)
{
    HRESULT                         hr        = E_FAIL;
    std::vector<DxuiTextView::Row>  rows;
    BasicCrossReference::Report     report;
    std::string                     reason;
    std::wstring                    text;
    size_t                          start     = 0;
    size_t                          end       = 0;
    bool                            isProgram = preview.kind == PreviewContent::Kind::Listing && !preview.bytes.empty();



    if (isProgram)
    {
        hr = BasicCrossReference::Build (preview.bytes, report, reason);
    }

    if (SUCCEEDED (hr))
    {
        text = TextEncoding::NarrowToWide (BasicCrossReference::Format (report));

        while (start < text.size())
        {
            end = text.find (L'\n', start);
            end = (end == std::wstring::npos) ? text.size() : end;

            rows.push_back (DxuiTextView::Row { { text.substr (start, end - start) } });

            start = end + 1;
        }
    }
    else
    {
        rows = BuildTextRows (preview, lineAddresses, colors);
    }

    return rows;
}





////////////////////////////////////////////////////////////////////////////////
//
//  PreviewText::BuildTextRows
//
//  A listing that is not a valid program ends with a blank row and the
//  warning that says why.
//
////////////////////////////////////////////////////////////////////////////////

std::vector<DxuiTextView::Row> PreviewText::BuildTextRows (const PreviewContent & preview, bool lineAddresses, const SourceSyntax::Colors & colors,
                                                           TableForm form, std::vector<int> * outRowParagraph, int legendColumns, bool isShort)
{
    std::vector<DxuiTextView::Row>  rows;
    std::vector<DxuiTextView::Row>  warnings;
    std::vector<Word>               addresses;



    //  A catalog's heading is apart from its contents, in the muted text color.
    if (!preview.heading.empty())
    {
        DxuiTextView::Row  heading { { preview.heading } };

        if (colors.address != 0)
        {
            heading.spans.push_back ({ 0, 0, (int) preview.heading.size(), colors.address });
        }

        rows.push_back (std::move (heading));
        rows.push_back (DxuiTextView::Row { { std::wstring() } });
    }

    if (lineAddresses && preview.kind == PreviewContent::Kind::Listing)
    {
        addresses = GetLineAddresses (preview.bytes, preview.integerBasic);
    }

    if (!addresses.empty())
    {
        AddListingRows (preview.lines, addresses, !preview.integerBasic, colors, rows);
    }
    else if (preview.kind == PreviewContent::Kind::Document)
    {
        rows = BuildDocumentRows (preview.paragraphs, colors, form, outRowParagraph, legendColumns, isShort);
    }
    else if (preview.kind == PreviewContent::Kind::Details)
    {
        rows = BuildDetailRows (preview.details);
    }
    else if (preview.source)
    {
        //  An assembler's source has its line numbers, right aligned in a
        //  column of their own, as an editor's gutter has them, and its syntax
        //  colored by the grammar of the assembler it was written for, as the
        //  debugger colors it.
        size_t                     digits    = std::to_wstring ((std::max) (preview.lines.size(), (size_t) 1)).size();
        SourceSyntax::Assembler    assembler = SourceSyntax::DetectAssembler (preview.lines);
        SourceSyntax::Listing      listing   = SourceSyntax::DetectListing (preview.lines);

        for (size_t i = 0; i < preview.lines.size(); i++)
        {
            DxuiTextView::Row  row { { std::format (L"{:>{}}", i + 1, digits), preview.lines[i] } };

            row.wrapIndent = GetOperandColumn (preview.lines[i]);

            if (colors.mnemonic != 0)
            {
                for (const SourceSyntax::Run & run : SourceSyntax::GetLineRuns (preview.lines[i], assembler, listing))
                {
                    row.spans.push_back ({ 1, run.start, run.length, colors.Get (run.token) });
                }
            }

            rows.push_back (std::move (row));
        }
    }
    else if (preview.disassembly)
    {
        for (const std::wstring & line : preview.lines)
        {
            rows.push_back (MakeDisassemblyRow (line, colors));
        }
    }
    else if (preview.kind == PreviewContent::Kind::Listing)
    {
        AddListingRows (preview.lines, addresses, !preview.integerBasic && !preview.businessBasic, colors, rows);
    }
    else
    {
        //  A comment can continue from line to line, so each line starts in
        //  the state the line above it ended in.
        LanguageSyntax::State  state    = LanguageSyntax::State::Normal;
        bool                   colorize = preview.language != SourceLanguage::None && colors.mnemonic != 0;



        for (const std::wstring & line : preview.lines)
        {
            rows.push_back (DxuiTextView::Row { { line } });

            if (preview.assembler)
            {
                rows.back().wrapIndent = GetOperandColumn (line);
            }

            if (!colorize)
            {
                continue;
            }

            for (const SourceSyntax::Run & run : LanguageSyntax::GetLineRuns (line, preview.language, state))
            {
                rows.back().spans.push_back ({ 0, run.start, run.length, colors.Get (run.token) });
            }
        }
    }

    if (!preview.warning.empty())
    {
        warnings = BuildWarningRows (preview.warning);

        rows.push_back (DxuiTextView::Row());
        rows.insert    (rows.end(), warnings.begin(), warnings.end());
    }

    return rows;
}





////////////////////////////////////////////////////////////////////////////////
//
//  PreviewText::BuildWarningRows
//
//  A catalog's rows don't wrap, so a warning of several sentences, as a
//  damaged directory's is, goes in a row a sentence.
//
////////////////////////////////////////////////////////////////////////////////

std::vector<DxuiTextView::Row> PreviewText::BuildWarningRows (const std::wstring & warning)
{
    std::vector<DxuiTextView::Row>  rows;
    DxuiTextView::Row               row;
    size_t                          start = 0;



    row.warning = true;

    while (start < warning.size())
    {
        size_t  end = warning.find (L". ", start);

        end       = (end == std::wstring::npos) ? warning.size() : end + 1;
        row.cells = { warning.substr (start, end - start) };
        rows.push_back (row);

        start = warning.find_first_not_of (L' ', end);
        start = (start == std::wstring::npos) ? warning.size() : start;
    }

    return rows;
}





////////////////////////////////////////////////////////////////////////////////
//
//  PreviewText::AddListingRows
//
//  An Applesoft line feed inside a REM, a DATA payload or a string is listed as
//  a line break, so the host lines after it have no line number. Each one is
//  set under the statements of the line it continues, and the address column
//  advances only on a numbered line.
//
////////////////////////////////////////////////////////////////////////////////

void PreviewText::AddListingRows (
    const std::vector<std::wstring>     &  lines,
    const std::vector<Word>             &  addresses,
    bool                                   applesoft,
    const SourceSyntax::Colors          &  colors,
    std::vector<DxuiTextView::Row>      &  ioRows)
{
    size_t        numbered = 0;
    BasicContext  context  = BasicContext::Normal;



    for (const std::wstring & line : lines)
    {
        DxuiTextView::Row  row       { SplitLineNumber (line) };
        size_t             first     = line.find_first_not_of (L' ');
        bool               continued = first == std::wstring::npos || !iswdigit (line[first]);

        if (continued)
        {
            row.cells.insert (row.cells.begin(), std::wstring());
        }
        else
        {
            context = BasicContext::Normal;
        }

        if (!addresses.empty())
        {
            row.cells.insert (row.cells.begin(), (!continued && numbered < addresses.size()) ? std::format (L"${:04X}", addresses[numbered]) : std::wstring());
        }

        if (!continued)
        {
            numbered++;
        }

        AddBasicSpans (row, colors, context);

        context = AddEscapeSpans (row, colors, context, applesoft);
        ioRows.push_back (std::move (row));
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  PreviewText::AddBasicSpans
//
//  A listing row's cells are its load address, when the address column is
//  on, its line number and its statements. The address and the number are in the muted color, and the
//  statements are colored as GetBasicRuns reads them.
//
//  A row that continues a REM is a comment throughout, and one that continues
//  a string is a string through its closing quote.
//
////////////////////////////////////////////////////////////////////////////////

void PreviewText::AddBasicSpans (
    DxuiTextView::Row           &  ioRow,
    const SourceSyntax::Colors  &  colors,
    BasicContext                   context)
{
    int           last     = (int) ioRow.cells.size() - 1;
    std::wstring  text     = (last < 0) ? std::wstring() : ioRow.cells.back();
    size_t        from     = 0;
    size_t        close    = std::wstring::npos;
    bool          inString = context == BasicContext::String || context == BasicContext::DataString;



    if (colors.mnemonic == 0 || last < 0)
    {
        return;
    }

    for (int cell = 0; cell < last; cell++)
    {
        ioRow.spans.push_back ({ cell, 0, (int) ioRow.cells[(size_t) cell].size(), colors.address });
    }

    if (context == BasicContext::Rem)
    {
        ioRow.spans.push_back ({ last, 0, (int) text.size(), colors.Get (SourceSyntax::Token::Comment) });
        return;
    }

    if (inString)
    {
        close = text.find (L'"');
        from  = (close == std::wstring::npos) ? text.size() : close + 1;

        ioRow.spans.push_back ({ last, 0, (int) from, colors.Get (SourceSyntax::Token::String) });
    }

    for (const SourceSyntax::Run & run : GetBasicRuns (text.substr (from)))
    {
        ioRow.spans.push_back ({ last, (int) from + run.start, run.length, colors.Get (run.token) });
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  PreviewText::AddEscapeSpans
//
//  ApplesoftTokenizer lists a control character in a REM, a string or a DATA
//  payload as ^ and a letter, and a literal caret as ^^. Each escape gets an
//  inverse span in its REM's or string's color, which marks the two characters
//  as one byte. The text is left as listed, so a copied line tokenizes back to
//  the same bytes.
//
//  A REM runs to the end of its line and a DATA payload to a colon outside a
//  string. The context the row ends in is where the next row starts, when it
//  continues this one.
//
////////////////////////////////////////////////////////////////////////////////

PreviewText::BasicContext PreviewText::AddEscapeSpans (
    DxuiTextView::Row           &  ioRow,
    const SourceSyntax::Colors  &  colors,
    BasicContext                   context,
    bool                           applesoft)
{
    constexpr wchar_t  kCaret       = L'^';
    constexpr wchar_t  kFirstLetter = L'@';
    constexpr wchar_t  kLastLetter  = L'_';
    int                last         = (int) ioRow.cells.size() - 1;
    std::wstring       text         = (last < 0) ? std::wstring() : ioRow.cells.back();
    size_t             i            = 0;
    size_t             n            = text.size();



    while (i < n)
    {
        wchar_t             c        = text[i];
        wchar_t             next     = (i + 1 < n) ? text[i + 1] : L'\0';
        bool                isEscape = applesoft && context != BasicContext::Normal && c == kCaret && next >= kFirstLetter && next <= kLastLetter;
        bool                isQuote  = c == L'"';
        DxuiTextView::Span  span;

        if (isEscape && next != kCaret)
        {
            span.cell    = last;
            span.start   = (int) i;
            span.length  = 2;
            span.argb    = (colors.mnemonic == 0)           ? 0
                         : (context == BasicContext::Rem)   ? colors.Get (SourceSyntax::Token::Comment)
                         : (context != BasicContext::Data)  ? colors.Get (SourceSyntax::Token::String)
                                                            : 0;
            span.inverse = true;

            ioRow.spans.push_back (span);
        }

        if (isEscape)
        {
            i += 2;
            continue;
        }

        switch (context)
        {
            case BasicContext::Normal:
                context = isQuote                               ? BasicContext::String
                        : (text.compare (i, 3, L"REM") == 0)    ? BasicContext::Rem
                        : (text.compare (i, 4, L"DATA") == 0)   ? BasicContext::Data
                                                                : context;
                break;

            case BasicContext::String:
                context = isQuote ? BasicContext::Normal : context;
                break;

            case BasicContext::Data:
                context = isQuote ? BasicContext::DataString : (c == L':') ? BasicContext::Normal : context;
                break;

            case BasicContext::DataString:
                context = isQuote ? BasicContext::Data : context;
                break;

            case BasicContext::Rem:
                break;
        }

        i++;
    }

    return context;
}





////////////////////////////////////////////////////////////////////////////////
//
//  PreviewText::GetBasicRuns
//
//  Applesoft, Integer BASIC and Business BASIC statements: a keyword of any
//  of them where a word starts, a variable for any other word, strings,
//  numbers, and a REM to the end of the line as a comment.
//
////////////////////////////////////////////////////////////////////////////////

std::vector<SourceSyntax::Run> PreviewText::GetBasicRuns (const std::wstring & statements)
{
    std::vector<SourceSyntax::Run>  runs;
    size_t                          i = 0;
    size_t                          n = statements.size();



    while (i < n)
    {
        wchar_t  ch     = statements[i];
        size_t   end    = i + 1;
        bool     isWord = iswalpha (ch) && (i == 0 || !iswalnum (statements[i - 1]));
        size_t   length = isWord ? MatchBasicKeyword (statements, i) : 0;

        if (ch == L'"')
        {
            end = statements.find (L'"', i + 1);
            end = (end == std::wstring::npos) ? n : end + 1;
            runs.push_back ({ (int) i, (int) (end - i), SourceSyntax::Token::String });
        }
        else if (length > 0 && statements.compare (i, length, L"REM") == 0)
        {
            runs.push_back ({ (int) i, (int) (n - i), SourceSyntax::Token::Comment });
            end = n;
        }
        else if (length > 0)
        {
            end = i + length;
            runs.push_back ({ (int) i, (int) length, SourceSyntax::Token::Mnemonic });
        }
        else if (isWord)
        {
            while (end < n && (iswalnum (statements[end]) || statements[end] == L'$' || statements[end] == L'%'))
            {
                end++;
            }

            runs.push_back ({ (int) i, (int) (end - i), SourceSyntax::Token::Symbol });
        }
        else if (iswdigit (ch) || (ch == L'.' && end < n && iswdigit (statements[end])))
        {
            while (end < n && (iswdigit (statements[end]) || statements[end] == L'.'))
            {
                end++;
            }

            runs.push_back ({ (int) i, (int) (end - i), SourceSyntax::Token::Number });
        }

        i = end;
    }

    return runs;
}





////////////////////////////////////////////////////////////////////////////////
//
//  PreviewText::MatchBasicKeyword
//
//  The length of the longest keyword of Applesoft, Integer BASIC or Business
//  BASIC at `at`, or zero. The keywords are the detokenizers' keywords that
//  start with a letter.
//
////////////////////////////////////////////////////////////////////////////////

size_t PreviewText::MatchBasicKeyword (const std::wstring & text, size_t at)
{
    static const std::vector<std::wstring>  s_keywords = []()
    {
        std::set<std::wstring>     found;
        std::vector<std::wstring>  sorted;

        for (int token = ApplesoftTokenizer::kFirstToken; token <= ApplesoftTokenizer::kLastToken; token++)
        {
            const char *  keyword = ApplesoftTokenizer::GetKeyword ((Byte) token);

            found.insert ((keyword != nullptr) ? TextEncoding::NarrowToWide (keyword) : std::wstring());
        }

        for (int token = 0; token <= IntegerBasicDetokenizer::kLastToken; token++)
        {
            const char *  keyword = IntegerBasicDetokenizer::GetKeyword ((Byte) token);

            found.insert ((keyword != nullptr) ? TextEncoding::NarrowToWide (keyword) : std::wstring());
        }

        for (int token = 0x80; token <= 0xFF; token++)
        {
            const char *  keyword  = BusinessBasic::GetKeyword ((Byte) token);
            const char *  extended = BusinessBasic::GetExtended ((Byte) token);

            found.insert ((keyword  != nullptr) ? TextEncoding::NarrowToWide (keyword)  : std::wstring());
            found.insert ((extended != nullptr) ? TextEncoding::NarrowToWide (extended) : std::wstring());
        }

        for (const std::wstring & keyword : found)
        {
            if (!keyword.empty() && iswalpha (keyword[0]))
            {
                sorted.push_back (keyword);
            }
        }

        std::ranges::sort (sorted, [] (const std::wstring & a, const std::wstring & b) { return a.size() > b.size(); });
        return sorted;
    }();



    for (const std::wstring & keyword : s_keywords)
    {
        if (text.compare (at, keyword.size(), keyword) == 0)
        {
            return keyword.size();
        }
    }

    return 0;
}





////////////////////////////////////////////////////////////////////////////////
//
//  PreviewText::MakeDisassemblyRow
//
//  A disassembled line is its address, its bytes and its instruction,
//  colored as the debugger colors them. A line starting with a semicolon is
//  a comment, and one starting with a space is a label.
//
////////////////////////////////////////////////////////////////////////////////

DxuiTextView::Row PreviewText::MakeDisassemblyRow (const std::wstring & line, const SourceSyntax::Colors & colors)
{
    DxuiTextView::Row  row    { { line } };
    size_t             column = GetInstructionColumn (line);



    if (colors.mnemonic == 0 || line.empty())
    {
        return row;
    }

    if (line[0] == L';' || line[0] == L' ')
    {
        row.spans.push_back ({ 0, 0, (int) line.size(), colors.Get ((line[0] == L';') ? SourceSyntax::Token::Comment : SourceSyntax::Token::Symbol) });
        return row;
    }

    if (column >= line.size())
    {
        return row;
    }

    row.spans.push_back ({ 0, 0, (int) s_kAddressDigits, colors.address });
    row.spans.push_back ({ 0, (int) s_kBytesColumn, (int) (column - s_kBytesColumn), colors.bytes });

    for (SourceSyntax::Run run : SourceSyntax::GetInstructionRuns (line.substr (column)))
    {
        std::wstring  word = line.substr (column + run.start, run.length);

        //  A data line's DFB, DW, ADRL, STR or HEX, and ??? over bytes that
        //  aren't an instruction, are not mnemonics.
        if (run.token == SourceSyntax::Token::Mnemonic && !SourceSyntax::IsMnemonic (word) && !IsUndocumentedMnemonic (word) && !Is65816Mnemonic (word))
        {
            run.token = SourceSyntax::Token::Directive;
        }

        row.spans.push_back ({ 0, (int) column + run.start, run.length, colors.Get (run.token) });
    }

    return row;
}





////////////////////////////////////////////////////////////////////////////////
//
//  PreviewText::GetInstructionColumn
//
//  Past the bytes: hex pairs each followed by a space, from the bytes
//  column, then the spaces that pad them. A 65816 line has a fourth byte
//  and so starts its instruction further right than a 6502 line.
//
////////////////////////////////////////////////////////////////////////////////

size_t PreviewText::GetInstructionColumn (const std::wstring & line)
{
    size_t  at = s_kBytesColumn;



    while (at + 2 < line.size() && iswxdigit (line[at]) && iswxdigit (line[at + 1]) && line[at + 2] == L' ')
    {
        at += 3;
    }

    while (at < line.size() && line[at] == L' ')
    {
        at++;
    }

    return at;
}





////////////////////////////////////////////////////////////////////////////////
//
//  PreviewText::IsUndocumentedMnemonic
//
//  The NMOS 6502's undocumented instructions, as a disassembly writes them.
//
////////////////////////////////////////////////////////////////////////////////

bool PreviewText::IsUndocumentedMnemonic (const std::wstring & word)
{
    static const std::set<std::wstring>  s_kMnemonics =
    {
        L"ALR", L"ANC", L"ANE", L"ARR", L"DCP", L"ISC", L"JAM", L"LAS", L"LAX", L"LXA", L"RLA", L"RRA",
        L"SAX", L"SBX", L"SHA", L"SHX", L"SHY", L"SLO", L"SRE", L"TAS",
    };



    return s_kMnemonics.contains (word);
}





////////////////////////////////////////////////////////////////////////////////
//
//  PreviewText::Is65816Mnemonic
//
//  The 65816's instructions the 6502 and 65C02 don't have.
//
////////////////////////////////////////////////////////////////////////////////

bool PreviewText::Is65816Mnemonic (const std::wstring & word)
{
    static const std::set<std::wstring>  s_kMnemonics =
    {
        L"BRL", L"COP", L"JML", L"JSL", L"MVN", L"MVP", L"PEA", L"PEI", L"PER", L"PHB", L"PHD", L"PHK",
        L"PLB", L"PLD", L"REP", L"RTL", L"SEP", L"TCD", L"TCS", L"TDC", L"TSC", L"TXY", L"TYX", L"WDM",
        L"XBA", L"XCE",
    };



    return s_kMnemonics.contains (word);
}





////////////////////////////////////////////////////////////////////////////////
//
//  PreviewText::GetLineAddresses
//
//  Where each line of a BASIC program starts in memory.
//
//  An Applesoft line begins with a pointer to the next one, and a pointer is
//  an absolute address, so the first line's pointer less the second line's
//  offset in the file is the address the program loads at.
//
//  An Integer BASIC line begins with its length, and the program sits against
//  HIMEM, which DOS 3.3 on a 48K machine leaves at $9600. The addresses assume
//  that HIMEM, since the file does not record one.
//
////////////////////////////////////////////////////////////////////////////////

std::vector<Word> PreviewText::GetLineAddresses (const std::vector<Byte> & program, bool integerBasic)
{
    std::vector<size_t>  starts;
    std::vector<Word>    addresses;
    size_t               offset    = 0;
    Word                 firstLink = 0;
    Word                 base      = 0;



    if (integerBasic)
    {
        while (offset < program.size() && program[offset] != 0 && offset + program[offset] <= program.size())
        {
            starts.push_back (offset);
            offset += program[offset];
        }

        base = (Word) (kIntegerBasicHimem - program.size());
    }

    while (!integerBasic && offset + 4 <= program.size())
    {
        Word    link = (Word) (program[offset] | (program[offset + 1] << 8));
        size_t  end  = offset + 4;

        if (link == 0)
        {
            break;
        }

        while (end < program.size() && program[end] != 0)
        {
            end++;
        }

        if (end >= program.size())
        {
            break;
        }

        if (starts.empty())
        {
            firstLink = link;
        }

        starts.push_back (offset);
        offset = end + 1;

        if (starts.size() == 1)
        {
            base = (Word) (firstLink - offset);
        }
    }

    for (size_t start : starts)
    {
        addresses.push_back ((Word) (base + start));
    }

    return addresses;
}





////////////////////////////////////////////////////////////////////////////////
//
//  PreviewText::SplitLineNumber
//
//  A listing line's number and the statement after the spaces that follow it,
//  or the whole line as one cell when it does not start with a number.
//
////////////////////////////////////////////////////////////////////////////////

std::vector<std::wstring> PreviewText::SplitLineNumber (const std::wstring & line)
{
    size_t  first = line.find_first_not_of (L' ');
    size_t  end   = std::wstring::npos;
    size_t  text  = std::wstring::npos;



    if (first != std::wstring::npos && iswdigit (line[first]))
    {
        end  = line.find_first_not_of (L"0123456789", first);
        text = (end == std::wstring::npos) ? std::wstring::npos : line.find_first_not_of (L' ', end);
    }

    if (text == std::wstring::npos || text == end)
    {
        return { line };
    }

    return { line.substr (0, end), line.substr (text) };
}





////////////////////////////////////////////////////////////////////////////////
//
//  PreviewText::GetOperandColumn
//
////////////////////////////////////////////////////////////////////////////////

int PreviewText::GetOperandColumn (const std::wstring & line)
{
    size_t  at = (line.empty() || line[0] == L'*' || line[0] == L';') ? std::wstring::npos : 0;



    at = (at == std::wstring::npos) ? at : line.find_first_of (L' ');
    at = (at == std::wstring::npos) ? at : line.find_first_not_of (L' ', at);
    at = (at == std::wstring::npos) ? at : line.find_first_of (L' ', at);
    at = (at == std::wstring::npos) ? at : line.find_first_not_of (L' ', at);

    return (at == std::wstring::npos) ? 0 : (int) at;
}





////////////////////////////////////////////////////////////////////////////////
//
//  PreviewText::FormatPreviewError
//
//  "No preview", and three lines below it, why. An image refused for its size
//  has a whole sentence about the file for the command line; the preview
//  has only the reason. A read under way is no failure, and its message
//  has no heading.
//
////////////////////////////////////////////////////////////////////////////////

std::wstring PreviewText::FormatPreviewError (const std::wstring & message)
{
    std::wstring  reason = message;



    if (message.find (L"Cannot mount a ") != std::wstring::npos)
    {
        reason = message.substr (message.find (L"Cannot mount a "));
    }

    if (message == CassoExplorerBrowser::s_kWorkingText)
    {
        return message;
    }

    if (reason.starts_with (L"No preview"))
    {
        return reason;
    }

    return L"No preview\n\n\n" + reason;
}
