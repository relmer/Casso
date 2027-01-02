#pragma once

#include "Pch.h"

#include "CassoExplorer/Model/CatalogModel.h"
#include "CassoExplorer/Model/PicturePreview.h"
#include "FileTypes/DecodedFile.h"
#include "FileTypes/IigsResources.h"
#include "Machines/Apple2/Common/VolumeTypes.h"


class MemoryBus;
class Microcode;
struct AddressNameTables;
struct DisassembledInstruction;
enum class VolumeKind;
struct ApplesoftListingError;





struct AppleSingleFile;





////////////////////////////////////////////////////////////////////////////////
//
//  HostCharset
//
//  The character set a file from the host is text in, if any.
//
////////////////////////////////////////////////////////////////////////////////

enum class HostCharset
{
    None,       // not text
    Ascii,      // printable ASCII, tabs and line breaks only
    Dos,        // DOS code page 437, with its line-drawing characters
    Windows,    // Windows code page 1252
    Utf8,       // UTF-8, which a view of one character for each byte cannot draw
};





////////////////////////////////////////////////////////////////////////////////
//
//  VariableRow
//
//  One Applesoft variable, or one element of an array, from a VAR file.
//
////////////////////////////////////////////////////////////////////////////////

struct VariableRow
{
    std::wstring  name;          // A, N%, S$, FN F, or an element such as B%(2)
    std::wstring  type;          // Real, Integer, String or Function
    std::wstring  value;
    std::wstring  length;        // a string's length; empty for any other type
    int           array = -1;    // the element's array, in `arrays`; -1 for a simple variable
    size_t        index = 0;     // the element's place in its array

    bool  operator== (const VariableRow &) const = default;
};



//  An array in a VAR file: its name and the subscripts in its DIM.
struct VariableArray
{
    std::wstring  name;          // B%
    std::wstring  dimensions;    // (2) or (1,2)
    size_t        count = 0;

    bool  operator== (const VariableArray &) const = default;
};





////////////////////////////////////////////////////////////////////////////////
//
//  ViewChoice
//
//  A view of a file the preview's View as offers: its default, or one of
//  the others PreviewViewChoices lists.
//
////////////////////////////////////////////////////////////////////////////////

enum class ViewChoice
{
    Default,
    Text,
    Hex,
    Disassembly,
    HiRes,
    DoubleHiRes,
    LoRes,
    ResourceFork,
};





////////////////////////////////////////////////////////////////////////////////
//
//  PreviewContent
//
//  What the preview pane shows for one entry, by kind. Text-shaped kinds
//  hold lines; a picture holds pixels; a catalog holds rows; an error
//  holds the decoder's own message and where it stopped.
//
////////////////////////////////////////////////////////////////////////////////

struct PreviewContent
{
    //  Shell is Windows' own preview of a host file, which the window hosts.
    //  Variables is a VAR file's Applesoft variables.
    //  Document is styled paragraphs, and Grid headings and rows, from a
    //  format FileFormatTable decodes.
    enum class Kind { Listing, Text, Picture, Hex, Catalog, Details, Error, Shell, Variables, Document, Grid };

    Kind                       kind   = Kind::Hex;
    std::vector<std::wstring>  lines;

    //  A catalog's first line, the file system, which the pane draws dimmer than
    //  the lines below it.
    std::wstring               heading;

    //  Why a listing that is shown is not a valid program, or what a catalog
    //  could not read, shown after it.
    std::wstring               warning;
    std::vector<uint32_t>      bgra;

    //  An animated picture's frames, the first also in `bgra`; empty for any
    //  other picture.
    std::vector<PictureFrame>  frames;
    int                        width  = 0;
    int                        height = 0;

    //  A picture's pixel height over its width on the machine's monitor. A
    //  IIgs screen fills a 4:3 monitor, so its pixels are taller than wide.
    float                      pixelAspect = 1.0f;
    std::vector<CatalogRow>    rows;
    std::vector<Paragraph>     paragraphs;
    Grid                       grid;

    //  A note for each font of the picture's text that isn't available.
    std::vector<std::wstring>  fontNotes;

    //  The rows are what an archive holds, shown as the file list shows a
    //  folder rather than as a catalog.
    bool                       archive = false;

    //  What an image with no file system says about itself, as label and value.
    std::vector<std::pair<std::wstring, std::wstring>>  details;
    std::wstring                                        message;

    //  The details are listed above the view, as an AppleSingle file's are
    //  above the file it holds.
    bool                                                detailsAbove = false;

