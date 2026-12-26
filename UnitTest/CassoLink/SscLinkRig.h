#pragma once

#include "Pch.h"

#include "../EhmTestHelper.h"
#include "../EmuTests/FixtureProvider.h"
#include "../EmuTests/GuestSession.h"
#include "../EmuTests/SscMachine.h"
#include "CassoLink/CassoLinkHost.h"
#include "CassoLink/LinkBootstrap.h"
#include "CassoLink/LinkProgram.h"
#include "Devices/Disk/DiskImageStore.h"
#include "Machines/Apple2/Common/SectorInterleave.h"
#include "Seams/InProcessByteStream.h"
#include "InMemoryCassoLinkFolder.h"
#include "ProgramPreload.h"
#include "SteppedByteStream.h"





////////////////////////////////////////////////////////////////////////////////
//
//  SscLinkRig
//
//  An SscMachine with the DOS 3.3 fixture in drive 2, the PC on the card's
//  connector, and a CassoLinkHost on the test's thread through a
//  SteppedByteStream. The machine starts from a link disk or at BASIC's prompt.
//
////////////////////////////////////////////////////////////////////////////////

struct SscLinkRig : SscMachine
{
    static constexpr uint64_t  kCharCycles    = (uint64_t) LinkBootstrap::kCharPauseUs * kClockHz / 1'000'000;
    static constexpr uint64_t  kLineCycles    = (uint64_t) LinkBootstrap::kLinePauseMs * kClockHz / 1'000;
    static constexpr uint64_t  kLoaderWait    = (uint64_t) LinkBootstrap::kLoaderReadyWaitMs * kClockHz / 1'000;
    static constexpr DWORD     kLinkBaud      = 115200;
    static constexpr int       kDiskSlot      = 6;

    std::shared_ptr<InProcessByteStream>  machineEnd;
    std::shared_ptr<InProcessByteStream>  pcEnd;
    std::shared_ptr<SteppedByteStream>    stream;
    InMemoryCassoLinkFolder               folder;
    std::unique_ptr<CassoLinkHost>        host;
    std::vector<Byte>                     disk;

    explicit SscLinkRig (const Setup & setup)
        : SscMachine (setup)
    {
        FixtureProvider       fixtures;
        std::vector<uint8_t>  bytes;



        AssertSucceeded (fixtures.OpenFixture ("CassoExplorer/dos33.dsk", bytes));
        disk.assign (bytes.begin(), bytes.end());

        AssertSucceeded (machine.GetDiskStore().MountFromBytes (kDiskSlot, 1, "", DiskFormat::Dsk, disk));

        InProcessByteStream::CreateVirtualPair (machineEnd, pcEnd);
        AssertSucceeded (machine.GetConnectors().AttachSerialStream (setup.slot, machineEnd));

        stream = std::make_shared<SteppedByteStream> (machine, pcEnd);
        host   = std::make_unique<CassoLinkHost> (stream, folder, [] () { return std::array<Byte, 4> {}; });
    }

    //  Boots the disk image in drive 1 until the loader's screen lists an
    //  interface.
    void  BootToWaiting (const std::vector<Byte> & boot)
    {
        AssertSucceeded (machine.GetDiskStore().MountFromBytes (kDiskSlot, 0, "", DiskFormat::Dsk, boot));
        GuestSession::StartFromPowerOn (machine);
        RunUntilWaiting();
    }

    //  The universal disk's loader written to memory where the disk loads it,
    //  and started, until its screen lists an interface.
    void  StartUniversalLoader (const LinkShimOptions & options)
    {
        std::vector<Byte>  payload;
        Word               at = LinkProgram::kUniversalAddress;



        AssertSucceeded (LinkProgram::BuildUniversalPayload (options, payload));
        machine.GetRunner().RunCycles (kResetCycles);

        for (Byte value : payload)
        {
            machine.GetCpu()->WriteByte (at++, value);
        }

        machine.GetCpu()->SetPC (LinkProgram::kUniversalAddress);
        RunUntilWaiting();
    }

    void  RunUntilWaiting()
    {
        RunUntil ([this] () { return Row (2).starts_with ("WAITING FOR THE PC ON:") && IsAnyListed(); }, kMostCycles, L"the waiting screen");
    }

