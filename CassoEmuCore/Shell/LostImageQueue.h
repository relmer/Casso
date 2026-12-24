#pragma once

#include "Pch.h"

#include "Devices/Disk/ChangePrompt.h"





////////////////////////////////////////////////////////////////////////////////
//
//  LostImageQueue
//
//  The disks that are only in memory, or have changes that are. There is one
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
        bool          isHardDisk  = true;
        int           slot        = 0;
        int           drive       = 0;
        std::string   path;
        bool          isFileNewer = false;       // the file has writes from later in the machine's history
        bool          isDiskIi    = false;       // a 5.25-inch disk, with its question in `prompt`
        ChangePrompt  prompt;
    };

    //  In place of the drive's earlier entry, or else last.
    void           Add      (const Image & image);

    //  True when the drive had an entry.
    bool           Remove   (bool isHardDisk, int slot, int drive, bool isDiskIi = false);
    void           Clear    ()       { m_images.clear(); }

    bool           IsEmpty  () const { return m_images.empty(); }
    const Image  & GetFirst () const { return m_images.front(); }

private:
    std::vector<Image>::iterator  Find (bool isHardDisk, int slot, int drive, bool isDiskIi);

    std::vector<Image>  m_images;
};