    //  A VAR file's simple variables and array elements, and its arrays.
    std::vector<VariableRow>                            variables;
    std::vector<VariableArray>                          arrays;
    size_t                                              offset  = 0;

    //  A hex preview hands its bytes over as they are, for a view that reads
    //  the rows it draws, rather than as rendered lines of text.
    std::vector<Byte>          bytes;
    Word                       origin = 0;

    //  Labeled runs of the bytes the hex view outlines, such as a resource
    //  fork's resources, in order of their first byte and not overlapping.
    std::vector<IigsResources::Part>  regions;

    //  A hex preview of text, which opens showing only its characters.
    bool                       textFile = false;

    //  The character set of a file the shell lists, such as one inside a zip.
    HostCharset                hostCharset = HostCharset::None;

    //  A hex preview of a file on the host, which the window reads from the
    //  file as it draws rather than from `bytes`.
    std::wstring               hostPath;

    //  Set for an Integer BASIC listing, whose lines are laid out differently
    //  from Applesoft's.
    bool                       integerBasic = false;

    //  Set for an Apple /// Business BASIC listing, which has no bytes to find
    //  its lines' addresses in and no caret escapes.
    bool                       businessBasic = false;

    //  Set for a text preview of an assembler's source, drawn with its line
    //  numbers.
    bool                       source = false;

    //  Set for an assembler's source decoded from its Apple form, as Merlin
    //  saves it, whose wrapped lines continue under the operand.
    bool                       assembler = false;

    //  Set for a hex preview rendered as 6502 instructions in `lines`.
    bool                       disassembly = false;

    //  The language of a text preview's source, which its lines are colored
    //  as, or None.
    SourceLanguage             language    = SourceLanguage::None;

    //  Set for a hex preview of a file whose type is 6502 code, which its type
    //  assigns to the hex view or a disassembly. A file in the hex view only
    //  because no other preview fits it is not one.
    bool                       executable  = false;

    //  A picture's mode, as chosen and as drawn, with its bytes in `bytes` and
    //  its load address in `origin`, so it can be drawn again for another
    //  monitor, or a double hi-res picture the other way, without a read.
    PicturePreview::Mode       pictureMode   = PicturePreview::Mode::None;
    PicturePreview::Mode       pictureChosen = PicturePreview::Mode::None;

    //  A WOZ image, for Disk properties. Its catalog has the image's WOZ info
    //  and metadata in `details`, listed above it.
    std::wstring               wozPath;

    //  Set for a disk with a game's saved game on it, which previews as either
    //  the saved game or the disk; `savedGameShown` indicates which.
    bool                       hasSavedGame   = false;
    bool                       savedGameShown = false;
    std::wstring               savedGameName;    // the switch's label for the saved game; empty for "Saved game"

    //  The character set text was read in, Default when the preview has no
    //  choice of one, and the record length a random-access text file was
    //  split by, 0 for any other file. The sheet form is the one a
    //  spreadsheet with formulas is listed in, None for any other file.
    Charset                    charset      = Charset::Default;
    size_t                     recordLength = 0;
    SheetForm                  sheetForm    = SheetForm::None;

    //  The characters listed in a Wizardry roster, which the character editor
    //  opens; -1 for any other file. For Wizardry IV, the saved games.
    int                        rosterCharacters = -1;
    bool                       rosterIsSlots    = false;

    //  The game of an Ultima saved game and its characters, which the Ultima
    //  character editor opens. Empty and -1 for any other file.
    int                                   ultimaCharacters  = -1;
    std::optional<UltimaSavedGame::Game>  ultimaGame;
    bool                                  ultimaIsProtected = false;   // the image file is marked write-protected
    bool                                  ultimaCanWrite    = true;    // a changed character can be written in the image's format
    std::wstring                          ultimaImage;                 // the disk image, when it is previewed from its folder

    //  A disk image previewed from its folder as its saved game: the image,
    //  the roster file on it and its catalog index, the volume's name, and whether the volume can't
    //  be written. The image is empty when the roster is a file the list has open.
    std::wstring  rosterImage;
    std::string   rosterFile;
    size_t        rosterCatalogIndex = 0;
    std::string   rosterVolume;
    bool          rosterReadOnly     = false;

    //  The views in View as besides the default, the current one, and the
    //  default's name.
    std::vector<ViewChoice>    viewChoices;
    ViewChoice                 viewAs       = ViewChoice::Default;
    std::wstring               defaultView;

    bool  operator== (const PreviewContent &) const = default;
};





