#pragma once

#include "Pch.h"

#include "GuestRun.h"
#include "Shell/MachineHost.h"





////////////////////////////////////////////////////////////////////////////////
//
//  BootMarker
//
//  The least a disk needs to boot. Its first sector, or its block 0, is a
//  program that puts a marker in memory and then jumps to itself. The Disk II
//  ROM and every block device's firmware load it at $0800 and jump to $0801
//  when its first byte is 1.
//
////////////////////////////////////////////////////////////////////////////////

class BootMarker
{
public:
    static constexpr Word  kMarkerAddress = 0x0900;
    static constexpr Byte  kMarker        = 0x5A;
    static constexpr Word  kLoopAddress   = 0x0806;


    static void  Write (std::vector<Byte> & ioImage)
    {
        constexpr Byte  kProgram[] =
        {
            0x01,                    //  one sector to load
            0xA9, kMarker,           //  $801  LDA #marker
            0x8D, 0x00, 0x09,        //  $803  STA $0900
            0x4C, 0x06, 0x08,        //  $806  JMP $0806
        };

        std::copy (std::begin (kProgram), std::end (kProgram), ioImage.begin());
    }


    static std::vector<Byte>  MakeDisk (size_t bytes)
    {
        std::vector<Byte>  image (bytes, 0);



        Write (image);

        return image;
    }


    //  Runs the machine until the program jumps to itself, with the marker in
    //  memory, and returns the cycles that took.
    static uint64_t  RunUntilBooted (MachineHost & host, uint64_t cycleCap, const std::wstring & what)
    {
        uint64_t  spent = GuestRun::RunUntilPc (host, kLoopAddress, cycleCap, what);



        Microsoft::VisualStudio::CppUnitTestFramework::Assert::AreEqual (kMarker, host.GetMemoryBus().ReadByte (kMarkerAddress), what.c_str());

        return spent;
    }
};
