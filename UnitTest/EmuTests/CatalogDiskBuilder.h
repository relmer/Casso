#pragma once

#include "Pch.h"

#include "../EhmTestHelper.h"
#include "Devices/Disk/FilePath.h"
#include "DiskRunnerFixtures.h"
#include "Machines/Apple2/Common/Dos33Skeleton.h"
#include "Machines/Apple2/Common/Dos33Volume.h"
#include "Machines/Apple2/Common/NibbleFormat.h"
#include "Machines/Apple2/Common/ProDosSkeleton.h"
#include "Machines/Apple2/Common/ProDosVolume.h"





////////////////////////////////////////////////////////////////////////////////
//
//  CatalogDiskBuilder
//
//  Disks with a catalog, built in memory for the disk command tests: a
//  DOS 3.3 disk that starts HELLO and has section headings in its catalog, a
//  ProDOS disk that starts a system program, and a ProDOS master to copy the
//  system from.
//
//  A heading is a catalog entry with no sectors. Its track and sector are
//  past the end of the disk, its type is a locked text file, and its name is
//  the text to print. Backspaces at the start of the name move the text over
//  the type and size. DOS 3.3 can't make such an entry, so the catalog bytes
//  are written here.
//
////////////////////////////////////////////////////////////////////////////////

class CatalogDiskBuilder
{
public:

    //  The DOS 3.3 disk's catalog, counted from 1 as --index counts. The
    //  title and HELLO are unique names, the rule is the name of three
    //  entries, and the blank line is the name of two.
    static constexpr int           kRuleIndex     = 3;
    static constexpr int           kHelloIndex    = 5;
    static constexpr size_t        kSharedEntries = 5;
    static constexpr const char *  kTitle         = "A\b\b\b\b\b\b\b\bUTILITY DISK";
    static constexpr const char *  kRule          = "A\b\b\b\b\b\b\b\b============";
    static constexpr const char *  kBlankLine     = "A\b\b\b\b\b\b\b\b            ";
    static constexpr const char *  kHello         = "HELLO";
    static constexpr const char *  kBinary        = "EDIT.X";

    static constexpr const char *  kKernel        = "PRODOS";
    static constexpr const char *  kBasicSystem   = "BASIC.SYSTEM";
    static constexpr const char *  kFirstSystem   = "MERLIN.SYSTEM";
    static constexpr const char *  kDataFile      = "PARMS";

    //  Where a booted DOS 3.3 reads the name of the program it runs, from the
    //  published layout of DOS.
    static constexpr int           kGreetingTrack  = 1;
    static constexpr int           kGreetingSector = 9;
    static constexpr size_t        kGreetingOffset = 0x75;
    static constexpr size_t        kNameFieldBytes = 30;
    static constexpr Byte          kHighBit        = 0x80;
    static constexpr Byte          kHighSpace      = 0xA0;



    static size_t GetGreetingOffset()
    {
        return Dos33Skeleton::GetSectorOffset (kGreetingTrack, kGreetingSector) + kGreetingOffset;
    }



    static FilePayload MakeFile (Byte type, size_t bytes, Word loadAddress = 0)
    {
        FilePayload  payload;



        payload.bytes          = DiskRunnerFixtures::MakePayload (bytes);
        payload.type           = type;
        payload.loadAddress    = loadAddress;
        payload.hasLoadAddress = loadAddress != 0;

        return payload;
    }



    static void AddDosFile (std::vector<Byte> & ioImage, const char * name, const FilePayload & payload)
    {
        std::vector<Byte>  next;



        AssertSucceeded (Dos33Volume (ioImage).Write (FilePath::Parse (name), payload, next));

        ioImage = std::move (next);
    }



    static void AddProDosFile (std::vector<Byte> & ioImage, const char * name, const FilePayload & payload)
    {
        std::vector<Byte>  next;



        AssertSucceeded (ProDosVolume (ioImage).Write (FilePath::Parse (name), payload, next));

        ioImage = std::move (next);
    }



    //  A heading in the first unused entry of the catalog's first sectors.
    static void AddHeading (std::vector<Byte> & ioImage, const std::string & text)
    {
        for (int sector = DiskRunnerFixtures::kCatalogFirstSector; sector > 0; sector--)
        {
            size_t  first = Dos33Skeleton::GetSectorOffset (DiskRunnerFixtures::kVtocTrack, sector) + DiskRunnerFixtures::kEntryBase;

            for (size_t i = 0; i < kEntriesPerSector; i++)
            {
                size_t  at = first + i * kEntryBytes;

                if (ioImage[at] == 0)
                {
                    ioImage[at]                                   = kNoTrack;
                    ioImage[at + 1]                               = kNoTrack;
                    ioImage[at + DiskRunnerFixtures::kEntOffType] = DiskRunnerFixtures::kLockedBit;
                    PutNameField (ioImage, at + kNameOffset, text);

                    return;
                }
            }
        }

        Microsoft::VisualStudio::CppUnitTestFramework::Assert::Fail (L"the catalog has no unused entry");
    }