////////////////////////////////////////////////////////////////////////////////
//
//  PreviewDecoder
//
//  Which kind of preview an entry gets, and the rendering of it.
//
//  THE KIND FOLLOWS THE TYPE BYTE and, for a binary, the graphics rule. File
//  contents are not inspected, since the catalog type already identifies the
//  file, and a type A file that will not detokenize is shown as an error, not
//  as a hex dump.
//
//  A hex preview contains the payload's bytes and their start address, and
//  the hex view reads them directly. A disassembly renders the same bytes
//  through the NMOS table from the same address into lines. An executable
//  file opens as a disassembly, and any other binary as bytes.
//
////////////////////////////////////////////////////////////////////////////////

class PreviewDecoder
{
public:
    //  How a hex preview is drawn: Auto is a disassembly for an executable
    //  file and bytes for any other.
    enum class HexForm { Auto, Bytes, Disassembly };

    static PreviewContent::Kind  Decide (const FileEntry & entry, VolumeKind kind, size_t byteCount, Word loadAddress, bool hasLoadAddress);

    //  Whether a file's type marks it as 6502 code: a DOS 3.3 B file, or a
    //  ProDOS BIN, SYS, REL or CMD file.
    static bool  IsExecutableType (Byte type, VolumeKind kind);
    static bool  IsAlwaysCodeType (Byte type, VolumeKind kind);

    //  Whether a binary's first instructions read as 6502 code rather than
    //  as data.
    static bool  LooksLikeCode (std::span<const Byte> bytes, Word origin);

    //  Whether code can be loaded at an address: not over the zero page or
    //  the stack, and not into the I/O space at $C000 to $CFFF.
    static bool  IsCodeAddress (Word origin);

    //  The whole preview for one file's payload. `bus` is handed to the video
    //  modes and never read; a test proves it with a bus that fails on read.
    //  A format FileFormatTable identifies is decoded first; one that fails
    //  to decode is rendered by its type, with the reason as the warning.
    static HRESULT  Render (const FileEntry    & entry,
                            VolumeKind           kind,
                            const FilePayload  & payload,
                            HexForm              hexForm,
                            MemoryBus          & bus,
                            PreviewContent     & outContent,
                            PicturePreview::Monitor  monitor    = PicturePreview::Monitor::Color,
                            uint32_t                 customArgb = PicturePreview::kDefaultCustomArgb,
                            const DecodeOptions    & options    = DecodeOptions());

    static HRESULT  RenderByType (const FileEntry    & entry,
                                  VolumeKind           kind,
                                  const FilePayload  & payload,
                                  HexForm              hexForm,
                                  MemoryBus          & bus,
                                  PreviewContent     & outContent,
                                  PicturePreview::Monitor  monitor,
                                  uint32_t                 customArgb,
                                  bool                     drawPictures = true);

    //  A decoded file as a preview.
    static void  FromDecoded (DecodedFile decoded, PreviewContent & outContent);

    //  A disk image's catalog, for an image selected in the file list.
    static void  RenderCatalog (const VolumeListing & listing, VolumeKind kind, PreviewContent & outContent);

    //  A DOS 3.3 or ProDOS catalog as the guest's own CATALOG or CAT prints it.
    static void  RenderDos33Catalog  (const VolumeListing & listing, std::vector<std::wstring> & outLines);
    static void  RenderProDosCatalog (const VolumeListing & listing, std::vector<std::wstring> & outLines);

    //  An Apple Pascal or CP/M catalog as the Filer or STAT prints it.
    static void  RenderBlockCatalog  (const VolumeListing & listing, VolumeKind kind, std::vector<std::wstring> & outLines);

    static PreviewContent::Kind  DecideCpm (const FilePayload & payload);

    //  A text file that isn't high-bit ASCII, as host text.
    static void  DecodeVolumeText    (const FilePayload & payload, std::string & outText);

    //  The labeled lines of the disk command runner's description of an image
    //  with no file system, as label and value; false when the message has none.
    static bool  ParseDetails (const std::string & message, std::vector<std::pair<std::wstring, std::wstring>> & outDetails);

    //  What an AppleSingle host file holds: its name, type, aux type, size
    //  and dates, as label and value.
    static void  RenderAppleSingle (const AppleSingleFile & file, PreviewContent & outContent);

