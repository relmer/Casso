#include "Pch.h"

#include "Shell/LostImageQueue.h"





////////////////////////////////////////////////////////////////////////////////
//
//  LostImageQueue::Add
//
////////////////////////////////////////////////////////////////////////////////

void LostImageQueue::Add (const Image & image)
{
    auto  found = Find (image.isHardDisk, image.slot, image.drive);



    if (found == m_images.end())
    {
        m_images.push_back (image);
    }
    else
    {
        *found = image;
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  LostImageQueue::Remove
//
////////////////////////////////////////////////////////////////////////////////

bool LostImageQueue::Remove (bool isHardDisk, int slot, int drive)
{
    auto  found   = Find (isHardDisk, slot, drive);
    bool  isFound = found != m_images.end();



    if (isFound)
    {
        m_images.erase (found);
    }

    return isFound;
}





////////////////////////////////////////////////////////////////////////////////
//
//  LostImageQueue::Find
//
////////////////////////////////////////////////////////////////////////////////

std::vector<LostImageQueue::Image>::iterator LostImageQueue::Find (bool isHardDisk, int slot, int drive)
{
    return std::find_if (m_images.begin(), m_images.end(), [isHardDisk, slot, drive] (const Image & image)
    {
        return image.isHardDisk == isHardDisk && image.slot == slot && image.drive == drive;
    });
}
