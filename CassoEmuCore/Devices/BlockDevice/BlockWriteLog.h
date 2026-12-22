#pragma once

#include "Pch.h"

#include "Devices/BlockDevice/IBlockSource.h"





////////////////////////////////////////////////////////////////////////////////
//
//  BlockWriteLog
//
//  The writes made to a BlockDeviceMedia while history is on, so a keyframe
//  is a version number rather than every written block. A version is a point
//  in the media's writes: each write makes the next one. The log has the
//  written blocks at its base version, and each write after that in order.
//
//  The media that writes the log is on the thread that runs the machine. A
//  replay on a second machine reads the same log on a worker thread, so every
//  method locks.
//
////////////////////////////////////////////////////////////////////////////////

class BlockWriteLog
{
public:
    using WrittenBlocks = IBlockSource::WrittenBlocks;
    using Content       = WrittenBlocks::mapped_type;

    void      Append  (uint64_t version, uint32_t block, const Content & content);

    //  The written blocks at `version`. Fails with ERROR_INVALID_DATA,
    //  and `outWritten` isn't changed, when the log doesn't have the version.
    HRESULT   Resolve (uint64_t version, WrittenBlocks & outWritten) const;

    //  Drops the versions before `version`.
    void      FoldTo  (uint64_t version);

    //  Drops everything: the log is `written` at `baseVersion`.
    void      Reset   (const WrittenBlocks & written, uint64_t baseVersion);

    uint64_t  GetBaseVersion () const;
    uint64_t  GetLastVersion () const;
    size_t    GetEntryCount  () const;

private:
    struct Entry
    {
        uint64_t  version = 0;
        uint32_t  block   = 0;
        Content   content;
    };

    //  With the lock taken.
    uint64_t  GetLast () const { return m_entries.empty() ? m_baseVersion : m_entries.back().version; }

    mutable std::mutex  m_lock;
    WrittenBlocks       m_base;
    uint64_t            m_baseVersion = 0;

    //  Ascending by version, each one past m_baseVersion.
    std::deque<Entry>   m_entries;
};
