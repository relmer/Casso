#pragma once

#include "Pch.h"
#include "Machines/Apple2/Common/UltimaSavedGame.h"





////////////////////////////////////////////////////////////////////////////////
//
//  FileFormat
//
//  The rows of contracts/file-types.md, each a format FileFormatTable
//  identifies and decodes.
//
////////////////////////////////////////////////////////////////////////////////

enum class FileFormat
{
    None, PascalText, RandomText, Merlin, ScAssembler, Lisa,
    BusinessBasic, PascalCode, Omf, AppleWorksWp, AppleWorksDb,
    AppleWorksSs, AppleWorksGsWp, Teach, VisiCalc, Gutenberg,
    MagicWindow, SuperHiRes, PackedSuperHiRes, Paintworks,
    SuperHiRes3200, DreamGrafix, SuperHiRes3201, IigsAnimation,
    Lz4fh, PrintShopGraphic, PrintShopGsClipArt, ShapeTable,
    IigsIcons, HiResFont, Apple3Font, FontrixFont, PrintShopFont,
    IigsFont, WizardryScenario, InfocomStory, HiResScreen,
    DoubleHiResScreen, LoResScreen, MacPaint, Disassembly, UltimaSave,
    WizardryRoster, HexDump, QuickDrawPicture, PackedQuickDrawPicture,
    HostImage,
};





////////////////////////////////////////////////////////////////////////////////
//
//  Charset
//
//  The character set text is read in: Apple text, ASCII with the high bit
//  set or clear; Mac OS Roman, as the IIgs writes; or ISO 8859-1.
//
////////////////////////////////////////////////////////////////////////////////

enum class Charset { Default, AppleText, MacOsRoman, Iso8859_1 };





////////////////////////////////////////////////////////////////////////////////
//
//  SheetForm
//
//  A spreadsheet's cells as the values the program draws or as the formulas
//  typed, None for a file that has no such choice.
//
////////////////////////////////////////////////////////////////////////////////

enum class SheetForm { None, Values, Formulas };





////////////////////////////////////////////////////////////////////////////////
//
//  DoubleHiResForm
//
//  How a double hi-res picture is drawn. Auto is black and white for a
//  picture whose name ends .A2FM or whose dots are drawn as black and white,
//  and simple color otherwise. Simple color
//  is each four dots one of the sixteen colors, as Casso draws the screen;
//  windowed color is each dot the color of the four dots that end at it.
//
////////////////////////////////////////////////////////////////////////////////

enum class DoubleHiResForm { Auto, BlackAndWhite, SimpleColor, WindowedColor, LatchedColor };





////////////////////////////////////////////////////////////////////////////////
//
//  DisassemblyCpu
//
//  The processor code is disassembled for on a copy, None for a code file
//  copied as its bytes: the 6502's documented opcodes, the 6502's with its
//  undocumented ones, the 65C02, or the 65816.
//
////////////////////////////////////////////////////////////////////////////////

enum class DisassemblyCpu { None, Mos6502, Mos6502Undocumented, Wdc65C02, Wdc65816 };





////////////////////////////////////////////////////////////////////////////////
//
//  SourceLanguage
//
//  The programming language of lines of source text, colored as that
//  language in a preview; None for text that isn't colored. Z80 is 8080
//  assembly too, and Basic is Microsoft's.
//
////////////////////////////////////////////////////////////////////////////////

enum class SourceLanguage { None, Pascal, Fortran, Z80, C, Basic };





class  IQuickDrawFonts;
struct Paragraph;





//  Disk images, each as its sectors in DOS order.
using DiskSectorsList = std::span<const std::vector<Byte>>;





////////////////////////////////////////////////////////////////////////////////
//
//  DecodeOptions
//
//  Chosen in a file's preview while its tab is open: the record length
//  that replaces the one found, 0 for the one found, and the character set,
//  Default for Mac OS Roman in a IIgs format and Apple text otherwise.
//
//  A caller that draws a Wizardry roster's maps as they are finished sets
//  onMapsDrawn. It is called with all of the document's paragraphs before the
//  first map is drawn and after each level, and returns false to stop.
//
////////////////////////////////////////////////////////////////////////////////

