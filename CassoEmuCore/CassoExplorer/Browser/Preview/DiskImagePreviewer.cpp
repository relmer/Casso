#include "Pch.h"

#include "CassoExplorer/Browser/Preview/DiskImagePreviewer.h"
#include "CassoExplorer/Browser/Preview/PictureMonitorChoice.h"
#include "CassoExplorer/Browser/Preview/PreviewViewState.h"
#include "CassoExplorer/CassoExplorerBrowser.h"
#include "CassoExplorer/Model/BrowserModel.h"
#include "CassoExplorer/Model/DiskImageCatalog.h"
#include "CassoExplorer/Model/DiskOperations.h"
#include "CassoExplorer/Model/IImageRecords.h"
#include "CassoExplorer/Model/DiskMessageText.h"
#include "CassoExplorer/Model/PreviewViewChoices.h"
#include "Core/TextEncoding.h"
#include "Devices/Disk/Archives/ContainerDiskFileIo.h"
#include "Devices/Disk/DiskImageSession.h"
#include "Devices/Disk/IDiskFileIo.h"
#include "FileTypes/DiskSaveTable.h"
#include "FileTypes/WizardryMaze.h"
#include "Devices/Disk/Store/DiskSourceFormat.h"
#include "Machines/Apple2/Common/SectorDecodeCache.h"
#include "Machines/Apple2/Common/VolumeImage.h"
#include "Seams/Win32DiskFileIo.h"
#include "Machines/Apple2/Common/WozLoader.h"





////////////////////////////////////////////////////////////////////////////////
//
//  DiskImagePreviewer::DiskImagePreviewer
//
////////////////////////////////////////////////////////////////////////////////

DiskImagePreviewer::DiskImagePreviewer (const BrowserParts & parts, const PreviewParts & previewParts)
    : m_parts        (parts),
      m_previewParts (previewParts)
{
    m_decodes.SetLister  (Decode);
    m_listings.SetLister ([this] (const std::wstring & imagePath, std::vector<ImageContents> & outContents)
    {
        return ListImage (m_parts.catalog.GetRecords(), imagePath, outContents);
    });
}





