#pragma once

#include "FixtureProvider.h"
#include "HResultAssert.h"
#include "Core/TextEncoding.h"
#include "Debugger/Handlers/BreakpointHandlers.h"
#include "Debugger/Handlers/ExecutionHandlers.h"
#include "Debugger/Handlers/PascalHandlers.h"
#include "Debugger/Pascal/PascalCodeFiles.h"
#include "Debugger/Pascal/PascalMachine.h"
#include "Debugger/Pascal/PascalSegmentTable.h"
#include "Debugger/Pascal/PascalTargetMemory.h"
#include "DebuggerTests/HandlerTestRig.h"
#include "Devices/Disk/FilePath.h"
#include "EmuTests/GuestSession.h"
#include "EmuTests/TextScreenScraper.h"
#include "Machines/Apple2/Common/PascalVolume.h"
#include "Machines/Apple2/Common/VolumeTypes.h"





////////////////////////////////////////////////////////////////////////////////
//
//  PascalSystem
//
//  A version of Apple Pascal the tests boot, with the disks its files are on.
//
////////////////////////////////////////////////////////////////////////////////

struct PascalSystem
{
    const char    * fixtures = nullptr;     // the folder of its fixtures
    const char    * bootDisk = nullptr;
    const char    * disk128K = nullptr;     // the disk with 128K.APPLE and 128K.PASCAL, or null for the 64K system
    PascalVersion   version  = PascalVersion::Unknown;

    std::string   GetText() const { return std::string (fixtures) + ((disk128K != nullptr) ? " 128K" : ""); }
    std::wstring  GetLabel() const { return TextEncoding::NarrowToWide (GetText()); }
};

static constexpr PascalSystem s_kPascalSystems[] =
{
    { "1.0", "apple-pascal-1.0-apple1.dsk", nullptr,                       PascalVersion::Apple2_10 },
    { "1.1", "apple-pascal-1.1-apple1.dsk", nullptr,                       PascalVersion::Apple2_11 },
    { "1.2", "apple-pascal-1.2-apple1.dsk", nullptr,                       PascalVersion::Apple2_12 },
    { "1.2", "apple-pascal-1.2-apple1.dsk", "apple-pascal-1.2-apple3.dsk", PascalVersion::Apple2_12 },
    { "1.3", "apple-pascal-1.3.dsk",        nullptr,                       PascalVersion::Apple2_13 },
    { "1.3", "apple-pascal-1.3.dsk",        "apple-pascal-1.3-apple3.dsk", PascalVersion::Apple2_13 },
};





////////////////////////////////////////////////////////////////////////////////
//
//  PascalGuestRig
//
//  A machine that boots Apple Pascal from a disk made in memory, from the
//  version's boot disk and a fixture's code file. The file is
//  SYSTEM.STARTUP, which Pascal runs when it starts, so nothing is typed.
//
////////////////////////////////////////////////////////////////////////////////

class PascalGuestRig
{
public:
    static constexpr uint64_t  kSliceCycles  = 2'000;
    static constexpr uint64_t  kBudgetCycles = 120'000'000;

    MachineHandlerRig<BreakpointHandlers>  rig;
    ExecutionHandlers                      execution;
    PascalHandlers                         pascalHandlers;
    PascalTargetMemory                     memory;
    PascalMachine                          machine;

    //  `others` are more fixtures, whose code files are put on the disk.
    PascalGuestRig (const PascalSystem & system, const char * program, std::span<const char * const> others = {})
        : rig ((system.disk128K != nullptr) ? "Apple2eEnhanced" : "Apple2e", TestMachine::Slots::DiskOnly), memory (rig.target), machine (memory)
    {
        std::vector<Byte>  boot = GuestSession::RequireFetchedDisk (system.bootDisk);



        rig.session.AddHandler (&execution);
        rig.session.AddHandler (&pascalHandlers);

        RemoveFile (boot, "SYSTEM.EDITOR");
        RemoveFile (boot, "SYSTEM.FILER");

        if (system.disk128K != nullptr)
        {
            std::vector<Byte>  extra = GuestSession::RequireFetchedDisk (system.disk128K);

            ReplaceFile (boot, "SYSTEM.APPLE",  ReadFile (extra, "128K.APPLE"));
            ReplaceFile (boot, "SYSTEM.PASCAL", ReadFile (extra, "128K.PASCAL"));
        }

        WriteFile (boot, "SYSTEM.STARTUP", ReadFixture (system, program, ".code"));

        for (const char * other : others)
        {
            WriteFile (boot, (std::string (other) + ".CODE").c_str(), ReadFixture (system, other, ".code"));
        }

        GuestSession::Mount (rig.machine, boot);
        m_boot = std::move (boot);
    }

    //  The boot disk as it is, for a test that uses Apple's programs.
    explicit PascalGuestRig (const PascalSystem & system)
        : rig ("Apple2e", TestMachine::Slots::DiskOnly), memory (rig.target), machine (memory)
    {
        rig.session.AddHandler (&execution);
        rig.session.AddHandler (&pascalHandlers);
        GuestSession::Mount (rig.machine, GuestSession::RequireFetchedDisk (system.bootDisk));
    }

