#pragma once

#include "Pch.h"
#include "../EhmTestHelper.h"
#include "../Inspector/RepairFixtures.h"
#include "Machines/Apple2/Common/Dos33Volume.h"





////////////////////////////////////////////////////////////////////////////////
//
//  Ultima1981DiskBuilder
//
//  A player disk in the layout the 1981 Ultima writes: a DOS 3.3 disk with
//  the file NAME=CASSO, and Applesoft variables on track 26 for a dwarf thief
//  at column 40, row 34 of the second continent, whose map is the file
//  BTERRA1. A full disk also has every array of counts, the readied items, the
//  time, and the parts of the save file that the game loads it by.
//
////////////////////////////////////////////////////////////////////////////////

class Ultima1981DiskBuilder
{
public:

    //  Applesoft floats: 100, 25, 18, 12, 10, 15, 3, 4, 96.5, 1, 40 and 34.
    static constexpr Byte  k100[]  = { 0x87, 0x48, 0, 0, 0 };
    static constexpr Byte  k25[]   = { 0x85, 0x48, 0, 0, 0 };
    static constexpr Byte  k18[]   = { 0x85, 0x10, 0, 0, 0 };
    static constexpr Byte  k12[]   = { 0x84, 0x40, 0, 0, 0 };
    static constexpr Byte  k10[]   = { 0x84, 0x20, 0, 0, 0 };
    static constexpr Byte  k15[]   = { 0x84, 0x70, 0, 0, 0 };
    static constexpr Byte  k3[]    = { 0x82, 0x40, 0, 0, 0 };
    static constexpr Byte  k4[]    = { 0x83, 0x00, 0, 0, 0 };
    static constexpr Byte  k96[]   = { 0x87, 0x41, 0, 0, 0 };
    static constexpr Byte  k1[]    = { 0x81, 0x00, 0, 0, 0 };
    static constexpr Byte  k40[]   = { 0x86, 0x20, 0, 0, 0 };
    static constexpr Byte  k34[]   = { 0x86, 0x08, 0, 0, 0 };
    static constexpr Byte  k0[]    = { 0x00, 0x00, 0, 0, 0 };
    static constexpr Byte  k2[]    = { 0x82, 0x00, 0, 0, 0 };
    static constexpr Byte  k2500[] = { 0x8C, 0x1C, 0x40, 0, 0 };


    static void Append (std::vector<Byte> & image, std::initializer_list<Byte> bytes)
    {
        image.insert (image.end(), bytes);
    }


    static void AppendFloat (std::vector<Byte> & image, const Byte (&value)[5])
    {
        image.insert (image.end(), std::begin (value), std::end (value));
    }


    static void AppendVariable (std::vector<Byte> & image, char first, char second, const Byte (&value)[5])
    {
        Append (image, { (Byte) first, (Byte) second });
        AppendFloat (image, value);
    }


    //  An array's header, its first values, and zeros for the rest.
    static void AppendArray (std::vector<Byte> & image, char first, char second, int elements, std::initializer_list<const Byte (*)[5]> values)
    {
        size_t  bytes = 7 + (size_t) elements * 5;
        size_t  end   = image.size() + bytes;

        Append (image, { (Byte) first, (Byte) second, (Byte) bytes, (Byte) (bytes >> 8), 0x01, 0x00, (Byte) elements });

        for (const auto * value : values)
        {
            AppendFloat (image, *value);
        }

        image.resize (end, 0);
    }


    static void PutWord (std::vector<Byte> & image, size_t at, size_t value)
    {
        image[at]     = (Byte) value;
        image[at + 1] = (Byte) (value >> 8);
    }


    //  The file's header and the game's pointers to its tables, and the sector
    //  list of the file, whose first twelve sectors are the save's.
    static void AddFileParts (std::vector<Byte> & image, size_t arraysAt, std::vector<Byte> & disk)
    {
        constexpr size_t  kAddress = 0x7800;
        constexpr size_t  kBase    = kAddress - 4;
        constexpr size_t  kStrings = 0x8E32;
        constexpr size_t  kListAt  = (26 * 16 + 12) * 256;

        PutWord (image, 0,  kAddress);
        PutWord (image, 2,  0x1E01);
        PutWord (image, 4,  kBase + 0x0E);
        PutWord (image, 6,  kBase + arraysAt);
        PutWord (image, 8,  kBase + image.size());
        PutWord (image, 10, kStrings);

        std::fill_n (disk.begin() + kListAt, 256, (Byte) 0);

        for (size_t i = 0; i < 12; i++)
        {
            disk[kListAt + 12 + i * 2] = 32;
            disk[kListAt + 13 + i * 2] = (Byte) (11 - i);
        }
    }


    static std::vector<Byte> MakeFullDisk()
    {
        return MakeDisk (true);
    }


    static std::vector<Byte> MakeDisk (bool isFull = false)
    {
        std::vector<Byte>  disk = RepairFixtures::MakeDos33();
        std::vector<Byte>  written;
        std::vector<Byte>  image (isFull ? 0x0E : 0x15, 0);
        size_t             arraysAt = 0;
        FilePayload        payload;
        FilePayload        terrain;

        payload.bytes = { 0x8D };
        payload.type  = 0x00;

        AssertSucceeded (Dos33Volume (disk).Write (FilePath::Parse ("NAME=CASSO"), payload, written));
        disk = std::move (written);

        //  Grass everywhere, with a town at the top left.
        terrain.bytes.assign (4096, 0x10);
        terrain.bytes[0]       = 0x62;
        terrain.type           = 0x04;
        terrain.loadAddress    = 0x1000;
        terrain.hasLoadAddress = true;

        AssertSucceeded (Dos33Volume (disk).Write (FilePath::Parse ("BTERRA1"), terrain, written));
        disk = std::move (written);

        if (isFull)
        {
            Append         (image, { 'D', 0x80, 1, 0, 0x90, 0, 0 });
            AppendVariable (image, 'T', 'I', k2500);
        }

        AppendVariable (image, 'X',  0,  k1);
        AppendVariable (image, 'F', 'O', k96);
        AppendVariable (image, 'E', 'P', k1);
        AppendVariable (image, 'T', 'X', k40);
        AppendVariable (image, 'T', 'Y', k34);
        AppendVariable (image, 'F', 'A', k1);
        arraysAt = image.size();
        Append (image, { 'C', 0x00, 0x39, 0x00, 0x01, 0x00, 0x0A });

        for (const auto * value : { &k100, &k25, &k25, &k18, &k12, &k10, &k15, &k100, &k3, &k4 })
        {
            AppendFloat (image, *value);
        }

        if (isFull)
        {
            AppendArray (image, 'P', 'W', 16, { &k0, &k2 });
            AppendArray (image, 'A', 'R', 6,  { &k0, &k1 });
            AppendArray (image, 'S', 'P', 11, { &k0, &k0, &k0, &k3 });
            AppendArray (image, 'R', 'E', 4,  { &k3, &k1, &k1, &k4 });
            AddFileParts (image, arraysAt, disk);
        }
        else
        {
            //  PW: hands, then two daggers.
            Append (image, { 'P', 'W', 0x16, 0x00, 0x01, 0x00, 0x02 });
            AppendFloat (image, k0);
            AppendFloat (image, k2);
            AppendFloat (image, k0);
        }

        for (size_t i = 0; i < image.size(); i++)
        {
            size_t  sector = 11 - i / 256;

            disk[(26 * 16 + sector) * 256 + i % 256] = image[i];
        }

        return disk;
    }
};