////////////////////////////////////////////////////////////////////////////////
//
//  DiskImagePreviewer::ListImage
//
//  The image's catalog, read on the listing thread with a file reader and
//  catalog separate from the window's. The catalog is stored in the image's
//  record, so the next selection of a large image finds it. The reader opens
//  an image inside another, such as a partition, as the window's does.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT DiskImagePreviewer::ListImage (IImageRecords * records, const std::wstring & imagePath, std::vector<ImageContents> & outContents)
{
    Win32DiskFileIo      disk;
    ContainerDiskFileIo  io         { disk };
    DiskOperations       operations { io };
    DiskImageCatalog     catalog    { operations };
    ImageContents        contents;
    HRESULT              hr         = S_OK;



    catalog.SetRecords (records);

    //  A failed read arrives with its contents, for the preview's message.
    hr = catalog.Describe (imagePath, std::string(), contents);
    IGNORE_RETURN_VALUE (hr, S_OK);

    outContents.clear();
    outContents.push_back (std::move (contents));

    return S_OK;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DiskImagePreviewer::TryTakeListing
//
//  The image is listed on the listing thread when there is a window to post
//  to. True when its catalog arrived; outIsWaiting while it is being read,
//  and outIsLarge when the image is larger than a floppy's largest.
//
////////////////////////////////////////////////////////////////////////////////

bool DiskImagePreviewer::TryTakeListing (const std::wstring & imagePath, ImageContents & outContents, bool & outIsWaiting, bool & outIsLarge)
{
    static constexpr uint64_t  s_kLargeBytes = 4ull * 1024 * 1024;



    FileStamp                   stamp;
    std::vector<ImageContents>  items;
    HRESULT                     hr     = S_OK;
    HRESULT                     hrRead = S_OK;



    outIsWaiting = false;
    outIsLarge   = false;

    if (!m_listings.HasTarget())
    {
        return false;
    }

    if (!m_listings.TryTake (imagePath, imagePath, items, hrRead) || items.empty())
    {
        hr           = m_parts.operations.GetFileIo().Stat (TextEncoding::WideToNarrow (imagePath), stamp);
        outIsWaiting = true;
        outIsLarge   = SUCCEEDED (hr) && stamp.sizeBytes >= s_kLargeBytes;
        return false;
    }

    outContents = std::move (items.front());

    return true;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DiskImagePreviewer::Decode
//
//  The image read and decoded on the decoding thread, for the decode cache.
//  The listing that arrives has no items; only its arrival matters.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT DiskImagePreviewer::Decode (const std::wstring & imagePath, std::vector<Byte> & outUnused)
{
    HRESULT              hr      = S_OK;
    Win32DiskFileIo      disk;
    ContainerDiskFileIo  io      { disk };
    std::string          narrow  = TextEncoding::WideToNarrow (imagePath);
    std::vector<Byte>    bytes;
    std::vector<Byte>    sectors;
    SectorDecodeReport   report;



    outUnused.clear();

    hr = io.ReadAllBytes (narrow, bytes);
    CHR (hr);

    hr = VolumeImage::Load (bytes, narrow, sectors, report);
    CHR (hr);

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DiskImagePreviewer::IsDecodeReady
//
//  Whether the image can be previewed now without a slow decode: it is not a
//  WOZ or NIB image, its decode is cached, or its decode just finished.
//  Otherwise the decode is started on its thread.
//
////////////////////////////////////////////////////////////////////////////////

bool DiskImagePreviewer::IsDecodeReady (const std::wstring & imagePath)
{
    std::string        narrow = TextEncoding::WideToNarrow (imagePath);
    DiskFormat         format = DiskFormat::Dsk;
    HRESULT            hr     = DiskSourceFormat::GetSourceFormatByExtension (narrow, format);
    std::vector<Byte>  bytes;
    std::vector<Byte>  unused;
    bool               isSlow = SUCCEEDED (hr) && VolumeImage::IsBitStreamFormat (format);



    //  A decode that failed before the cache stored it is not started again.
    if (!isSlow || m_decoded.contains (imagePath))
    {
        return true;
    }

    hr = m_parts.operations.GetFileIo().ReadAllBytes (narrow, bytes);

    if (FAILED (hr) || SectorDecodeCache::Contains (bytes))
    {
        return true;
    }

    if (!m_decodes.TryTake (imagePath, imagePath, unused, hr))
    {
        return false;
    }

    m_decoded.insert (imagePath);

    return true;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DiskImagePreviewer::PreviewImageCatalog
//
//  The image's catalog, cached; its details when it has no file system.
//
////////////////////////////////////////////////////////////////////////////////

void DiskImagePreviewer::PreviewImageCatalog (const std::wstring & imagePath)
{
    ImageContents  contents;
    VolumeListing  listing;
    VolumeKind     kind     = VolumeKind::Unknown;
    DecodedFile    diskSave;
    bool           hasSave  = false;



    if (!m_parts.model.TryGetCachedCatalog (imagePath, listing, kind))
    {
        IImageRecords  * records   = m_parts.catalog.GetRecords();
        bool             hasRecord = records != nullptr && records->FindContents (imagePath, contents);
        bool             isListed  = false;
        bool             isWaiting = false;
        bool             isLarge   = false;

        if (!hasRecord)
        {
            isListed = TryTakeListing (imagePath, contents, isWaiting, isLarge);
        }

        //  A small image is listed in moments, so the previous preview is
        //  left in place until the listing arrives, rather than Working.
        if (isWaiting && !isLarge)
        {
            m_isListingPending = true;
            return;
        }

        if (isWaiting || (!hasRecord && !isListed && !IsDecodeReady (imagePath)))
        {
            m_previewParts.preview.kind    = PreviewContent::Kind::Error;
            m_previewParts.preview.message = CassoExplorerBrowser::s_kWorkingText;
            return;
        }

        if (!isListed)
        {
            HRESULT  hrDescribe = m_parts.catalog.Describe (imagePath, std::string(), contents);

            IGNORE_RETURN_VALUE (hrDescribe, S_OK);
        }

        listing = std::move (contents.listing);
        kind    = contents.kind;

        //  A disk with no file system may be a game's saved game, such as an
        //  Infocom save disk.
        hasSave = !contents.result.Succeeded() && TryDecodeDiskSave (imagePath, diskSave);

        if (hasSave && m_previewParts.viewState.IsSavedGameShown())
        {
            PreviewDecoder::FromDecoded (diskSave, m_previewParts.preview);
            m_previewParts.preview.ultimaImage    = imagePath;
            m_previewParts.preview.hasSavedGame   = true;
            m_previewParts.preview.savedGameShown = true;
            m_previewParts.preview.savedGameName  = diskSave.viewName;
            return;
        }

        if (!contents.result.Succeeded() && PreviewPartitions (imagePath, contents.layout, contents.partitions, contents.error))
        {
            return;
        }

        if (!contents.result.Succeeded() && PreviewDecoder::ParseDetails (contents.result.message, m_previewParts.preview.details))
        {
            m_previewParts.preview.kind         = PreviewContent::Kind::Details;
            m_previewParts.preview.hasSavedGame  = hasSave;
            m_previewParts.preview.savedGameName = diskSave.viewName;
            AddWozDetails (imagePath);
            return;
        }

        if (!contents.result.Succeeded())
        {
            m_previewParts.preview.kind    = PreviewContent::Kind::Error;
            m_previewParts.preview.message = contents.error;
            return;
        }

        m_parts.model.CacheCatalog (imagePath, listing, kind);
    }

    if (m_previewParts.viewState.IsSavedGameShown() && PreviewSavedGame (imagePath, listing, kind))
    {
        m_previewParts.preview.hasSavedGame   = true;
        m_previewParts.preview.savedGameShown = true;
        return;
    }

    //  A DOS 3.3 or ProDOS disk may also be a game's saved game, such as an
    //  Ultima IV or Ultima V save disk, whose map is in sectors outside its
    //  files.
    hasSave = (kind == VolumeKind::Dos33 || kind == VolumeKind::ProDos) && TryDecodeDiskSave (imagePath, diskSave);

    if (hasSave && m_previewParts.viewState.IsSavedGameShown())
    {
        PreviewDecoder::FromDecoded (diskSave, m_previewParts.preview);
        m_previewParts.preview.ultimaImage    = imagePath;
        m_previewParts.preview.hasSavedGame   = true;
        m_previewParts.preview.savedGameShown = true;
        m_previewParts.preview.savedGameName  = diskSave.viewName;
        return;
    }

    PreviewDecoder::RenderCatalog (listing, kind, m_previewParts.preview);
    AddWozDetails (imagePath);

    m_previewParts.preview.hasSavedGame  = hasSave || FindSavedGame (listing, kind) != nullptr;
    m_previewParts.preview.savedGameName = diskSave.viewName;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DiskImagePreviewer::TryDecodeDiskSave
//
//  The image decoded by DiskSaveTable::DecodeImage, with a companion disk
//  looked for in the same folder. False for an image that can't be read or
//  that no entry accepts.
//
////////////////////////////////////////////////////////////////////////////////

bool DiskImagePreviewer::TryDecodeDiskSave (const std::wstring & imagePath, DecodedFile & outFile)
{
    HRESULT                    hr       = S_OK;
    std::string                narrow   = TextEncoding::WideToNarrow (imagePath);
    std::vector<Byte>          bytes;
    IImageRecords            * records  = m_parts.catalog.GetRecords();
    IImageRecords::SavedGame   known    = (records != nullptr) ? records->FindSavedGame (imagePath) : IImageRecords::SavedGame::Unknown;
    bool                       isRead   = false;
    bool                       isFound  = false;
    bool                       isReady  = false;
    bool                       isBeside = false;



    //  A disk found before to have no saved game isn't decoded again, and
    //  one whose decode isn't ready is previewed as its catalog until it is.
    BAIL_OUT_IF (known == IImageRecords::SavedGame::None, S_OK);

    isReady = IsDecodeReady (imagePath);
    BAIL_OUT_IF (!isReady, S_OK);

    hr = m_parts.operations.GetFileIo().ReadAllBytes (narrow, bytes);
    CHR (hr);

    isRead = true;

    hr = DiskSaveTable::DecodeImage (bytes, narrow, [this, &narrow, &isBeside] (DiskSaveTable::IsFoundFn isCompanion, std::vector<Byte> & outSectors)
                                     {
                                         isBeside = true;
                                         return DiskSaveTable::FindBeside (m_parts.operations.GetFileIo(), narrow, isCompanion, outSectors);
                                     }, outFile);

    isFound = SUCCEEDED (hr);

Error:
    //  A disk whose save is on a companion disk may have one once the
    //  companion is copied beside it, so no saved game isn't stored for it.
    if (isRead && records != nullptr && (isFound || !isBeside))
    {
        records->StoreSavedGame (imagePath, isFound);
    }

    return isFound;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DiskImagePreviewer::FindSavedGame
//
//  A Wizardry scenario disk's SCENARIO.DATA, Wizardry IV's WERDNA.DATA or
//  Wizardry V's PLAYER.DATA, or null for any other disk.
//
////////////////////////////////////////////////////////////////////////////////

const FileEntry * DiskImagePreviewer::FindSavedGame (const VolumeListing & listing, VolumeKind kind)
{
    auto  scenario = std::find_if (listing.entries.begin(), listing.entries.end(),
                                   [] (const FileEntry & entry)
                                   {
                                       return !entry.isDirectory && (_stricmp (entry.name.c_str(), "SCENARIO.DATA") == 0 || _stricmp (entry.name.c_str(), "PLAYER.DATA") == 0
                                                                   || _stricmp (entry.name.c_str(), "WERDNA.DATA") == 0);
                                   });



    return (kind == VolumeKind::Pascal && scenario != listing.entries.end()) ? &*scenario : nullptr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DiskImagePreviewer::PreviewSavedGame
//
//  A Wizardry disk previews as the saved game in its SCENARIO.DATA,
//  PLAYER.DATA or WERDNA.DATA: the roster or the save slots, and the maps of the maze levels. False, with the
//  preview cleared, for any other disk or a file that doesn't decode.
//
//  The disk is decoded on another thread. Until it is, the listing is pending
//  and the preview is made again when it arrives. The maps are drawn after
//  the text, by PreviewMaps.
//
////////////////////////////////////////////////////////////////////////////////

bool DiskImagePreviewer::PreviewSavedGame (const std::wstring & imagePath, const VolumeListing & listing, VolumeKind kind)
{
    const FileEntry  * scenario = FindSavedGame (listing, kind);
    SavedGameDisks     disks;



    if (scenario == nullptr)
    {
        return false;
    }

    m_isListingPending = !IsDecodeReady (imagePath);

    if (m_isListingPending)
    {
        return true;
    }

    if (_stricmp (scenario->name.c_str(), "SCENARIO.DATA") != 0)
    {
        ReadDisk  (imagePath, disks);
        ReadSides (imagePath, disks);
    }

    RenderEntry (imagePath, scenario->name, *scenario, kind, disks, true);

    if (m_previewParts.preview.kind != PreviewContent::Kind::Document)
    {
        m_previewParts.preview = PreviewContent();
        return false;
    }

    m_previewParts.preview.viewChoices.clear();

    m_previewParts.preview.rosterImage        = imagePath;
    m_previewParts.preview.rosterFile         = scenario->name;
    m_previewParts.preview.rosterCatalogIndex = scenario->catalogIndex;
    m_previewParts.preview.rosterVolume       = listing.volumeName;
    m_previewParts.preview.rosterReadOnly     = listing.isReadOnly;

    return true;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DiskImagePreviewer::ReadDisk
//
//  The saved games of Wizardry IV and V have item numbers, and the text for
//  them is elsewhere on the disk.
//
////////////////////////////////////////////////////////////////////////////////

void DiskImagePreviewer::ReadDisk (const std::wstring & imagePath, SavedGameDisks & outDisks)
{
    IDiskFileIo         & fileIo = m_parts.operations.GetFileIo();
    std::string           narrow = TextEncoding::WideToNarrow (imagePath);
    std::vector<Byte>     bytes;
    SectorDecodeReport    report;
    HRESULT               hr     = S_OK;



    hr = fileIo.ReadAllBytes (narrow, bytes);

    if (SUCCEEDED (hr))
    {
        hr = VolumeImage::Load (bytes, narrow, outDisks.sectors, report);
    }

    //  Without the disk, the items aren't listed.
    IGNORE_RETURN_VALUE (hr, S_OK);
}





////////////////////////////////////////////////////////////////////////////////
//
//  DiskImagePreviewer::ReadSides
//
//  The mazes of Wizardry IV and V are on the other disks. Sides that aren't cached are
//  decoded by PreviewMaps on its thread, or here without a window to post to.
//
////////////////////////////////////////////////////////////////////////////////

void DiskImagePreviewer::ReadSides (const std::wstring & imagePath, SavedGameDisks & outDisks)
{
    IDiskFileIo  & fileIo = m_parts.operations.GetFileIo();
    std::string    narrow = TextEncoding::WideToNarrow (imagePath);



    outDisks.hasSides        = true;
    outDisks.areSidesPending = m_maps.HasTarget() && !WizardryMaze::AreSidesCached (fileIo, narrow);

    if (!outDisks.areSidesPending)
    {
        WizardryMaze::FindSides (fileIo, narrow, outDisks.sides);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  DiskImagePreviewer::PreviewPartitions
//
//  An image of partitions previews as its partition map and a line for
//  each partition: its label, and its volume and size. A Sider drive's
//  lines are labeled with each partition's operating system, and for an
//  unformatted Sider drive the preview is `error`, the text stored with the
//  image's listing. False for an image with no partitions.
//
////////////////////////////////////////////////////////////////////////////////

bool DiskImagePreviewer::PreviewPartitions (const std::wstring & imagePath, PartitionLayoutKind layout, const std::vector<PartitionEntry> & entries, const std::wstring & error)
{
    bool  isSider = layout == PartitionLayoutKind::Sider;



    if (isSider && entries.empty())
    {
        m_previewParts.preview.kind    = PreviewContent::Kind::Error;
        m_previewParts.preview.message = error;
        return true;
    }

    if (layout == PartitionLayoutKind::None || entries.empty())
    {
        return false;
    }

    m_previewParts.preview.details.clear();
    m_previewParts.preview.details.emplace_back (L"Partition map", TextEncoding::NarrowToWide (PartitionLayout::GetLayoutName (layout)));

    for (const PartitionEntry & entry : entries)
    {
        m_previewParts.preview.details.emplace_back ((isSider && !entry.partition.type.empty()) ? TextEncoding::NarrowToWide (entry.partition.type) : DiskImageCatalog::GetPartitionLabel (imagePath, entry, false),
                                        TextEncoding::NarrowToWide (PartitionAccess::GetVolumeLabel (entry) + ", " + PartitionAccess::FormatSize (entry.byteCount)));
    }

    m_previewParts.preview.kind = PreviewContent::Kind::Details;

    return true;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DiskImagePreviewer::AddWozDetails
//
//  A WOZ image's path, for Edit metadata, and for a catalog, the image's WOZ
//  info and metadata as an image with no file system has them in its
//  details, to list above the catalog. Any other image, or a file that can't
//  be read, has neither.
//
////////////////////////////////////////////////////////////////////////////////

void DiskImagePreviewer::AddWozDetails (const std::wstring & imagePath)
{
    HRESULT                 hr     = S_OK;
    bool                    isWoz  = _wcsicmp (fs::path (imagePath).extension().wstring().c_str(), L".woz") == 0;
    std::vector<Byte>       bytes;
    WozLoader::Description  woz;
    bool                    parsed = false;
    DetailIterator          analysis;



    CBR (isWoz);

    hr = m_parts.operations.GetFileIo().ReadAllBytes (TextEncoding::WideToNarrow (imagePath), bytes);
    CHR (hr);

    WozLoader::Describe (bytes, woz);
    CBR (woz.isWoz);

    m_previewParts.preview.wozPath = imagePath;

    //  The analysis after the WOZ sections is about an image with no catalog,
    //  so a catalog has only the WOZ sections.
    if (m_previewParts.preview.kind == PreviewContent::Kind::Catalog)
    {
        parsed   = PreviewDecoder::ParseDetails (DiskImageSession::DescribeWozChunks (bytes) + DiskImageSession::DescribeContainerHeader (bytes), m_previewParts.preview.details);
        analysis = std::find_if (m_previewParts.preview.details.begin(), m_previewParts.preview.details.end(), [] (const std::pair<std::wstring, std::wstring> & d) { return d.first == kAnalysisHeading && d.second.empty(); });

        m_previewParts.preview.details.erase (analysis, m_previewParts.preview.details.end());
        IGNORE_RETURN_VALUE (parsed, false);
    }

Error:
    return;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DiskImagePreviewer::IsUltimaFile
//
//  Of a file that has an Ultima's characters or its party. The 1981 Ultima's
//  save isn't in the catalog, which has a file with the character's name.
//
////////////////////////////////////////////////////////////////////////////////

bool DiskImagePreviewer::IsUltimaFile (const FileEntry & entry, VolumeKind kind)
{
    static constexpr std::pair<VolumeKind, const char *>  kFiles[] = { { VolumeKind::ProDos, "U1.VARS"   }, { VolumeKind::Dos33,  "ROST"      }, { VolumeKind::Dos33, "PRTY" },
                                                                       { VolumeKind::ProDos, "ROSTER"    }, { VolumeKind::ProDos, "PRTY.DATA" } };



    return (kind == VolumeKind::Dos33 && entry.name.starts_with ("NAME="))
           || std::ranges::any_of (kFiles, [&entry, kind] (const std::pair<VolumeKind, const char *> & file) { return file.first == kind && file.second == entry.name; });
}





////////////////////////////////////////////////////////////////////////////////
//
//  DiskImagePreviewer::PreviewUltimaFile
//
//  The disk's saved game, with the views of the file to choose from. False for
//  a file on a disk with no Ultima saved game.
//
////////////////////////////////////////////////////////////////////////////////

bool DiskImagePreviewer::PreviewUltimaFile (const std::wstring & imagePath, const std::string & entryPath, const FileEntry & entry, VolumeKind kind)
{
    HRESULT                        hr       = S_OK;
    const std::vector<ViewChoice>  choices  = { ViewChoice::Text, ViewChoice::Hex, ViewChoice::Disassembly };
    ViewChoice                     view     = m_previewParts.viewState.GetViewAs();
    bool                           isChosen = std::ranges::find (choices, view) != choices.end();
    bool                           isFound  = false;
    DecodedFile                    save;



    isFound = TryDecodeDiskSave (imagePath, save) && save.ultimaCharacters > 0;
    BAIL_OUT_IF (!isFound, S_OK);

    if (isChosen)
    {
        RenderEntry (imagePath, entryPath, entry, kind, SavedGameDisks(), false);
    }
    else
    {
        PreviewDecoder::FromDecoded (save, m_previewParts.preview);
        m_previewParts.preview.ultimaImage = imagePath;
    }

    m_previewParts.preview.viewChoices = choices;
    m_previewParts.preview.viewAs      = isChosen ? view : ViewChoice::Default;
    m_previewParts.preview.defaultView = L"Saved game";

Error:
    return isFound;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DiskImagePreviewer::PreviewEntry
//
////////////////////////////////////////////////////////////////////////////////

void DiskImagePreviewer::PreviewEntry (const std::wstring & imagePath, const std::string & entryPath, const FileEntry & entry, VolumeKind kind)
{
    SavedGameDisks  disks;
    bool            isRoster = _stricmp (entry.name.c_str(), "WERDNA.DATA") == 0 || _stricmp (entry.name.c_str(), "PLAYER.DATA") == 0;



    if (IsUltimaFile (entry, kind) && PreviewUltimaFile (imagePath, entryPath, entry, kind))
    {
        return;
    }

    //  The item names are in another file of the disk, and the maze is on the
    //  other sides.
    if (kind == VolumeKind::Pascal && isRoster)
    {
        ReadDisk  (imagePath, disks);
        ReadSides (imagePath, disks);
    }

    RenderEntry (imagePath, entryPath, entry, kind, disks, false);
}





////////////////////////////////////////////////////////////////////////////////
//
//  DiskImagePreviewer::RenderEntry
//
//  One file in an image, read and rendered: its contents, the details of a
//  file that cannot be read, or why not. With a window to post to, a saved
//  game's maps are only their sizes here, and PreviewMaps draws them.
//
//  A disk previewed as its saved game is in the default view, with no others
//  to choose: hex or text of the file isn't a saved game.
//
////////////////////////////////////////////////////////////////////////////////

void DiskImagePreviewer::RenderEntry (const std::wstring & imagePath, const std::string & entryPath, const FileEntry & entry, VolumeKind kind, const SavedGameDisks & disks, bool isDisk)
{
    DiskOperations::Result  result;
    FilePayload             payload;
    HRESULT                 hr          = S_OK;
    PreviewDecoder::HexForm hexForm     = PreviewDecoder::HexForm::Auto;
    ViewChoice              view        = ViewChoice::Default;
    std::wstring            fileKey     = isDisk ? imagePath : imagePath + L"|" + TextEncoding::NarrowToWide (entryPath);
    DecodeOptions           options     = m_previewParts.viewState.GetDecodeOptions (imagePath, entryPath);



    result = m_parts.operations.Read (TextEncoding::WideToNarrow (imagePath), entryPath, payload, entry.catalogIndex);

    if (!result.Succeeded() && PreviewDecoder::ParseDetails (result.message, m_previewParts.preview.details))
    {
        m_previewParts.preview.kind = PreviewContent::Kind::Details;
        return;
    }

    if (!result.Succeeded())
    {
        m_previewParts.preview.kind    = PreviewContent::Kind::Error;
        m_previewParts.preview.message = DiskMessageText::FormatImageError (imagePath, result.message);
        return;
    }

    hexForm = m_previewParts.viewState.GetHexForm (fileKey);
    view    = m_previewParts.viewState.GetViewAs();

    if (isDisk)
    {
        hexForm = PreviewDecoder::HexForm::Auto;
        view    = ViewChoice::Default;
    }

    options.diskSectors     = disks.sectors;
    options.otherDisks      = disks.sides;
    options.drawMaps        = !m_maps.HasTarget();
    options.areSidesPending = disks.areSidesPending;
    hr                      = PreviewViewChoices::Render (view, entry, kind, payload, hexForm, m_previewParts.bus, m_previewParts.preview, m_previewParts.monitor.GetPreviewMonitor(), m_previewParts.monitor.GetCustomArgb(), options);

    //  A double hi-res picture's monitor follows its form, which is known once
    //  it is decoded.
    if (SUCCEEDED (hr))
    {
        hr = m_previewParts.monitor.RedrawForForm();
    }

    if (SUCCEEDED (hr) && m_previewParts.preview.kind == PreviewContent::Kind::Document)
    {
        m_maps.Start (PreviewMaps::Source { imagePath, entry, kind, std::move (payload), disks.sectors, disks.hasSides, disks.areSidesPending }, m_previewParts.preview);
    }

    if (FAILED (hr) && m_previewParts.preview.message.empty())
    {
        m_previewParts.preview.kind    = PreviewContent::Kind::Error;
        m_previewParts.preview.message = L"This file could not be previewed.";
    }
}
