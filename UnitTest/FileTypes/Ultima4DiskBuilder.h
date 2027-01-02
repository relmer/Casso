#pragma once

#include "Pch.h"
#include "../EhmTestHelper.h"
#include "../Inspector/RepairFixtures.h"
#include "Machines/Apple2/Common/Dos33Volume.h"
#include "Machines/Apple2/Common/Ultima4Save.h"





////////////////////////////////////////////////////////////////////////////////
//
//  Ultima4DiskBuilder
//
//  A save disk in the layout Ultima IV writes: a DOS 3.3 disk whose tracks 0
//  to 15 are a world of grass with a town at column 86, row 107, and whose
//  catalog has ROST, with two characters and the virtues, and PRTY, with the
//  party at that town.
//
////////////////////////////////////////////////////////////////////////////////

class Ultima4DiskBuilder
{
public:

    static constexpr size_t  kRecord = 32;
    static constexpr Byte    kGrass  = 0x04;
    static constexpr Byte    kTown   = 0x0A;
    static constexpr int     kPartyX = 86;
    static constexpr int     kPartyY = 107;


    static void PutCharacter (std::vector<Byte> & roster, size_t at, const char * name, bool isFemale, Byte classIndex)
    {
        for (size_t i = 0; name[i] != 0; i++)
        {
            roster[at + i] = (Byte) (name[i] | 0x80);
        }

        roster[at + 0x10] = isFemale ? 0x7B : 0x5C;
        roster[at + 0x11] = classIndex;
        roster[at + 0x12] = 'G' | 0x80;
        roster[at + 0x13] = 0x21;
        roster[at + 0x14] = 0x26;
        roster[at + 0x15] = 0x16;
        roster[at + 0x16] = 0x16;
        roster[at + 0x18] = 0x03;
        roster[at + 0x1A] = 0x03;
        roster[at + 0x1C] = 0x02;
        roster[at + 0x1D] = 0x40;
        roster[at + 0x1E] = 3;
        roster[at + 0x1F] = 1;
    }


    static void PutFile (std::vector<Byte> & disk, const char * name, const std::vector<Byte> & bytes)
    {
        FilePayload        payload;
        std::vector<Byte>  written;

        payload.bytes          = bytes;
        payload.type           = 0x04;
        payload.loadAddress    = 0x1000;
        payload.hasLoadAddress = true;

        AssertSucceeded (Dos33Volume (disk).Write (FilePath::Parse (name), payload, written));
        disk = std::move (written);
    }


    static std::vector<Byte> MakeRoster()
    {
        std::vector<Byte>  roster (Ultima4Save::kRosterBytes, 0);



        PutCharacter (roster, 0,       "JAMES",  false, 1);
        PutCharacter (roster, kRecord, "MARIAH", true,  0);

        for (size_t i = 0; i < 8; i++)
        {
            roster[0x100 + i] = (Byte) (0x50 + i);
        }

        return roster;
    }


    static std::vector<Byte> MakeDisk (const std::vector<Byte> & roster = MakeRoster(), Byte partySize = 0)
    {
        std::vector<Byte>  disk   = RepairFixtures::MakeDos33();
        std::vector<Byte>  party  (Ultima4Save::kPartyBytes, 0);
        size_t             region = (size_t) (kPartyY / 16) * 16 + (size_t) (kPartyX / 16);



        party[0x00] = kPartyX;
        party[0x01] = kPartyY;
        party[0x0F] = partySize;

        PutFile (disk, "ROST", roster);
        PutFile (disk, "PRTY", party);

        //  The world after the files, which DOS puts from track 17 out.
        std::fill (disk.begin(), disk.begin() + 16 * 16 * 256, kGrass);
        disk[region * 256 + (size_t) (kPartyY % 16) * 16 + (size_t) (kPartyX % 16)] = kTown;

        return disk;
    }
};
