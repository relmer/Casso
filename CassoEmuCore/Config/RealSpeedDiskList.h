#pragma once

#include "Pch.h"

class JsonValue;





////////////////////////////////////////////////////////////////////////////////
//
//  RealSpeedDiskEntry
//
//  One disk set to load at real speed: its file's path and the SHA-256 of its
//  bytes when it was last seen.
//
////////////////////////////////////////////////////////////////////////////////

struct RealSpeedDiskEntry
{
    std::string  path;
    std::string  sha256;
};





////////////////////////////////////////////////////////////////////////////////
//
//  RealSpeedDiskList
//
//  The disks that load at real speed while fast floppies are on. A disk
//  matches an entry by its path or by its contents, so a mark survives a
//  moved file and a file the guest wrote to, but not both at once. A match
//  updates the entry to the disk as it is now.
//
//  Read on the CPU thread at each mount and changed on the UI thread, so
//  every member takes the lock.
//
////////////////////////////////////////////////////////////////////////////////

class RealSpeedDiskList
{
public:
    bool                             Match      (const std::string & path, const std::string & sha256);
    bool                             IsMarked   (const std::string & path, const std::string & sha256) const;
    void                             SetMarked  (const std::string & path, const std::string & sha256, bool isMarked);
    std::vector<RealSpeedDiskEntry>  GetEntries () const;
    void                             SetEntries (std::vector<RealSpeedDiskEntry> entries);

    static JsonValue  EntriesToJson   (const std::vector<RealSpeedDiskEntry> & entries);
    static void       EntriesFromJson (const JsonValue & array, std::vector<RealSpeedDiskEntry> & outEntries);

private:
    static constexpr size_t  kNotFound = SIZE_MAX;

    size_t  FindLocked (const std::string & path, const std::string & sha256) const;

    mutable std::mutex               m_lock;
    std::vector<RealSpeedDiskEntry>  m_entries;
};
