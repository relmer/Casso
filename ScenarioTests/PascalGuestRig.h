#pragma once

#include "Apple3Guest.h"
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
#include "Machines/Apple2/Common/IVolume.h"
#include "Machines/Apple2/Common/PascalVolume.h"
#include "Machines/Apple2/Common/VolumeImage.h"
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
    const char    * update   = nullptr;     // the disk with SOS.INTERP and SYSTEM.PASCAL, for the version Apple released as an update

    bool          IsApple3() const { return version >= PascalVersion::Apple3_10; }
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
    { "Apple3-1.0", "apple3-pascal-1.0-1.dsk", nullptr, PascalVersion::Apple3_10 },
    { "Apple3-1.1", "apple3-pascal-1.1-1.dsk", nullptr, PascalVersion::Apple3_11 },
    { "Apple3-1.2", "apple3-pascal-1.1-1.dsk", nullptr, PascalVersion::Apple3_12, "apple3-pascal-1.2-update1.dsk" },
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
    static constexpr uint64_t  kBudgetCycles = 240'000'000;

    MachineHandlerRig<BreakpointHandlers>  rig;
    ExecutionHandlers                      execution;
    PascalHandlers                         pascalHandlers;
    PascalTargetMemory                     memory;
    PascalMachine                          machine;

    //  `others` are more fixtures, whose code files are put on the disk.
    PascalGuestRig (const PascalSystem & system, const char * program, std::span<const char * const> others = {})
        : rig (MakeRig (system)), memory (rig.target), machine (memory)
    {
        std::vector<Byte>  boot = GuestSession::RequireFetchedDisk (system.bootDisk);



        rig.session.AddHandler (&execution);
        rig.session.AddHandler (&pascalHandlers);

        RemoveFile (boot, "SYSTEM.FILER");

        if (!system.IsApple3())
        {
            RemoveFile (boot, "SYSTEM.EDITOR");
        }

        if (system.update != nullptr)
        {
            std::vector<Byte>  update = GuestSession::RequireFetchedDisk (system.update);



            ReplaceFile (boot, "SOS.INTERP",    ReadFile (update, "SOS.INTERP"),    PascalVolume::kKindData);
            ReplaceFile (boot, "SYSTEM.PASCAL", ReadFile (update, "SYSTEM.PASCAL"), PascalVolume::kKindData);
        }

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

        Mount (system, boot);
        m_boot = std::move (boot);
    }

    //  The boot disk as it is, for a test that uses Apple's programs.
    explicit PascalGuestRig (const PascalSystem & system)
        : rig (MakeRig (system)), memory (rig.target), machine (memory)
    {
        rig.session.AddHandler (&execution);
        rig.session.AddHandler (&pascalHandlers);
        Mount (system, GuestSession::RequireFetchedDisk (system.bootDisk));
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
        if (rig.machine.GetApple3() != nullptr)
        {
            Apple3Guest::Type (rig.machine, std::string (1, key));
            return;
        }

        rig.machine.GetRefs().keyboard->PressKey ((Byte) key);
    }

    //  A word of the interpreter's zero page or of a frame. They are in main
    //  memory on an Apple II, and in SOS's zero page for programs and the bank of
    //  the frames on an Apple ///, whichever bank the 6502 reads now.
    Word PeekMain (Word address)
    {
        constexpr Word  kPage          = 0x100;
        constexpr Word  kZeroPage      = 0x1A00;
        constexpr Word  kFrameBankByte = 0x1653;
        Byte            low            = 0;
        Byte            high           = 0;



        if (rig.machine.GetApple3() != nullptr)
        {
            Byte  extension = 0;
            auto  peek      = [&] (Word at, Byte & outValue)
            {
                return rig.target.TryPeek ((at < kPage) ? DebugAddress::MakeSystem ((Word) (kZeroPage + at)) : PascalAddress::GetDebugAddress (PascalAddress::Make (extension, at)), outValue);
            };



            Microsoft::VisualStudio::CppUnitTestFramework::Assert::IsTrue (rig.target.TryPeek (DebugAddress::MakeSystem (kFrameBankByte), extension));
            Microsoft::VisualStudio::CppUnitTestFramework::Assert::IsTrue (peek (address, low) && peek ((Word) (address + 1), high));
            return (Word) (low | (high << 8));
        }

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
        Mount (system, disk);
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



        if (rig.machine.GetApple3() != nullptr)
        {
            return Apple3Guest::GetScreenText (rig.machine);
        }

        for (const std::string & row : TextScreenScraper::Scrape (rig.machine))
        {
            text += row + "\n";
        }

        return text;
    }

private:

    static MachineHandlerRig<BreakpointHandlers> MakeRig (const PascalSystem & system)
    {
        if (system.IsApple3())
        {
            return MachineHandlerRig<BreakpointHandlers> ("Apple3", TestMachine::Video::Timed);
        }

        return MachineHandlerRig<BreakpointHandlers> ((system.disk128K != nullptr) ? "Apple2eEnhanced" : "Apple2e", TestMachine::Slots::DiskOnly);
    }

    void Mount (const PascalSystem & system, const std::vector<Byte> & disk)
    {
        if (system.IsApple3())
        {
            Apple3Guest::MountBytes (rig.machine, Apple3Guest::kDrive1, "pascal.dsk", DiskFormat::Dsk, disk);
            return;
        }

        GuestSession::Mount (rig.machine, disk);
    }

    //  An Apple ///'s disks are SOS disks, which have the ProDOS format.
    static std::unique_ptr<IVolume> OpenVolume (const std::vector<Byte> & sectors)
    {
        return VolumeImage::CreateVolume (VolumeImage::DetectFilesystem (sectors), sectors);
    }

    static std::vector<Byte> ReadFile (const std::vector<Byte> & sectors, const char * name)
    {
        FilePayload  payload;



        AssertSucceeded (OpenVolume (sectors)->Read (FilePath::FromName (name), payload), TextEncoding::NarrowToWide (name).c_str());

        return payload.bytes;
    }

    static void RemoveFile (std::vector<Byte> & ioSectors, const char * name)
    {
        std::vector<Byte>  changed;



        if (VolumeImage::DetectFilesystem (ioSectors) == VolumeKind::ProDos)
        {
            ioSectors = Apple3Guest::RemoveFile (ioSectors, name);
            return;
        }

        AssertSucceeded (PascalVolume (ioSectors).Delete (FilePath::FromName (name), changed), TextEncoding::NarrowToWide (name).c_str());
        ioSectors = std::move (changed);
    }

    static void WriteFile (std::vector<Byte> & ioSectors, const char * name, std::vector<Byte> bytes, Byte kind = PascalVolume::kKindNone)
    {
        FilePayload        payload;
        std::vector<Byte>  changed;



        payload.bytes = std::move (bytes);
        payload.type  = (kind != PascalVolume::kKindNone) ? kind : std::string (name).ends_with (".TEXT") ? PascalVolume::kKindText : PascalVolume::kKindCode;

        AssertSucceeded (OpenVolume (ioSectors)->Write (FilePath::FromName (name), payload, changed), TextEncoding::NarrowToWide (name).c_str());
        ioSectors = std::move (changed);
    }

    static void ReplaceFile (std::vector<Byte> & ioSectors, const char * name, std::vector<Byte> bytes, Byte kind = PascalVolume::kKindNone)
    {
        RemoveFile (ioSectors, name);
        WriteFile  (ioSectors, name, std::move (bytes), kind);
    }

    std::vector<Byte>  m_boot;
};