struct DecodeOptions
{
    using MapsDrawnFn = std::function<bool (const std::vector<Paragraph> & paragraphs)>;

    size_t                  recordLength     = 0;
    Charset                 charset          = Charset::Default;
    bool                    formulas         = false;                  // a spreadsheet's formulas as typed, not their values
    bool                    hiResMono        = false;                  // a hi-res picture's dots in black and white
    DoubleHiResForm         doubleHiRes      = DoubleHiResForm::Auto;
    bool                    basicColor       = false;                  // a BASIC listing as RTF, its keywords, strings and remarks colored
    bool                    basicRawControls = false;                  // an Applesoft listing's control characters as the bytes, not ^D
    DisassemblyCpu          disassembly      = DisassemblyCpu::None;   // a code file copied as a disassembly for this processor
    bool                    longRegisters    = true;                   // 65816 code starts with 16-bit registers
    bool                    followFlags      = true;                   // 65816 register widths follow REP and SEP
    bool                    hexDump          = false;                  // a file copied as a hex dump of its bytes
    bool                    plainText        = false;                  // only the text, for a search: no text styles, and no picture drawn
    std::span<const Byte>   diskSectors;                               // the disk the file is on, in DOS order, for a file that refers to others
    DiskSectorsList         otherDisks;                                // other disks of the same game, from the image's folder
    bool                    levelMaps        = true;                   // a Wizardry roster's maze maps and party line; false for a caller that reads only the characters
    bool                    drawMaps         = true;                   // false for each of those maps' size with no picture
    bool                    areSidesPending  = false;                  // otherDisks isn't read yet, so every Wizardry IV or V level has a heading and no map
    MapsDrawnFn             onMapsDrawn;                               // called as the maps are drawn
    const IQuickDrawFonts * quickDrawFonts   = nullptr;                // the fonts a QuickDraw II picture's text is drawn in
};





////////////////////////////////////////////////////////////////////////////////
//
//  Run, Paragraph and Grid
//
//  A document's text in styled runs, a tab a character of the text, and a
//  grid's headings and rows of cell strings.
//
//  A run's color is a role, drawn in the theme's color for it on screen and
//  in a fixed color in a copy out. A run with a swatch, an ARGB color, has a
//  square of that color before its text, as a map's legend has. A paragraph with a picture is the
//  picture alone, in 32-bit BGRA pixels. One with a width and height but no
//  pixels is the space for a picture that isn't drawn yet.
//
////////////////////////////////////////////////////////////////////////////////

enum class RunColor { Text, Good, Bad, Muted, Keyword, String, Comment, Number, Label };



//  A swatch drawn as dark and light diagonal stripes, as a map marks what
//  couldn't be read, for a Run's swatch or a PictureTip line. Its alpha is
//  0, so it can't be a real color.
inline constexpr uint32_t  kHatchedSwatch = 0x00FFFFFF;



struct Run
{
    std::wstring  text;
    bool          bold      = false;
    bool          italic    = false;
    bool          underline = false;
    RunColor      color     = RunColor::Text;
    uint32_t      swatch    = 0;
    std::wstring  tip;                          // hover text on screen, or empty for none

    bool  operator== (const Run &) const = default;
};



enum class Alignment { Left, Center, Right, Justified };



//  What a cell of a picture is, as tooltip lines, each with the color it is
//  drawn in, or 0 for a line with no color.
struct PictureTip
{
    std::vector<std::pair<uint32_t, std::wstring>>  lines;

    bool  operator== (const PictureTip &) const = default;
};



struct RecordTable;