    //  Whether the waiting screen lists an interface, on any of its rows from
    //  the first.
    bool  IsAnyListed()
    {
        std::vector<std::string>  rows = Rows();



        return std::any_of (rows.begin() + 4, rows.end(), [] (const std::string & row) { return !row.empty(); });
    }

    //  The lines written to the card, each character at the session's pace.
    //  Each line but the last is followed by the prompt, which has to be on
    //  the screen within the session's pause after a line.
    void  Send (const std::vector<std::string> & lines)
    {
        for (const std::string & line : lines)
        {
            for (char c : line)
            {
                AssertSucceeded (pcEnd->Write (reinterpret_cast<const Byte *> (&c), 1));
                machine.GetRunner().RunCycles (kCharCycles);
            }

            if (&line != &lines.back())
            {
                RunUntil ([this] () { return IsAtPrompt (GetPrompt()) || IsAtPrompt ('*'); }, kLineCycles, L"the prompt after a line");
                machine.GetRunner().RunCycles (kStepCycles);
            }
        }
    }

    //  Whether the loader's or the probe's $A5 arrives within `most` cycles.
    bool  IsReadySent (uint64_t most)
    {
        Byte      got[64] = {};
        size_t    read    = 0;
        uint64_t  spent   = 0;
        bool      isSent  = false;



        while (!isSent && spent <= most)
        {
            AssertSucceeded (pcEnd->Read (got, sizeof (got), 0, read));
            isSent = std::find (got, got + read, LinkBootstrap::kLoaderReady) != got + read;

            if (!isSent)
            {
                spent += machine.GetRunner().RunCycles (kStepCycles);
            }
        }

        return isSent;
    }

    //  The loader typed into the monitor through the card, its $A5, and the
    //  shim sent to it.
    void  Bootstrap()
    {
        std::vector<std::string>  lines;
        std::vector<Byte>         transfer;



        AssertSucceeded (LinkBootstrap::BuildLines (lines));
        Send (lines);
        Assert::IsTrue (IsReadySent (kLoaderWait), Widen ("the loader's $A5: " + Screen()).c_str());

        AssertSucceeded (LinkBootstrap::BuildShimTransfer (kLinkBaud, transfer));
        AssertSucceeded (pcEnd->Write (transfer.data(), transfer.size()));
    }

    //  The link program started by the shim, which is running (ProgramPreload).
    void  StartProgram()
    {
        ProgramPreload::Load (machine, *pcEnd);
    }

    //  A sector of drive 2 read over the link and compared with the image's.
    void  AssertReads (Byte track, Byte sector, const wchar_t * what)
    {
        const Byte         sectors[] = { sector };
        std::vector<Byte>  data;
        CassoLinkStatus    status;



        AssertSucceeded (host->ReadSectors (2, track, sectors, data, status));
        Assert::AreEqual<int> (CassoLinkHost::kErrorNone, status.error, what);
        Assert::IsTrue (data == GetImageSector (track, sector), what);
    }

    //  A link disk of an earlier version of Casso. universal-1.34.2.dsk is the
    //  universal disk built from the sources of v1.34.2, whose program is
    //  version 126, and link-shim11-19200.dsk has version 11 of the shim.
    static std::vector<Byte>  ReadLinkDisk (const char * name)
    {
        FixtureProvider       fixtures;
        std::vector<uint8_t>  bytes;



        AssertSucceeded (fixtures.OpenFixture (std::string ("CassoLink/") + name, bytes));
        return std::vector<Byte> (bytes.begin(), bytes.end());
    }

    //  Drive 2 read by this version's program, loaded over the link by this
    //  version's shim.
    void  AssertReadsWithTheCurrentProgram (Byte track, Byte sector)
    {
        AssertReads (track, sector, L"drive 2's catalog over an older disk's link");

        Assert::AreEqual<int> (LinkProgram::kProgramVersion, host->GetClient().programVersion, L"the current program is loaded");
        Assert::AreEqual<int> (LinkProgram::kShimVersion, host->GetClient().shimVersion, L"over the current shim");
        Assert::IsTrue (host->HasStreamRules());
    }

    //  A physical sector of drive 2's image.
    std::vector<Byte>  GetImageSector (Byte track, Byte sector) const
    {
        size_t  offset = (size_t) (track * 16 + SectorInterleave::GetDosFileIndexForPhysicalSector (sector)) * 256;



        return std::vector<Byte> (disk.begin() + (ptrdiff_t) offset, disk.begin() + (ptrdiff_t) offset + 256);
    }
};
