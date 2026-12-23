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
#include "Machines/Apple2/Common/AppleKeyboard.h"
#include "Machines/Apple2/Common/LanguageCard.h"
#include "Machines/Apple2/Common/SectorInterleave.h"
#include "Seams/InProcessByteStream.h"
#include "FakeScc8530.h"
#include "InMemoryCassoLinkFolder.h"
#include "ProgramPreload.h"
#include "SteppedByteStream.h"





////////////////////////////////////////////////////////////////////////////////
//
//  IigsIoPage
//
//  The //e's keyboard device covers $C000 to $C063, $C036 to $C03B with it,
//  and starts below the 8530. This device has its range, so it is dispatched
//  ahead of it, and sends the 8530's addresses to the fake and the rest to
//  the keyboard.
//
////////////////////////////////////////////////////////////////////////////////

class IigsIoPage : public MemoryDevice
{
public:
    IigsIoPage (MemoryDevice & keyboard, FakeScc8530 & scc) : m_keyboard (keyboard), m_scc (scc) {}

    Word  GetStart () const override { return m_keyboard.GetStart(); }
    Word  GetEnd   () const override { return m_keyboard.GetEnd(); }
    void  Reset    () override       {}

    Byte  Read (Word address) override
    {
        return IsScc (address) ? m_scc.Read (address) : m_keyboard.Read (address);
    }

    void  Write (Word address, Byte value) override
    {
        if (IsScc (address))
        {
            m_scc.Write (address, value);
        }
        else
        {
            m_keyboard.Write (address, value);
        }
    }

private:
    bool  IsScc (Word address) const { return address >= m_scc.GetStart() && address <= m_scc.GetEnd(); }

    MemoryDevice  & m_keyboard;
    FakeScc8530   & m_scc;
};





////////////////////////////////////////////////////////////////////////////////
//
//  SccLinkRig
//
//  An enhanced //e made to look like a IIgs: an ID call at $FE1F that clears
//  the C flag, a port's firmware in slots 1 and 2, and a fake 8530 at $C036
//  to $C03B with the PC on its channel B, the modem port. The universal disk
//  is in drive 1 and the DOS 3.3 fixture in drive 2, and a CassoLinkHost runs
//  on the test's thread through a SteppedByteStream.
//
////////////////////////////////////////////////////////////////////////////////

struct SccLinkRig
{
    using Assert = Microsoft::VisualStudio::CppUnitTestFramework::Assert;

    static constexpr uint64_t  kStepCycles = 17'030;        // a frame
    static constexpr uint64_t  kMostCycles = 20'000'000;
    static constexpr int       kDiskSlot   = 6;
    static constexpr Word      kRomStart   = 0xD000;
    static constexpr Word      kIdCall     = 0xFE1F;

    TestMachine                           machine;
    FakeScc8530                           scc;
    std::unique_ptr<IigsIoPage>           ioPage;
    std::shared_ptr<InProcessByteStream>  appleEnd;
    std::shared_ptr<InProcessByteStream>  pcEnd;
    std::shared_ptr<SteppedByteStream>    stream;
    InMemoryCassoLinkFolder               folder;
    std::unique_ptr<CassoLinkHost>        host;
    std::vector<Byte>                     disk;

    //  Drive 1's universal disk is built for `baud`.
    explicit SccLinkRig (DWORD baud)
        : machine ("Apple2eEnhanced", TestMachine::Slots::DiskOnly)
    {
        FixtureProvider       fixtures;
        std::vector<uint8_t>  bytes;
        LinkShimOptions       options;
        std::vector<Byte>     boot;



        AssertSucceeded (fixtures.OpenFixture ("CassoExplorer/dos33.dsk", bytes));
        disk.assign (bytes.begin(), bytes.end());

        machine.SetVideoTiming (std::make_unique<VideoTiming>());
        machine.GetCpu()->SetVideoTiming (machine.GetVideoTiming());

        PatchIdCall();
        ioPage = std::make_unique<IigsIoPage> (*machine.GetRefs().keyboard, scc);
        machine.GetMemoryBus().AddDevice (ioPage.get());
        machine.GetMmu()->AttachSlotRom (1, MakePortFirmware());
        machine.GetMmu()->AttachSlotRom (2, MakePortFirmware());

        InProcessByteStream::CreateVirtualPair (appleEnd, pcEnd);
        scc.Attach (FakeScc8530::kB, appleEnd);

        options.baud = baud;
        AssertSucceeded (LinkProgram::BuildUniversalBootDisk (options, boot));

        machine.PowerCycle();
        AssertSucceeded (machine.GetDiskStore().MountFromBytes (kDiskSlot, 0, "", DiskFormat::Dsk, boot));
        AssertSucceeded (machine.GetDiskStore().MountFromBytes (kDiskSlot, 1, "", DiskFormat::Dsk, disk));

        stream = std::make_shared<SteppedByteStream> (machine, pcEnd);
        host   = std::make_unique<CassoLinkHost> (stream, folder, [] () { return std::array<Byte, 4> {}; });
    }

    ~SccLinkRig()
    {
        machine.GetMemoryBus().RemoveDevice (ioPage.get());
    }

    //  A port's firmware for slots 1 and 2: the Pascal signature and the
    //  Super Serial Card's ID byte, each entry an RTS.
    static std::vector<Byte>  MakePortFirmware()
    {
        std::vector<Byte>  rom (256, 0);



        rom[0x05] = 0x38;
        rom[0x07] = 0x18;
        rom[0x0B] = 0x01;
        rom[0x0C] = 0x31;

        for (size_t entry = 0x0D; entry <= 0x10; entry++)
        {
            rom[entry] = 0x40;
        }

        rom[0x40] = 0x60;
        return rom;
    }

    //  The ROM's ID call, an RTS on a //e, made a IIgs's: CLC and RTS. $FE20,
    //  the monitor's LT, is overwritten.
    void  PatchIdCall()
    {
        LanguageCard       * lc  = machine.GetRefs().languageCard;
        std::vector<Byte>    rom (0x10000 - kRomStart);



        for (size_t i = 0; i < rom.size(); i++)
        {
            rom[i] = lc->ReadRom ((Word) (kRomStart + i));
        }

        rom[kIdCall - kRomStart]     = 0x18;
        rom[kIdCall - kRomStart + 1] = 0x60;

        lc->SetRomData (rom);
        lc->RebindWindow();
    }

    //  Boots drive 1 until `text` is on the screen.
    void  BootUntilText (const std::string & text)
    {
        uint64_t  spent = 0;



        while (Screen().find (text) == std::string::npos && spent < kMostCycles)
        {
            spent += machine.RunCycles (kStepCycles);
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