//  A picture's tips are a grid of tipCell-pixel cells from (tipLeft, tipTop),
//  tipColumns wide, row by row. A map with many cells and few kinds of cell
//  has a tip for each kind, the kind of each cell in tipKinds, and the cell's
//  column and row as the first line of its tip. A paragraph with a table is
//  the table alone.
struct Paragraph
{
    Alignment                           alignment  = Alignment::Left;
    std::vector<Run>                    runs;
    std::vector<uint32_t>               picture;
    int                                 width      = 0;
    int                                 height     = 0;
    std::vector<PictureTip>             tips;
    std::vector<uint16_t>               tipKinds;                       // each cell's index in tips; empty for a tip a cell
    int                                 tipCell    = 0;
    int                                 tipLeft    = 0;
    int                                 tipTop     = 0;
    int                                 tipColumns = 0;
    int                                 pingX      = -1;                // a picture's ping center, in its pixels; -1 for none
    int                                 pingY      = -1;
    bool                                canZoom    = false;             // the wheel zooms the picture and a drag pans it
    bool                                isLegend   = false;             // each run is an entry, laid out in columns as many as fit
    bool                                hasRule    = false;             // a horizontal line under the paragraph
    std::vector<Run>                    shortRuns;                      // in place of the runs when they don't fit on a line; empty for none
    int                                 cellRuns   = 0;                 // how many of the first runs repeat a record's cells
    std::shared_ptr<const RecordTable>  table;

    bool  operator== (const Paragraph &) const = default;

    //  The tip of the cell at a pixel of the picture.
    std::optional<PictureTip> GetTipAt (int x, int y) const
    {
        int                        column = (tipCell > 0 && x >= tipLeft) ? (x - tipLeft) / tipCell : -1;
        int                        row    = (tipCell > 0 && y >= tipTop)  ? (y - tipTop)  / tipCell : -1;
        size_t                     index  = (column >= 0 && column < tipColumns && row >= 0) ? (size_t) row * (size_t) tipColumns + (size_t) column : SIZE_MAX;
        bool                       isKind = index < tipKinds.size();
        size_t                     at     = isKind ? tipKinds[index] : tipKinds.empty() ? index : SIZE_MAX;
        std::optional<PictureTip>  tip;

        if (at < tips.size())
        {
            tip = tips[at];

            if (isKind)
            {
                tip->lines.insert (tip->lines.begin(), { 0, std::format (L"Column {}, row {}", column, row) });
            }
        }

        return tip;
    }
};





////////////////////////////////////////////////////////////////////////////////
//
//  RecordTable
//
//  Records, such as a game's characters, drawn as a table with a heading
//  row and a row a record where the view is wide enough, and as each
//  record's card where it isn't. A record has a run for each column, the
//  lines of its card, and lines under it in either form, such as a
//  character's inventory. The title, when there is one, is a bold heading
//  above either form, with a rule under it above the cards.
//
//  Between those widths, a record is a line with its first cell, then its
//  other cells as fields. A record's heading replaces that line, and the
//  columns in notInFields, in the heading or a detail, aren't repeated as
//  fields under it. A table has every column, so it omits the first
//  cellRuns runs of a detail, which repeat them.
//
////////////////////////////////////////////////////////////////////////////////

struct RecordTable
{
    struct Record
    {
        std::vector<Run>        cells;
        std::vector<Paragraph>  card;
        std::vector<Paragraph>  details;
        std::vector<Run>        heading;

        bool  operator== (const Record &) const = default;
    };

    std::wstring               title;
    std::vector<std::wstring>  headings;
    std::vector<Record>        records;
    std::set<size_t>           notInFields;

    bool  operator== (const RecordTable &) const = default;
};



