#pragma once

#include "Pch.h"

#include "../EhmTestHelper.h"
#include "Devices/Disk/BlockImage.h"
#include "Devices/Disk/FilePath.h"
#include "Devices/Disk/Inspector/Blocks/BlockMapBuilder.h"
#include "Machines/Apple2/Common/HfsWriter.h"
#include "Machines/Apple2/Common/PascalVolume.h"
#include "Machines/Apple2/Common/ProDosSkeleton.h"
#include "Machines/Apple2/Common/ProDosVolume.h"
#include "Machines/Apple2/Common/VolumeTypes.h"





////////////////////////////////////////////////////////////////////////////////
//
//  TestFileSystem / TestVolumeSpec
//
//  The file systems a test volume is built in, and how one volume differs
//  from another: BETA's length, ALPHA's type (ProDOS's aux type, Pascal's
//  kind, HFS's Finder information) and date, BETA written ahead of ALPHA so
//  both are at other blocks, and a third file, GAMMA.
//
////////////////////////////////////////////////////////////////////////////////

enum class TestFileSystem
{
    ProDos,
    Pascal,
    Hfs,
};


struct TestVolumeSpec
{
    static constexpr Word  kDate = 0x5A21;

    size_t  betaBytes   = 3000;
    bool    isAlternate = false;
    Word    alphaDate   = kDate;
    bool    isReversed  = false;
    bool    hasGamma    = false;
};





////////////////////////////////////////////////////////////////////////////////
//
//  BlockVolumeBuilder
//
//  ProDOS, Pascal and HFS volumes in memory for the block inspector's tests,
//  each with the files ALPHA and BETA, and a ProDOS extended file written
//  byte by byte, since no writer makes one. Each byte of a file is its seed
//  plus the number of the block it is in, so a block's first byte
//  identifies it.
//
////////////////////////////////////////////////////////////////////////////////

class BlockVolumeBuilder
{
public:
    static constexpr size_t    kBlockBytes   = 512;
    static constexpr size_t    k800KBlocks   = 1600;
    static constexpr size_t    kPascalBlocks = 280;
    static constexpr size_t    kAlphaBytes   = 300;
    static constexpr size_t    kGammaBytes   = 100;
    static constexpr Byte      kAlphaSeed    = 0x10;
    static constexpr Byte      kBetaSeed     = 0x40;
    static constexpr Byte      kGammaSeed    = 0x70;
    static constexpr Word      kLoadAddress  = 0x2000;
    static constexpr Word      kOtherAddress = 0x3000;
    static constexpr Word      kTime         = 0x0C1E;
    static constexpr uint32_t  kPascalFirst  = 6;

    //  The bytes ALPHA's Finder information starts with on HFS, to find
    //  its catalog record by.
    static constexpr std::array<Byte, 8>  kAlphaFinder = { 'A', 'L', 'P', 'H', 'T', 'E', 'S', 'T' };

    static vector<Byte> Make (TestFileSystem fileSystem, const TestVolumeSpec & spec = {})
    {
        switch (fileSystem)
        {
            case TestFileSystem::ProDos:
                return MakeProDos (spec);

            case TestFileSystem::Pascal:
                return MakePascal (spec);

            default:
                return MakeHfs (spec);
        }
    }


    static BlockMap Map (const vector<Byte> & bytes)
    {
        BlockImage  image (bytes);
        BlockMap    map;



        BlockMapBuilder::Build (image, map);

        return map;
    }


    static int FindFile (const BlockMap & map, const std::wstring & path)
    {
        auto  found = std::find (map.files.begin(), map.files.end(), path);



        Microsoft::VisualStudio::CppUnitTestFramework::Assert::IsTrue (found != map.files.end(), (L"no file " + path).c_str());

        return (int) (found - map.files.begin());
    }


    static FilePayload MakePayload (size_t bytes, Byte seed, Word date = TestVolumeSpec::kDate)
    {
        FilePayload  payload;



        payload.bytes.resize (bytes);

        for (size_t i = 0; i < bytes; i++)
        {
            payload.bytes[i] = (Byte) (seed + i / kBlockBytes);
        }

        payload.type           = ProDosVolume::kTypeBinary;
        payload.loadAddress    = kLoadAddress;
        payload.hasLoadAddress = true;
        payload.createdDate    = date;
        payload.createdTime    = kTime;
        payload.modifiedDate   = date;
        payload.modifiedTime   = kTime;
        payload.hasDates       = true;

        return payload;
    }


    //  The first place `pattern` is in `bytes`, or SIZE_MAX.
    static size_t FindBytes (const vector<Byte> & bytes, std::span<const Byte> pattern)
    {
        auto  found = std::search (bytes.begin(), bytes.end(), pattern.begin(), pattern.end());



        return found == bytes.end() ? SIZE_MAX : (size_t) (found - bytes.begin());
    }


