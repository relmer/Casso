#pragma once

#include "Pch.h"
#include "../EhmTestHelper.h"
#include "Machines/Apple2/Common/ProDosSkeleton.h"
#include "Machines/Apple2/Common/ProDosVolume.h"
#include "Machines/Apple2/Common/Ultima5Save.h"





////////////////////////////////////////////////////////////////////////////////
//
//  Ultima5DiskBuilder
//
//  A Britannia disk in the layout Ultima V writes: a ProDOS disk whose blocks
//  152 to 279 are a world of deep water with grass at column 74, row 9, and
//  whose catalog has ROSTER, with two characters, food and gold, and
//  PRTY.DATA, with the party on that grass and the date.
//
////////////////////////////////////////////////////////////////////////////////

class Ultima5DiskBuilder
{
public:

    static constexpr Byte  kDeepWater = 0x01;
    static constexpr Byte  kGrass     = 0x05;
    static constexpr int   kPartyX    = 74;
    static constexpr int   kPartyY    = 9;


    static void PutCharacter (std::vector<Byte> & roster, int index, const char * name, bool inParty, bool isFemale, char characterClass)
    {
        size_t  length = strlen (name);
        size_t  at     = 0x80 + (size_t) index * 16;

        for (size_t i = 0; i < length; i++)
        {
            roster[(size_t) index * 8 + i] = (Byte) (i + 1 < length ? name[i] | 0x80 : name[i]);
        }

        roster[at]      = inParty ? 0x00 : 0xFF;
        roster[at + 1]  = isFemale ? 0x3D : 0x3E;
        roster[at + 2]  = (Byte) characterClass;
        roster[at + 3]  = 'G';
        roster[at + 4]  = 0x21;
        roster[at + 5]  = 0x19;
        roster[at + 6]  = 0x15;
        roster[at + 7]  = 0x07;
        roster[at + 8]  = 0x01;
        roster[at + 9]  = 0x20;
        roster[at + 10] = 0x02;
        roster[at + 11] = 0x40;
        roster[at + 12] = 0x03;
        roster[at + 13] = 0x50;
        roster[at + 14] = 0x03;
        roster[at + 15] = 0xFF;
    }


    static void PutFile (std::vector<Byte> & disk, const char * name, const std::vector<Byte> & bytes)
    {
        FilePayload        payload;
        std::vector<Byte>  written;

        payload.bytes          = bytes;
        payload.type           = ProDosVolume::kTypeBinary;
        payload.loadAddress    = 0x1000;
        payload.hasLoadAddress = true;

        AssertSucceeded (ProDosVolume (disk).Write (FilePath::Parse (name), payload, written));
        disk = std::move (written);
    }


    static void PutTile (std::vector<Byte> & disk, int x, int y, Byte tile)
    {
        int  chunk = (y / 16) * 16 + (x / 16);

        disk[ProDosSkeleton::GetBlockByteOffset (disk.size(), 152 + chunk / 2, (size_t) (chunk % 2) * 256 + (size_t) (y % 16) * 16 + (size_t) (x % 16))] = tile;
    }


    static std::vector<Byte> MakeRoster()
    {
        std::vector<Byte>  roster (Ultima5Save::kRosterBytes, 0);



        PutCharacter (roster, 0, "CASSO", true,  false, 'A');
        PutCharacter (roster, 1, "IOLO",  false, false, 'B');
        roster[0x180] = 0x02;
        roster[0x181] = 0x34;
        roster[0x182] = 0x06;
        roster[0x183] = 0x60;

        return roster;
    }


    static std::vector<Byte> MakeDisk (const std::vector<Byte> & roster = MakeRoster())
    {
        std::vector<Byte>  disk  (Ultima5Save::kImageBytes, 0);
        std::vector<Byte>  party (Ultima5Save::kPartyBytes, 0);



        AssertSucceeded (ProDosSkeleton::Write (disk, "BRITANNIA"));

        party[0x00] = kPartyX;
        party[0x01] = kPartyY;
        party[0x1A] = 0x01;
        party[0x1B] = 0x39;
        party[0x1C] = 0x04;
        party[0x1D] = 0x07;
        party[0x1E] = 0x09;
        party[0x1F] = 0x05;

        PutFile (disk, "ROSTER",    roster);
        PutFile (disk, "PRTY.DATA", party);

        for (int y = 0; y < Ultima5Save::kWorldSide; y++)
        {
            for (int x = 0; x < Ultima5Save::kWorldSide; x++)
            {
                PutTile (disk, x, y, kDeepWater);
            }
        }

        PutTile (disk, kPartyX, kPartyY, kGrass);

        return disk;
    }
};