//  The paragraphs with each table as its title in bold and its records'
//  cards and details, a blank line between records: the form a copy out
//  uses.
inline std::vector<Paragraph> FlattenRecordTables (const std::vector<Paragraph> & paragraphs)
{
    std::vector<Paragraph>  flat;

    for (const Paragraph & paragraph : paragraphs)
    {
        if (paragraph.table == nullptr)
        {
            flat.push_back (paragraph);
            continue;
        }

        if (!paragraph.table->title.empty())
        {
            Paragraph  title;

            title.runs = { Run { paragraph.table->title, true } };
            flat.push_back (title);
        }

        for (size_t i = 0; i < paragraph.table->records.size(); i++)
        {
            const RecordTable::Record &  record = paragraph.table->records[i];

            if (i > 0)
            {
                flat.push_back (Paragraph());
            }

            flat.insert (flat.end(), record.card.begin(),    record.card.end());
            flat.insert (flat.end(), record.details.begin(), record.details.end());
        }
    }

    return flat;
}



struct Grid
{
    std::vector<std::wstring>               columns;
    std::vector<std::vector<std::wstring>>  rows;

    bool  operator== (const Grid &) const = default;
};





////////////////////////////////////////////////////////////////////////////////
//
//  PictureFrame
//
//  One frame of an animated picture, the size of the picture, and how long
//  it is shown, in milliseconds. A delay of 0 means "as fast as possible",
//  which a player slows to a rate a screen can draw.
//
////////////////////////////////////////////////////////////////////////////////

struct PictureFrame
{
    std::vector<uint32_t>  bgra;
    int                    delayMs = 0;

    bool  operator== (const PictureFrame &) const = default;
};



//  The most pixels in all of an animation's frames: 64 MB at 4 bytes each.
inline constexpr size_t  kMaxAnimationPixels = 16 * 1024 * 1024;





////////////////////////////////////////////////////////////////////////////////
//
//  DecodedFile
//
//  A file decoded whole, as lines, a document, a grid or a picture. The
//  notes list what the decoder couldn't represent, such as a feature of a
//  later version or the missing lines of a short picture. The character set
//  is the one the text was read in, Default for a format that has one fixed
//  set, and the record length the one a random-access text file was split
//  by. The sheet form is the one a spreadsheet with formulas was decoded
//  in. An animated picture has each of its frames in `frames`, the first
//  also in `bgra`, which a copy out and a thumbnail use. For any other
//  picture, `frames` is empty.
//
////////////////////////////////////////////////////////////////////////////////

struct DecodedFile
{
    enum class Kind { Lines, Document, Grid, Picture };

    FileFormat                 format       = FileFormat::None;
    Kind                       kind         = Kind::Lines;
    std::vector<std::wstring>  lines;
    std::vector<Paragraph>     paragraphs;
    Grid                       grid;
    std::vector<uint32_t>      bgra;
    std::vector<PictureFrame>  frames;
    int                        width        = 0;
    int                        height       = 0;
    float                      pixelAspect  = 1.0f;   // a picture's pixel height over its width on the machine's monitor
    std::vector<std::wstring>  notes;
    std::vector<std::wstring>  fontNotes;   // a picture's text in fonts that aren't available, a note a font
    Charset                    charset      = Charset::Default;
    size_t                     recordLength = 0;
    SheetForm                  sheetForm    = SheetForm::None;
    bool                       disassembly  = false;   // the lines are a listing of code, colored as one
    SourceLanguage             language     = SourceLanguage::None;   // the lines are source in this language, colored as it
    std::wstring               viewName;    // the preview switch's label for a disk decoded as a whole; empty for "Saved game"
    int                        rosterCharacters = -1;   // a Wizardry roster's listed characters, or Wizardry IV's saved games; -1 for any other file
    bool                       rosterIsSlots    = false;   // the roster is Wizardry IV's save slots
    int                        ultimaCharacters = -1;   // the characters in an Ultima saved game; -1 for any other file

    bool  ultimaIsProtected = false;   // the image file is marked write-protected
    bool  ultimaCanWrite    = true;    // a changed character can be written in the image's format

    std::optional<UltimaSavedGame::Game>  ultimaGame;   // empty for any other file
};
