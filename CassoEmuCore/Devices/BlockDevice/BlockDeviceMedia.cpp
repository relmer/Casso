#include "Pch.h"

#include "Core/PathResolver.h"
#include "Core/StateReader.h"
#include "Core/StateWriter.h"
#include "Devices/BlockDevice/BlockDeviceMedia.h"
#include "Devices/BlockDevice/BlockWriteLog.h"
#include "Devices/BlockDevice/FileBlockSource.h"
#include "Devices/BlockDevice/MemoryBlockSource.h"
#include "Devices/Disk/Archives/WrappedImageFileIo.h"
#include "Devices/Disk/DiskImage.h"
#include "Devices/Floppy35/Gcr35Track.h"
#include "Machines/Apple2/Common/WozLoader.h"
#include "Devices/Disk/Containers/TwoImgContainer.h"
#include "Devices/Disk/IBlockStore.h"
#include "Devices/Disk/IDiskFileIo.h"
#include "Devices/Disk/Inspector/Blocks/BlockImageFile.h"
#include "Devices/Disk/PackedImage.h"





////////////////////////////////////////////////////////////////////////////////
//
//  BlockDeviceMedia
//
////////////////////////////////////////////////////////////////////////////////

BlockDeviceMedia::BlockDeviceMedia() = default;





////////////////////////////////////////////////////////////////////////////////
//
//  ~BlockDeviceMedia
//
////////////////////////////////////////////////////////////////////////////////

BlockDeviceMedia::~BlockDeviceMedia()
{
    HRESULT  hr = Detach();



    IGNORE_RETURN_VALUE (hr, S_OK);

    ReleaseRetained();
}





////////////////////////////////////////////////////////////////////////////////
//
//  IsNibbleImage
//
////////////////////////////////////////////////////////////////////////////////

bool BlockDeviceMedia::IsNibbleImage (const std::string & path)
{
    std::string  ext = std::filesystem::path (path).extension().string();



    std::transform (ext.begin(), ext.end(), ext.begin(), [] (char c) { return (char) std::tolower ((unsigned char) c); });

    return ext == ".nib" || ext == ".nb2" || ext == ".app";
}





////////////////////////////////////////////////////////////////////////////////
//
//  IsPathOf
//
//  Whether `path` is the media's path, or a path it had before SaveToFile.
//
////////////////////////////////////////////////////////////////////////////////

bool BlockDeviceMedia::IsPathOf (const std::string & path, const std::string & current, const std::vector<std::string> & former)
{
    return path == current || std::find (former.begin(), former.end(), path) != former.end();
}





////////////////////////////////////////////////////////////////////////////////
//
//  IsFloppyBlockCount
//
////////////////////////////////////////////////////////////////////////////////

bool BlockDeviceMedia::IsFloppyBlockCount (uint32_t blockCount)
{
    constexpr uint32_t  kBlocks140K = 280;
    constexpr uint32_t  kBlocks400K = 800;
    constexpr uint32_t  kBlocks800K = 1600;



    return blockCount == kBlocks140K || blockCount == kBlocks400K || blockCount == kBlocks800K;
}