    static std::vector<Byte> ReadFixture (const PascalSystem & system, const char * program, const char * suffix)
    {
        FixtureProvider    fixtures;
        std::vector<Byte>  bytes;
        std::string        path  = std::format ("Debugger/Pascal/{}/{}{}", system.fixtures, program, suffix);
        std::wstring       label = TextEncoding::NarrowToWide (path);



        AssertSucceeded (fixtures.OpenFixture (path, bytes), label.c_str());

        return bytes;
    }

    static PascalCodeImage ReadCode (const PascalSystem & system, const char * program)
    {
        PascalCodeImage  image;
        std::string      error;



        AssertSucceeded (PascalCodeImage::Read (ReadFixture (system, program, ".code"), image, error), TextEncoding::NarrowToWide (error).c_str());

        return image;
    }

    //  Runs until `isDone` is true between two instructions, or fails with the
    //  screen's text once the budget is spent.
    void RunUntil (const std::function<bool ()> & isDone, const wchar_t * what)
    {
        uint64_t  spent = 0;



        while (!isDone())
        {
            spent += rig.machine.GetRunner().RunCycles (kSliceCycles);

            if (spent > kBudgetCycles)
            {
                std::string  screen = GetScreen();

                Microsoft::VisualStudio::CppUnitTestFramework::Assert::Fail ((std::wstring (what) + L"\n" + TextEncoding::NarrowToWide (screen)).c_str());
            }
        }
    }

    void RunUntilScreenHas (const char * text)
    {
        RunUntil ([&] { return GetScreen().find (text) != std::string::npos; }, TextEncoding::NarrowToWide (text).c_str());
    }

    void PressKey (char key)
    {
        rig.machine.GetRefs().keyboard->PressKey ((Byte) key);
    }

    //  A word of main memory, where every build has its zero page and frames,
    //  whichever bank the 6502 reads now.
    Word PeekMain (Word address)
    {
        Byte  low  = 0;
        Byte  high = 0;



        Microsoft::VisualStudio::CppUnitTestFramework::Assert::IsTrue (rig.target.TrySelectMemorySpace ("MAIN"));
        Microsoft::VisualStudio::CppUnitTestFramework::Assert::IsTrue (rig.target.TryPeek (address, low) && rig.target.TryPeek ((Word) (address + 1), high));
        rig.target.TrySelectMemorySpace ({});
        return (Word) (low | (high << 8));
    }

    //  The boot disk again, with these files in place of the ones it had, as
    //  after a program is compiled, and the machine turned on again.
    void ReplaceProgram (const PascalSystem & system, const char * program, const std::string & listing, const char * listingFile)
    {
        std::vector<Byte>  disk      = m_boot;
        std::vector<Byte>  text;
        size_t             badOffset = 0;



        ReplaceFile (disk, "SYSTEM.STARTUP", ReadFixture (system, program, ".code"));

        AssertSucceeded (PascalVolume::EncodeText (listing, text, badOffset), L"the listing is not text");
        WriteFile (disk, listingFile, std::move (text));
        rig.machine.PowerCycle();
        GuestSession::Mount (rig.machine, disk);
    }

    //  Until the p-machine is in a segment of the program.
    void RunToProgram (const PascalCodeImage & image)
    {
        RunUntil ([&] { return IsIn (image); }, L"the program doesn't run");
    }

    bool IsIn (const PascalCodeImage & image)
    {
        PascalRegisters      registers;
        PascalLocation       location;
        PascalLoadedSegment  segment;



        if (!machine.Update (false) || !machine.TryGetLocation (location) || image.FindSegment (location.segment) == nullptr)
        {
            return false;
        }

        return machine.TryGetRegisters (registers) &&
               PascalSegmentTable::TryRead (machine, registers.seg, segment) &&
               segment.code.hash == image.FindSegment (location.segment)->hash;
    }

    std::string GetScreen()
    {
        std::string  text;



        for (const std::string & row : TextScreenScraper::Scrape (rig.machine))
        {
            text += row + "\n";
        }

        return text;
    }

private:
    static std::vector<Byte> ReadFile (const std::vector<Byte> & sectors, const char * name)
    {
        FilePayload  payload;



        AssertSucceeded (PascalVolume (sectors).Read (FilePath::FromName (name), payload), TextEncoding::NarrowToWide (name).c_str());

        return payload.bytes;
    }

    static void RemoveFile (std::vector<Byte> & ioSectors, const char * name)
    {
        std::vector<Byte>  changed;



        AssertSucceeded (PascalVolume (ioSectors).Delete (FilePath::FromName (name), changed), TextEncoding::NarrowToWide (name).c_str());
        ioSectors = std::move (changed);
    }

    static void WriteFile (std::vector<Byte> & ioSectors, const char * name, std::vector<Byte> bytes)
    {
        FilePayload        payload;
        std::vector<Byte>  changed;



        payload.bytes = std::move (bytes);
        payload.type  = std::string (name).ends_with (".TEXT") ? PascalVolume::kKindText : PascalVolume::kKindCode;

        AssertSucceeded (PascalVolume (ioSectors).Write (FilePath::FromName (name), payload, changed), TextEncoding::NarrowToWide (name).c_str());
        ioSectors = std::move (changed);
    }

    static void ReplaceFile (std::vector<Byte> & ioSectors, const char * name, std::vector<Byte> bytes)
    {
        RemoveFile (ioSectors, name);
        WriteFile  (ioSectors, name, std::move (bytes));
    }

    std::vector<Byte>  m_boot;
};
