#include "Pch.h"

#include "Devices/Disk/DriveImageRule.h"
#include "Devices/Disk/Inspector/Blocks/BlockImageFile.h"





////////////////////////////////////////////////////////////////////////////////
//
//  DriveImageRule::Accepts
//
//  A Disk II loads sector, nibble and WOZ images, and a 2IMG file of any of
//  its payload formats, but no Disk Copy container and no block image with
//  neither. The 3.5-inch drives are one mechanism, which takes
//  a 3.5-inch WOZ and an 800- or 1,600-block image in any block container.
//  A hard disk takes blocks up to its capacity, except a floppy's size,
//  which the classifier has already made a floppy.
//
////////////////////////////////////////////////////////////////////////////////

bool DriveImageRule::Accepts (const ReceivingDrive & drive, const ImageClass & imageClass)
{
    ImageLayout  layout   = imageClass.layout;
    bool         isDiskII = layout == ImageLayout::Sector || layout == ImageLayout::Nibble || layout == ImageLayout::Woz || layout == ImageLayout::TwoImg;
    bool         isBlocks = layout == ImageLayout::Raw || layout == ImageLayout::TwoImg || layout == ImageLayout::DiskCopy42;



    if (!imageClass.IsClassified())
    {
        return false;
    }

    switch (drive.kind)
    {
        case ReceivingDriveKind::Floppy525:
        {
            return imageClass.formFactor == ImageFormFactor::Floppy525 && isDiskII;
        }

        case ReceivingDriveKind::Apple35:
        case ReceivingDriveKind::UniDisk35:
        {
            return imageClass.formFactor == ImageFormFactor::Floppy35;
        }

        case ReceivingDriveKind::HardDisk:
        {
            bool  isKind = imageClass.formFactor == ImageFormFactor::HardDisk || drive.isRealDrive;

            return isKind && isBlocks && imageClass.blockCount <= drive.maxBlocks;
        }

        case ReceivingDriveKind::Recorder:
        {
            return imageClass.formFactor == ImageFormFactor::Tape;
        }
    }

    return false;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveImageRule::GetAcceptedText
//
////////////////////////////////////////////////////////////////////////////////

std::wstring DriveImageRule::GetAcceptedText (const ReceivingDrive & drive)
{
    ImageClass  capacity;



    switch (drive.kind)
    {
        case ReceivingDriveKind::Floppy525:
        {
            return L"5.25-inch disk images";
        }

        case ReceivingDriveKind::Apple35:
        case ReceivingDriveKind::UniDisk35:
        {
            return L"400K and 800K disk images";
        }

        case ReceivingDriveKind::HardDisk:
        {
            capacity.status         = ImageStatus::Classified;
            capacity.formFactor     = ImageFormFactor::HardDisk;
            capacity.formattedBytes = (uint64_t) drive.maxBlocks * BlockImageFile::kBlockBytes;

            return std::format (L"Hard disk images up to {}", ImageClassifier::FormatSize (capacity));
        }

        case ReceivingDriveKind::Recorder:
        {
            return L"Tape recordings";
        }
    }

    return std::wstring();
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveImageRule::GetAcceptedTerms
//
////////////////////////////////////////////////////////////////////////////////

std::vector<std::wstring> DriveImageRule::GetAcceptedTerms (const ReceivingDrive & drive)
{
    ImageClass  capacity;



    switch (drive.kind)
    {
        case ReceivingDriveKind::Floppy525:
        {
            return { L"5.25\"", L"140K" };
        }

        case ReceivingDriveKind::Apple35:
        case ReceivingDriveKind::UniDisk35:
        {
            return { L"3.5\"", L"400K", L"800K" };
        }

        case ReceivingDriveKind::HardDisk:
        {
            capacity.status         = ImageStatus::Classified;
            capacity.formFactor     = ImageFormFactor::HardDisk;
            capacity.formattedBytes = (uint64_t) drive.maxBlocks * BlockImageFile::kBlockBytes;

            return { L"Hard disk", std::format (L"Up to {}", ImageClassifier::FormatSize (capacity)) };
        }

        case ReceivingDriveKind::Recorder:
        {
            return { L"Tape recordings" };
        }
    }

    return {};
}