    //  A DOS 3.3 disk that starts HELLO. Tracks 0 to 2 aren't empty, as on a
    //  disk with DOS. Its catalog takes more than one sector.
    static std::vector<Byte> MakeDos33()
    {
        std::vector<Byte>  image = DiskRunnerFixtures::MakeBlankDos33Image();



        std::fill_n (image.begin(), kDosSectors * (size_t) NibbleFormat::kSectorByteSize, kDosFiller);
        PutNameField (image, GetGreetingOffset(), kHello);

        AddHeading (image, kTitle);
        AddHeading (image, kRule);
        AddHeading (image, kRule);
        AddHeading (image, kBlankLine);
        AddDosFile (image, kHello,     MakeFile (Dos33Volume::kTypeApplesoft, kHelloBytes));
        AddDosFile (image, kBinary,    MakeFile (Dos33Volume::kTypeBinary, kSmallBytes, kLoadAddress));
        AddHeading (image, kBlankLine);
        AddHeading (image, kRule);
        AddDosFile (image, "SEND",     MakeFile (Dos33Volume::kTypeApplesoft, kSmallBytes));

        return image;
    }



    //  A ProDOS disk that starts MERLIN.SYSTEM.
    static std::vector<Byte> MakeProDos()
    {
        std::vector<Byte>  image = DiskRunnerFixtures::MakeBlankProDosDsk();



        AddProDosFile (image, kKernel,      MakeFile (ProDosVolume::kTypeSystem, kSmallBytes));
        AddProDosFile (image, kDataFile,    MakeFile (ProDosVolume::kTypeBinary, kSmallBytes, kLoadAddress));
        AddProDosFile (image, kFirstSystem, MakeFile (ProDosVolume::kTypeSystem, kSmallBytes));

        return image;
    }



    //  A ProDOS disk with a loader in its boot blocks, PRODOS and
    //  BASIC.SYSTEM, which is all that create --bootable copies.
    static std::vector<Byte> MakeProDosMaster()
    {
        std::vector<Byte>  image = DiskRunnerFixtures::MakeBlankProDosDsk();



        for (int block = 0; block < kBootBlocks; block++)
        {
            for (size_t i = 0; i < (size_t) ProDosSkeleton::kBlockByteSize; i++)
            {
                image[ProDosSkeleton::GetBlockByteOffset (image.size(), block, i)] = GetLoaderByte (block, i);
            }
        }

        AddProDosFile (image, kKernel,      MakeFile (ProDosVolume::kTypeSystem, kKernelBytes));
        AddProDosFile (image, kBasicSystem, MakeFile (ProDosVolume::kTypeSystem, kSmallBytes));

        return image;
    }



    //  A byte of the master's boot blocks, never 0.
    static Byte GetLoaderByte (int block, size_t at)
    {
        return (Byte) (((size_t) block * 101 + at * 7) % 255 + 1);
    }


private:

    static constexpr size_t  kEntriesPerSector = 7;
    static constexpr size_t  kEntryBytes       = 0x23;
    static constexpr size_t  kNameOffset       = 0x03;
    static constexpr Byte    kNoTrack          = 0x7F;
    static constexpr size_t  kDosSectors       = 3 * 16;    // tracks 0 to 2
    static constexpr Byte    kDosFiller        = 0xA9;
    static constexpr int     kBootBlocks       = 2;
    static constexpr size_t  kHelloBytes       = 700;       // with its length, three sectors and a track/sector list
    static constexpr size_t  kSmallBytes       = 300;
    static constexpr size_t  kKernelBytes      = 17000;     // 34 blocks and an index block
    static constexpr Word    kLoadAddress      = 0x6000;



    //  Text in high ASCII, padded with high-ASCII spaces to the width of a
    //  catalog name.
    static void PutNameField (std::vector<Byte> & ioImage, size_t at, const std::string & text)
    {
        for (size_t i = 0; i < kNameFieldBytes; i++)
        {
            ioImage[at + i] = i < text.size() ? (Byte) (text[i] | kHighBit) : kHighSpace;
        }
    }
};
