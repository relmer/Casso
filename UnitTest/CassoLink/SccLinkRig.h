#pragma once

#include "Pch.h"

#include "../EhmTestHelper.h"
#include "../EmuTests/FixtureProvider.h"
#include "../EmuTests/TestMachine.h"
#include "../EmuTests/TextScreenScraper.h"
#include "CassoLink/CassoLinkHost.h"
#include "CassoLink/LinkProgram.h"
#include "Core/MachineConfig.h"
#include "Core/TextEncoding.h"
#include "Devices/Disk/DiskImageStore.h"
#include "Devices/Scc8530Channel.h"
#include "Machines/Apple2/Common/AppleKeyboard.h"
#include "Machines/Apple2/Common/SectorInterleave.h"
#include "Seams/InProcessByteStream.h"
#include "InMemoryCassoLinkFolder.h"
#include "ProgramPreload.h"
#include "SteppedByteStream.h"





////////////////////////////////////////////////////////////////////////////////
//
//  SccLinkRig
//
//  The hidden //e with a IIgs's 8530 and CPU clock, and the PC on its modem
//  port. The universal disk is in drive 1 and the DOS 3.3 fixture in drive 2,
//  and a CassoLinkHost runs on the test's thread through a SteppedByteStream.
//
////////////////////////////////////////////////////////////////////////////////

struct SccLinkRig
{
    using Assert = Microsoft::VisualStudio::CppUnitTestFramework::Assert;

    static constexpr uint64_t  kStepCycles  = 17'030;        // a frame
    static constexpr uint64_t  kMostCycles  = 20'000'000;
    static constexpr int       kDiskSlot    = 6;
    static constexpr int       kPrinterPort = 1;
    static constexpr int       kModemPort   = 2;

    TestMachine                           machine;
    std::shared_ptr<InProcessByteStream>  appleEnd;
    std::shared_ptr<InProcessByteStream>  pcEnd;
    std::shared_ptr<SteppedByteStream>    stream;
    InMemoryCassoLinkFolder               folder;
    std::unique_ptr<CassoLinkHost>        host;
    std::vector<Byte>                     disk;

    //  Drive 1's universal disk is built for `baud`.
    explicit SccLinkRig (DWORD baud)
        : machine ("Apple2eGs", TestMachine::Slots::DiskOnly)
    {
        FixtureProvider       fixtures;
        std::vector<uint8_t>  bytes;
        LinkShimOptions       options;
        std::vector<Byte>     boot;



        AssertSucceeded (fixtures.OpenFixture ("CassoExplorer/dos33.dsk", bytes));
        disk.assign (bytes.begin(), bytes.end());

        machine.EnsureVideoTiming();

        InProcessByteStream::CreateVirtualPair (appleEnd, pcEnd);
        AssertSucceeded (machine.GetConnectors().AttachSerialStream (kModemPort, appleEnd));

        options.baud = baud;
        AssertSucceeded (LinkProgram::BuildUniversalBootDisk (options, boot));

        machine.PowerCycle();
        AssertSucceeded (machine.GetDiskStore().MountFromBytes (kDiskSlot, 0, "", DiskFormat::Dsk, boot));
        AssertSucceeded (machine.GetDiskStore().MountFromBytes (kDiskSlot, 1, "", DiskFormat::Dsk, disk));

        stream = std::make_shared<SteppedByteStream> (machine, pcEnd);
        host   = std::make_unique<CassoLinkHost> (stream, folder, [] () { return std::array<Byte, 4> {}; });
    }

    //  A port's 8530 channel.
    Scc8530Channel &  GetChannel (int port)
    {
        return *static_cast<Scc8530Channel *> (machine.GetRefs().serialChips.at ((size_t) port - 1));
    }

    //  Boots drive 1 until `text` is on the screen.
    void  BootUntilText (const std::string & text)
    {
        uint64_t  spent = 0;



        while (Screen().find (text) == std::string::npos && spent < kMostCycles)
        {
            spent += machine.GetRunner().RunCycles (kStepCycles);
        }

        Assert::IsTrue (Screen().find (text) != std::string::npos, TextEncoding::NarrowToWide (Screen()).c_str());
    }

    //  A physical sector of drive 2's image.
    std::vector<Byte>  GetImageSector (Byte track, Byte sector) const
    {
        size_t  offset = (size_t) (track * 16 + SectorInterleave::GetDosFileIndexForPhysicalSector (sector)) * 256;



        return std::vector<Byte> (disk.begin() + (ptrdiff_t) offset, disk.begin() + (ptrdiff_t) offset + 256);
    }

    std::string  Screen()
    {
        std::string  joined;



        for (const std::string & row : TextScreenScraper::Scrape40 (machine.GetMemoryBus(), TextScreenScraper::kTextPage1))
        {
            joined += row + "|";
        }

        return joined;
    }
};
