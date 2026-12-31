#include "Pch.h"

#include "Devices/BlockDevice/FileBlockSource.h"

#include "Devices/BlockDevice/BlockDeviceMedia.h"
#include "Devices/Disk/IBlockStore.h"
#include "Devices/Disk/Inspector/Blocks/BlockImageFile.h"





////////////////////////////////////////////////////////////////////////////////
//
//  FileBlockSource
//
////////////////////////////////////////////////////////////////////////////////

FileBlockSource::FileBlockSource (std::unique_ptr<BlockImageFile> file) :
    m_file (std::move (file))
{
}





////////////////////////////////////////////////////////////////////////////////
//
//  FileBlockSource
//
////////////////////////////////////////////////////////////////////////////////

FileBlockSource::FileBlockSource (std::unique_ptr<BlockImageFile> file, std::map<uint32_t, std::vector<Byte>> originals) :
    m_file     (std::move (file)),
    m_original (std::move (originals))
{
}





////////////////////////////////////////////////////////////////////////////////
//
//  ~FileBlockSource
//
////////////////////////////////////////////////////////////////////////////////

FileBlockSource::~FileBlockSource() = default;





////////////////////////////////////////////////////////////////////////////////
//
//  FileBlockSource::ReadBlock
//
////////////////////////////////////////////////////////////////////////////////

HRESULT FileBlockSource::ReadBlock (uint32_t block, std::span<Byte> outBytes)
{
    return m_file->GetStore().ReadBlocks (block, 1, outBytes);
}





////////////////////////////////////////////////////////////////////////////////
//
//  FileBlockSource::ReadAttachedBlock
//
//  A written block's content from before its first write; any other block
//  from the file.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT FileBlockSource::ReadAttachedBlock (uint32_t block, std::span<Byte> outBytes)
{
    auto  original = m_original.find (block);



    if (original == m_original.end())
    {
        return m_file->GetStore().ReadBlocks (block, 1, outBytes);
    }

    std::copy (original->second.begin(), original->second.end(), outBytes.begin());

    return S_OK;
}





////////////////////////////////////////////////////////////////////////////////
//
//  FileBlockSource::WriteBlock
//
//  The block's content before its first write is read first, for a state
//  loaded from before that write.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT FileBlockSource::WriteBlock (uint32_t block, std::span<const Byte> bytes)
{
    HRESULT  hr = S_OK;



    if (!m_original.contains (block))
    {
        std::vector<Byte>  before (BlockDeviceMedia::kBlockBytes);

        hr = m_file->GetStore().ReadBlocks (block, 1, before);
        CHR (hr);

        m_original[block] = std::move (before);
    }

    hr = m_file->GetStore().WriteBlocks (block, bytes);
    CHR (hr);

    m_hasPendingWrites = true;

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  FileBlockSource::RestoreWritten
//
//  A block written since the save gets its content from before its first
//  write; a block the save had written gets the saved content.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT FileBlockSource::RestoreWritten (const WrittenBlocks & written)
{
    HRESULT  hr = S_OK;



    for (const auto & [changed, original] : m_original)
    {
        if (!written.contains (changed))
        {
            hr = m_file->GetStore().WriteBlocks (changed, original);
            CHR (hr);
        }
    }

    for (const auto & [saved, bytes] : written)
    {
        hr = m_file->GetStore().WriteBlocks (saved, *bytes);
        CHR (hr);
    }

    m_hasPendingWrites = m_hasPendingWrites || !m_original.empty() || !written.empty();

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  FileBlockSource::Flush
//
////////////////////////////////////////////////////////////////////////////////

HRESULT FileBlockSource::Flush()
{
    HRESULT  hr          = S_OK;
    bool     isUnchanged = false;



    BAIL_OUT_IF (!m_hasPendingWrites, S_OK);

    isUnchanged = m_file->IsFileUnchanged();
    CBREx (isUnchanged, HRESULT_FROM_WIN32 (ERROR_FILE_INVALID));

    hr = m_file->Commit();
    CHR (hr);

    m_hasPendingWrites = false;

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  FileBlockSource::HasChangedOnHost
//
////////////////////////////////////////////////////////////////////////////////

bool FileBlockSource::HasChangedOnHost()
{
    return !m_file->IsFileUnchanged();
}





////////////////////////////////////////////////////////////////////////////////
//
//  FileBlockSource::GetFormat
//
////////////////////////////////////////////////////////////////////////////////

const char * FileBlockSource::GetFormat() const
{
    switch (m_file->GetKind())
    {
        case BlockContainerKind::TwoImg:      return "2IMG, ProDOS order";
        case BlockContainerKind::DiskCopy42:  return "Disk Copy 4.2";
        default:                              return "ProDOS order";
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  FileBlockSource::GetFileIdentity
//
////////////////////////////////////////////////////////////////////////////////

ImageIdentity FileBlockSource::GetFileIdentity() const
{
    return ImageIdentity { m_file->GetStamp(), true };
}





////////////////////////////////////////////////////////////////////////////////
//
//  FileBlockSource::ReadAll
//
//  A part of the file at a time, so the memory in use while it is read is not
//  much more than the blocks'.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT FileBlockSource::ReadAll()
{
    constexpr uint32_t  kPartBlocks = 2048;
    HRESULT             hr          = S_OK;
    uint32_t            count       = m_file->GetBlockCount();
    std::vector<Byte>   part          ((size_t) std::min (count, kPartBlocks) * BlockDeviceMedia::kBlockBytes, 0);



    for (uint32_t block = 0; block < count; block += kPartBlocks)
    {
        hr = m_file->GetStore().ReadBlocks (block, std::min (count - block, kPartBlocks), part);
        CHR (hr);
    }

    m_isWhole = m_isWhole || m_file->IsFileUnchanged();

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  FileBlockSource::CopyAttachedBlocks
//
//  The blocks now, with each written block's content before its first write
//  put back.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT FileBlockSource::CopyAttachedBlocks (std::vector<Byte> & outBlocks)
{
    constexpr size_t  kBlockBytes = BlockDeviceMedia::kBlockBytes;
    HRESULT           hr          = S_OK;
    uint32_t          count       = m_file->GetBlockCount();



    outBlocks.assign ((size_t) count * kBlockBytes, 0);

    hr = m_file->GetStore().ReadBlocks (0, count, outBlocks);
    CHR (hr);

    m_isWhole = m_isWhole || m_file->IsFileUnchanged();

    for (const auto & [block, original] : m_original)
    {
        std::copy (original.begin(), original.end(), outBlocks.begin() + (ptrdiff_t) ((size_t) block * kBlockBytes));
    }

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  FileBlockSource::GetAttachedBlocks
//
//  Made once and shared by every copy after.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT FileBlockSource::GetAttachedBlocks (std::shared_ptr<const std::vector<Byte>> & outBlocks)
{
    HRESULT            hr     = S_OK;
    std::vector<Byte>  blocks;



    if (m_attachedBlocks == nullptr)
    {
        hr = CopyAttachedBlocks (blocks);
        CHR (hr);

        m_attachedBlocks = std::make_shared<const std::vector<Byte>> (std::move (blocks));
    }

    outBlocks = m_attachedBlocks;

Error:
    return hr;
}





