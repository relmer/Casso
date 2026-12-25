#pragma once

#include "Pch.h"

#include "Devices/BlockDevice/IBlockSource.h"

class StateReader;
class StateWriter;





////////////////////////////////////////////////////////////////////////////////
//
//  BlockWriteLog
//
//  The writes made to a BlockDeviceMedia while history is on, so a keyframe
//  is a version number rather than every written block. A version is a point
//  in the media's writes: each write makes the next one.
//
//  The versions are in stretches. A stretch has each write after its base
//  version in order, and begins either from a set of written blocks or from
//  a version of an earlier stretch, where history forked. So the writes on
//  both sides of a fork have different versions, and a keyframe of either
//  resolves. Stretches begin in ascending version order.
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

    //  Reads a block's content from when the media was attached.
    using AttachedReader = std::function<HRESULT (uint32_t block, std::span<Byte> outBytes)>;

    void      Append  (uint64_t version, uint32_t block, const Content & content);

    //  The written blocks at `version`. Fails with ERROR_INVALID_DATA,
    //  and `outWritten` isn't changed, when the log doesn't have the version.
    HRESULT   Resolve (uint64_t version, WrittenBlocks & outWritten) const;

    //  Drops the versions before `version` in its stretch, when no earlier
    //  stretch leads to it.
    void      FoldTo  (uint64_t version);

    //  Drops every version not needed for one of `versions`.
    void      DropUnused (std::span<const uint64_t> versions);

    //  Drops everything: the log is `written` at `baseVersion`.
    void      Reset   (const WrittenBlocks & written, uint64_t baseVersion);

    //  Begins a stretch at `baseVersion`, past every version in the log: from
    //  the blocks at `forkVersion`, or from `written`.
    void      Fork    (uint64_t forkVersion, uint64_t baseVersion);
    void      Begin   (const WrittenBlocks & written, uint64_t baseVersion);

    //  The base of the first stretch, and the last version of the last one.
    bool      HasVersion     (uint64_t version) const;
    uint64_t  GetBaseVersion () const;
    uint64_t  GetLastVersion () const;
    size_t    GetEntryCount  () const;

    //  Whether every version has the same written blocks.
    bool      IsUniform      () const;

    //  The log for a state file. Each stretch that begins from written blocks
    //  gets every block in the log, with the attached content of the ones it
    //  doesn't have, so a version resolves the same over other attached
    //  blocks. Import replaces this log. On damaged data it fails with
    //  ERROR_INVALID_DATA, and this log isn't changed.
    HRESULT   Export (const AttachedReader & readAttached, StateWriter & writer) const;
    HRESULT   Import (StateReader & reader, uint32_t blockCount);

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

    struct Stretch
    {
        uint64_t                 baseVersion = 0;

        //  The version the stretch begins from, or nullopt when it begins
        //  from `base`.
        std::optional<uint64_t>  forkVersion;
        WrittenBlocks            base;

        //  Ascending by version, each one past baseVersion.
        std::deque<Entry>        entries;

        uint64_t  GetLastVersion () const { return entries.empty() ? baseVersion : entries.back().version; }
    };

    //  What DropUnused found a stretch is needed for.
    struct Use
    {
        uint64_t  lowest    = UINT64_MAX;
        uint64_t  highest   = 0;
        size_t    versions  = 0;
        size_t    forks     = 0;
    };

    using Stretches = std::map<uint64_t, Stretch>;
    using Uses      = std::map<uint64_t, Use>;

    //  The stretch whose versions `version` is among, whether or not it has
    //  that one; the end when the version is before the first.
    Stretches::const_iterator  FindStretch (uint64_t version) const;
    Stretches::iterator        FindStretch (uint64_t version);

    void  FindUses   (std::span<const uint64_t> versions, Uses & outUses) const;
    void  JoinForked (Uses & uses);

    HRESULT  ReadEveryBlock (const AttachedReader & readAttached, WrittenBlocks & outBlocks) const;
    HRESULT  ImportStretch  (StateReader & reader, uint32_t blockCount);

    //  A block number below blockCount, and the block's content.
    static HRESULT  ImportBlock (StateReader & reader, uint32_t blockCount, uint32_t & outBlock, Content & outContent);

    //  By the base version each stretch began at.
    Stretches  m_stretches;
    uint64_t   m_revision = 0;
};
