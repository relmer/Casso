#include "Pch.h"

#include "Devices/BlockDevice/BlockDeviceMedia.h"

#include "Devices/BlockDevice/FileBlockSource.h"
#include "Devices/BlockDevice/MemoryBlockSource.h"
#include "Devices/Disk/Containers/TwoImgContainer.h"
#include "Devices/Disk/IBlockStore.h"
#include "Devices/Disk/IDiskFileIo.h"
#include "Devices/Disk/Inspector/Blocks/BlockImageFile.h"
#include "Devices/Disk/PackedImage.h"
#include "Devices/Disk/PreservedCopy.h"
#include "Devices/Disk/SavedImage.h"





////////////////////////////////////////////////////////////////////////////////
//
//  BlockDeviceMedia::GetFileIdentity
//
//  Of media in memory, the file's when the media was last on it.
//
////////////////////////////////////////////////////////////////////////////////

ImageIdentity BlockDeviceMedia::GetFileIdentity() const
{
    ImageIdentity  identity = (m_source != nullptr) ? m_source->GetFileIdentity() : ImageIdentity();



    return identity.recorded ? identity : m_fileIdentity;
}





////////////////////////////////////////////////////////////////////////////////
//
//  BlockDeviceMedia::SaveImage
//
//  The image is the blocks as they were attached, since the written ones are
//  in the machine's state. They don't change while the media is in the drive,
//  so they are packed once. The exception is a file that wasn't read whole
//  before another program changed it: a block not read before comes from the
//  changed file, in the image as in what the guest reads.
//
//  Media in memory, and media whose file changed, is saved as having unflushed
//  writes: the file doesn't have its contents.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT BlockDeviceMedia::SaveImage (SavedImage & outImage)
{
    HRESULT                                   hr         = S_OK;
    bool                                      isAttached = IsAttached();
    bool                                      isOnFile   = isAttached && m_source->GetFileIdentity().recorded;
    bool                                      hasChanged = isOnFile && HasChangedOnHost();
    std::shared_ptr<const std::vector<Byte>>  shared;
    std::vector<Byte>                         copy;



    CBREx (isAttached, HRESULT_FROM_WIN32 (ERROR_NOT_READY));

    if (hasChanged && !IsWhole())
    {
        m_packed.reset();
    }

    if (m_packed == nullptr && isOnFile)
    {
        hr = m_source->CopyAttachedBlocks (copy);
        CHR (hr);

        hr = PackedImage::Pack (copy, m_packed);
        CHR (hr);
    }
    else if (m_packed == nullptr)
    {
        hr = m_source->GetAttachedBlocks (shared);
        CHR (hr);

        hr = PackedImage::Pack (*shared, m_packed);
        CHR (hr);
    }

    outImage.path               = m_path;
    outImage.identity           = GetFileIdentity();
    outImage.isLocked           = m_protect.imageFlag;
    outImage.hasUnflushedWrites = !isOnFile || hasChanged || HasPendingWrites();
    outImage.image              = m_packed;

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  BlockDeviceMedia::Swap
//
//  Every field that is the media's, and not the drive's.
//
////////////////////////////////////////////////////////////////////////////////

void BlockDeviceMedia::Swap (BlockDeviceMedia & other)
{
    std::swap (m_source,         other.m_source);
    std::swap (m_path,           other.m_path);
    std::swap (m_pathKey,        other.m_pathKey);
    std::swap (m_fileSeries,     other.m_fileSeries);
    std::swap (m_blockCount,     other.m_blockCount);
    std::swap (m_protect,        other.m_protect);
    std::swap (m_written,        other.m_written);
    std::swap (m_changes,        other.m_changes);
    std::swap (m_identity,       other.m_identity);
    std::swap (m_identityAt,     other.m_identityAt);
    std::swap (m_retained,       other.m_retained);
    std::swap (m_formerPaths,    other.m_formerPaths);
    std::swap (m_isInMemoryCopy, other.m_isInMemoryCopy);
    std::swap (m_isUnsaved,      other.m_isUnsaved);
    std::swap (m_hasNewWrites,   other.m_hasNewWrites);
    std::swap (m_isEarlier,      other.m_isEarlier);
    std::swap (m_reason,         other.m_reason);
    std::swap (m_history,        other.m_history);
    std::swap (m_fileIdentity,   other.m_fileIdentity);
    std::swap (m_packed,         other.m_packed);
}





////////////////////////////////////////////////////////////////////////////////
//
//  BlockDeviceMedia::BeginRestore
//
////////////////////////////////////////////////////////////////////////////////

void BlockDeviceMedia::BeginRestore()
{
    m_setAside = std::make_unique<BlockDeviceMedia>();

    Swap (*m_setAside);
}





////////////////////////////////////////////////////////////////////////////////
//
//  BlockDeviceMedia::UndoRestore
//
////////////////////////////////////////////////////////////////////////////////

void BlockDeviceMedia::UndoRestore()
{
    if (m_setAside != nullptr)
    {
        Swap (*m_setAside);
    }

    CommitRestore();
}





////////////////////////////////////////////////////////////////////////////////
//
//  BlockDeviceMedia::CommitRestore
//
//  Media that a keyframe has goes to m_retained in memory, as media that an
//  attach replaced does, so a state from before the load loads. Nothing is
//  flushed.
//
////////////////////////////////////////////////////////////////////////////////

void BlockDeviceMedia::CommitRestore()
{
    if (m_setAside != nullptr)
    {
        if (m_setAside->IsAttached())
        {
            m_setAside->MoveToRetained();
        }

        for (RetainedMedia & kept : m_setAside->m_retained)
        {
            if (!kept.history.keyframes.empty() && TryMoveToMemory (kept))
            {
                m_retained.push_back (std::exchange (kept, RetainedMedia()));
            }
        }

        m_setAside->Release();
        m_setAside->ReleaseRetained();
        m_setAside.reset();
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  BlockDeviceMedia::TryMoveToMemory
//
//  The media's write log has every block written to it, so a keyframe's
//  state loads without the writes that weren't flushed.
//
////////////////////////////////////////////////////////////////////////////////

bool BlockDeviceMedia::TryMoveToMemory (RetainedMedia & kept)
{
    HRESULT                                   hr       = S_OK;
    bool                                      released = false;
    ImageIdentity                             identity;
    std::shared_ptr<const std::vector<Byte>>  blocks;



    BAIL_OUT_IF (kept.isInMemory, S_OK);

    DropStalePacked (kept);

    hr = kept.source->GetAttachedBlocks (blocks);
    CHR (hr);

    identity = kept.source->GetFileIdentity();

    if (identity.recorded)
    {
        kept.fileIdentity = identity;
    }

    kept.source     = std::make_unique<MemoryBlockSource> (std::move (blocks));
    kept.isInMemory = true;
    kept.written.clear();

    released = ChangeClaim (kept.pathKey, false);
    IGNORE_RETURN_VALUE (released, false);

    kept.pathKey.clear();

Error:
    return SUCCEEDED (hr);
}





////////////////////////////////////////////////////////////////////////////////
//
//  BlockDeviceMedia::MountSaved
//
//  The path isn't reserved until the media is on its file.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT BlockDeviceMedia::MountSaved (const SavedImage & saved, std::shared_ptr<const std::vector<Byte>> content)
{
    HRESULT  hr      = S_OK;
    bool     isWhole = content != nullptr && !content->empty() && content->size() % kBlockBytes == 0;



    CBREx (isWhole, HRESULT_FROM_WIN32 (ERROR_INVALID_DATA));

    hr = Detach();
    CHR (hr);

    m_blockCount        = (uint32_t) (content->size() / kBlockBytes);
    m_source            = std::make_unique<MemoryBlockSource> (std::move (content));
    m_path              = saved.path;
    m_protect.imageFlag = saved.isLocked;
    m_protect.flagKind  = saved.isLocked ? WriteProtectFlagKind::TwoImg : WriteProtectFlagKind::None;
    m_isInMemoryCopy    = true;
    m_fileIdentity      = saved.identity;
    m_packed            = saved.image;
    m_history           = MakeHistory();

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  BlockDeviceMedia::ReturnSavedToFile
//
//  A file as it was at the save has the media's blocks, but for the ones that
//  weren't flushed, so with none of those it isn't read.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT BlockDeviceMedia::ReturnSavedToFile (IDiskFileIo & fileIo, const WriteProtectInfo & hostProtect, bool hasUnflushedWrites)
{
    HRESULT                          hr        = S_OK;
    bool                             isCurrent = false;
    bool                             canWrite  = !hostProtect.Any();
    std::unique_ptr<BlockImageFile>  file;
    std::wstring                     error;
    WriteProtectInfo                 protect   = hostProtect;



    CBREx (m_isInMemoryCopy, HRESULT_FROM_WIN32 (ERROR_INVALID_STATE));

    m_isUnsaved         = true;
    m_hasNewWrites      = hasUnflushedWrites;
    protect.userSetting = m_protect.userSetting;

    hr = BlockImageFile::Open (fileIo, m_path, file, error);
    CHR (hr);

    isCurrent         = m_fileIdentity.Matches (ImageIdentity { file->GetStamp(), true });
    protect.imageFlag = TwoImgContainer::IsLocked (file->GetHeader());
    protect.flagKind  = (file->GetKind() == BlockContainerKind::TwoImg) ? WriteProtectFlagKind::TwoImg : WriteProtectFlagKind::None;

    CBREx (canWrite || !isCurrent || !hasUnflushedWrites, HRESULT_FROM_WIN32 (ERROR_WRITE_PROTECT));

    hr = PutOnFile (fileIo, std::move (file), !isCurrent ? FileContents::Compare : (hasUnflushedWrites ? FileContents::Write : FileContents::Trust));
    CHR (hr);

    m_protect = protect;

Error:
    m_reason = FAILED (hr) ? GetReasonInMemory (hr) : m_reason;

    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  BlockDeviceMedia::KeepInMemory
//
//  The path isn't reserved, since the file isn't used.
//
////////////////////////////////////////////////////////////////////////////////

void BlockDeviceMedia::KeepInMemory (IDiskFileIo & fileIo)
{
    (void) fileIo;

    m_isUnsaved    = true;
    m_hasNewWrites = false;
    m_reason       = ImageMoveReason::TemporaryMachine;
}





////////////////////////////////////////////////////////////////////////////////
//
//  BlockDeviceMedia::LeaveNewerFile
//
////////////////////////////////////////////////////////////////////////////////

HRESULT BlockDeviceMedia::LeaveNewerFile (IDiskFileIo & fileIo, const WriteProtectInfo & hostProtect, bool & outIsMoved)
{
    HRESULT  hr = S_OK;



    outIsMoved = false;

    BAIL_OUT_IF (!IsAttached() || m_isUnsaved, S_OK);

    hr = MoveToMemory (fileIo);
    CHR (hr);

    ForgetFile();

    hr         = ReturnSavedToFile (fileIo, hostProtect, true);
    outIsMoved = FAILED (hr);

    if (hr == STG_E_NOTCURRENT)
    {
        m_reason = ImageMoveReason::FileNewer;
    }

    CHR (hr);

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  BlockDeviceMedia::ReturnToBranchFile
//
//  Media in memory since its file changed or didn't open stays there: that was
//  reported, and the user picks where it goes.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT BlockDeviceMedia::ReturnToBranchFile (IDiskFileIo & fileIo, const std::string & path, const WriteProtectInfo & hostProtect, bool & outIsMoved)
{
    HRESULT  hr       = S_OK;
    bool     isPicked = m_isUnsaved && !IsOlderThanFile() && path == m_path;



    outIsMoved = false;

    BAIL_OUT_IF (!IsAttached() || IsKeptInMemory() || isPicked, S_OK);

    hr = MoveToMemory (fileIo);
    CHR (hr);

    UseFile (path);

    hr         = ReturnSavedToFile (fileIo, hostProtect, true);
    outIsMoved = FAILED (hr);

    if (hr == STG_E_NOTCURRENT)
    {
        m_reason = ImageMoveReason::FileNewer;
    }

    CHR (hr);

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  BlockDeviceMedia::UseFile
//
//  The first path stays first, since every keyframe of the media has it.
//
////////////////////////////////////////////////////////////////////////////////

void BlockDeviceMedia::UseFile (const std::string & path)
{
    bool  isListed = std::ranges::contains (m_formerPaths, m_path);



    if (path != m_path)
    {
        if (!isListed)
        {
            m_formerPaths.push_back (m_path);
        }

        m_path       = path;
        m_fileSeries = MakeFirstVersion();
    }

    ForgetFile();
}





////////////////////////////////////////////////////////////////////////////////
//
//  BlockDeviceMedia::PutOnFile
//
//  Only the blocks that differ are written, each one once. After an
//  interrupted write, no block in the file is older than it was. The file's
//  source has each written block as it was attached, for a state loaded from
//  before the write.
//
//  A path that isn't reserved for the media is reserved here, and released
//  after a failure.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT BlockDeviceMedia::PutOnFile (IDiskFileIo & fileIo, std::unique_ptr<BlockImageFile> file, FileContents contents)
{
    HRESULT                                   hr        = S_OK;
    bool                                      isSize    = false;
    bool                                      isSame    = false;
    bool                                      isWritten = false;
    bool                                      isNewKey  = m_pathKey.empty();
    bool                                      isClaimed = false;
    std::string                               key       = isNewKey ? GetClaimKey (fileIo, m_path) : m_pathKey;
    std::shared_ptr<const std::vector<Byte>>  attached;
    std::vector<Byte>                         onFile;
    std::map<uint32_t, std::vector<Byte>>     originals;



    if (isNewKey)
    {
        isClaimed = ReservePath (key, false);
        CBREx (isClaimed, HRESULT_FROM_WIN32 (ERROR_SHARING_VIOLATION));
    }

    hr = m_source->GetAttachedBlocks (attached);
    CHR (hr);

    isSize = file->GetBlockCount() == m_blockCount && attached->size() == (size_t) m_blockCount * kBlockBytes;
    CBREx (isSize, (contents == FileContents::Compare) ? STG_E_NOTCURRENT : HRESULT_FROM_WIN32 (ERROR_INVALID_DATA));

    if (contents != FileContents::Trust)
    {
        onFile.assign (attached->size(), 0);

        hr = file->GetStore().ReadBlocks (0, m_blockCount, onFile);
        CHR (hr);
    }

    for (uint32_t block = 0; contents != FileContents::Trust && block < m_blockCount; block++)
    {
        size_t                 at      = (size_t) block * kBlockBytes;
        auto                   written = m_written.find (block);
        std::span<const Byte>  now     = (written != m_written.end()) ? std::span<const Byte> (*written->second)
                                                                      : std::span<const Byte> (attached->data() + at, kBlockBytes);



        isSame = std::equal (now.begin(), now.end(), onFile.begin() + (ptrdiff_t) at);
        CBREx (isSame || contents == FileContents::Write, STG_E_NOTCURRENT);

        if (!isSame)
        {
            hr = file->GetStore().WriteBlocks (block, now);
            CHR (hr);

            isWritten = true;
        }
    }

    //  A read-only file that has the media's blocks opens, and isn't written.
    if (isWritten)
    {
        hr = file->Commit();
        CHR (hr);
    }

    for (const auto & [block, bytes] : m_written)
    {
        auto  from = attached->begin() + (ptrdiff_t) ((size_t) block * kBlockBytes);

        originals[block].assign (from, from + kBlockBytes);
    }

    m_source         = std::make_unique<FileBlockSource> (std::move (file), std::move (originals));
    m_isInMemoryCopy = false;
    m_isUnsaved      = false;
    m_hasNewWrites   = false;
    m_pathKey        = key;

    ReadWhole();

Error:
    if (FAILED (hr) && isClaimed)
    {
        isClaimed = !ChangeClaim (key, false);
        IGNORE_RETURN_VALUE (isClaimed, false);
    }

    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  BlockDeviceMedia::SaveBesideFile
//
//  A raw image in ProDOS order, whatever the first file's format was.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT BlockDeviceMedia::SaveBesideFile (IDiskFileIo & fileIo, std::string & outNewPath)
{
    HRESULT       hr        = S_OK;
    HRESULT       hrRemove  = S_OK;
    bool          isWriting = false;
    std::string   path;
    std::wstring  error;



    outNewPath.clear();

    hr = PreservedCopy::FindPathBeside (fileIo, m_path, ".hdv", path);
    CHR (hr);

    isWriting = true;

    hr = SaveToFile (fileIo, path, error);
    CHR (hr);

    outNewPath = path;

Error:
    if (FAILED (hr) && isWriting)
    {
        hrRemove = fileIo.Remove (path);
        IGNORE_RETURN_VALUE (hrRemove, S_OK);
    }

    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  BlockDeviceMedia::IsFlushedToNewFile
//
////////////////////////////////////////////////////////////////////////////////

bool BlockDeviceMedia::IsFlushedToNewFile (ImageFlush flush) const
{
    bool  isWhole = flush == ImageFlush::Whole && !IsKeptInMemory();
    bool  hasNew  = (flush == ImageFlush::Whole || flush == ImageFlush::Writes) && m_hasNewWrites;



    return m_isUnsaved && (isWhole || hasNew);
}





////////////////////////////////////////////////////////////////////////////////
//
//  BlockDeviceMedia::FlushOrSaveBeside
//
////////////////////////////////////////////////////////////////////////////////

HRESULT BlockDeviceMedia::FlushOrSaveBeside (IDiskFileIo & fileIo, ImageFlush flush, std::string & outNewPath, ImageMoveReason & outReason)
{
    HRESULT  hr = Flush();



    outNewPath.clear();

    outReason = m_isUnsaved      ? m_reason
              : m_hasFlushFailed ? ImageMoveReason::NotWritten
                                 : ImageMoveReason::FileChanged;

    BAIL_OUT_IF (IsFlushHeld(), S_OK);

    if (flush == ImageFlush::InPlace)
    {
        hr = (SUCCEEDED (hr) && IsFlushedToNewFile (ImageFlush::Whole)) ? STG_E_NOTCURRENT : hr;
    }
    else if (FAILED (hr) || IsFlushedToNewFile (flush))
    {
        hr = SaveBesideFile (fileIo, outNewPath);
    }

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  BlockDeviceMedia::MoveToMemory
//
//  Blocks that couldn't be read when the file was attached come from the file
//  as it is now. When they can't be read, the media is on its file.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT BlockDeviceMedia::MoveToMemory (IDiskFileIo & fileIo)
{
    HRESULT                                   hr         = S_OK;
    bool                                      isAttached = IsAttached();
    bool                                      hasWrites  = HasPendingWrites();
    bool                                      released   = false;
    ImageIdentity                             identity;
    std::shared_ptr<const std::vector<Byte>>  blocks;



    (void) fileIo;

    CBREx (isAttached, HRESULT_FROM_WIN32 (ERROR_NOT_READY));
    BAIL_OUT_IF (m_isInMemoryCopy, S_OK);

    hr = m_source->GetAttachedBlocks (blocks);
    CHR (hr);

    identity = m_source->GetFileIdentity();

    if (identity.recorded)
    {
        m_fileIdentity = identity;
    }

    m_source         = std::make_unique<MemoryBlockSource> (std::move (blocks));
    m_isInMemoryCopy = true;
    m_isUnsaved      = true;
    m_hasNewWrites   = hasWrites;
    m_reason         = ImageMoveReason::FileChanged;

    released = ChangeClaim (m_pathKey, false);
    IGNORE_RETURN_VALUE (released, false);

    m_pathKey.clear();
    m_packed.reset();

Error:
    return hr;
}





