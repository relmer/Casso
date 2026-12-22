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
//  The writes made while recording is paused are one version, with one entry
//  for each block, since no replay runs through a pause.
//
//  A log is used on one thread: the one that runs the machine, for the log a
//  media writes. A replay on a second machine has a copy of it, made on that
//  thread and never changed. A copy has pointers to the same contents, which
//  don't change either.
//
////////////////////////////////////////////////////////////////////////////////

class BlockWriteLog
{
public:
    using WrittenBlocks = IBlockSource::WrittenBlocks;
    using Content       = WrittenBlocks::mapped_type;

    void      Append      (uint64_t version, uint32_t block, const Content & content);

    //  The blocks written while recording was paused, as one version. They
    //  replace the versions from `version` on.
    void      AppendGroup (uint64_t version, const WrittenBlocks & written);

    //  The written blocks at `version`. Fails with ERROR_INVALID_DATA,
    //  and `outWritten` isn't changed, when the log doesn't have the version.
    HRESULT   Resolve     (uint64_t version, WrittenBlocks & outWritten) const;

    //  Drops the versions before `version`.
    void      FoldTo      (uint64_t version);

    //  Drops everything: the log is `written` at `baseVersion`.
    void      Reset       (const WrittenBlocks & written, uint64_t baseVersion);

    uint64_t  GetBaseVersion () const { return m_baseVersion; }
    uint64_t  GetLastVersion () const { return m_entries.empty() ? m_baseVersion : m_entries.back().version; }
    size_t    GetEntryCount  () const { return m_entries.size(); }

    //  Changes with each change to the log. A copy has the same one until
    //  either changes.
    uint64_t  GetRevision    () const { return m_revision; }

private:
    struct Entry
    {
        uint64_t  version = 0;
        uint32_t  block   = 0;
        Content   content;
    };

    std::deque<Entry>::iterator  FindVersion (uint64_t version);

    WrittenBlocks       m_base;
    uint64_t            m_baseVersion = 0;
    uint64_t            m_revision    = 0;

    //  Ascending by version, each one past m_baseVersion. The entries of a
    //  group have one version.
    std::deque<Entry>   m_entries;
};