////////////////////////////////////////////////////////////////////////////////
//
//  Attach
//
//  Opens the image and checks it before claiming the path: a DOS-order 2IMG
//  file, an image larger than the drive, an empty image, a DiskCopy 4.2
//  image whose data checksum does not match, and a path attached to another
//  drive all fail, and nothing is written to the file. So do a nibble image,
//  which is a 5.25-inch disk's raw track data and not blocks, and a raw image
//  that isn't a whole number of blocks, which is damaged: read as blocks, its
//  last partial block was dropped.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT BlockDeviceMedia::Attach (
    IDiskFileIo             & fileIo,
    const std::string       & path,
    uint32_t                  maxBlocks,
    const WriteProtectInfo  & hostProtect,
    std::wstring            & outError)
{
    constexpr size_t                 kSignatureBytes = 4;
    HRESULT                          hr              = S_OK;
    HRESULT                          probe           = S_OK;
    std::unique_ptr<BlockImageFile>  file;
    WrappedImageFileIo             * wrapped         = nullptr;
    std::string                      key             = GetClaimKey (fileIo, path);
    uint32_t                         blockCount      = 0;
    uint64_t                         series          = 0;
    bool                             isClaimed       = false;
    bool                             isSumValid      = true;
    bool                             isWoz           = false;
    bool                             isNibble        = IsNibbleImage (path);
    FileStamp                        stamp;
    std::vector<Byte>                head       (kSignatureBytes, 0);
    std::vector<Byte>                bytes;
    std::vector<Byte>                wozBlocks;



    hr = Detach();
    CHR (hr);

    probe = fileIo.ReadAt (path, 0, head);
    isWoz = SUCCEEDED (probe) && head[0] == 'W' && head[1] == 'O' && head[2] == 'Z';

    if (isWoz)
    {
        hr = fileIo.ReadAllBytes (path, bytes);
        CHR (hr);

        hr = DecodeWoz (bytes, wozBlocks, outError);
        CHR (hr);

        blockCount = (uint32_t) (wozBlocks.size() / kBlockBytes);
        CBREx (blockCount <= maxBlocks, HRESULT_FROM_WIN32 (ERROR_DISK_TOO_FRAGMENTED));

        isClaimed = ReservePath (key, true);
        CBREx (isClaimed, HRESULT_FROM_WIN32 (ERROR_SHARING_VIOLATION));

        m_protect           = hostProtect;
        m_protect.imageFlag = true;
        m_source            = std::make_unique<MemoryBlockSource> (std::make_shared<const std::vector<Byte>> (std::move (wozBlocks)));
        m_path              = path;
        m_pathKey           = key;
        m_fileSeries        = MakeFirstVersion();
        m_blockCount        = blockCount;
        m_history           = MakeHistory();

        BAIL_OUT_IF (true, S_OK);
    }

    CBRF (!isNibble, outError = L"The image is a nibble image of a 5.25-inch disk, not a block image.");

    hr = BlockImageFile::Open (fileIo, path, file, outError);
    CHR (hr);

    //  An image in a container, such as a CHD file, is the size of the image
    //  inside it, not of the container.
    wrapped = file->GetWrapped();

    if (file->GetKind() == BlockContainerKind::Raw)
    {
        hr = (wrapped != nullptr) ? wrapped->Stat (wrapped->GetInnerName(), stamp) : fileIo.Stat (path, stamp);
        CHR (hr);

        CBRF (stamp.sizeBytes % kBlockBytes == 0,
              outError = std::format (L"The image is {} bytes, which isn't a whole number of 512-byte blocks, so it's damaged.", stamp.sizeBytes));
    }

    blockCount = file->GetBlockCount();

    CBREx (blockCount > 0,          HRESULT_FROM_WIN32 (ERROR_BAD_FORMAT));
    CBREx (blockCount <= maxBlocks, HRESULT_FROM_WIN32 (ERROR_DISK_TOO_FRAGMENTED));

    hr = file->IsDataChecksumValid (isSumValid);
    CHR (hr);

    CBREx (isSumValid, HRESULT_FROM_WIN32 (ERROR_CRC));

    series    = GetFileSeries (key, ImageIdentity { file->GetStamp(), true });
    isClaimed = ReservePath (key, true);
    CBREx (isClaimed, HRESULT_FROM_WIN32 (ERROR_SHARING_VIOLATION));

    m_protect           = hostProtect;
    m_protect.imageFlag = TwoImgContainer::IsLocked (file->GetHeader());
    m_protect.flagKind  = (file->GetKind() == BlockContainerKind::TwoImg) ? WriteProtectFlagKind::TwoImg : WriteProtectFlagKind::None;
    m_source            = std::make_unique<FileBlockSource> (std::move (file));
    m_path              = path;
    m_pathKey           = key;
    m_fileSeries        = series;
    m_blockCount        = blockCount;
    m_history           = MakeHistory();

    ReadWhole();

Error:
    if (hr == HRESULT_FROM_WIN32 (ERROR_DISK_TOO_FRAGMENTED))
    {
        outError = std::format (L"The image has {} blocks, and this drive takes at most {}.", blockCount, maxBlocks);
    }
    else if (hr == HRESULT_FROM_WIN32 (ERROR_BAD_FORMAT) && outError.empty())
    {
        outError = L"The image has no blocks.";
    }
    else if (hr == HRESULT_FROM_WIN32 (ERROR_CRC))
    {
        outError = L"The image's Disk Copy checksum doesn't match its data, so the image is damaged.";
    }
    else if (hr == HRESULT_FROM_WIN32 (ERROR_SHARING_VIOLATION))
    {
        outError = L"The image is attached to another drive.";
    }

    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DecodeWoz
//
//  A WOZ image of a 3.5-inch disk whose every block decodes. The error text
//  lists the first blocks that don't.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT BlockDeviceMedia::DecodeWoz (const std::vector<Byte> & bytes, std::vector<Byte> & outBlocks, std::wstring & outError)
{
    constexpr size_t        kListed  = 8;
    HRESULT                 hr       = S_OK;
    WozLoader::Description  about;
    DiskImage               image;
    std::vector<uint32_t>   missing;
    std::wstring            list;
    bool                    isLoaded = false;



    WozLoader::Describe (bytes, about);

    if (!about.isWoz || about.diskType != WozLoader::kDiskType35)
    {
        outError = (about.isWoz && about.diskType == WozLoader::kDiskType525) ? L"Cannot mount a 5.25-inch image in a 3.5-inch drive."
                                                                               : L"The WOZ image isn't a 3.5-inch disk.";
        CBREx (false, HRESULT_FROM_WIN32 (ERROR_BAD_FORMAT));
    }

    image.LoadFromBytes (DiskFormat::Woz, bytes, "");
    isLoaded = image.IsLoaded();

    if (!isLoaded)
    {
        outError = L"The WOZ image's tracks don't load.";
        CBREx (false, HRESULT_FROM_WIN32 (ERROR_BAD_FORMAT));
    }

    Gcr35Track::DecodeWoz (image, (about.info.sides == 1) ? 1 : 2, outBlocks, missing);

    if (!missing.empty())
    {
        for (size_t i = 0; i < missing.size() && i < kListed; i++)
        {
            list += (i == 0) ? std::format (L"{}", missing[i]) : std::format (L", {}", missing[i]);
        }

        outError = std::format (L"The WOZ image has {} blocks that don't decode: {}{}.", missing.size(), list, missing.size() > kListed ? L" and more" : L"");
        CBREx (false, HRESULT_FROM_WIN32 (ERROR_FILE_CORRUPT));
    }

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  Detach
//
////////////////////////////////////////////////////////////////////////////////

HRESULT BlockDeviceMedia::Detach()
{
    HRESULT  hr       = S_OK;
    bool     attached = IsAttached();



    if (attached)
    {
        hr = Flush();
        Release();
    }

    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  Release
//
////////////////////////////////////////////////////////////////////////////////

void BlockDeviceMedia::Release()
{
    bool  released = ChangeClaim (m_pathKey, false);



    IGNORE_RETURN_VALUE (released, false);

    m_source.reset();
    m_path.clear();
    m_pathKey.clear();
    m_fileSeries = 0;
    m_blockCount = 0;
    m_protect    = {};
    m_written.clear();
    m_changes++;
    m_formerPaths.clear();
    m_packed.reset();

    m_hasFlushFailed = false;
    m_isInMemoryCopy = false;
    m_isUnsaved      = false;
    m_hasNewWrites   = false;
    m_isEarlier      = false;
    m_history        = {};
    m_fileIdentity   = {};
}





////////////////////////////////////////////////////////////////////////////////
//
//  Retain
//
////////////////////////////////////////////////////////////////////////////////

HRESULT BlockDeviceMedia::Retain()
{
    HRESULT  hr = S_OK;



    BAIL_OUT_IF (!IsAttached(), S_OK);

    hr = Flush();
    CHR (hr);

    MoveToRetained();

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  MoveToRetained
//
////////////////////////////////////////////////////////////////////////////////

void BlockDeviceMedia::MoveToRetained()
{
    RetainedMedia  kept;



    kept.source      = std::move (m_source);
    kept.written     = std::move (m_written);
    kept.path        = std::move (m_path);
    kept.formerPaths = std::move (m_formerPaths);
    kept.pathKey     = std::move (m_pathKey);
    kept.fileSeries  = m_fileSeries;
    kept.blockCount  = m_blockCount;
    kept.protect     = m_protect;
    kept.isInMemory  = m_isInMemoryCopy;
    kept.history     = std::move (m_history);

    kept.fileIdentity = m_fileIdentity;
    kept.packed       = std::move (m_packed);
    kept.isUnsaved    = m_isUnsaved;
    kept.hasNewWrites = m_hasNewWrites;
    kept.hasLater     = m_hasLaterWrites;
    kept.isEarlier    = m_isEarlier;
    kept.reason       = m_reason;

    m_retained.push_back (std::move (kept));

    m_path.clear();
    m_formerPaths.clear();
    m_pathKey.clear();
    m_fileSeries     = 0;
    m_blockCount     = 0;
    m_protect        = {};
    m_hasFlushFailed = false;
    m_isInMemoryCopy = false;
    m_isUnsaved      = false;
    m_hasNewWrites   = false;
    m_isEarlier      = false;
    m_history        = {};
    m_fileIdentity   = {};
    m_packed.reset();
    m_written.clear();
    m_changes++;
}





////////////////////////////////////////////////////////////////////////////////
//
//  CommitRetain
//
//  The attach that replaced the media Retain moved has succeeded. The
//  media's blocks go to memory, as a retired floppy's do, so a state from
//  before the attach loads after the file is deleted too.
//
//  Media that was only in memory was replaced by the user's choice. If the
//  machine goes on from before the attach, ReturnToFile runs for it, and a
//  failure is reported again. Media from KeepInMemory stays in memory then.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT BlockDeviceMedia::CommitRetain()
{
    HRESULT                                   hr          = S_OK;
    bool                                      hasRetained = !m_retained.empty();
    ImageIdentity                             identity;
    std::shared_ptr<const std::vector<Byte>>  blocks;



    CBRAEx (hasRetained, E_UNEXPECTED);

    DropStalePacked (m_retained.back());

    hr = m_retained.back().source->GetAttachedBlocks (blocks);
    CHR (hr);

    identity = m_retained.back().source->GetFileIdentity();

    if (identity.recorded)
    {
        SetCopiesFileIdentity (m_retained.back().path, identity);
        m_retained.back().fileIdentity = identity;
    }

    m_retained.back().source     = std::make_unique<MemoryBlockSource> (std::move (blocks));
    m_retained.back().isInMemory = true;
    m_retained.back().isUnsaved  = m_retained.back().isUnsaved && m_retained.back().reason == ImageMoveReason::TemporaryMachine;
    m_retained.back().written.clear();

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  SeatRetained
//
//  An empty path is an empty drive, from before an attach. The media in the
//  drive is then retained, which only history does.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT BlockDeviceMedia::SeatRetained (const std::string & path)
{
    HRESULT  hr      = S_OK;
    auto     found   = std::find_if (m_retained.begin(), m_retained.end(), [&path] (const RetainedMedia & entry) { return IsPathOf (path, entry.path, entry.formerPaths); });
    bool     isFound = found != m_retained.end();
    bool     isKept  = !m_history.keyframes.empty() || (m_history.log != nullptr && m_history.writer == nullptr);   // a replay copy's log has no writer



    BAIL_OUT_IF (IsPathOf (path, m_path, m_formerPaths), S_OK);

    if (path.empty() && isKept)
    {
        MoveToRetained();
        m_retained.back().written.clear();
        BAIL_OUT_IF (true, S_OK);
    }

    CBREx (isFound, HRESULT_FROM_WIN32 (ERROR_INVALID_DATA));

    SeatRetainedAt ((size_t) (found - m_retained.begin()));

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  SeatRetainedAt
//
//  Nothing is flushed: a state is being loaded, and the outgoing media goes
//  to m_retained with its pending writes.
//
////////////////////////////////////////////////////////////////////////////////

void BlockDeviceMedia::SeatRetainedAt (size_t index)
{
    RetainedMedia  seat     = std::move (m_retained[index]);
    RetainedMedia  outgoing;



    m_retained.erase (m_retained.begin() + (ptrdiff_t) index);

    if (IsAttached())
    {
        outgoing.source      = std::move (m_source);
        outgoing.path        = std::move (m_path);
        outgoing.formerPaths = std::move (m_formerPaths);
        outgoing.pathKey     = std::move (m_pathKey);
        outgoing.fileSeries  = m_fileSeries;
        outgoing.blockCount  = m_blockCount;
        outgoing.protect     = m_protect;
        outgoing.isInMemory  = m_isInMemoryCopy;
        outgoing.history     = std::move (m_history);

        outgoing.fileIdentity = m_fileIdentity;
        outgoing.packed       = std::move (m_packed);
        outgoing.isUnsaved    = m_isUnsaved;
        outgoing.hasNewWrites = m_hasNewWrites;
        outgoing.hasLater     = m_hasLaterWrites;
        outgoing.isEarlier    = m_isEarlier;
        outgoing.reason       = m_reason;

        m_retained.push_back (std::move (outgoing));
    }

    m_source         = std::move (seat.source);
    m_path           = std::move (seat.path);
    m_formerPaths    = std::move (seat.formerPaths);
    m_pathKey        = std::move (seat.pathKey);
    m_fileSeries     = seat.fileSeries;
    m_blockCount     = seat.blockCount;
    m_protect        = seat.protect;
    m_isInMemoryCopy = seat.isInMemory;
    m_isUnsaved      = seat.isUnsaved;
    m_hasNewWrites   = seat.hasNewWrites;
    m_hasLaterWrites = seat.hasLater;
    m_isEarlier      = seat.isEarlier;
    m_reason         = seat.reason;
    m_history        = std::move (seat.history);
    m_fileIdentity   = seat.fileIdentity;
    m_packed         = std::move (seat.packed);
    m_written.clear();
    m_changes++;
}





////////////////////////////////////////////////////////////////////////////////
//
//  UndoRetain
//
//  The media a failed attach left in the drive is detached first, so its
//  file is released.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT BlockDeviceMedia::UndoRetain()
{
    HRESULT                      hr          = S_OK;
    bool                         hasRetained = !m_retained.empty();
    IBlockSource::WrittenBlocks  written;



    CBRAEx (hasRetained, E_UNEXPECTED);

    hr = Detach();
    CHR (hr);

    written = std::move (m_retained.back().written);

    SeatRetainedAt (m_retained.size() - 1);

    m_written = std::move (written);

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  PruneRetained
//
//  The machine is live, so the media in the drive is newest.
//
////////////////////////////////////////////////////////////////////////////////

void BlockDeviceMedia::PruneRetained (std::span<const uint64_t> ids)
{
    ReleaseUnused (ids);

    m_isEarlier = false;

    PruneHistory (m_history, ids);
}





////////////////////////////////////////////////////////////////////////////////
//
//  ReleaseUnused
//
//  Media on its file has any pending blocks written before its file is
//  released, unless a keyframe loaded them or other media is on the file: its
//  file has newer ones.
//
////////////////////////////////////////////////////////////////////////////////

void BlockDeviceMedia::ReleaseUnused (std::span<const uint64_t> ids)
{
    HRESULT  hr       = S_OK;
    bool     released = false;



    for (auto kept = m_retained.begin(); kept != m_retained.end();)
    {
        PruneHistory (kept->history, ids);

        if (!kept->history.keyframes.empty())
        {
            ++kept;
        }
        else
        {
            hr = (kept->isEarlier || kept->pathKey.empty()) ? S_OK : kept->source->Flush();
            IGNORE_RETURN_VALUE (hr, S_OK);

            released = ChangeClaim (kept->pathKey, false);
            IGNORE_RETURN_VALUE (released, false);

            kept = m_retained.erase (kept);
        }
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  ReleaseRetainedFiles
//
//  Media whose blocks can't be read into memory is left on its file. Each
//  copy of the file's media in memory gets the file's identity as it is
//  left, so a file this media wrote isn't taken for one another program
//  changed when a copy returns to it.
//
////////////////////////////////////////////////////////////////////////////////

void BlockDeviceMedia::ReleaseRetainedFiles()
{
    HRESULT                                   hr       = S_OK;
    bool                                      released = false;
    ImageIdentity                             identity;
    std::shared_ptr<const std::vector<Byte>>  blocks;



    for (RetainedMedia & kept : m_retained)
    {
        if (kept.isInMemory)
        {
            continue;
        }

        hr = kept.isEarlier ? S_OK : kept.source->Flush();
        IGNORE_RETURN_VALUE (hr, S_OK);

        DropStalePacked (kept);

        hr = kept.source->GetAttachedBlocks (blocks);

        if (SUCCEEDED (hr))
        {
            identity = kept.source->GetFileIdentity();

            if (identity.recorded)
            {
                SetCopiesFileIdentity (kept.path, identity);
                kept.fileIdentity = identity;
            }

            kept.source     = std::make_unique<MemoryBlockSource> (std::move (blocks));
            kept.isInMemory = true;

            released = ChangeClaim (kept.pathKey, false);
            IGNORE_RETURN_VALUE (released, false);

            kept.pathKey.clear();
        }
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  SetCopiesFileIdentity
//
//  Not a copy whose identity ClearCopiesFileIdentity cleared, and not one that
//  was saved to another file since: neither has this file's contents.
//
////////////////////////////////////////////////////////////////////////////////

void BlockDeviceMedia::SetCopiesFileIdentity (const std::string & path, const ImageIdentity & identity)
{
    if (m_isInMemoryCopy && m_fileIdentity.recorded && m_path == path)
    {
        m_fileIdentity = identity;
    }

    for (RetainedMedia & kept : m_retained)
    {
        if (kept.fileIdentity.recorded && kept.path == path)
        {
            kept.fileIdentity = identity;
        }
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  ClearCopiesFileIdentity
//
////////////////////////////////////////////////////////////////////////////////

void BlockDeviceMedia::ClearCopiesFileIdentity (const std::string & path)
{
    for (RetainedMedia & kept : m_retained)
    {
        if (kept.path == path)
        {
            kept.fileIdentity = {};
        }
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  ClearCopiesOfChangedFile
//
//  Without this, a copy whose file another program changed before the attach
//  gets the file's new identity when the media in the drive is taken out, and
//  would be written over that program's change.
//
////////////////////////////////////////////////////////////////////////////////

void BlockDeviceMedia::ClearCopiesOfChangedFile()
{
    ImageIdentity  identity = GetFileIdentity();



    for (RetainedMedia & kept : m_retained)
    {
        if (kept.path == m_path && !kept.fileIdentity.Matches (identity))
        {
            kept.fileIdentity = {};
        }
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  NoteKeyframe
//
//  The keyframe just taken has the version now. The log begins at the first
//  one: no write was added to it before that.
//
////////////////////////////////////////////////////////////////////////////////

void BlockDeviceMedia::NoteKeyframe (uint64_t id)
{
    if (m_history.writer == nullptr)
    {
        return;
    }

    if (m_history.keyframes.empty())
    {
        m_history.writer->Reset (m_written, m_history.version);
    }

    m_history.keyframes[id] = m_history.version;
}





////////////////////////////////////////////////////////////////////////////////
//
//  PruneHistory
//
//  Drops the keyframes not in `ids`, and the writes that neither those left
//  nor the media now needs.
//
////////////////////////////////////////////////////////////////////////////////

void BlockDeviceMedia::PruneHistory (WriteHistory & history, std::span<const uint64_t> ids)
{
    std::vector<uint64_t>  versions;



    std::erase_if (history.keyframes, [ids] (const auto & keyframe) { return !std::binary_search (ids.begin(), ids.end(), keyframe.first); });

    if (history.writer == nullptr)
    {
        return;
    }

    versions.reserve (history.keyframes.size() + 1);
    versions.push_back (history.version);

    for (const auto & [id, version] : history.keyframes)
    {
        versions.push_back (version);
    }

    history.writer->DropUnused (versions);
}





////////////////////////////////////////////////////////////////////////////////
//
//  ForkHistory
//
////////////////////////////////////////////////////////////////////////////////

void BlockDeviceMedia::ForkHistory()
{
    uint64_t  version = 0;



    if (m_history.writer == nullptr || m_history.keyframes.empty())
    {
        return;
    }

    version = MakeFirstVersion();

    m_history.writer->Fork (m_history.version, version);
    m_history.version = version;
}





////////////////////////////////////////////////////////////////////////////////
//
//  StopHistory
//
//  Retained media has no blocks to put in its log: no keyframe is left that
//  would load it.
//
////////////////////////////////////////////////////////////////////////////////

void BlockDeviceMedia::StopHistory()
{
    RestartHistory (m_history, m_written);

    for (RetainedMedia & kept : m_retained)
    {
        RestartHistory (kept.history, {});
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  SaveHistory
//
////////////////////////////////////////////////////////////////////////////////

HRESULT BlockDeviceMedia::SaveHistory (std::span<const uint64_t> ids, SavedImageHistory::HardDisk & outSaved)
{
    HRESULT  hr     = S_OK;
    bool     isUsed = false;



    outSaved = {};

    if (IsAttached())
    {
        outSaved.paths = m_formerPaths;
        outSaved.paths.push_back (m_path);

        hr = ExportHistory (m_history, *m_source, m_written, ids, outSaved.writes);
        CHR (hr);
    }
    else
    {
        outSaved.writes.keyframeVersions.assign (ids.size(), 0);
    }

    for (RetainedMedia & kept : m_retained)
    {
        isUsed = std::any_of (ids.begin(), ids.end(), [&kept] (uint64_t id) { return kept.history.keyframes.contains (id); });

        if (isUsed)
        {
            hr = SaveRetained (kept, ids, outSaved.retained.emplace_back());
            CHR (hr);
        }
    }

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  SaveRetained
//
//  The blocks as attached are packed once, by this or by an earlier save.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT BlockDeviceMedia::SaveRetained (RetainedMedia & kept, std::span<const uint64_t> ids, SavedImageHistory::RetainedDisk & outSaved)
{
    HRESULT                                   hr       = S_OK;
    ImageIdentity                             identity = kept.source->GetFileIdentity();
    std::shared_ptr<const std::vector<Byte>>  blocks;



    DropStalePacked (kept);

    if (kept.packed == nullptr)
    {
        hr = kept.source->GetAttachedBlocks (blocks);
        CHR (hr);

        hr = PackedImage::Pack (*blocks, kept.packed);
        CHR (hr);
    }

    outSaved.paths = kept.formerPaths;
    outSaved.paths.push_back (kept.path);

    outSaved.protect  = kept.protect;
    outSaved.identity = identity.recorded ? identity : kept.fileIdentity;
    outSaved.image    = kept.packed;

    hr = ExportHistory (kept.history, *kept.source, kept.written, ids, outSaved.writes);
    CHR (hr);

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DropStalePacked
//
////////////////////////////////////////////////////////////////////////////////

void BlockDeviceMedia::DropStalePacked (RetainedMedia & kept)
{
    if (kept.packed != nullptr && kept.source->HasChangedOnHost())
    {
        kept.packed.reset();
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  ExportHistory
//
//  With no keyframe of this media, the log was not added to, so the one saved
//  begins at the blocks as they are now.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT BlockDeviceMedia::ExportHistory (
    const WriteHistory                 & history,
    IBlockSource                       & source,
    const IBlockSource::WrittenBlocks  & written,
    std::span<const uint64_t>            ids,
    SavedImageHistory::WriteLog        & outSaved)
{
    HRESULT                hr      = S_OK;
    StateWriter            writer;
    BlockWriteLog          current;
    const BlockWriteLog  * log     = history.log.get();



    outSaved         = {};
    outSaved.version = history.version;

    for (uint64_t id : ids)
    {
        auto  found = history.keyframes.find (id);

        outSaved.keyframeVersions.push_back ((found != history.keyframes.end()) ? found->second : 0);
    }

    BAIL_OUT_IF (log == nullptr, S_OK);

    if (history.keyframes.empty())
    {
        current.Reset (written, history.version);
        log = &current;
    }

    hr = log->Export ([&source] (uint32_t block, std::span<Byte> outBytes) { return source.ReadAttachedBlock (block, outBytes); }, writer);
    CHR (hr);

    outSaved.log = writer.TakeBytes();

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  RestoreHistory
//
//  The saved log replaces the media's, which a load began again, and the saved
//  retained media replaces what the drive has. Each is read before anything is
//  replaced, and nothing changes on a failure.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT BlockDeviceMedia::RestoreHistory (uint64_t firstId, const SavedImageHistory::HardDisk & saved, const SavedImageHistory::PathTest & isKeptInMemory)
{
    HRESULT                     hr       = S_OK;
    bool                        hasMedia = saved.writes.version != 0;
    bool                        isSame   = hasMedia == (m_history.writer != nullptr) && hasMedia == !saved.paths.empty();
    BlockWriteLog               imported;
    std::vector<RetainedMedia>  retained;



    CBREx (isSame, HRESULT_FROM_WIN32 (ERROR_INVALID_DATA));

    if (hasMedia)
    {
        hr = ImportLog (m_history, m_blockCount, saved.writes, imported);
        CHR (hr);
    }

    for (const SavedImageHistory::RetainedDisk & disk : saved.retained)
    {
        hr = RestoreRetained (firstId, disk, retained.emplace_back());
        CHR (hr);

        //  As KeepInMemory sets the media in the drive.
        if (isKeptInMemory (retained.back().path))
        {
            retained.back().isUnsaved = true;
            retained.back().reason    = ImageMoveReason::TemporaryMachine;
        }
    }

    ReleaseUnused ({});

    m_retained = std::move (retained);

    if (hasMedia)
    {
        UseLog (m_history, std::move (imported), firstId, saved.writes);

        m_formerPaths = SavedImageHistory::GetFormerPaths (saved.paths, m_path);
    }

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  RestoreRetained
//
//  The media is a copy in memory whose path isn't reserved, as media that
//  left its file is. With no identity set, its file isn't written.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT BlockDeviceMedia::RestoreRetained (uint64_t firstId, const SavedImageHistory::RetainedDisk & saved, RetainedMedia & outKept)
{
    HRESULT            hr      = S_OK;
    bool               hasDisk = saved.image != nullptr && !saved.paths.empty();
    bool               isWhole = false;
    std::vector<Byte>  blocks;
    BlockWriteLog      imported;



    CBREx (hasDisk, HRESULT_FROM_WIN32 (ERROR_INVALID_DATA));

    hr = saved.image->Unpack (blocks);
    CHR (hr);

    isWhole = !blocks.empty() && blocks.size() % kBlockBytes == 0;
    CBREx (isWhole, HRESULT_FROM_WIN32 (ERROR_INVALID_DATA));

    outKept.blockCount   = (uint32_t) (blocks.size() / kBlockBytes);
    outKept.source       = std::make_unique<MemoryBlockSource> (std::make_shared<const std::vector<Byte>> (std::move (blocks)));
    outKept.path         = saved.paths.back();
    outKept.formerPaths  = SavedImageHistory::GetFormerPaths (saved.paths, outKept.path);
    outKept.protect      = saved.protect;
    outKept.isInMemory   = true;
    outKept.fileIdentity = saved.identity;
    outKept.packed       = saved.image;
    outKept.history      = MakeHistory();

    hr = ImportLog (outKept.history, outKept.blockCount, saved.writes, imported);
    CHR (hr);

    UseLog (outKept.history, std::move (imported), firstId, saved.writes);

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  ImportLog
//
//  Every version saved with the log must be in it.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT BlockDeviceMedia::ImportLog (const WriteHistory & history, uint32_t blockCount, const SavedImageHistory::WriteLog & saved, BlockWriteLog & outLog)
{
    HRESULT      hr         = S_OK;
    bool         isWholeLog = false;
    bool         hasEach    = false;
    StateReader  reader (saved.log);



    //  From a copy, so the log's revision goes on from the one before.
    outLog = *history.writer;

    hr = outLog.Import (reader, blockCount);
    CHR (hr);

    isWholeLog = reader.IsAtEnd();
    CBREx (isWholeLog, HRESULT_FROM_WIN32 (ERROR_INVALID_DATA));

    hasEach = outLog.HasVersion (saved.version) && std::all_of (saved.keyframeVersions.begin(), saved.keyframeVersions.end(), [&outLog] (uint64_t each) { return each == 0 || outLog.HasVersion (each); });
    CBREx (hasEach, HRESULT_FROM_WIN32 (ERROR_INVALID_DATA));

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  UseLog
//
////////////////////////////////////////////////////////////////////////////////

void BlockDeviceMedia::UseLog (WriteHistory & history, BlockWriteLog && log, uint64_t firstId, const SavedImageHistory::WriteLog & saved)
{
    uint64_t  range = 0;
    uint64_t  last  = 0;



    *history.writer = std::move (log);
    history.version = saved.version;
    history.keyframes.clear();

    for (size_t i = 0; i < saved.keyframeVersions.size(); i++)
    {
        if (saved.keyframeVersions[i] != 0)
        {
            history.keyframes[firstId + i] = saved.keyframeVersions[i];
        }
    }

    //  Later logs' versions are past the saved ones.
    last  = history.writer->GetLastVersion() >> kWriteBits;
    range = GetVersionRanges().load();

    while (range < last && !GetVersionRanges().compare_exchange_weak (range, last))
    {
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  GetHistoryBytes
//
////////////////////////////////////////////////////////////////////////////////

size_t BlockDeviceMedia::GetHistoryBytes() const
{
    size_t  entries = (m_history.writer != nullptr) ? m_history.writer->GetEntryCount() : 0;



    for (const RetainedMedia & kept : m_retained)
    {
        entries += (kept.history.writer != nullptr) ? kept.history.writer->GetEntryCount() : 0;
    }

    return entries * kBlockBytes;
}





////////////////////////////////////////////////////////////////////////////////
//
//  GetVersionRanges
//
//  The last range of versions given to a log, in any machine in the process.
//
////////////////////////////////////////////////////////////////////////////////

std::atomic<uint64_t> & BlockDeviceMedia::GetVersionRanges()
{
    static std::atomic<uint64_t>  s_ranges = 0;



    return s_ranges;
}





////////////////////////////////////////////////////////////////////////////////
//
//  MakeFirstVersion
//
//  Each log's versions, and those after each fork or restart, are in a range
//  no other log in the process has, so a keyframe of other media, or from
//  before a restart, never has a version the log has.
//
////////////////////////////////////////////////////////////////////////////////

uint64_t BlockDeviceMedia::MakeFirstVersion()
{
    return ++GetVersionRanges() << kWriteBits;
}





////////////////////////////////////////////////////////////////////////////////
//
//  MakeHistory
//
//  An empty log, for media just attached.
//
////////////////////////////////////////////////////////////////////////////////

BlockDeviceMedia::WriteHistory BlockDeviceMedia::MakeHistory()
{
    WriteHistory  history;



    history.writer = std::make_shared<BlockWriteLog>();
    history.log    = history.writer;

    RestartHistory (history, {});

    return history;
}





////////////////////////////////////////////////////////////////////////////////
//
//  CopyLog
//
//  With no write between two replays, both have one copy, so the second
//  machine's disks aren't mounted again.
//
////////////////////////////////////////////////////////////////////////////////

std::shared_ptr<const BlockWriteLog> BlockDeviceMedia::CopyLog (WriteHistory & history)
{
    std::shared_ptr<const BlockWriteLog>  copy = history.copy.lock();



    if (history.log != nullptr && (copy == nullptr || copy->GetRevision() != history.log->GetRevision()))
    {
        copy         = std::make_shared<const BlockWriteLog> (*history.log);
        history.copy = copy;
    }

    return copy;
}





////////////////////////////////////////////////////////////////////////////////
//
//  RestartHistory
//
//  The log is `written`, at a version no keyframe has. A replay copy's log
//  doesn't change.
//
////////////////////////////////////////////////////////////////////////////////

void BlockDeviceMedia::RestartHistory (WriteHistory & history, const IBlockSource::WrittenBlocks & written)
{
    if (history.writer == nullptr)
    {
        return;
    }

    history.version = MakeFirstVersion();
    history.keyframes.clear();
    history.writer->Reset (written, history.version);
}





////////////////////////////////////////////////////////////////////////////////
//
//  FindLog
//
////////////////////////////////////////////////////////////////////////////////

const BlockWriteLog * BlockDeviceMedia::FindLog (const std::string & path, uint64_t version, size_t & outIndex) const
{
    const BlockWriteLog  * log = nullptr;



    outIndex = kInDrive;

    if (IsPathOf (path, m_path, m_formerPaths))
    {
        log = m_history.log.get();
    }

    for (size_t i = 0; i < m_retained.size() && (log == nullptr || !log->HasVersion (version)); i++)
    {
        const RetainedMedia  & kept      = m_retained[i];
        const BlockWriteLog  * candidate = IsPathOf (path, kept.path, kept.formerPaths) ? kept.history.log.get() : nullptr;

        if (candidate != nullptr && (log == nullptr || candidate->HasVersion (version)))
        {
            log      = candidate;
            outIndex = i;
        }
    }

    return log;
}





////////////////////////////////////////////////////////////////////////////////
//
//  BlockDeviceMedia::ReservePath
//
////////////////////////////////////////////////////////////////////////////////

bool BlockDeviceMedia::ReservePath (const std::string & key, bool isInMemoryOnly)
{
    bool  isReserved = ChangeClaim (key, true);



    for (RetainedMedia & kept : m_retained)
    {
        if (!isReserved && !key.empty() && kept.pathKey == key && (kept.isInMemory || !isInMemoryOnly))
        {
            kept.pathKey.clear();
            isReserved = true;
        }
    }

    return isReserved;
}





////////////////////////////////////////////////////////////////////////////////
//
//  BlockDeviceMedia::GetFileSeries
//
////////////////////////////////////////////////////////////////////////////////

uint64_t BlockDeviceMedia::GetFileSeries (const std::string & key, const ImageIdentity & identity) const
{
    for (const RetainedMedia & kept : m_retained)
    {
        if (!key.empty() && kept.pathKey == key && kept.fileSeries != 0 && kept.fileIdentity.Matches (identity))
        {
            return kept.fileSeries;
        }
    }

    return MakeFirstVersion();
}





////////////////////////////////////////////////////////////////////////////////
//
//  BlockDeviceMedia::IsFileCurrent
//
//  As the media left it, or as media attached from it later did.
//
////////////////////////////////////////////////////////////////////////////////

bool BlockDeviceMedia::IsFileCurrent (const ImageIdentity & identity) const
{
    bool  isCurrent = m_fileIdentity.Matches (identity);



    for (const RetainedMedia & kept : m_retained)
    {
        bool  isSameFile = m_fileSeries != 0 && kept.fileSeries == m_fileSeries;

        isCurrent = isCurrent || (isSameFile && (kept.fileIdentity.Matches (identity) || kept.source->GetFileIdentity().Matches (identity)));
    }

    return isCurrent;
}





////////////////////////////////////////////////////////////////////////////////
//
//  ReturnToFile
//
//  A block the dropped history wrote to the file gets its content back, so
//  the file matches the media.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT BlockDeviceMedia::ReturnToFile (IDiskFileIo & fileIo)
{
    HRESULT                          hr        = S_OK;
    bool                             isCurrent = false;
    std::unique_ptr<BlockImageFile>  file;
    std::wstring                     error;



    BAIL_OUT_IF (!m_isInMemoryCopy, S_OK);

    hr = BlockImageFile::Open (fileIo, m_path, file, error);
    CHR (hr);

    isCurrent = IsFileCurrent (ImageIdentity { file->GetStamp(), true });

    hr = PutOnFile (fileIo, std::move (file), isCurrent ? FileContents::Write : FileContents::Compare);
    CHR (hr);

Error:
    if (FAILED (hr))
    {
        m_isUnsaved    = true;
        m_hasNewWrites = true;
        m_reason       = GetReasonInMemory (hr);
    }

    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  BlockDeviceMedia::ReturnCopyToFile
//
////////////////////////////////////////////////////////////////////////////////

HRESULT BlockDeviceMedia::ReturnCopyToFile (IDiskFileIo & fileIo)
{
    HRESULT                          hr    = S_OK;
    std::unique_ptr<BlockImageFile>  file;
    std::wstring                     error;



    hr = BlockImageFile::Open (fileIo, m_path, file, error);
    CHR (hr);

    hr = PutOnFile (fileIo, std::move (file), FileContents::Write);
    CHR (hr);

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  BlockDeviceMedia::CompareWithFile
//
////////////////////////////////////////////////////////////////////////////////

HRESULT BlockDeviceMedia::CompareWithFile (IDiskFileIo & fileIo, bool & outIsSame)
{
    HRESULT                          hr      = S_OK;
    std::unique_ptr<BlockImageFile>  file;
    std::vector<Byte>                onFile  (kBlockBytes, 0);
    std::vector<Byte>                current (kBlockBytes, 0);
    std::wstring                     error;



    outIsSame = false;

    hr = BlockImageFile::Open (fileIo, m_path, file, error);
    CHR (hr);

    outIsSame = file->GetBlockCount() == m_blockCount;

    for (uint32_t block = 0; outIsSame && block < m_blockCount; block++)
    {
        hr = file->GetStore().ReadBlocks (block, 1, onFile);
        CHR (hr);

        hr = ReadBlock (block, current);
        CHR (hr);

        outIsSame = onFile == current;
    }

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  SaveToFile
//
//  The file gets the blocks as they were when the media was attached, and
//  MoveToFile writes each block written since, as ReturnToFile does. The
//  earlier path is released, and `path` is reserved for the media.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT BlockDeviceMedia::SaveToFile (IDiskFileIo & fileIo, const std::string & path, std::wstring & outError)
{
    HRESULT                                   hr         = S_OK;
    bool                                      isAttached = IsAttached();
    bool                                      isSize     = false;
    bool                                      isClaimed  = false;
    bool                                      released   = false;
    std::string                               key        = GetClaimKey (fileIo, path);
    std::unique_ptr<BlockImageFile>           file;
    std::shared_ptr<const std::vector<Byte>>  attached;



    CBREx (isAttached, HRESULT_FROM_WIN32 (ERROR_INVALID_STATE));

    isClaimed = ChangeClaim (key, true);
    CBREx (isClaimed, HRESULT_FROM_WIN32 (ERROR_SHARING_VIOLATION));

    hr = m_source->GetAttachedBlocks (attached);
    CHR (hr);

    hr = fileIo.WriteAllBytes (path, *attached);
    CHR (hr);

    hr = BlockImageFile::Open (fileIo, path, file, outError);
    CHR (hr);

    isSize = file->GetBlockCount() == m_blockCount;
    CBREx (isSize, HRESULT_FROM_WIN32 (ERROR_INVALID_DATA));

    hr = MoveToFile (std::move (file));
    CHR (hr);

    released = ChangeClaim (m_pathKey, false);
    IGNORE_RETURN_VALUE (released, false);

    m_formerPaths.push_back (std::move (m_path));
    m_path       = path;
    m_pathKey    = key;
    m_fileSeries = MakeFirstVersion();

Error:
    if (FAILED (hr) && isClaimed)
    {
        released = ChangeClaim (key, false);
        IGNORE_RETURN_VALUE (released, false);
    }

    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  MoveToFile
//
//  Each block written since the media was attached is written through the
//  file's source, which saves each block's content from before its first
//  write, for a state loaded from before it.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT BlockDeviceMedia::MoveToFile (std::unique_ptr<BlockImageFile> file)
{
    HRESULT                        hr     = S_OK;
    std::unique_ptr<IBlockSource>  source = std::make_unique<FileBlockSource> (std::move (file));



    for (const auto & [block, bytes] : m_written)
    {
        hr = source->WriteBlock (block, *bytes);
        CHR (hr);
    }

    hr = source->Flush();
    CHR (hr);

    m_source         = std::move (source);
    m_isInMemoryCopy = false;
    m_isUnsaved      = false;
    m_hasNewWrites   = false;

    ReadWhole();

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  ReleaseRetained
//
////////////////////////////////////////////////////////////////////////////////

void BlockDeviceMedia::ReleaseRetained()
{
    bool  released = false;



    for (const RetainedMedia & kept : m_retained)
    {
        released = ChangeClaim (kept.pathKey, false);
        IGNORE_RETURN_VALUE (released, false);
    }

    m_retained.clear();
}





////////////////////////////////////////////////////////////////////////////////
//
//  ReadBlock
//
//  A written block from the overlay, any other from the source.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT BlockDeviceMedia::ReadBlock (uint32_t block, std::span<Byte> outBytes)
{
    HRESULT  hr       = S_OK;
    size_t   length   = outBytes.size();
    bool     attached = IsAttached();
    auto     written  = m_written.end();



    CBRAEx (length == kBlockBytes, E_INVALIDARG);
    CBREx  (attached,              HRESULT_FROM_WIN32 (ERROR_NOT_READY));
    CBREx  (block < m_blockCount,  HRESULT_FROM_WIN32 (ERROR_SECTOR_NOT_FOUND));

    written = m_written.find (block);

    if (written != m_written.end())
    {
        std::copy_n (written->second->begin(), kBlockBytes, outBytes.begin());
        BAIL_OUT_IF (true, S_OK);
    }

    hr = m_source->ReadBlock (block, outBytes);
    CHR (hr);

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  WriteBlock
//
//  Each write makes the next version, with or without history, so a replay
//  copy counts the versions the first machine did.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT BlockDeviceMedia::WriteBlock (uint32_t block, std::span<const Byte> bytes)
{
    HRESULT  hr          = S_OK;
    bool     isProtected = m_protect.Any();
    bool     attached    = IsAttached();
    size_t   length      = bytes.size();



    CBRAEx (length == kBlockBytes, E_INVALIDARG);
    CBREx  (attached,                    HRESULT_FROM_WIN32 (ERROR_NOT_READY));
    CBREx  (block < m_blockCount,        HRESULT_FROM_WIN32 (ERROR_SECTOR_NOT_FOUND));
    CBREx  (!isProtected,                HRESULT_FROM_WIN32 (ERROR_WRITE_PROTECT));

    hr = m_source->WriteBlock (block, bytes);
    CHR (hr);

    m_written[block] = std::make_shared<const std::vector<Byte>> (bytes.begin(), bytes.end());
    m_hasNewWrites   = m_isUnsaved;
    m_hasLaterWrites = IsOlderThanFile();
    m_changes++;
    m_history.version++;

    if (m_history.writer != nullptr && !m_history.keyframes.empty())
    {
        m_history.writer->Append (m_history.version, block, m_written[block]);
    }

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  Flush
//
//  A flush that fails partway drops the writes from the source, so they are
//  written to it again for the next flush.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT BlockDeviceMedia::Flush()
{
    HRESULT  hr      = S_OK;
    HRESULT  hrAgain = S_OK;



    BAIL_OUT_IF (IsFlushHeld() || m_source == nullptr, S_OK);

    hr               = m_source->Flush();
    m_hasFlushFailed = FAILED (hr) && hr != HRESULT_FROM_WIN32 (ERROR_FILE_INVALID);

    if (m_hasFlushFailed)
    {
        hrAgain = m_source->RestoreWritten (m_written);
        IGNORE_RETURN_VALUE (hrAgain, S_OK);
    }

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  ReadWhole
//
//  A file that can't be read whole is attached anyway, and each read of a bad
//  block fails.
//
////////////////////////////////////////////////////////////////////////////////

void BlockDeviceMedia::ReadWhole()
{
    HRESULT  hr = m_source->ReadAll();



    IGNORE_RETURN_VALUE (hr, S_OK);
}





////////////////////////////////////////////////////////////////////////////////
//
//  HasChangedOnHost
//
////////////////////////////////////////////////////////////////////////////////

bool BlockDeviceMedia::HasChangedOnHost()
{
    return m_source != nullptr && m_source->HasChangedOnHost();
}





////////////////////////////////////////////////////////////////////////////////
//
//  HasPendingWrites
//
////////////////////////////////////////////////////////////////////////////////

bool BlockDeviceMedia::HasPendingWrites() const
{
    return m_source != nullptr && m_source->HasPendingWrites();
}





////////////////////////////////////////////////////////////////////////////////
//
//  IsOnPath
//
//  Whether the media in the drive is the file at path.
//
////////////////////////////////////////////////////////////////////////////////

bool BlockDeviceMedia::IsOnPath (const IDiskFileIo & fileIo, const std::string & path) const
{
    return IsAttached() && !m_pathKey.empty() && GetClaimKey (fileIo, path) == m_pathKey;
}





////////////////////////////////////////////////////////////////////////////////
//
//  IsPathAttached
//
////////////////////////////////////////////////////////////////////////////////

bool BlockDeviceMedia::IsPathAttached (const IDiskFileIo & fileIo, const std::string & path)
{
    std::string  key     = GetClaimKey (fileIo, path);
    bool         isFree  = ChangeClaim (key, true);



    if (isFree)
    {
        isFree = ChangeClaim (key, false);
        IGNORE_RETURN_VALUE (isFree, false);
        return false;
    }

    return true;
}





////////////////////////////////////////////////////////////////////////////////
//
//  NormalizePath
//
//  The key one-writer-per-path compares: lowercase, with forward slashes
//  turned to backslashes, since the host's file names ignore case.
//
////////////////////////////////////////////////////////////////////////////////

std::string BlockDeviceMedia::NormalizePath (const std::string & path)
{
    std::string  key = path;



    for (char & ch : key)
    {
        ch = (ch == '/') ? '\\' : (char) std::tolower ((unsigned char) ch);
    }

    return key;
}





////////////////////////////////////////////////////////////////////////////////
//
//  GetClaimKey
//
//  The path in full, and the file system it is on unless that is the host's:
//  the same path on two file systems in memory is two files. Only the key is
//  made full. The media's path is saved in a machine state, which loads only
//  over media with the same path.
//
////////////////////////////////////////////////////////////////////////////////

std::string BlockDeviceMedia::GetClaimKey (const IDiskFileIo & fileIo, const std::string & path)
{
    std::string  key      = NormalizePath (PathResolver::MakeAbsolutePath (path, fileIo.GetWorkingDirectory()));
    uintptr_t    systemId = fileIo.GetFileSystemId();



    if (systemId != 0)
    {
        key = std::format ("{:x}|{}", systemId, key);
    }

    return key;
}





////////////////////////////////////////////////////////////////////////////////
//
//  ChangeClaim
//
//  Marks a path as attached to a drive, returning false when another drive has it, or
//  releases it. The attached paths are shared by every machine in the
//  process, so the set is guarded.
//
////////////////////////////////////////////////////////////////////////////////

bool BlockDeviceMedia::ChangeClaim (const std::string & key, bool isClaim)
{
    static std::mutex             s_lock;
    static std::set<std::string>  s_paths;
    std::lock_guard<std::mutex>   guard (s_lock);
    bool                          changed = false;



    if (isClaim)
    {
        changed = !key.empty() && s_paths.insert (key).second;
    }
    else
    {
        changed = s_paths.erase (key) > 0;
    }

    return changed;
}





////////////////////////////////////////////////////////////////////////////////
//
//  BlockDeviceMedia::SaveState
//
//  The media's path and size, then each written block and its content, or a
//  keyframe's version. A keyframe has the path the media was attached with,
//  so the media's state is the same before and after it is saved to a new
//  file, and a replay from before the save matches the keyframes there.
//
////////////////////////////////////////////////////////////////////////////////

void BlockDeviceMedia::SaveState (StateWriter & writer) const
{
    HRESULT              hr          = S_OK;
    bool                 isVersion   = writer.IsKeyframe() && IsAttached() && !m_isWholeInKeyframes;
    bool                 hasIdentity = !writer.IsKeyframe() && IsAttached();
    uint32_t             count       = static_cast<uint32_t> (m_written.size());
    const std::string  & path        = writer.IsKeyframe() ? GetFirstPath() : m_path;



    writer.WriteUInt32 (static_cast<uint32_t> (path.size()));
    writer.WriteBytes  (reinterpret_cast<const Byte *> (path.data()), path.size());

    if (isVersion)
    {
        writer.WriteUInt32 (m_blockCount);
        writer.WriteUInt32 (kIsVersion);
        writer.WriteUInt64 (m_history.version);
        return;
    }

    if (hasIdentity && m_identityAt != m_changes)
    {
        hr = GetIdentity (m_written, m_identity);

        m_identityAt = SUCCEEDED (hr) ? m_changes : UINT64_MAX;
        hasIdentity  = SUCCEEDED (hr);
    }

    writer.WriteUInt32 (m_blockCount);
    writer.WriteUInt32 (hasIdentity ? (count | kHasIdentity) : count);

    for (const auto & [block, content] : m_written)
    {
        writer.WriteUInt32 (block);
        writer.WriteShared (content, content->data());
    }

    if (hasIdentity)
    {
        writer.WriteUInt64 (m_identity);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  BlockDeviceMedia::GetIdentity
//
//  A hash of every block in order, eight bytes at a time.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT BlockDeviceMedia::GetIdentity (const IBlockSource::WrittenBlocks & written, uint64_t & outIdentity) const
{
    constexpr uint64_t  kSeed  = 0xCBF29CE484222325;
    constexpr uint64_t  kPrime = 0x100000001B3;
    constexpr int       kTurn  = 29;
    HRESULT             hr     = S_OK;
    uint64_t            hash   = kSeed;
    uint64_t            word   = 0;
    auto                next   = written.begin();
    const Byte        * bytes  = nullptr;
    std::vector<Byte>   attached (kBlockBytes, 0);



    for (uint32_t block = 0; block < m_blockCount; block++)
    {
        if (next != written.end() && next->first == block)
        {
            bytes = next->second->data();
            ++next;
        }
        else
        {
            hr = m_source->ReadAttachedBlock (block, attached);
            CHR (hr);

            bytes = attached.data();
        }

        for (size_t at = 0; at < kBlockBytes; at += sizeof (word))
        {
            memcpy (&word, bytes + at, sizeof (word));
            hash = std::rotl ((hash ^ word) * kPrime, kTurn);
        }
    }

    outIdentity = (hash != 0) ? hash : 1;

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  BlockDeviceMedia::SaveEmptyState
//
//  What SaveState writes for media with no path, no blocks and no writes.
//
////////////////////////////////////////////////////////////////////////////////

void BlockDeviceMedia::SaveEmptyState (StateWriter & writer)
{
    writer.WriteUInt32 (0);
    writer.WriteUInt32 (0);
    writer.WriteUInt32 (0);
}





////////////////////////////////////////////////////////////////////////////////
//
//  BlockDeviceMedia::LoadState
//
//  A block written since the save gets its content from before its first
//  write; a block the save had written gets the saved content. Media other
//  than the saved media, by path or by size, is bad data. So is a keyframe
//  whose version the media's write log doesn't have, which is found before
//  the drive's media changes.
//
//  A load of a state with blocks begins the log again, with history off. With
//  history on, the state's blocks are added to it, at a version past every
//  other, so the keyframes from before the load are in it too.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT BlockDeviceMedia::LoadState (StateReader & reader)
{
    HRESULT                                                       hr          = S_OK;
    uint32_t                                                      pathLength  = 0;
    uint32_t                                                      blockCount  = 0;
    uint32_t                                                      count       = 0;
    uint32_t                                                      block       = 0;
    uint64_t                                                      saved       = 0;
    uint64_t                                                      identity    = 0;
    uint64_t                                                      version     = 0;
    bool                                                          isPath      = false;
    bool                                                          hasIdentity = false;
    bool                                                          isVersion   = false;
    const BlockWriteLog                                         * log         = nullptr;
    size_t                                                        index       = kInDrive;
    std::string                                                   path;
    std::vector<Byte>                                             content;
    std::map<uint32_t, std::shared_ptr<const std::vector<Byte>>>  written;



    reader.ReadUInt32 (pathLength);
    CBREx (pathLength <= MAX_PATH * 4, HRESULT_FROM_WIN32 (ERROR_INVALID_DATA));

    path.resize (pathLength);
    reader.ReadBytes  (reinterpret_cast<Byte *> (path.data()), pathLength);
    reader.ReadUInt32 (blockCount);
    reader.ReadUInt32 (count);

    hr = reader.GetResult();
    CHR (hr);

    isVersion = count == kIsVersion;

    if (isVersion)
    {
        count = 0;
        reader.ReadUInt64 (version);

        hr = reader.GetResult();
        CHR (hr);

        log = FindLog (path, version, index);
        CBREx (log != nullptr, HRESULT_FROM_WIN32 (ERROR_INVALID_DATA));

        hr = log->Resolve (version, written);
        CHR (hr);
    }

    hasIdentity  = (count & kHasIdentity) != 0;
    count       &= ~kHasIdentity;

    //  A state from before an attach has the media the attach replaced.
    if (index != kInDrive)
    {
        SeatRetainedAt (index);
    }
    else if (!IsPathOf (path, m_path, m_formerPaths))
    {
        hr = SeatRetained (path);
        CHR (hr);
    }

    isPath = IsPathOf (path, m_path, m_formerPaths);
    CBREx (isPath && blockCount == m_blockCount && count <= m_blockCount, HRESULT_FROM_WIN32 (ERROR_INVALID_DATA));

    for (uint32_t i = 0; i < count; i++)
    {
        content.assign (kBlockBytes, 0);

        reader.ReadUInt32 (block);
        reader.ReadBytes  (content.data(), content.size());

        hr = reader.GetResult();
        CHR (hr);

        CBREx (block < m_blockCount, HRESULT_FROM_WIN32 (ERROR_INVALID_DATA));

        written[block] = std::make_shared<const std::vector<Byte>> (std::move (content));
    }

    if (hasIdentity)
    {
        reader.ReadUInt64 (saved);

        hr = reader.GetResult();
        CHR (hr);
    }

    //  Before any block is written: an image that changed since the save
    //  is not written to.
    if (hasIdentity && m_source != nullptr)
    {
        hr = GetIdentity (written, identity);
        CHR (hr);

        CBREx (identity == saved, HRESULT_FROM_WIN32 (ERROR_INVALID_DATA));
    }

    if (m_source != nullptr)
    {
        hr = m_source->RestoreWritten (written);
        CHR (hr);
    }

    m_written   = std::move (written);
    m_isEarlier = isVersion;
    m_changes++;

    if (isVersion)
    {
        m_history.version = version;
    }
    else if (m_history.writer != nullptr && !m_history.keyframes.empty())
    {
        m_history.version = MakeFirstVersion();
        m_history.writer->Begin (m_written, m_history.version);
    }
    else
    {
        RestartHistory (m_history, m_written);
    }

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  BlockDeviceMedia::CopyForReplay
//
//  The blocks as they were when the media was attached, and the write log as
//  it is now, since the replay runs on another thread while this machine
//  writes, drops and cuts history. An empty drive's copy has no content, and
//  can have the images history retained.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT BlockDeviceMedia::CopyForReplay (ReplayBlockMedia & outCopy)
{
    HRESULT  hr = S_OK;



    outCopy = {};

    if (IsAttached())
    {
        hr = m_source->GetAttachedBlocks (outCopy.content);
        CHR (hr);

        outCopy.path        = m_path;
        outCopy.formerPaths = m_formerPaths;
        outCopy.protect     = m_protect;
        outCopy.log         = CopyLog (m_history);
    }

    for (RetainedMedia & kept : m_retained)
    {
        ReplayBlockMedia  copy;



        hr = kept.source->GetAttachedBlocks (copy.content);
        CHR (hr);

        copy.path        = kept.path;
        copy.formerPaths = kept.formerPaths;
        copy.protect     = kept.protect;
        copy.log         = CopyLog (kept.history);

        outCopy.retained.push_back (std::move (copy));
    }

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  BlockDeviceMedia::MountReplayCopy
//
//  After a copy with no content, the drive is empty. The copy's retained
//  images are retained here, in memory, for a state from before a change.
//  Each one's write log is a copy of the first machine's, which a load reads
//  and a write doesn't change.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT BlockDeviceMedia::MountReplayCopy (const ReplayBlockMedia & copy)
{
    HRESULT  hr      = S_OK;
    size_t   size    = 0;
    bool     isWhole = false;



    hr = Detach();
    CHR (hr);

    if (copy.content != nullptr)
    {
        size    = copy.content->size();
        isWhole = size > 0 && size % kBlockBytes == 0;
        CBRAEx (isWhole, E_INVALIDARG);

        m_source      = std::make_unique<MemoryBlockSource> (copy.content);
        m_path        = copy.path;
        m_formerPaths = copy.formerPaths;
        m_blockCount  = (uint32_t) (size / kBlockBytes);
        m_protect     = copy.protect;

        m_history     = {};
        m_history.log = copy.log;
    }

    ReleaseRetained();

    for (const ReplayBlockMedia & earlier : copy.retained)
    {
        RetainedMedia  kept;
        size_t         bytes       = (earlier.content != nullptr) ? earlier.content->size() : 0;
        bool           isWholeCopy = bytes > 0 && bytes % kBlockBytes == 0;



        CBRAEx (isWholeCopy, E_INVALIDARG);

        kept.source     = std::make_unique<MemoryBlockSource> (earlier.content);
        kept.path        = earlier.path;
        kept.formerPaths = earlier.formerPaths;
        kept.blockCount  = (uint32_t) (bytes / kBlockBytes);
        kept.protect     = earlier.protect;
        kept.isInMemory  = true;
        kept.history.log = earlier.log;

        m_retained.push_back (std::move (kept));
    }

Error:
    return hr;
}
