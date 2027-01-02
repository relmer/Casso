#pragma once

#include "Pch.h"
#include "Machines/Apple2/Common/Ultima3Save.h"





////////////////////////////////////////////////////////////////////////////////
//
//  Ultima3DiskBuilder
//
//  A player disk in the layout Ultima III writes: a party of two at column 6,
//  row 13, from roster slots 3 and 1; the two members' characters; a roster
//  with those two and one more; and a map of grass with water along its top
//  row and a town under the party. MakeLaterDisk builds the same saved game in
//  the layout of the other release, one sector later on the disk.
//
////////////////////////////////////////////////////////////////////////////////

class Ultima3DiskBuilder
{
public:

    static constexpr size_t  kPartyAt   = 0x3500;
    static constexpr size_t  kMembersAt = 0x3600;
    static constexpr size_t  kRosterAt  = 0x3700;
    static constexpr size_t  kMapAt     = 0x3D00;
    static constexpr size_t  kRecord    = 64;
    static constexpr size_t  kLaterBy   = 0x100;
    static constexpr Byte    kGrass     = 0x04;
    static constexpr Byte    kTown      = 0x18;


    static void PutName (std::vector<Byte> & bytes, size_t at, const char * name)
    {
        for (size_t i = 0; name[i] != 0; i++)
        {
            bytes[at + i] = (Byte) (name[i] | 0x80);
        }
    }


    //  A character: an elf paladin, or a dwarf cleric, with stats and
    //  amounts in binary-coded decimal.
    static void PutCharacter (std::vector<Byte> & bytes, size_t at, const char * name, bool isPaladin)
    {
        PutName (bytes, at, name);

        bytes[at + 0x11] = 'G' | 0x80;
        bytes[at + 0x12] = 0x20;
        bytes[at + 0x13] = 0x15;
        bytes[at + 0x14] = 0x05;
        bytes[at + 0x15] = 0x10;
        bytes[at + 0x16] = (isPaladin ? 'E' : 'D') | 0x80;
        bytes[at + 0x17] = (isPaladin ? 'P' : 'C') | 0x80;
        bytes[at + 0x18] = (isPaladin ? 'M' : 'F') | 0x80;
        bytes[at + 0x19] = 0x02;
        bytes[at + 0x1A] = 0x01;
        bytes[at + 0x1B] = 0x23;
        bytes[at + 0x1C] = 0x01;
        bytes[at + 0x1D] = 0x50;
        bytes[at + 0x1F] = 0x30;
        bytes[at + 0x21] = 0x35;
        bytes[at + 0x24] = 0x55;
        bytes[at + 0x28] = 2;
        bytes[at + 0x30] = 5;
    }


    static std::vector<Byte> MakeDisk()
    {
        std::vector<Byte>  bytes (Ultima3Save::kImageBytes, 0);



        bytes[kPartyAt + 1] = 2;
        bytes[kPartyAt + 3] = 6;
        bytes[kPartyAt + 4] = 13;
        bytes[kPartyAt + 6] = 3;
        bytes[kPartyAt + 7] = 1;

        PutCharacter (bytes, kMembersAt,               "ROB",    true);
        PutCharacter (bytes, kMembersAt + kRecord,     "MANDI",  false);
        PutCharacter (bytes, kRosterAt,                "MANDI",  false);
        PutCharacter (bytes, kRosterAt + kRecord,      "LOKIL",  false);
        PutCharacter (bytes, kRosterAt + 2 * kRecord,  "ROB",    true);

        std::fill (bytes.begin() + kMapAt + 64, bytes.begin() + kMapAt + 64 * 64, kGrass);
        bytes[kMapAt + 13 * 64 + 6] = kTown;

        return bytes;
    }


    static std::vector<Byte> MakeLaterDisk()
    {
        std::vector<Byte>  bytes = MakeDisk();



        bytes.insert (bytes.begin(), kLaterBy, (Byte) 0);
        bytes.resize (Ultima3Save::kImageBytes);

        return bytes;
    }


    //  As the game writes the party's data when the party disperses.
    static std::vector<Byte> MakeDiskWithNoParty()
    {
        std::vector<Byte>  disk = MakeDisk();

        disk[kPartyAt + 1] = 0;
        std::fill_n (disk.begin() + kPartyAt + 6, 4,                    (Byte) 0);
        std::fill_n (disk.begin() + kMembersAt,   4 * kRecord, (Byte) 0);

        return disk;
    }
};
