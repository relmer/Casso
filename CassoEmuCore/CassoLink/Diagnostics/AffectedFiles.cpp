#include "Pch.h"

#include "CassoLink/Diagnostics/AffectedFiles.h"
#include "CassoLink/Diagnostics/ReadTestData.h"
#include "Core/TextEncoding.h"
#include "Devices/Disk/Inspector/FileMap/FileMap.h"
#include "Devices/Disk/Inspector/FileMap/SectorSource.h"





////////////////////////////////////////////////////////////////////////////////
//
//  SectorOwners::Encode
//
////////////////////////////////////////////////////////////////////////////////

void SectorOwners::Encode (std::vector<Byte> & ioBytes) const
{
    ioBytes.push_back (isKnown ? 1 : 0);
    ioBytes.push_back ((Byte) (files.size() & 0xFF));
    ioBytes.push_back ((Byte) (files.size() >> 8));

    for (const std::string & file : files)
    {
        AppendText (file, ioBytes);
    }

    for (Word owner : owners)
    {
        ioBytes.push_back ((Byte) (owner & 0xFF));
        ioBytes.push_back ((Byte) (owner >> 8));
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  SectorOwners::Decode
//
////////////////////////////////////////////////////////////////////////////////

HRESULT SectorOwners::Decode (std::span<const Byte> bytes, size_t & ioAt)
{
    static constexpr size_t  kFixedBytes = 3;
    HRESULT                  hr          = S_OK;
    size_t                   count       = 0;
    bool                     hasCount    = bytes.size() >= ioAt + kFixedBytes;
    bool                     hasText     = false;
    bool                     hasOwners   = false;
    bool                     isValid     = true;



    CBREx (hasCount, HRESULT_FROM_WIN32 (ERROR_INVALID_DATA));

    isKnown  = bytes[ioAt] != 0;
    count    = (size_t) bytes[ioAt + 1] | ((size_t) bytes[ioAt + 2] << 8);
    ioAt    += kFixedBytes;

    files.clear();

    for (size_t index = 0; index < count; index++)
    {
        std::string  file;

        hasText = TryReadText (bytes, ioAt, file);
        CBREx (hasText, HRESULT_FROM_WIN32 (ERROR_INVALID_DATA));

        files.push_back (file);
    }

    hasOwners = bytes.size() >= ioAt + 2 * kSectorCount;
    CBREx (hasOwners, HRESULT_FROM_WIN32 (ERROR_INVALID_DATA));

    for (Word & owner : owners)
    {
        owner    = (Word) (bytes[ioAt] | (bytes[ioAt + 1] << 8));
        ioAt    += 2;
        isValid  = isValid && (owner >= kFirstUse || owner < files.size());
    }

    CBREx (isValid, HRESULT_FROM_WIN32 (ERROR_INVALID_DATA));

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  SectorOwners::AppendText
//
////////////////////////////////////////////////////////////////////////////////

void SectorOwners::AppendText (const std::string & text, std::vector<Byte> & ioBytes)
{
    size_t  length = (std::min) (text.size(), (size_t) UINT8_MAX);



    ioBytes.push_back ((Byte) length);
    ioBytes.insert    (ioBytes.end(), text.begin(), text.begin() + (ptrdiff_t) length);
}





////////////////////////////////////////////////////////////////////////////////
//
//  SectorOwners::TryReadText
//
////////////////////////////////////////////////////////////////////////////////

bool SectorOwners::TryReadText (std::span<const Byte> bytes, size_t & ioAt, std::string & outText)
{
    size_t  length  = ioAt < bytes.size() ? bytes[ioAt] : 0;
    bool    isWhole = ioAt < bytes.size() && ioAt + 1 + length <= bytes.size();



    if (isWhole)
    {
        std::span<const Byte>  text = bytes.subspan (ioAt + 1, length);

        outText.assign (text.begin(), text.end());
        ioAt += 1 + length;
    }

    return isWhole;
}





////////////////////////////////////////////////////////////////////////////////
//
//  AffectedFiles::FindOwners
//
//  A sector in more than one file is given to the first, and a folder's
//  sectors to the folder, which is one of the files. A disk with no file
//  system the map reads, or with a catalog that is cut short, has no known
//  owners.
//
////////////////////////////////////////////////////////////////////////////////

SectorOwners AffectedFiles::FindOwners (const SectorList & sectors)
{
    auto                  analysis = std::make_unique<DiskAnalysis>();
    SectorOwners          found;
    std::vector<FileMap>  maps;
    bool                  isMapped = false;



    {
        SectorSource  source (*analysis);

        for (size_t at = 0; at < sectors.size(); at++)
        {
            if (sectors[at] != nullptr)
            {
                source.SetPhysical ((int) at / NibbleFormat::kSectorsPerTrack, (int) at % NibbleFormat::kSectorsPerTrack, sectors[at]);
            }
        }

        maps = FileMapBuilder::Build (source, NibbleFormat::kDefaultVolume);
    }

    isMapped = !maps.empty() && maps[0].fileSystem != MapFileSystem::None && maps[0].isCatalogComplete && maps[0].files.size() < SectorOwners::kFirstUse;

    if (!isMapped)
    {
        return found;
    }

    const FileMap  & map = maps[0];
    std::vector<int>  places (map.files.size(), -1);

    found.isKnown    = true;
    found.volumeName = TextEncoding::WideToUtf8 (map.volumeName);

    for (size_t file = 0; file < map.files.size(); file++)
    {
        if (!map.files[file].isDeleted)
        {
            places[file] = (int) found.files.size();
            found.files.push_back (TextEncoding::WideToUtf8 (map.files[file].path));
        }
    }

    for (size_t at = 0; at < found.owners.size(); at++)
    {
        int   half  = 0;
        int   cell  = map.GetCellOf ((int) at / NibbleFormat::kSectorsPerTrack, (int) at % NibbleFormat::kSectorsPerTrack, half);
        Word  owner = SectorOwners::kFree;

        if (cell < 0 || cell >= (int) map.cells.size())
        {
            continue;
        }

        switch (map.cells[(size_t) cell].role)
        {
            case SectorRole::BootArea:             owner = SectorOwners::kBoot;     break;
            case SectorRole::VtocOrKeyBlock:
            case SectorRole::CatalogOrDirectory:
            case SectorRole::UnusedCatalogSector:  owner = SectorOwners::kCatalog;  break;
            case SectorRole::VolumeBitmap:         owner = SectorOwners::kFreeMap;  break;
            case SectorRole::AllocatedUnowned:     owner = SectorOwners::kUnknown;  break;
            default:                               break;
        }

        for (int file : map.cells[(size_t) cell].owners)
        {
            if (owner == SectorOwners::kFree && file >= 0 && file < (int) places.size() && places[(size_t) file] >= 0)
            {
                owner = (Word) places[(size_t) file];
            }
        }

        found.owners[at] = owner;
    }

    return found;
}





////////////////////////////////////////////////////////////////////////////////
//
//  AffectedFiles::Find
//
////////////////////////////////////////////////////////////////////////////////

AffectedFiles::Result AffectedFiles::Find (const SectorOwners & owners, const ClassList & classes)
{
    Result                     result;
    std::vector<AffectedFile>  files (owners.files.size());



    result.isKnown = owners.isKnown;

    for (size_t at = 0; at < classes.size(); at++)
    {
        bool  isUnreadable = classes[at] == ReadClass::Unreadable;
        bool  isWeak       = classes[at] == ReadClass::Weak;
        Word  owner        = owners.owners[at];

        if (!isUnreadable && !isWeak)
        {
            continue;
        }

        if (owner < files.size())
        {
            files[owner].unreadable += isUnreadable ? 1 : 0;
            files[owner].weak       += isWeak ? 1 : 0;
        }
        else
        {
            result.catalogErrors += owner == SectorOwners::kCatalog ? 1 : 0;
            result.freeMapErrors += owner == SectorOwners::kFreeMap ? 1 : 0;
            result.bootErrors    += owner == SectorOwners::kBoot    ? 1 : 0;
            result.freeErrors    += owner == SectorOwners::kFree    ? 1 : 0;
        }
    }

    for (size_t file = 0; file < files.size(); file++)
    {
        if (files[file].unreadable + files[file].weak > 0)
        {
            files[file].name = owners.files[file];
            result.files.push_back (files[file]);
        }
    }

    return result;
}





