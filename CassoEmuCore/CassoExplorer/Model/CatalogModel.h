#pragma once

#include "Pch.h"

#include "CassoExplorer/Model/CollectionCells.h"
#include "Config/IFileSystem.h"
#include "Devices/Disk/ImageClassifier.h"
#include "Machines/Apple2/Common/VolumeTypes.h"


enum class VolumeKind;





////////////////////////////////////////////////////////////////////////////////
//
//  CatalogRow
//
//  One row of the file list, whichever side it came from. Text columns are
//  already formatted so the widget shows them as they are; the numeric
//  originals ride along for sorting.
//
////////////////////////////////////////////////////////////////////////////////

struct CatalogRow
{
    std::wstring  name;
    std::wstring  typeText;
    std::wstring  addressText;
    uint64_t      sizeBytes    = 0;

    //  A file on a ProDOS volume: each fork's length, both together, and the
    //  access flags as DNBIWR, a dash for each one clear. hasForks is false
    //  for a file on a volume with no forks or access flags.
    uint64_t      dataForkBytes     = 0;
    uint64_t      resourceForkBytes = 0;
    bool          hasResourceFork   = false;
    bool          hasForks          = false;
    std::wstring  accessText;

    int64_t       modifiedUnix = 0;
    bool          hasModified  = false;

    //  A catalog records its date as the wall-clock time where it was written,
    //  converted with no zone; a host file's is a real instant. The first is
    //  shown as recorded, the second in local time.
    bool  modifiedIsWallClock = false;

    //  What the Home folder records of an item; homeGroup is 0 anywhere else.
    int           homeGroup     = 0;
    uint32_t      homeOrder     = 0;
    bool          homePinned    = false;
    bool          isShared      = false;
    int64_t       accessedUnix  = 0;
    int64_t       activityUnix  = 0;
    std::wstring  folderDisplay;
    std::wstring  sharedBy;
    std::wstring  activity;
    int64_t       sharedUnix    = 0;
    bool          locked        = false;
    bool          isDirectory   = false;
    bool          isDiskImage   = false;
    bool          isPartition   = false;   // a partition of an image, which opens as the list of its volumes
    bool          hasVolume     = false;   // a partition whose volume Casso reads, which opens as the volume's catalog

    //  A host item's attributes: a hidden one's icon is drawn faded, and a
    //  compressed or encrypted one's name in color, as Explorer draws them.
    bool  isHidden            = false;
    bool  isCompressed        = false;
    bool  isEncrypted         = false;

    //  A known folder whose drive is not attached: drawn dimmed, and opens
    //  nothing.
    bool  isMissing           = false;

    //  A file the shell opens as a folder, such as a zip: it opens and lists
    //  as one.
    bool  isArchive           = false;

    //  A drive in This PC, whose tile shows how full it is: sizeBytes holds
    //  its capacity and freeBytes what is left.
    bool      isDrive         = false;
    uint64_t  freeBytes       = 0;

    //  A root's row: the folder or drive it opens, whose icon it shows.
    std::wstring  hostPath;

    //  The name in a folder's desktop.ini, which Explorer lists it by, as
    //  iCloud Drive for the folder iCloudDrive; empty for every other row,
    //  which is listed by its own name.
    std::wstring  label;

    //  A shell folder's item: 1 and up, its place in the folder's own Name
    //  order, which Explorer's Name column follows; 0 for any other row.
    int  shellOrder = 0;

    //  A Recycle Bin row: the shell's id for the item, the folder it was
    //  deleted from, and when.
    std::wstring  recycledId;
    std::wstring  originalFolder;

    //  A search result's folder, and for a file inside a disk image, the
    //  image it is in.
    std::wstring  folderPath;
    std::wstring  folderShown;
    int           searchRank        = 0;   // the index's relevance
    bool          isGroupCopy       = false;   // listed again under another of its groups
    bool          homeInList        = false;   // Home's item in its grouped list, not in a section
    std::wstring  imagePath;
    size_t        imageCatalogIndex = 0;

