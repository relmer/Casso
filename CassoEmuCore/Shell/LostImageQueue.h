#pragma once

#include "Pch.h"





////////////////////////////////////////////////////////////////////////////////
//
//  LostImageQueue
//
//  The hard disks and 3.5-inch disks that are only in memory. There is one
//  infobar, so it is about the first disk in the queue until the user saves the
//  disk or closes the infobar, and then about the next one. A drive has one
//  entry.
//
////////////////////////////////////////////////////////////////////////////////

class LostImageQueue
{
public:
    struct Image
    {
        bool         isHardDisk  = true;
        int          slot        = 0;
        int          drive       = 0;
        std::string  path;
        bool         isFileNewer = false;       // the file has writes from later in the machine's history
    };

    //  In place of the drive's earlier entry, or else last.
    void           Add      (const Image & image);

    //  True when the drive had an entry.
    bool           Remove   (bool isHardDisk, int slot, int drive);
    void           Clear    ()       { m_images.clear(); }

    bool           IsEmpty  () const { return m_images.empty(); }
    const Image  & GetFirst () const { return m_images.front(); }

private:
    std::vector<Image>::iterator  Find (bool isHardDisk, int slot, int drive);

    std::vector<Image>  m_images;
};
