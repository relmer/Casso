#pragma once

#include "Pch.h"

#include "CassoExplorer/Model/IRosterWriteTarget.h"

class DiskOperations;





////////////////////////////////////////////////////////////////////////////////
//
//  ImageSectorsTarget
//
//  A whole disk image as the file a character editor writes. The bytes are
//  the disk's sectors, as DiskOperations::ReadRawSectors returns them. Create
//  one for each time the editor opens.
//
////////////////////////////////////////////////////////////////////////////////

class ImageSectorsTarget : public IRosterWriteTarget
{
public:
    //  Returns the local time, for the backup copy's file name.
    using GetNowFn = std::function<std::chrono::local_seconds()>;

    ImageSectorsTarget (DiskOperations & operations, std::string image, GetNowFn getNow);

    bool     IsSameFile (std::span<const Byte> sectors) override;
    Outcome  Write      (std::span<const Byte> sectors) override;

private:
    DiskOperations  & m_operations;
    std::string       m_image;
    GetNowFn          m_getNow;
    bool              m_backedUp   = false;
};
