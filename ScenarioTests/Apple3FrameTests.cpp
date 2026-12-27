#include "Pch.h"

#include "Apple3Guest.h"

#include "EmuTests/GuestSession.h"
#include "EmuTests/TestMachine.h"
#include "HResultAssert.h"
#include "Core/MachineConfig.h"
#include "Machines/Apple3/Apple3Screen.h"
#include "Machines/Apple3/Apple3System.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;
namespace fs = std::filesystem;





////////////////////////////////////////////////////////////////////////////////
//
//  Apple3FrameTests
//
//  Casso's half of scripts/CompareMameFrame.ps1. One test makes a Business
//  BASIC disk for each video mode, whose startup program draws in that mode
//  and then loops. The other boots disks and writes the frame each has drawn,
//  one byte for the color number of each dot.
//
//  Each disk has a separate machine and thread.
//
////////////////////////////////////////////////////////////////////////////////

TEST_CLASS (Apple3FrameTests)
{
public:

    using Guest = Apple3Guest;

    static constexpr DWORD    kEnvironmentChars = 4096;
    static constexpr LPCWSTR  kpszFolder        = L"CASSO_FRAME_FOLDER";
    static constexpr LPCWSTR  kpszSeconds       = L"CASSO_FRAME_SECONDS";


    struct ModeDisk
    {
        const char                      * name = nullptr;
        std::vector<std::string>          program;
        std::vector<Byte>                 bytes;
        std::unique_ptr<TestMachine>      machine;
    };


    struct Frame
    {
        fs::path                          disk;
        std::vector<Byte>                 colors;
        std::unique_ptr<TestMachine>      machine;
    };


    static void Configure (MachineConfig & config) { config.memoryK = 256; }


    static std::wstring RequireEnvironment (LPCWSTR name)
    {
        std::wstring  value (kEnvironmentChars, L'\0');
        DWORD         chars = GetEnvironmentVariableW (name, value.data(), kEnvironmentChars);



        Assert::IsTrue (chars > 0 && chars < kEnvironmentChars, name);
        value.resize (chars);

        return value;
    }


    //  Lines across the whole screen in every color, crossing at the center,
    //  and text in the graphics driver's font.
    static std::vector<std::string> MakeGraphicsProgram (int mode, int width, int step, int page = 1)
    {
        std::string  last = std::to_string (width - 1);
        std::string  each = std::to_string (step);



        return
        {
            "10 INVOKE \"BGRAF.INV\":OPEN#1,\".GRAFIX\"",
            "20 PERFORM GRAFIXMODE(%" + std::to_string (mode) + ",%" + std::to_string (page) + "):PERFORM INITGRAFIX",
            "30 PERFORM FILLPORT:PERFORM GRAFIXON",
            "40 FOR I=0 TO " + last + " STEP " + each,
            "50 C=I/" + each + ":C=C-16*INT(C/16):X=" + last + "-I",
            "60 PERFORM PENCOLOR(%C):PERFORM MOVETO(%I,%0):PERFORM LINETO(%X,%191):NEXT",
            "70 PERFORM PENCOLOR(%15):PERFORM MOVETO(%0,%100)",
            "80 PRINT#1;\"Casso 0123456789\"",
            "90 GOTO 90",
        };
    }


    //  Every printing character, normal and inverse.
    static std::vector<std::string> MakeTextProgram (int mode)
    {
        return
        {
            "10 PRINT CHR$(16);CHR$(" + std::to_string (mode) + ");CHR$(28);",
            "20 FOR I=32 TO 126:PRINT CHR$(I);:NEXT:PRINT CHR$(18);",
            "30 FOR I=32 TO 126:PRINT CHR$(I);:NEXT:PRINT CHR$(17);",
            "40 GOTO 40",
        };
    }


    //  A line of text in each color, on the color opposite it.
    static std::vector<std::string> MakeColorTextProgram()
    {
        return
        {
            "10 PRINT CHR$(16);CHR$(1);CHR$(28);",
            "20 FOR I=0 TO 15:PRINT CHR$(19);CHR$(I);CHR$(20);CHR$(15-I);",
            "30 PRINT \"Casso color \";I:NEXT",
            "40 GOTO 40",
        };
    }


    //  Runs `work` on each item's machine, one thread for each.
    template <typename Item>
    static void RunEach (std::vector<Item> & items, const std::function<void (Item &)> & work)
    {
        std::vector<std::thread>  threads;



        for (Item & item : items)
        {
            item.machine->ReleaseDiskOwnership();

            threads.emplace_back ([&item, &work] ()
            {
                item.machine->ClaimDiskOwnership();
                work (item);
                item.machine->ReleaseDiskOwnership();
            });
        }

        for (std::thread & thread : threads)
        {
            thread.join();
        }

        for (Item & item : items)
        {
            item.machine->ClaimDiskOwnership();
        }
    }


    static void WriteFile (const fs::path & path, const std::vector<Byte> & bytes)
    {
        std::ofstream  stream (path, std::ios::binary);



        stream.write (reinterpret_cast<const char *> (bytes.data()), (std::streamsize) bytes.size());
        Assert::IsTrue (stream.good(), path.c_str());
    }


    TEST_METHOD (OnDemand_WriteModeDisks)
    {
        constexpr int          kSaveSeconds = 5;
        fs::path               folder       = RequireEnvironment (kpszFolder);
        Guest::Boot            boot         = Guest::MakeBoot (Configure, Guest::MakeBasicWithNoStartup(), "\n)");
        std::vector<ModeDisk>  disks;



        disks.push_back ({ "text40",      MakeTextProgram      (0) });
        disks.push_back ({ "text40color", MakeColorTextProgram() });
        disks.push_back ({ "text80",      MakeTextProgram      (2) });
        disks.push_back ({ "hires280",    MakeGraphicsProgram  (0, 280, 7) });
        disks.push_back ({ "color280",    MakeGraphicsProgram  (1, 280, 7) });
        disks.push_back ({ "hires560",    MakeGraphicsProgram  (2, 560, 14) });
        disks.push_back ({ "color140",    MakeGraphicsProgram  (3, 140, 5) });
        disks.push_back ({ "hires280-2",  MakeGraphicsProgram  (0, 280, 7,  2) });
        disks.push_back ({ "color280-2",  MakeGraphicsProgram  (1, 280, 7,  2) });
        disks.push_back ({ "hires560-2",  MakeGraphicsProgram  (2, 560, 14, 2) });
        disks.push_back ({ "color140-2",  MakeGraphicsProgram  (3, 140, 5,  2) });

        for (ModeDisk & disk : disks)
        {
            disk.machine = std::make_unique<TestMachine> ("Apple3", TestMachine::Video::Timed, Configure);
            Guest::LoadBoot (*disk.machine, boot);
        }

        RunEach<ModeDisk> (disks, [] (ModeDisk & disk)
        {
            for (const std::string & line : disk.program)
            {
                Guest::RunCommand (*disk.machine, line);
            }

            Guest::RunCommand (*disk.machine, "SAVE HELLO");
            disk.machine->GetRunner().RunCycles (Guest::kTicksPerSecond * kSaveSeconds);
        });

        for (ModeDisk & disk : disks)
        {
            disk.bytes = Guest::GetDiskBytes (*disk.machine, Guest::kDrive1);
            Assert::IsFalse (disk.bytes == boot.disk, std::wstring (disk.name, disk.name + strlen (disk.name)).c_str());
            WriteFile (folder / (std::string (disk.name) + ".dsk"), disk.bytes);
        }
    }


    //  Every .dsk and .woz in the folder is booted for the given seconds, and
    //  its frame is written beside it as a .idx file.
    TEST_METHOD (OnDemand_WriteFrames)
    {
        fs::path            folder  = RequireEnvironment (kpszFolder);
        uint64_t            seconds = std::stoull (RequireEnvironment (kpszSeconds));
        std::vector<Frame>  frames;



        for (const fs::directory_entry & entry : fs::directory_iterator (folder))
        {
            bool  isWoz = entry.path().extension() == ".woz";

            if (isWoz || entry.path().extension() == ".dsk")
            {
                std::ifstream      stream (entry.path(), std::ios::binary);
                std::vector<Byte>  bytes  ((std::istreambuf_iterator<char> (stream)), std::istreambuf_iterator<char>());
                Frame              frame;

                frame.disk    = entry.path();
                frame.machine = std::make_unique<TestMachine> ("Apple3", TestMachine::Video::Timed, Configure);
                Guest::MountBytes (*frame.machine, Guest::kDrive1, isWoz ? "boot.woz" : "boot.dsk", isWoz ? DiskFormat::Woz : DiskFormat::Dsk, bytes);
                frames.push_back (std::move (frame));
            }
        }

        Assert::IsFalse (frames.empty(), L"The folder has no .dsk or .woz file");

        RunEach<Frame> (frames, [seconds] (Frame & frame)
        {
            std::unique_ptr<Apple3Screen>  screen = std::make_unique<Apple3Screen>();

            frame.machine->GetRunner().RunCycles (Guest::kTicksPerSecond * seconds);
            frame.machine->GetApple3()->GetVideo().Render (*screen);

            for (int y = 0; y < Apple3Screen::kHeight; y++)
            {
                for (int x = 0; x < Apple3Screen::kWidth; x++)
                {
                    frame.colors.push_back (screen->Get (x, y));
                }
            }
        });

        for (const Frame & frame : frames)
        {
            fs::path  out = frame.disk;

            WriteFile (out.replace_extension (".idx"), frame.colors);
        }
    }
};
