#pragma once

#include "Pch.h"

#include "Core/StateReader.h"
#include "Core/StateWriter.h"
#include "Devices/BlockDevice/IReplayMedia.h"
#include "Devices/Floppy35/Gcr35Track.h"
#include "Devices/Floppy35/Sony35Drive.h"
#include "EmuTests/FakeDiskFileIo.h"
#include "HResultAssert.h"





////////////////////////////////////////////////////////////////////////////////
//
//  Sony35TestDrive
//
//  800K disks with one byte value in every block, written and read back
//  through a 3.5-inch drive's lines.
//
////////////////////////////////////////////////////////////////////////////////

namespace Sony35TestDrive
{
    constexpr Byte         kOldMark      = 0xA1;
    constexpr Byte         kNewMark      = 0xB2;
    constexpr Byte         kWriteMark    = 0x3C;
    constexpr size_t       kDiskBytes    = Gcr35Track::kBlocksTwoSides * Gcr35Track::kDataBytes;
    constexpr const char * kOldPath      = "old.po";
    constexpr const char * kNewPath      = "new.po";
    constexpr const char * kWozPath      = "disk.woz";
    constexpr int          kCmdMotorOn   = 0x8;
    constexpr int          kCmdMotorOff  = 0x9;
    constexpr int          kCmdEject     = 0xD;
    constexpr uint64_t     kSecondNs     = 1'000'000'000;
    constexpr size_t       kTrackSectors = 12;



    inline void  AddFile (FakeDiskFileIo & io, const std::string & path, Byte mark)
    {
        io.files[path]  = std::vector<Byte> (kDiskBytes, mark);
        io.stamps[path] = FileStamp { kDiskBytes, 1 };
    }


    inline void  Command (Sony35Drive & drive, int command)
    {
        for (bool lstrb : { false, true, false })
        {
            drive.SetSel    ((command & 2) != 0);
            drive.SetPhases ((command & 4) != 0, (command & 8) != 0, (command & 1) != 0, lstrb);
        }
    }


    //  The first byte of the disk's block 0, read back from its track.
    inline Byte  ReadMark (Sony35Drive & drive)
    {
        StateWriter             writer;
        ReplayBlockMedia        copy;
        Sony35Drive             reader (0);
        std::vector<Byte>       cells;
        std::vector<Byte>       decoded;
        std::vector<bool>       found;
        HRESULT                 hr     = S_OK;



        writer.SetKeyframe (true);

        hr = drive.CopyForReplay (copy);
        AssertSucceeded (hr, L"CopyForReplay");

        hr = reader.MountReplayCopy (copy);
        AssertSucceeded (hr, L"MountReplayCopy");

        hr = drive.SaveState (writer);
        AssertSucceeded (hr, L"SaveState");

        StateReader  state (writer.GetBytes());

        hr = reader.LoadState (state);
        AssertSucceeded (hr, L"LoadState");

        reader.SetEnabled (true);
        Command (reader, kCmdMotorOff);
        Command (reader, kCmdMotorOn);
        reader.Advance (kSecondNs);

        cells.assign (2 * Gcr35Track::GetTrackBits (0), 0);

        for (Byte & cell : cells)
        {
            cell = reader.ReadCell (0);
        }

        Gcr35Track::DecodeTrack (0, 0, cells, decoded, found);
        Microsoft::VisualStudio::CppUnitTestFramework::Assert::IsTrue (found.at (0), L"sector 0 decodes");

        return decoded.at (0);
    }


    //  Writes track 0, side 0 full of a byte. Stopping the motor flushes the
    //  disk.
    inline void  WriteTrack (Sony35Drive & drive, Byte value, bool isStopped = true)
    {
        std::vector<Byte>  data (kTrackSectors * Gcr35Track::kDataBytes, value);
        std::vector<Byte>  bits;



        drive.SetEnabled (true);
        Command (drive, kCmdMotorOn);
        Gcr35Track::BuildTrack (0, 0, Gcr35Track::kFormatTwoSides, data, bits);

        for (Byte bit : bits)
        {
            drive.WriteCell (bit, 0);
        }

        if (isStopped)
        {
            Command (drive, kCmdMotorOff);
        }
    }
}
