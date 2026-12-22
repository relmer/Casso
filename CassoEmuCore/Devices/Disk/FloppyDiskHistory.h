#pragma once

#include "Pch.h"





////////////////////////////////////////////////////////////////////////////////
//
//  FloppyDiskHistory
//
//  The last two disks seen in each floppy drive, so a drive menu can offer
//  the one that came out. A drive is a (slot, drive) pair. Paths compare the
//  way MountedImageState::IsSamePath compares them.
//
////////////////////////////////////////////////////////////////////////////////

class FloppyDiskHistory
{
public:
    void         Observe              (int slot, int drive, const std::string & path);
    std::string  GetSwapCandidate     (int slot, int drive, const std::string & mountedPath) const;

private:
    struct Entry
    {
        std::string  current;
        std::string  previous;
    };

    std::map<std::pair<int, int>, Entry>  m_entries;
};