    static vector<Byte> MakeProDos (const TestVolumeSpec & spec)
    {
        vector<Byte>  buffer (k800KBlocks * kBlockBytes, 0);
        FilePayload   alpha  = MakePayload (kAlphaBytes, kAlphaSeed, spec.alphaDate);
        FilePayload   beta   = MakePayload (spec.betaBytes, kBetaSeed);



        AssertSucceeded (ProDosSkeleton::Write (buffer, "BLOCKS"));

        alpha.loadAddress = spec.isAlternate ? kOtherAddress : kLoadAddress;

        WriteProDos (buffer, spec.isReversed ? "BETA" : "ALPHA", spec.isReversed ? beta : alpha);
        WriteProDos (buffer, spec.isReversed ? "ALPHA" : "BETA", spec.isReversed ? alpha : beta);

        if (spec.hasGamma)
        {
            WriteProDos (buffer, "GAMMA", MakePayload (kGammaBytes, kGammaSeed));
        }

        return buffer;
    }


    static void WriteProDos (vector<Byte> & ioBuffer, LPCSTR path, const FilePayload & payload)
    {
        vector<Byte>  next;



        AssertSucceeded (ProDosVolume (ioBuffer).Write (FilePath::Parse (path), payload, next));

        ioBuffer = next;
    }


    static vector<Byte> MakeHfs (const TestVolumeSpec & spec)
    {
        vector<Byte>  image;
        FilePayload   alpha = MakePayload (kAlphaBytes, kAlphaSeed);
        FilePayload   beta  = MakePayload (spec.betaBytes, kBetaSeed);



        AssertSucceeded (HfsWriter::Format (image, k800KBlocks, "Untitled"));

        alpha.finderInfo.assign (BlockFileEntry::kFinderInfoBytes, 0);
        std::copy (kAlphaFinder.begin(), kAlphaFinder.end(), alpha.finderInfo.begin());
        alpha.finderInfo.back() = spec.isAlternate ? 1 : 0;

        AssertSucceeded (HfsWriter::Write (image, FilePath::Parse (spec.isReversed ? "BETA" : "ALPHA"), spec.isReversed ? beta : alpha));
        AssertSucceeded (HfsWriter::Write (image, FilePath::Parse (spec.isReversed ? "ALPHA" : "BETA"), spec.isReversed ? alpha : beta));

        if (spec.hasGamma)
        {
            AssertSucceeded (HfsWriter::Write (image, FilePath::Parse ("GAMMA"), MakePayload (kGammaBytes, kGammaSeed)));
        }

        return image;
    }


    static vector<Byte> MakePascal (const TestVolumeSpec & spec)
    {
        constexpr uint32_t  kVolumeEnd = 6;

        vector<Byte>  image      (kPascalBlocks * kBlockBytes, 0);
        uint32_t      alphaCount = 1;
        uint32_t      betaCount  = (uint32_t) ((spec.betaBytes + kBlockBytes - 1) / kBlockBytes);
        uint32_t      alphaAt    = spec.isReversed ? kPascalFirst + betaCount : kPascalFirst;
        uint32_t      betaAt     = spec.isReversed ? kPascalFirst : kPascalFirst + alphaCount;
        Byte          kind       = spec.isAlternate ? PascalVolume::kKindText : PascalVolume::kKindData;



        PutWord (image, 2 * kBlockBytes + 2, kVolumeEnd);
        PutName (image, 2 * kBlockBytes + 6, "PASCAL");
        PutWord (image, 2 * kBlockBytes + 14, (Word) kPascalBlocks);

        AddPascalFile (image, spec.isReversed ? 2 : 1, "ALPHA", alphaAt, alphaCount, kAlphaBytes, kind, spec.alphaDate, kAlphaSeed);
        AddPascalFile (image, spec.isReversed ? 1 : 2, "BETA", betaAt, betaCount, spec.betaBytes - (betaCount - 1) * kBlockBytes, PascalVolume::kKindData, TestVolumeSpec::kDate, kBetaSeed);

        if (spec.hasGamma)
        {
            AddPascalFile (image, 3, "GAMMA", kPascalFirst + alphaCount + betaCount, 1, kGammaBytes, PascalVolume::kKindData, TestVolumeSpec::kDate, kGammaSeed);
        }

        return image;
    }


