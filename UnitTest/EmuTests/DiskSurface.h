#pragma once

#include "Pch.h"

#include "../EhmTestHelper.h"
#include "Devices/Disk/DiskImageStore.h"
#include "Machines/Apple2/Common/NibbleFormat.h"





////////////////////////////////////////////////////////////////////////////////
//
//  DiskSurface
//
//  Every track's bit stream, as the drive would see it, for an image
//  mounted through the store the emulator itself uses.
//
////////////////////////////////////////////////////////////////////////////////

class DiskSurface
{
public:

    using Assert = Microsoft::VisualStudio::CppUnitTestFramework::Assert;

    static void AssertSame (const vector<Byte> & sectors, const vector<Byte> & po)
    {
        DiskImageStore  fromDsk;
        auto            fromPo   = std::make_unique<DiskImageStore>();
        DiskImage     * dskImage = nullptr;
        DiskImage     * poImage  = nullptr;
        int             track    = 0;

        AssertSucceeded (fromDsk.MountFromBytes (6, 0, "merlin.dsk", DiskFormat::Dsk, sectors));
        AssertSucceeded (fromPo->MountFromBytes (6, 0, "merlin.po",  DiskFormat::Po,  po));

        dskImage = fromDsk.GetImage (6, 0);
        poImage  = fromPo->GetImage (6, 0);

        Assert::IsNotNull (dskImage);
        Assert::IsNotNull (poImage);

        Assert::AreEqual (dskImage->GetTrackCount(), poImage->GetTrackCount());

        for (track = 0; track < NibbleFormat::kTrackCount; track++)
        {
            Assert::AreEqual (dskImage->GetTrackBitCount (track), poImage->GetTrackBitCount (track),
                L"every track must be the same length on both");

            Assert::IsTrue (dskImage->GetTrackBits (track) == poImage->GetTrackBits (track),
                L"and carry the same nibbles -- a wrong reorder puts sectors at the wrong "
                L"physical addresses, which is invisible to any round trip and fatal here");
        }
    }
};
