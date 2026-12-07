#include "Pch.h"

#include "Devices/Disk/Containers/ImageContainer.h"
#include "Devices/Disk/Partitions/PartitionAccess.h"
#include "Machines/Apple2/Common/NibbleFormat.h"





////////////////////////////////////////////////////////////////////////////////
//
//  IsPartitionStep
//
//  True when the path's last part is a partition of a hard disk image, such
//  as `#13.po`.
//
////////////////////////////////////////////////////////////////////////////////

static bool IsPartitionStep (const std::string & path)
{
    size_t  separator = path.find_last_of ("|/\\");
    int     index     = 0;



    return PartitionAccess::TryParseStepName ((separator == std::string::npos) ? path : path.substr (separator + 1), index);
}





////////////////////////////////////////////////////////////////////////////////
//
//  ImageContainer::GetKind
//
//  `.hdv`, `.sider`, `.img` and `.iso` are raw blocks at any size; a `.po`, `.do` or
//  `.dsk` is raw blocks only when it is larger than a floppy, and a 140K one
//  is left to the emulator's formats. A hard disk's ProDOS partition is raw
//  blocks at any size but a floppy's. A `.chd` is a MAME CHD file.
//
////////////////////////////////////////////////////////////////////////////////

ImageContainerKind ImageContainer::GetKind (const std::string & path, size_t fileBytes)
{
    std::string  extension = std::filesystem::path (path).extension().string();
    bool         isFloppy  = fileBytes <= (size_t) NibbleFormat::kImageByteSize;



    std::transform (extension.begin(), extension.end(), extension.begin(),
                    [] (char c) { return (char) std::tolower ((unsigned char) c); });

    if (extension == ".2mg" || extension == ".2img")
    {
        return ImageContainerKind::TwoImg;
    }

    if (extension == ".dc" || extension == ".dc42" || extension == ".image")
    {
        return ImageContainerKind::DiskCopy42;
    }

    if (extension == ".shk" || extension == ".bxy" || extension == ".bny" || extension == ".bqy" || extension == ".sea" || extension == ".bse" || extension == ".qq" || extension == ".acu")
    {
        return ImageContainerKind::Archive;
    }

    if (extension == ".wav" || extension == ".mp3" || extension == ".ogg")
    {
        return ImageContainerKind::TapeRecording;
    }

    if (extension == ".sdk")
    {
        return ImageContainerKind::ShrinkItDisk;
    }

    if (extension == ".gz")
    {
        return ImageContainerKind::Gzip;
    }

    if (extension == ".chd")
    {
        return ImageContainerKind::Chd;
    }

    if (extension == ".hdv" || extension == ".sider" || extension == ".img" || extension == ".iso")
    {
        return ImageContainerKind::Blocks;
    }

    if (!isFloppy && (extension == ".po" || extension == ".do" || extension == ".dsk"))
    {
        return ImageContainerKind::Blocks;
    }

    if (extension == ".po" && fileBytes != 0 && fileBytes != (size_t) NibbleFormat::kImageByteSize && IsPartitionStep (path))
    {
        return ImageContainerKind::Blocks;
    }

    return ImageContainerKind::None;
}





////////////////////////////////////////////////////////////////////////////////
//
//  ImageContainer::IsListedExtension
//
//  The extensions, lower case and without the dot, that a folder lists as
//  disk images. `.img` and `.iso` are opened by the command-line tool but
//  aren't listed, since most files with them on a PC are PC disk images.
//
////////////////////////////////////////////////////////////////////////////////

bool ImageContainer::IsListedExtension (const std::string & extension)
{
    static constexpr const char *  kpszListed[] = { "d13", "hdv", "sider", "chd", "2mg", "2img", "dc", "dc42", "image", "shk", "sdk", "bxy", "bny", "bqy", "sea", "bse", "qq", "acu", "wav", "mp3", "ogg" };



    return std::any_of (std::begin (kpszListed), std::end (kpszListed),
                        [&] (const char * listed) { return extension == listed; });
}