    //  6502 code with the names of the Monitor's, Applesoft's and the disk's
    //  operating system's entry points, the NMOS undocumented opcodes, and on
    //  ProDOS its MLI calls. A relocatable file's code is read past its length,
    //  and its relocation dictionary is listed after it.
    //  `cpu` selects the instruction table. For the 65816, `longRegisters`
    //  sets the register widths at the start, and `followFlags` makes them
    //  follow REP and SEP.
    static void  RenderDisassembly (std::span<const Byte>        bytes,
                                    Word                         origin,
                                    VolumeKind                   kind,
                                    bool                         relocatable,
                                    std::vector<std::wstring>  & outLines,
                                    DisassemblyCpu               cpu           = DisassemblyCpu::Mos6502Undocumented,
                                    bool                         longRegisters = true,
                                    bool                         followFlags   = true);

    //  Where a code file is run from: its load address, or the address
    //  ProDOS or BASIC.SYSTEM loads a SYS or CMD file at, or a relocatable
    //  file's aux type, which is the address its code was assembled at.
    static Word  GetCodeOrigin (Byte type, VolumeKind kind, bool hasLoadAddress, Word loadAddress, bool hasAuxType, Word auxType);

    static const AddressNameTables            & GetAddressNames (VolumeKind kind);
    static const std::map<Byte, std::string>  & GetMliCalls     ();

    //  Whether a file's leading bytes read as text, with or without the high
    //  bit Apple text uses; a DOS 3.3 file's zero padding does not count.
    static bool  LooksLikeText (std::span<const Byte> bytes);

    //  An Apple text file's lines: the high bit cleared, a return ending each
    //  line, zero bytes dropped, and tabs expanded to the next stop of eight.
    static void  SplitAppleText (std::span<const Byte> bytes, std::vector<std::wstring> & outLines);

private:
    static std::wstring  ExtractFileSystem (std::vector<std::pair<std::wstring, std::wstring>> & ioDetails);

    static bool  IsApplesoftType (Byte type, VolumeKind kind);
    static bool  IsIntegerType   (Byte type, VolumeKind kind);
    static bool  IsTextType      (Byte type, VolumeKind kind);
    static bool  IsBinaryType    (Byte type, VolumeKind kind);

    //  A ProDOS date as CAT prints it, 17-AUG-84, or <NO DATE>.
    static std::wstring  FormatProDosDate      (const FileEntry & entry);
    static std::wstring  FormatAppleSingleDate (int32_t secondsFrom2000);
    static bool          IsCutOff              (const ApplesoftListingError & error);
    static std::wstring  DescribeCutOff        (const ApplesoftListingError & error);

    static constexpr size_t  s_kTextSampleBytes   = 4096;
    static constexpr size_t  kTabStop             = 8;

    //  Where ProDOS loads a SYS file. A SYS file's directory entry doesn't have a
    //  load address.
    static constexpr Word    s_kSystemLoadAddress = 0x2000;

    //  Where BASIC.SYSTEM loads and runs a CMD file.
    static constexpr Word    s_kCommandLoadAddress = 0x4000;

    //  Hi-res page 1, where an unpacked LZ4FH picture is drawn from.
    static constexpr Word    s_kHiResPage = 0x2000;

    //  The first address past the stack, and the I/O space's range.
    static constexpr Word    s_kFirstCodeAddress = 0x0200;
    static constexpr Word    s_kIoSpaceStart     = 0xC000;
    static constexpr Word    s_kIoSpaceEnd       = 0xD000;

    static constexpr const wchar_t *  s_kMonths[12] =
    {
        L"JAN", L"FEB", L"MAR", L"APR", L"MAY", L"JUN", L"JUL", L"AUG", L"SEP", L"OCT", L"NOV", L"DEC",
    };

    static void               SplitIntoLines (const std::string & text, std::vector<std::wstring> & outLines);
    static const Microcode  * GetNmosTable   ();
    static const Microcode  * GetCmosTable   ();

    static void  AddRelocationLines (std::span<const Byte> trailer, Word origin, Word end, std::vector<DisassembledInstruction> & ioLines);

    //  The MLI's entry, on ProDOS's global page.
    static constexpr Word          s_kMliEntry = 0xBF00;

    //  An EDASM relocation record: flags, the field's offset, and a byte.
    static constexpr size_t        s_kRelocationRecordSize = 4;
    static constexpr Byte          s_kRelocationExternal   = 0x10;

    //  Bytes of a dictionary listed a line.
    static constexpr size_t        s_kDataBytesPerLine = 8;

    //  How much of a binary LooksLikeCode reads, and the share of its first
    //  instructions that may be undocumented opcodes.
    static constexpr size_t        s_kCodeSampleBytes         = 256;
    static constexpr size_t        s_kCodeSampleInstructions  = 64;
    static constexpr size_t        s_kCodeUndocumentedPercent = 8;
};
