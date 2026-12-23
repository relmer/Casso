#pragma once

#include "Pch.h"

#include "../EhmTestHelper.h"
#include "../EmuTests/KeystrokeInjector.h"
#include "../EmuTests/TestMachine.h"
#include "../EmuTests/TextScreenScraper.h"
#include "CassoLink/Audio/CassetteByteStream.h"
#include "CassoLink/CassoLinkHost.h"
#include "CassoLink/LinkProgram.h"
#include "Core/TextEncoding.h"
#include "Devices/Disk/DiskImageStore.h"
#include "EmulatedCassetteAudio.h"
#include "InMemoryCassoLinkFolder.h"
#include "Machines/Apple2/Common/NibbleFormat.h"
#include "Machines/Apple2/Common/SectorInterleave.h"





////////////////////////////////////////////////////////////////////////////////
//
//  CassetteLinkRig
//
//  A ][+ or //e with the cassette build of the program, and the host on the
//  test's thread over a CassetteByteStream wired to the machine's cassette
//  port. Nothing waits on the PC's clock.
//
//  The program is placed at the address the Monitor's tape read loads it to,
//  and run. With Start::AtPrompt, the machine is at the BASIC prompt with no
//  program, and Connect attaches the host once the test has loaded one.
//
//  Audio is slow: a sector with data is about a second and a half of the
//  machine's time, and one whose bytes are all the same is sent as its value.
//  MakeDisk's disk has both.
//
////////////////////////////////////////////////////////////////////////////////

struct CassetteLinkRig
{
    using Assert = Microsoft::VisualStudio::CppUnitTestFramework::Assert;

    static constexpr int     kDiskSlot    = 6;
    static constexpr int     kSectors     = 16;
    static constexpr size_t  kSectorBytes = 256;
    static constexpr size_t  kTrackBytes  = (size_t) kSectors * kSectorBytes;

    //  The PC's cassette stream, with the bytes written to it.
    struct LoggedStream : CassetteByteStream
    {
        using CassetteByteStream::CassetteByteStream;

        std::vector<Byte>  written;

        HRESULT  Write (const Byte * data, size_t count) override
        {
            written.insert (written.end(), data, data + count);
            return CassetteByteStream::Write (data, count);
        }
    };

    enum class Start
    {
        Placed,
        AtPrompt,
    };

    TestMachine                             machine;
    std::shared_ptr<EmulatedCassetteAudio>  audio;
    std::shared_ptr<LoggedStream>           stream;
    InMemoryCassoLinkFolder                 folder;
    std::unique_ptr<CassoLinkHost>          host;
    std::vector<Byte>                       disk;

    //  `drive1` is a DOS-ordered image, mounted in drive 1.
    CassetteLinkRig (const char * model, const std::vector<Byte> & drive1, Start start = Start::Placed) :
        machine (model, TestMachine::Slots::DiskOnly),
        disk    (drive1)
    {
        machine.SetVideoTiming (std::make_unique<VideoTiming>());
        machine.GetCpu()->SetVideoTiming (machine.GetVideoTiming());
        machine.PowerCycle();

        if (start == Start::AtPrompt)
        {
            RunToPrompt();
        }

        AssertSucceeded (machine.GetDiskStore().MountFromBytes (kDiskSlot, 0, "", DiskFormat::Dsk, disk));

        if (start == Start::Placed)
        {
            Place();
            Connect();
        }
    }

    //  A disk whose even physical sectors have data, different in each, and
    //  whose odd ones are zeros.
    static std::vector<Byte>  MakeDisk()
    {
        std::vector<Byte>  image (NibbleFormat::kImageByteSize);



        for (size_t at = 0; at < image.size(); at += kSectorBytes * 2)
        {
            size_t  sector = at / kSectorBytes;
            size_t  offset = GetOffset ((Byte) (sector / kSectors), (Byte) (sector % kSectors));

            for (size_t i = 0; i < kSectorBytes; i++)
            {
                image[offset + i] = (Byte) (i * 7 + sector * 29 + 5);
            }
        }

        return image;
    }