    //  A disk image inside a ZIP the shell lists, or inside any container in
    //  Disk list's results, as a ContainerPath's text, which it opens by;
    //  empty for every other row.
    std::wstring  containerPath;
    std::string   imageDirectory;
    int64_t       deletedUnix       = 0;
    bool          hasDeleted        = false;

    //  A Disk list or Find duplicates row's columns.
    CollectionCells  collection;

    //  Why a host disk image can't be opened, once the image is read in the
    //  background; empty while it is unread and when it opens.
    std::wstring  imageProblem;

    //  A host file's form factor and formatted size, when it is an image,
    //  and when Casso last loaded it (0 for never). A stock disk's row is
    //  one of the stock system disks, offered before it is downloaded.
    ImageClass    imageClass;
    int64_t       lastUsedUnix    = 0;
    bool          isStockDisk     = false;
    bool          stockDownloaded = false;
    std::wstring  stockNote;

    //  In a picker opened from the emulator: the drive of the running machine
    //  the image is inserted in, such as "slot 6 drive 1", or empty.
    std::wstring  inDrive;

    //  A shell folder's row: the shell's own name for the item, which opens it
    //  whether or not it is a file; hostPath holds its path when it has one.
    std::wstring  shellId;

    //  A desktop entry such as OneDrive, whose icon is the entry's own rather
    //  than its folder's: the shell's name for the entry.
    std::wstring  iconId;

    //  Where the row came from in the listing it was built from, so a sort
    //  can be undone by the consumer and a selection can find its entry.
    size_t        sourceIndex  = 0;

    //  An item CassoLink's root lists that is not on the disk until it is
    //  opened or dragged: its boot disk, or its help, with hostPath where it
    //  is written; or the row that adds a machine, which is no file at all.
    enum class CassoLinkItem { None, AddMachine };

    CassoLinkItem  cassoLinkItem = CassoLinkItem::None;

    //  A linked machine that is not connected, whose apple is drawn in grays.
    bool           offline       = false;

    bool  operator== (const CatalogRow &) const = default;
};





////////////////////////////////////////////////////////////////////////////////
//
//  CatalogModel
//
//  FileEntry and host directory entries to rows, and the rows to an order.
//
//  A ROW IS TEXT PLUS THE NUMBER IT CAME FROM. The list widget paints text and
//  the sort compares numbers, and building both once here keeps the widget
//  from parsing "$2000" back into an address to order the column.
//
//  Folders sort ahead of files in every order, as the host's own browser
//  does, so a column sort never scatters directories among the files.
//
////////////////////////////////////////////////////////////////////////////////

class CatalogModel
{
public:
    //  In File Explorer's order: Name, Date modified, Type, Size, then the
    //  two only a disk catalog has.
    //  The last two are the Recycle Bin's, shown only there.
    //  The columns from FileSystem to Sha256 are Disk list's and Find duplicates'.
    //  FormFactor, FormattedSize and LastUsed are a host image's.
    enum class Column { Name, Modified, Type, Size, Address, Locked, OriginalLocation, DateDeleted, Folder, DataFork, ResourceFork, TotalSize, Access,
                        FileSystem, VolumeName, FileCount, FreeSpace, Crc32, Sha256, FormFactor, FormattedSize, LastUsed };

    static CatalogRow  FromFileEntry (const FileEntry & entry, VolumeKind kind, size_t sourceIndex);
    //  Whether a row goes before another in Sort's order.
    static bool        IsRowBefore   (const CatalogRow & a, const CatalogRow & b, Column column, bool descending);

    static CatalogRow  FromHostEntry (const FileSystemEntry & entry, bool isDiskImage, size_t sourceIndex);

    //  Whether Windows hides an extension whatever the user's setting: its
    //  file type has NeverShowExt, as a shortcut's does. Read once a type.
    static bool        IsExtensionNeverShown (const std::wstring & extension);

    //  The Type column's text for a disk image by its extension, as
    //  ProDOS-order disk image, or empty for a name that is not one.
    static std::wstring  GetDiskImageTypeName (const std::wstring & name);
    static std::wstring  GetFolderColumnText  (const std::wstring & path);

    static void  FromListing (const VolumeListing & listing, VolumeKind kind, std::vector<CatalogRow> & outRows);

    static void  Sort (std::vector<CatalogRow> & rows, Column column, bool descending);

