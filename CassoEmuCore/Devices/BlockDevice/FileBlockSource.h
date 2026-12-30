#pragma once

#include "Pch.h"

#include "Devices/BlockDevice/IBlockSource.h"

class BlockImageFile;





////////////////////////////////////////////////////////////////////////////////
//
//  FileBlockSource
//
//  A block image file. A write changes the file's blocks in memory, and Flush
//  writes them to the file. The source has each written block's content from
//  before its first write, so loading a state from before that write restores
//  the block, and a replay copy has the blocks as they were attached.
//
////////////////////////////////////////////////////////////////////////////////

class FileBlockSource : public IBlockSource
{
public:
    explicit FileBlockSource (std::unique_ptr<BlockImageFile> file);

    //  A file that already has blocks the guest wrote. `originals` has each
    //  one's content from before its first write.
    FileBlockSource (std::unique_ptr<BlockImageFile> file, std::map<uint32_t, std::vector<Byte>> originals);
    ~FileBlockSource() override;

    HRESULT  ReadBlock         (uint32_t block, std::span<Byte> outBytes) override;
    HRESULT  WriteBlock        (uint32_t block, std::span<const Byte> bytes) override;
    HRESULT  RestoreWritten    (const WrittenBlocks & written) override;

    //  Fails, writing nothing, when the file changed on the host since it was
    //  attached or last flushed.
    HRESULT        Flush              () override;
    bool           HasPendingWrites   () const override { return m_hasPendingWrites; }
    bool           HasChangedOnHost   () override;
    const char   * GetFormat          () const override;
    bool           IsWhole            () const override { return m_isWhole; }
    HRESULT        ReadAll            () override;
    HRESULT        GetAttachedBlocks  (std::shared_ptr<const std::vector<Byte>> & outBlocks) override;
    HRESULT        CopyAttachedBlocks (std::vector<Byte> & outBlocks) override;
    ImageIdentity  GetFileIdentity    () const override;
    HRESULT        ReadAttachedBlock  (uint32_t block, std::span<Byte> outBytes) override;

private:
    std::unique_ptr<BlockImageFile>           m_file;
    std::map<uint32_t, std::vector<Byte>>     m_original;
    std::shared_ptr<const std::vector<Byte>>  m_attachedBlocks;
    bool                                      m_hasPendingWrites = false;
    bool                                      m_isWhole          = false;
};
