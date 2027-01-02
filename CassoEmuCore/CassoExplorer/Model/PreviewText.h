#pragma once

#include "Pch.h"

#include "CassoExplorer/Model/PreviewDecoder.h"
#include "Ui/Debugger/SourceSyntax.h"





//  How a document's record tables are laid out, narrowest first: as cards;
//  as each record's fields, a label and its value each, two, three or four
//  to a line; or as a table, a row a record.
enum class TableForm { Cards, TwoFields, ThreeFields, FourFields, Table };





////////////////////////////////////////////////////////////////////////////////
//
//  PreviewText
//
//  A preview's content as the text view's rows: a BASIC listing's line
//  numbers and, on request, the address each line loads at; an assembler's
//  source with its line numbers and its syntax colored; a file's details as
//  labels and values; and the message for a preview that failed.
//
////////////////////////////////////////////////////////////////////////////////

class PreviewText
{
public:
    //  Where DOS 3.3 on a 48K machine leaves HIMEM, against which Integer BASIC
    //  keeps its program.
    static constexpr int       kIntegerBasicHimem = 0x9600;

    //  Half of the largest luminance GetSourceColors weighs, 255 times 1000.
    static constexpr uint32_t  s_kDarkLumaLimit   = 127500;

    //  The columns of Disassembler::FormatLine: four address digits, two
    //  spaces, then the bytes, padded, before the instruction.
    static constexpr size_t    s_kAddressDigits     = 4;
    static constexpr size_t    s_kBytesColumn       = 6;

    //  The text view's rows for a preview; given colors, an assembler's source
    //  and a disassembly have their syntax colored.
    //  `form` specifies the layout of a document's record tables;
    //  outRowParagraph, when given, has the paragraph of each row. With
    //  isShort, a paragraph with shortRuns has them in place of its runs.
    static std::vector<DxuiTextView::Row>  BuildTextRows      (const PreviewContent & preview, bool lineAddresses, const SourceSyntax::Colors & colors = {},
                                                              TableForm form = TableForm::Cards, std::vector<int> * outRowParagraph = nullptr, int legendColumns = 0, bool isShort = false);
    static std::vector<DxuiTextView::Row>  BuildDetailRows    (const std::vector<std::pair<std::wstring, std::wstring>> & details);
    static std::vector<DxuiTextView::Row>  BuildWarningRows   (const std::wstring & warning);
    static std::vector<DxuiTextView::Row>  BuildDocumentRows  (const std::vector<Paragraph> & paragraphs, const SourceSyntax::Colors & colors = {},
                                                              TableForm form = TableForm::Cards, std::vector<int> * outRowParagraph = nullptr, int legendColumns = 0, bool isShort = false);

    //  The rows of a record's details, at the indent of the record's lines.
    static std::vector<DxuiTextView::Row>  BuildRecordDetailRows (const RecordTable::Record & record, const SourceSyntax::Colors & colors, const std::wstring & indent, bool isShort = false);

    //  A paragraph's picture as a row's, or its space when it has no pixels
    //  yet, or null when it has neither.
    static std::shared_ptr<const DxuiTextView::Picture>  MakePicture   (const Paragraph & paragraph);
    static bool                                          HasPictureRow (const Paragraph & paragraph) { return !paragraph.picture.empty() || (paragraph.width > 0 && paragraph.height > 0); }

    //  A document run's color: green for Good, red for Bad and the muted
    //  text color for Muted, from the source colors, or zero for the text
    //  color.
    static uint32_t                        GetRunColor        (RunColor color, const SourceSyntax::Colors & colors);

    //  A BASIC program's cross-reference, a row a line of it. Any other
    //  preview, and a program that cannot be cross-referenced, has the rows
    //  of BuildTextRows.
    static std::vector<DxuiTextView::Row>  BuildCrossReferenceRows (const PreviewContent & preview, bool lineAddresses, const SourceSyntax::Colors & colors = {});

    //  Visual Studio's code colors for the theme's background, dark or light,
    //  as Casso's debugger colors its source.
    static SourceSyntax::Colors            GetSourceColors    (const IDxuiTheme * theme);

    //  Where each line of a BASIC program starts in memory.
    static std::vector<Word>               GetLineAddresses   (const std::vector<Byte> & program, bool integerBasic);
    static std::vector<std::wstring>       SplitLineNumber    (const std::wstring & line);

    //  Where a source line's operand starts, after its label and its
    //  mnemonic, or zero for a comment line or one with no operand.
    static int                             GetOperandColumn   (const std::wstring & line);
    static std::wstring                    FormatPreviewError (const std::wstring & message);

    //  An NMOS 6502 undocumented instruction's mnemonic, which a disassembly
    //  colors as an instruction.
    static bool  IsUndocumentedMnemonic (const std::wstring & word);

    //  A 65816 instruction the 6502 and 65C02 lack, which a disassembly also
    //  colors as an instruction.
    static bool  Is65816Mnemonic        (const std::wstring & word);

    //  A disassembled line's row, and the column its instruction starts in.
    static DxuiTextView::Row  MakeDisassemblyRow   (const std::wstring & line, const SourceSyntax::Colors & colors);
    static size_t             GetInstructionColumn (const std::wstring & line);

    //  Where a point in a BASIC listing's statements is: outside any string,
    //  REM or DATA payload, or inside one of them.
    enum class BasicContext { Normal, Rem, String, Data, DataString };

    //  A BASIC listing's rows. A line with no line number continues the line
    //  above it, and has an empty number cell and no address.
    static void                            AddListingRows    (const std::vector<std::wstring>  & lines,
                                                              const std::vector<Word>          & addresses,
                                                              bool                               applesoft,
                                                              const SourceSyntax::Colors       & colors,
                                                              std::vector<DxuiTextView::Row>   & ioRows);

    //  A BASIC listing's coloring: a row's address and line number cells, and
    //  its statements' keywords, variables, strings, numbers and REM. `context`
    //  indicates where the row starts, so a row that continues a REM or a
    //  string starts in its color.
    static void                            AddBasicSpans     (DxuiTextView::Row           & ioRow,
                                                              const SourceSyntax::Colors  & colors,
                                                              BasicContext                  context);

    //  Adds an inverse span over each ^ escape of an Applesoft control
    //  character in a REM, a string or a DATA payload, and returns the context
    //  the row ends in.
    static BasicContext                    AddEscapeSpans    (DxuiTextView::Row           & ioRow,
                                                              const SourceSyntax::Colors  & colors,
                                                              BasicContext                  context,
                                                              bool                          applesoft);
    static std::vector<SourceSyntax::Run>  GetBasicRuns      (const std::wstring & statements);
    static size_t                          MatchBasicKeyword (const std::wstring & text, size_t at);
    static void                            AddRunText        (DxuiTextView::Row & ioRow, const Run & run, uint32_t argb, const std::wstring & text);
    static void                            AddTableRows      (const RecordTable & table, const SourceSyntax::Colors & colors, TableForm form, bool isShort, std::vector<DxuiTextView::Row> & ioRows);
    static void                            AddLegendRows     (const std::vector<Run> & entries, const SourceSyntax::Colors & colors, int columns, std::vector<DxuiTextView::Row> & ioRows);

    //  Moves each value in a second column to a new row under its label, one
    //  stop past the row's indent.
    static std::vector<DxuiTextView::Row>  StackValues       (std::vector<DxuiTextView::Row> rows, const std::wstring & indent);
    static void                            AddFieldRows      (const RecordTable & table, const SourceSyntax::Colors & colors, int perLine, bool isShort, std::vector<DxuiTextView::Row> & ioRows);
};