    //  The count of fixed columns; a column after them is a shell property's.
    static constexpr size_t  kColumnCount = (size_t) Column::LastUsed + 1;

    //  A column's id, which the preferences and the session store. Through
    //  Folder, a column's id is its position, and a shell property's is its
    //  position less the added columns, the ids both had before the columns
    //  from DataFork on existed. Those have ids from kFirstAddedColumnId,
    //  above every property's id, since the properties are capped at
    //  kMaxPropertyColumns, so adding a column doesn't change an id, and an
    //  id doesn't indicate a position.
    static constexpr size_t  kOriginalColumnCount = (size_t) Column::Folder + 1;
    static constexpr int     kFirstAddedColumnId  = 100;
    static constexpr size_t  kMaxPropertyColumns  = (size_t) kFirstAddedColumnId - kOriginalColumnCount;

    static int   GetColumnId  (size_t column);
    static bool  TryGetColumn (int id, size_t & outColumn);

    //  The columns the header's menu offers that are hidden until chosen.
    static bool  IsHiddenUntilChosen (size_t column);

    //  Disk list's and Find duplicates' columns, visible only in their results.
    static bool  IsCollectionColumn  (size_t column);

    //  The columns in their order when none was dragged: each added column
    //  beside the ones it is like.
    static const std::vector<Column> &  GetDefaultOrder ();

    static std::wstring  FormatAccess (Byte access);

    //  A search's results by the index's relevance, which is no column.
    static constexpr Column  kRelevance   = (Column) 1000;

    //  A row's value of a shell property, as its column sorts by it: by number
    //  when both have one, else by text. A row without one sorts first.
    struct PropertyKey
    {
        bool          has     = false;
        bool          numeric = false;
        double        number  = 0.0;
        std::wstring  text;
        bool          isDate  = false;

        //  The group the property system puts the value in, as "250 GB - 500 GB",
        //  and a value of several parts, each a group of its own.
        std::wstring               groupLabel;
        int                        groupRank = 0;
        std::vector<std::wstring>  parts;
    };

    //  Sorts by a property, with a key for each row in the rows' order.
    //  Folders first, and the name breaking ties, as Sort.
    static void  SortByProperty (std::vector<CatalogRow> & rows, const std::vector<PropertyKey> & keys, bool descending);

    //  The DOS 3.3 letter, the ProDOS mnemonic or the Pascal kind for a type byte.
    static std::wstring  GetTypeText (Byte type, VolumeKind kind);

    //  An entry's type as the list has it, which on CP/M is its name's suffix.
    static std::wstring  GetEntryTypeText (const FileEntry & entry, VolumeKind kind);

    //  What a listing could not read, as a sentence for the preview and status
    //  bar, and empty for a clean read.
    static std::wstring  DescribeDamage (const VolumeListing & listing);

    static std::wstring  GetPascalKindText (Byte kind);

    static std::wstring  FormatAddress       (Word address);
    static bool          TryGetProDosAddress (const FileEntry & entry, Word & outAddress);

    //  A name as displayed in the list. DOS 3.3 names can contain control
    //  characters (a heading entry uses backspaces to overwrite CATALOG's type
    //  and size columns), and each is displayed in caret form: ^H for a
    //  backspace, ^? for DEL. The ranges of those pairs are returned so the
    //  list draws them muted, which distinguishes them from a typed caret and
    //  letter.
    static std::wstring  GetDisplayName (const std::wstring & name, std::vector<std::pair<int, int>> & outControlRanges);

    //  The bytes in one allocation unit: a sector on DOS 3.3, a block elsewhere.
    static uint64_t  GetUnitBytes (VolumeKind kind);
    static uint64_t  GetUnitBytes (const VolumeListing & listing, VolumeKind kind);
    static uint64_t  GetUnitBytes (const FileEntry & entry, VolumeKind kind);

private:
    static bool  IsBefore         (const CatalogRow & a, const CatalogRow & b, Column column, bool tiesReversed = false);
    static bool  IsPropertyBefore (const CatalogRow & a, const PropertyKey & keyA, const CatalogRow & b, const PropertyKey & keyB);
};
