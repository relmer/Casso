#include "Pch.h"

#include "Shell/LostImageQueue.h"





////////////////////////////////////////////////////////////////////////////////
//
//  LostImageQueue::Add
//
////////////////////////////////////////////////////////////////////////////////

void LostImageQueue::Add (const Image & image)
{
    auto  found = Find (image.isHardDisk, image.slot, image.drive, image.isDiskIi, image.lostId);



    if (found == m_images.end())
    {
        found = m_images.insert (found, image);
    }
    else
    {
        *found = image;
    }

    found->id = ++m_lastId;
}





////////////////////////////////////////////////////////////////////////////////
//
//  LostImageQueue::Remove
//
////////////////////////////////////////////////////////////////////////////////

bool LostImageQueue::Remove (bool isHardDisk, int slot, int drive, bool isDiskIi)
{
    auto  found   = Find (isHardDisk, slot, drive, isDiskIi);
    bool  isFound = found != m_images.end();



    if (isFound)
    {
        m_images.erase (found);
    }

    return isFound;
}





////////////////////////////////////////////////////////////////////////////////
//
//  LostImageQueue::RemoveExact
//
//  A file picker is open between the click and the answer, and the drive can
//  have a later entry by the end of it.
//
////////////////////////////////////////////////////////////////////////////////

void LostImageQueue::RemoveExact (const Image & image)
{
    std::erase_if (m_images, [&image] (const Image & entry) { return entry.id == image.id; });
}





////////////////////////////////////////////////////////////////////////////////
//
//  LostImageQueue::Clear
//
////////////////////////////////////////////////////////////////////////////////

void LostImageQueue::Clear()
{
    std::erase_if (m_images, [] (const Image & entry) { return entry.lostId == 0; });
}





////////////////////////////////////////////////////////////////////////////////
//
//  LostImageQueue::Find
//
////////////////////////////////////////////////////////////////////////////////

std::vector<LostImageQueue::Image>::iterator LostImageQueue::Find (bool isHardDisk, int slot, int drive, bool isDiskIi, uint64_t lostId)
{
    return std::find_if (m_images.begin(), m_images.end(), [isHardDisk, slot, drive, isDiskIi, lostId] (const Image & image)
    {
        return image.isHardDisk == isHardDisk && image.isDiskIi == isDiskIi && image.lostId == lostId && image.slot == slot && image.drive == drive;
    });
}
