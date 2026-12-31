#pragma once

#include "Pch.h"

#include "Machines/Apple2/Common/NibbleFormat.h"

enum class ReadClass : Byte;





////////////////////////////////////////////////////////////////////////////////
//
//  SectorOwners
//
//  What each physical sector of a disk is for: a file, by its place in
//  `files`, or one of the other uses below. isKnown is clear for a disk whose
//  catalog can't be read, and every sector's owner is then Unknown. Encode
//  doesn't write the volume name.
//
////////////////////////////////////////////////////////////////////////////////

struct SectorOwners
{
    static constexpr size_t  kSectorCount = (size_t) NibbleFormat::kTrackCount * NibbleFormat::kSectorsPerTrack;

    static constexpr Word    kUnknown     = 0xFFFF;
    static constexpr Word    kFree        = 0xFFFE;
    static constexpr Word    kCatalog     = 0xFFFD;
    static constexpr Word    kFreeMap     = 0xFFFC;
    static constexpr Word    kBoot        = 0xFFFB;
    static constexpr Word    kFirstUse    = kBoot;

    SectorOwners() { owners.fill (kUnknown); }

    std::array<Word, kSectorCount>  owners;
    std::vector<std::string>        files;
    std::string                     volumeName;
    bool                            isKnown = false;

    //  Encode adds the owners to the end of `ioBytes`, and Decode reads them
    //  at `ioAt`, which it moves past them.
    void     Encode (std::vector<Byte> & ioBytes) const;
    HRESULT  Decode (std::span<const Byte> bytes, size_t & ioAt);

    //  A text of up to 255 UTF-8 bytes, after its length.
    static void  AppendText  (const std::string & text, std::vector<Byte> & ioBytes);
    static bool  TryReadText (std::span<const Byte> bytes, size_t & ioAt, std::string & outText);
};





////////////////////////////////////////////////////////////////////////////////
//
//  AffectedFile
//
////////////////////////////////////////////////////////////////////////////////

struct AffectedFile
{
    std::string  name;
    int          unreadable = 0;
    int          weak       = 0;
};





////////////////////////////////////////////////////////////////////////////////
//
//  AffectedFiles
//
//  The files of a disk, and which of them have sectors that didn't read well.
//
//  FindOwners reads the file system from the sectors that have data, through
//  the map the disk inspector uses. A null pointer in `sectors` is a sector
//  with no data. The catalog's sectors have to be readable for the owners to
//  be known.
//
//  The list is of files with an unreadable or weak sector, in catalog order.
//  The catalog, the free-space map, and the boot area are counted apart.
//
////////////////////////////////////////////////////////////////////////////////

class AffectedFiles
{
public:
    static constexpr size_t  kSectorCount = SectorOwners::kSectorCount;

    using SectorList = std::array<const Byte *, kSectorCount>;
    using ClassList  = std::array<ReadClass, kSectorCount>;

    struct Result
    {
        std::vector<AffectedFile>  files;
        int                        catalogErrors = 0;
        int                        freeMapErrors = 0;
        int                        bootErrors    = 0;
        int                        freeErrors    = 0;
        bool                       isKnown       = false;

        bool  IsOnlyFreeSpace () const { return isKnown && files.empty() && catalogErrors + freeMapErrors + bootErrors == 0; }
    };

    static SectorOwners  FindOwners (const SectorList & sectors);
    static Result        Find       (const SectorOwners & owners, const ClassList & classes);
};