    //  Where a physical sector's bytes are in a DOS-ordered image.
    static size_t  GetOffset (Byte track, Byte sector)
    {
        return (size_t) (track * kSectors + SectorInterleave::GetDosFileIndexForPhysicalSector (sector)) * kSectorBytes;
    }

    //  Wires the host to the machine's cassette port, in place of its
    //  recorder.
    void  Connect (EmulatedCassetteAudio::Faults faults = EmulatedCassetteAudio::Faults(), uint32_t rate = 44100)
    {
        host.reset();
        stream.reset();
        audio.reset();

        audio  = std::make_shared<EmulatedCassetteAudio> (machine, rate, faults);
        stream = std::make_shared<LoggedStream> (audio);
        host   = std::make_unique<CassoLinkHost> (stream, folder, [] () { return std::array<Byte, 4> {}; });
        host->SetProgramChip (LinkChip::Cassette);
    }

    //  BASIC started from its entry point rather than from the boot, which
    //  waits for a disk.
    void  RunToPrompt()
    {
        static constexpr uint64_t  kResetCycles = 1'000'000;
        static constexpr uint64_t  kSlice       = 100'000;
        static constexpr uint64_t  kPromptCap   = 4'000'000;
        static constexpr Word      kBasicEntry  = 0xE000;

        uint64_t  spent = 0;



        machine.RunCycles (kResetCycles);
        machine.GetCpu()->SetPC (kBasicEntry);

        while (Screen().find ("| ]") == std::string::npos && spent < kPromptCap)
        {
            spent += machine.RunCycles (kSlice);
        }

        Assert::IsTrue (spent < kPromptCap, WideScreen().c_str());
    }

    //  The program where the Monitor's tape read puts it, and run.
    void  Place()
    {
        std::vector<Byte>  program;
        std::string        errors;
        Word               at = LinkProgram::kProgramAddress;



        AssertSucceeded (LinkProgram::AssembleProgram (program, errors, LinkChip::Cassette));

        for (Byte b : program)
        {
            machine.GetCpu()->WriteByte (at++, b);
        }

        machine.GetCpu()->SetPC (LinkProgram::kProgramAddress);
    }

    void  Type (const std::string & text)
    {
        for (char ch : text)
        {
            AssertSucceeded (KeystrokeInjector::InjectKey (machine, (Byte) ch));
        }
    }

    std::vector<Byte>  ReadSectors (Byte track, std::span<const Byte> sectors)
    {
        HRESULT            hr     = S_OK;
        std::vector<Byte>  data;
        CassoLinkStatus    status;



        hr = host->ReadSectors (1, track, sectors, data, status);
        Assert::AreEqual (S_OK, hr, WideScreen().c_str());
        Assert::AreEqual<int> (CassoLinkHost::kErrorNone, status.error, std::format (L"track {}", track).c_str());
        return data;
    }

    void  WriteSectors (Byte track, std::span<const Byte> sectors, std::span<const Byte> data)
    {
        HRESULT          hr     = S_OK;
        CassoLinkStatus  status;



        hr = host->WriteSectors (1, track, sectors, data, status);
        Assert::AreEqual (S_OK, hr, WideScreen().c_str());
        Assert::AreEqual<int> (CassoLinkHost::kErrorNone, status.error, std::format (L"track {}", track).c_str());
    }

    //  The sectors as they are in the image mounted, in the order given.
    std::vector<Byte>  GetImageSectors (Byte track, std::span<const Byte> sectors) const
    {
        std::vector<Byte>  data;



        for (Byte sector : sectors)
        {
            size_t  offset = GetOffset (track, sector);

            data.insert (data.end(), disk.begin() + (ptrdiff_t) offset, disk.begin() + (ptrdiff_t) (offset + kSectorBytes));
        }

        return data;
    }

    std::string  Screen()
    {
        std::string  text;



        for (const std::string & row : TextScreenScraper::Scrape40 (machine.GetMemoryBus(), 0x0400))
        {
            text += row + " | ";
        }

        return text;
    }

    std::wstring  WideScreen()
    {
        return TextEncoding::NarrowToWide (Screen());
    }
};
