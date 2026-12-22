#pragma once

#include "Pch.h"

#include "CassoExplorer/Model/DiskOperations.h"
#include "FileTypes/DecodedFile.h"

struct LinkOperation;





////////////////////////////////////////////////////////////////////////////////
//
//  ActionsTypes
//
//  The types CassoExplorerActions and its parts share. CassoExplorerActions derives from it, so
//  each is also CassoExplorerActions::<type>.
//
////////////////////////////////////////////////////////////////////////////////

struct ActionsTypes
{
    using Encoding = DiskOperations::Encoding;

    enum class Verb
    {
        Open,
        Get,
        Put,
        Delete,
        Rename,
        Boot,
        InsertDrive1,
        InsertDrive2,
        OpenInNewCasso,
        NewDisk,
        NewFolder,
        Format,
        ReadSectors,
        WriteSectors,
        ReadBlocks,
        WriteBlocks,
        Refresh,

        //  Windows' own verbs for a real file or folder: the programs that
        //  open it, and the shell's full context menu.
        OpenWith,
        MoreOptions,
        Cut,
        Copy,
        Paste,
        Share,

        //  The Recycle Bin's: its items back where they were, and all of
        //  them gone for good.
        Restore,
        EmptyRecycleBin,

        //  An archive's own Extract All, from the shell.
        ExtractAll,

        //  Every file on a disk image, copied into a folder beside it.
        ExtractFiles,
        Krunch,
        ChangeVolumeName,
        ChangeVolumeNumber,
        ReadAsCpm,
        DetectFilesystem,

        //  A disk's files: locked or unlocked, and a BASIC program or text
        //  file converted into a new file beside it.
        Lock,
        Unlock,
        ConvertTo,

        //  A ShrinkIt archive of the files selected, a ShrinkIt disk of the
        //  image selected, and an image's or an archive's test.
        MakeArchive,
        MakeShrinkItDisk,
        Test,

        //  The selected BASIC programs and binaries as a tape recording, and
        //  the selected image's disk as the cassette link's audio.
        ConvertToTapeAudio,
        ConvertToDiskAudio,

        //  The selected image written beside it in another image format.
        ConvertToDsk,
        ConvertToPo,
        ConvertToTwoImg,
        ConvertToHdv,
        ConvertToWoz,
        ConvertToNib,
        ConvertToNb2,
        ConvertToApp,

        //  The selected image set as a drive in an A2Pico card's A2retroNET.txt.
        AddToA2retroNet,

        //  A partition's blocks as an image file, and an image file over a
        //  partition.
        CopyPartitionToImage,
        ReplacePartition,

        //  The disk inspector, one window for each selected image, or for the
        //  image whose contents are listed.
        InspectDiskImage,

        //  Two selected images compared in one inspector window, the focused
        //  image as A.
        CompareDiskImages,

        //  Copy to folder, its conversion options chosen first.
        GetWithOptions,

        //  The selected image stored as the first of a later comparison, and
        //  the selected image compared with the stored one.
        SelectForCompare,
        CompareToPick,

        //  A break between groups of a menu's rows, not a command.
        Separator,
    };

    //  What a put does with the bytes. ByContent is the rule a left-drag
    //  follows: the name's type first, then the content. The others are the
    //  choices a right-drag's menu offers when the content rule would be a
    //  guess. PascalText and MerlinSource are the imports of the file format
    //  table, on the file systems each is written to.
    enum class Conversion { ByContent, Text, Applesoft, Binary, PascalText, MerlinSource };

    //  How a copy out writes each file: in its conversion, as the bytes on
    //  the volume, or as a hex dump of those bytes.
    enum class CopyForm { Converted, Raw, HexDump };

    //  Which files a copy out writes under the host file naming style: none,
    //  the ones it doesn't convert, or all of them, unconverted. ByStyle is
    //  All for AppleSingle and Unconverted for the others.
    enum class NamingScope { None, Unconverted, All, ByStyle };

    //  Whether the files a drop holds already say what they are, and the
    //  one row a menu shows when they do: "BIN $2000" for a recorded type,
    //  "Applesoft BASIC" for a listing a name promises.
    struct DropKind
    {
        bool          determined = false;
        std::wstring  label;
    };

    struct Outcome
    {
        HRESULT                   hr      = S_OK;
        std::wstring              message;
        int                       written = 0;

        //  The entries a put or a copy made in the directory it went into,
        //  by catalog path, so an undo can take them out again.
        std::vector<std::string>  created;

        //  A copy that completed from a damaged source: what could not be read
        //  went over as zeros, or entries may be missing. The warning is for
        //  the user, and a move does not take such a source away.
        bool                      damaged = false;
        std::wstring              warning;

        //  The files copied without their load addresses, and the file
        //  system that has no place for one.
        std::vector<std::wstring> addressless;
        std::wstring              addresslessSystem;

        //  The warning with the files copied without their load addresses
        //  listed after it, the reason given once.
        std::wstring  GetWarningText () const;

        //  An item the user chose not to write, by canceling its prompt or
        //  skipping it at a name clash. A move does not take its source away.
        bool                      skipped = false;

        bool  Succeeded() const { return SUCCEEDED (hr); }
        bool  IsWhole  () const { return Succeeded() && !damaged && !skipped; }
    };

    //  How one host file goes into an image. A descriptive or CiderPress
    //  suffix holding a type writes the bytes as a payload of that type;
    //  anything else goes through the runner with the conversion the content
    //  calls for.
    struct PutPlan
    {
        bool           usePayload       = false;
        std::string    catalogName;
        Encoding       encoding         = Encoding::Verbatim;
        std::string    typeName;
        bool           hasLoadAddress   = false;
        Word           loadAddress      = 0;
        FilePayload    payload;
        bool           guessedAddress   = false;

        //  The file said what it is -- a type or a conversion in its name, or
        //  an AppleSingle container -- rather than the content rule deciding.
        bool           namedItself      = false;
        std::wstring   refusal;

        //  The row of the file format table whose import made the payload.
        FileFormat     importFormat     = FileFormat::None;
    };

    using WrittenFn = std::function<void (const std::wstring & imagePath)>;

    //  Asked once per binary file whose name records no address, with the
    //  address the content suggests. False skips the file.
    using AddressFn = std::function<bool (const std::wstring & hostName, Word suggested, Word & outAddress)>;

    //  What a copy out does with a file of the same name in the folder, as
    //  in File Explorer's question: write over it, copy nothing, or keep
    //  both with the copy numbered.
    enum class Collision { Replace, Skip, KeepBoth };

    //  Asked once per file that is in the folder already, with its path and
    //  its place among the count of such files. With none, both are kept.
    using CollisionFn = std::function<Collision (const std::wstring & hostPath, int index, int count)>;

    //  The open Apple drive's whole disk read into an image file, or written
    //  from one, over the link. Each is queued and reported when it is done.
    //  A read with sectors it could not read calls onUnreadable instead of
    //  reporting a failure, so the user can choose to read it again with
    //  those sectors written as zeros.
    using UnreadableFn = std::function<void (const LinkOperation & operation, const std::string & link, int drive)>;

    //  Whether a drive has the link's boot disk; `then` runs on the window's
    //  thread with the answer, or with the failure.
    using LinkDiskFn = std::function<void (bool linkDisk, HRESULT result)>;

    //  The same search over bytes read on demand, a chunk at a time, so a file
    //  of any size is searched without being held in memory. Chunks overlap by
    //  the pattern's length less one, so a match across two is not missed.
    using ReadFn = std::function<void (uint64_t offset, std::span<uint8_t> out)>;
};
