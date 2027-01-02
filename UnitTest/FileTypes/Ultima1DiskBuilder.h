#pragma once

#include "Pch.h"
#include "../EhmTestHelper.h"
#include "Machines/Apple2/Common/ProDosSkeleton.h"
#include "Machines/Apple2/Common/ProDosVolume.h"





////////////////////////////////////////////////////////////////////////////////
//
//  Ultima1DiskBuilder
//
//  A player disk in the layout Ultima I: The Beginning writes: a ProDOS disk
//  with U1.VARS for a female dwarf thief at column 39, row 33.
//
////////////////////////////////////////////////////////////////////////////////

class Ultima1DiskBuilder
{
public:

    static void PutWord (std::vector<Byte> & vars, size_t at, int value)
    {
        vars[at]     = (Byte) (value & 0xFF);
        vars[at + 1] = (Byte) (value >> 8);
    }


    static std::vector<Byte> MakeVars()
    {
        std::vector<Byte>  vars (458, 0);
        const char       * name = "Casso";
        int                words[] = { 150, 25, 25, 17, 10, 13, 15, 100, 3, 4 };

        vars[0x06] = 39;
        vars[0x07] = 33;
        vars[0x4A] = 1;
        vars[0x0D] = 1;
        vars[0x0E] = 1;
        vars[0x11] = 1;
        vars[0x17] = 2;
        vars[0x32] = 1;
        PutWord (vars, 0x78, 200);

        for (size_t i = 0; name[i] != 0; i++)
        {
            vars[0x4B + i] = (Byte) name[i];
        }

        for (size_t i = 0; i < std::size (words); i++)
        {
            PutWord (vars, 0x59 + i * 2, words[i]);
        }

        return vars;
    }


    static std::vector<Byte> MakeDisk (const std::vector<Byte> & vars)
    {
        std::vector<Byte>  disk (143360, 0);
        std::vector<Byte>  written;
        FilePayload        payload;

        AssertSucceeded (ProDosSkeleton::Write (disk, "U1.PLAYER"));

        payload.bytes          = vars;
        payload.type           = ProDosVolume::kTypeBinary;
        payload.loadAddress    = 0x1000;
        payload.hasLoadAddress = true;

        AssertSucceeded (ProDosVolume (disk).Write (FilePath::Parse ("U1.VARS"), payload, written));

        return written;
    }
};