    //  An entry in the directory's slot and the file's blocks, each byte its
    //  seed plus its block's number in the file.
    static void AddPascalFile (vector<Byte> & image, uint32_t slot, LPCSTR name, uint32_t first, uint32_t count, size_t lastBytes, Byte kind, Word date, Byte seed)
    {
        constexpr size_t  kEntryBytes = 26;

        size_t  at = 2 * kBlockBytes + slot * kEntryBytes;



        PutWord (image, at, (Word) first);
        PutWord (image, at + 2, (Word) (first + count));
        PutWord (image, at + 4, kind);
        PutName (image, at + 6, name);
        PutWord (image, at + 22, (Word) lastBytes);
        PutWord (image, at + 24, date);
        PutWord (image, 2 * kBlockBytes + 16, (Word) std::max<uint32_t> (slot, image[2 * kBlockBytes + 16]));

        for (uint32_t block = 0; block < count; block++)
        {
            std::fill_n (image.begin() + (ptrdiff_t) ((first + block) * kBlockBytes), kBlockBytes, (Byte) (seed + block));
        }
    }


    //  A ProDOS extended file at `key` in the volume directory: its key
    //  block, a seedling data fork in the block after it, and a sapling
    //  resource fork, its index block and then its data blocks.
    static void AddExtended (vector<Byte> & image, LPCSTR name, uint32_t key, size_t dataBytes, size_t resourceBytes, Byte seed)
    {
        constexpr size_t    kEntryLength   = 0x27;
        constexpr size_t    kFirstEntry    = 4;
        constexpr size_t    kEntries       = 13;
        constexpr size_t    kResourceFork  = 0x100;
        constexpr size_t    kPointers      = 256;
        constexpr Byte      kExtended      = 0x50;
        constexpr Byte      kSeedling      = 1;
        constexpr Byte      kSapling       = 2;
        constexpr Byte      kTypeExtended  = 0xB3;
        constexpr Byte      kAccess        = 0xC3;
        constexpr Word      kVolumeKey     = 2;

        uint32_t  forks    = (uint32_t) ((resourceBytes + kBlockBytes - 1) / kBlockBytes);
        size_t    keyAt    = key * kBlockBytes;
        size_t    indexAt  = (key + 2) * kBlockBytes;
        size_t    entry    = 0;
        size_t    length   = strlen (name);



        image[keyAt] = kSeedling;
        PutWord (image, keyAt + 1, (Word) (key + 1));
        PutWord (image, keyAt + 3, 1);
        PutLong3 (image, keyAt + 5, (uint32_t) dataBytes);

        image[keyAt + kResourceFork] = kSapling;
        PutWord (image, keyAt + kResourceFork + 1, (Word) (key + 2));
        PutWord (image, keyAt + kResourceFork + 3, (Word) (forks + 1));
        PutLong3 (image, keyAt + kResourceFork + 5, (uint32_t) resourceBytes);

        std::fill_n (image.begin() + (ptrdiff_t) ((key + 1) * kBlockBytes), kBlockBytes, seed);

        for (uint32_t i = 0; i < forks; i++)
        {
            image[indexAt + i]             = (Byte) ((key + 3 + i) & 0xFF);
            image[indexAt + kPointers + i] = (Byte) ((key + 3 + i) >> 8);

            std::fill_n (image.begin() + (ptrdiff_t) ((key + 3 + i) * kBlockBytes), kBlockBytes, (Byte) (seed + 1 + i));
        }

        entry = 1;

        while (entry < kEntries && (image[kVolumeKey * kBlockBytes + kFirstEntry + entry * kEntryLength] >> 4) != 0)
        {
            entry++;
        }

        Microsoft::VisualStudio::CppUnitTestFramework::Assert::IsTrue (entry < kEntries, L"the volume directory has a free entry");

        entry = kVolumeKey * kBlockBytes + kFirstEntry + entry * kEntryLength;

        image[entry] = (Byte) (kExtended | length);
        std::copy (name, name + length, image.begin() + (ptrdiff_t) entry + 1);

        image[entry + 0x10] = kTypeExtended;
        PutWord (image, entry + 0x11, (Word) key);
        PutWord (image, entry + 0x13, (Word) (forks + 4));
        PutLong3 (image, entry + 0x15, (uint32_t) kBlockBytes);
        image[entry + 0x1E] = kAccess;
        PutWord (image, entry + 0x25, kVolumeKey);

        image[kVolumeKey * kBlockBytes + kFirstEntry + 0x21]++;
    }


    static void PutWord (vector<Byte> & image, size_t at, Word value)
    {
        image[at]     = (Byte) (value & 0xFF);
        image[at + 1] = (Byte) (value >> 8);
    }


    static void PutLong3 (vector<Byte> & image, size_t at, uint32_t value)
    {
        PutWord (image, at, (Word) (value & 0xFFFF));
        image[at + 2] = (Byte) (value >> 16);
    }


    static void PutName (vector<Byte> & image, size_t at, LPCSTR name)
    {
        size_t  length = strlen (name);



        image[at] = (Byte) length;
        std::copy (name, name + length, image.begin() + (ptrdiff_t) at + 1);
    }
};
