#include "Pch.h"

#include "DirectBootGuest.h"
#include "EhmTestHelper.h"
#include "FakeDiskFileIo.h"
#include "GuestSession.h"
#include "Devices/Disk/DiskCommandRunner.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





////////////////////////////////////////////////////////////////////////////////
//
//  GuestVisibleDirectBootTests
//
//  A direct-boot disk against DOS 3.3: the same program as the only thing on a
//  disk, and as a binary that a bootable DOS 3.3 disk's greeting runs. The
//  counts are emulated cycles, so they are the same on every host. The unit
//  suite's DirectBootGuestTests has the direct boot alone.
//
////////////////////////////////////////////////////////////////////////////////

TEST_CLASS (GuestVisibleDirectBootTests)
{
public:

    static constexpr const char *  kImagePath = "C:\\disks\\boot.dsk";
    static constexpr const char *  kHostFile  = "C:\\build\\prog.bin";

    static constexpr const char *  kBinaryName   = "PROG";
    static constexpr const char *  kGreetingName = "GREET";

    //  Applesoft, for the greeting a booting DOS 3.3 actually runs.
    static constexpr Byte  kPrintToken   = 0xBA;
    static constexpr Byte  kChrToken     = 0xE7;
    static constexpr Byte  kLineNumber   = 10;
    static constexpr Word  kProgramStart = 0x0801;

    //  SC-007's bar, as a ratio rather than a number of cycles, because the
    //  cost of a DOS boot is not ours to fix.
    static constexpr uint64_t  kDirectMustBeThisMuchFaster = 4;


    //  Tokenized by hand: 10 PRINT: PRINT CHR$(4);"BRUN PROG". There is no
    //  tokenizer in this build, and one line is small enough to read. The
    //  bare PRINT ahead of the command guarantees the cursor is at the start
    //  of a line, which is where DOS looks for its command character.
    static void AppendText (std::vector<Byte> & inOutProgram, const std::string & text)
    {
        size_t  i = 0;

        for (i = 0; i < text.size(); i++)
        {
            inOutProgram.push_back ((Byte) text[i]);
        }
    }

    static std::vector<Byte> MakeBrunGreeting()
    {
        std::vector<Byte>  program;
        Word               nextAt = 0;

        program.push_back (0);   program.push_back (0);         // link, filled in below
        program.push_back (kLineNumber);   program.push_back (0);

        program.push_back (kPrintToken);
        AppendText (program, ":");
        program.push_back (kPrintToken);
        program.push_back (kChrToken);
        AppendText (program, std::string ("(4);\"BRUN ") + kBinaryName + "\"");

        program.push_back (0);                                  // end of line

        //  Applesoft chains its lines by ADDRESS, so the link is where this
        //  line ends once loaded at the start of program space.
        nextAt = (Word) (kProgramStart + program.size());

        program[0] = (Byte) (nextAt & 0xFF);
        program[1] = (Byte) (nextAt >> 8);

        program.push_back (0);   program.push_back (0);         // end of program

        return program;
    }


    //
    //  ------------------------------------------------------------------
    //  Building the two disks.
    //  ------------------------------------------------------------------
    //

    static CommandLineOptions MakeOptions (CommandLineOptions::DiskOptions::Command command)
    {
        CommandLineOptions  options;

        options.subcommand     = CommandLineOptions::Subcommand::Disk;
        options.disk.command      = command;
        options.disk.imagePath = kImagePath;

        return options;
    }

    static std::vector<Byte> PlaceFile (const std::vector<Byte>  & image,
                                        const std::vector<Byte>  & bytes,
                                        const char               * name,
                                        const char               * typeName,
                                        Word                       loadAddress,
                                        bool                       hasLoadAddress)
    {
        FakeDiskFileIo      io;
        CommandLineOptions  put = MakeOptions (CommandLineOptions::DiskOptions::Command::Put);

        io.files[kImagePath]  = image;
        io.stamps[kImagePath] = FileStamp { image.size(), 100 };
        io.files[kHostFile]   = bytes;
        io.stamps[kHostFile]  = FileStamp { bytes.size(), 100 };

        put.disk.hostFile       = kHostFile;
        put.disk.path           = name;
        put.disk.typeName       = typeName;
        put.disk.loadAddress    = loadAddress;
        put.disk.hasLoadAddress = hasLoadAddress;

        {
            DiskCommandRunner  runner (io);

            Assert::AreEqual (DiskCommandResult::kClean, runner.Run (put).exitStatus,
                L"the placement must succeed before there is anything to boot into");
        }

        Assert::IsTrue (io.HasNoTemporaryFiles(), L"leaving no temporary beside the image");

        return io.files[kImagePath];
    }

    static std::vector<Byte> SetStartupTo (const std::vector<Byte> & image, const char * name)
    {
        FakeDiskFileIo      io;
        CommandLineOptions  boot = MakeOptions (CommandLineOptions::DiskOptions::Command::Boot);

        io.files[kImagePath]  = image;
        io.stamps[kImagePath] = FileStamp { image.size(), 100 };

        boot.disk.path = name;

        {
            DiskCommandRunner  runner (io);

            Assert::AreEqual (DiskCommandResult::kClean, runner.Run (boot).exitStatus,
                L"setting the startup program must succeed");
        }

        return io.files[kImagePath];
    }

    //  The same program, delivered the way it would be without this feature:
    //  a binary on a bootable DOS 3.3 disk, with a greeting that BRUNs it.
    //  That is the whole of the alternative, and it is what SC-007 compares
    //  against.
    static std::vector<Byte> BuildDos33Equivalent (const std::vector<Byte> & program)
    {
        std::vector<Byte>  image = GuestSession::RequireDos33Master();

        image = PlaceFile   (image, program, kBinaryName, "B", DirectBootGuest::kLoadAddress, true);
        image = PlaceFile   (image, MakeBrunGreeting(), kGreetingName, "A", 0, false);
        image = SetStartupTo (image, kGreetingName);

        return image;
    }


    //
    //  ------------------------------------------------------------------
    //  What the two disks cost, measured rather than asserted.
    //
    //  READ THIS BEFORE THE ASSERTIONS. The bar is a quarter, and it is
    //  applied to what the two DISKS spend, which is the whole boot minus the
    //  part the controller ROM spends before either disk's first byte
    //  executes. That part is measured here rather than assumed, and it is
    //  measured on BOTH images and required to be identical, because the
    //  subtraction is only legitimate if it is the same constant on both
    //  sides.
    //
    //  It has to be excluded, because it is bigger than the bar. The ROM
    //  recalibrates the head with eighty half-steps, each waiting through the
    //  monitor's own delay, and then reads a sector -- about 1.6 million
    //  cycles, a second and a half of a real machine's life, and more than a
    //  quarter of everything a DOS 3.3 boot spends. Applied to the whole
    //  boot, a bar of a quarter is therefore not merely missed but
    //  unreachable: no disk can beat it, including one holding nothing at
    //  all. The case below asserts that arithmetic rather than describing it,
    //  so the reinterpretation is a measurement in the suite instead of a
    //  claim in a document.
    //  ------------------------------------------------------------------
    //

    TEST_METHOD (ADirectBoot_ReachesTheProgramInUnderAQuarterOfWhatTheDos33RouteSpends)
    {
        //  The same binary, twice: once as the only thing on a disk, and once
        //  the way it would be delivered without this feature -- placed on a
        //  bootable DOS 3.3 master with a greeting that BRUNs it.
        constexpr Word                kLoadAddress = DirectBootGuest::kLoadAddress;
        std::vector<Byte>             program      = DirectBootGuest::MakeProgram (kLoadAddress);
        std::vector<Byte>             direct       = DirectBootGuest::BuildImage (program, kLoadAddress, kLoadAddress);
        std::vector<Byte>             viaDos       = BuildDos33Equivalent (program);
        Word                          hangAt       = DirectBootGuest::GetHangAddress (kLoadAddress);
        DirectBootGuest::BootOutcome  fast         = DirectBootGuest::Boot (direct, hangAt, 0, 0);
        DirectBootGuest::BootOutcome  slow         = DirectBootGuest::Boot (viaDos, hangAt, 0, 0);
        char                          note[512]    = {};
        std::string                   text;
        std::wstring                  verdict;
        uint64_t                      fromDirect   = 0;
        uint64_t                      fromDos      = 0;
        size_t                        i            = 0;



        Assert::IsTrue (slow.reached,
            L"the DOS 3.3 route must reach the program, or there is nothing to compare "
            L"against and the ratio below would be a comparison with a ceiling");

        Assert::IsTrue (slow.signature,
            L"and must have run it -- the same two bytes, from the same binary");

        Assert::IsTrue (fast.reached, L"the direct-boot disk must reach the program too");

        Assert::IsTrue (fast.signature, L"and run it");

        Assert::AreEqual (fast.handoff, slow.handoff,
            L"the two boots must spend exactly the same getting to the point where the "
            L"disk's own code starts -- same ROM, same recalibrate, same first sector -- "
            L"which is what makes it a shared constant that can be taken off both sides "
            L"rather than a convenient subtraction");

        fromDirect = fast.cycles - fast.handoff;
        fromDos    = slow.cycles - slow.handoff;

        snprintf (note, sizeof (note),
                  "SC-007: the controller ROM spends %llu emulated cycles before either "
                  "disk runs. Past that, the direct-boot image reached the payload in %llu "
                  "and the same binary BRUN from DOS 3.3 took %llu (%.1f%%). Whole boots: "
                  "%llu against %llu (%.1f%%)",
                  (unsigned long long) fast.handoff,
                  (unsigned long long) fromDirect,
                  (unsigned long long) fromDos,
                  100.0 * (double) fromDirect / (double) fromDos,
                  (unsigned long long) fast.cycles,
                  (unsigned long long) slow.cycles,
                  100.0 * (double) fast.cycles / (double) slow.cycles);

        Logger::WriteMessage (note);

        //  The measurement itself goes into the failure text, so a run that
        //  misses the bar says by how much rather than only that it did.
        text = std::string ("a direct boot must reach the payload in under a quarter of "
                            "what the equivalent DOS 3.3 route spends -- ") + note;

        for (i = 0; i < text.size(); i++)
        {
            verdict.push_back ((wchar_t) text[i]);
        }

        Assert::IsTrue (fromDirect * kDirectMustBeThisMuchFaster < fromDos, verdict.c_str());

        //  And the arithmetic that makes the whole-boot form of the same bar
        //  unreachable. If this ever stops holding, the exclusion above is no
        //  longer necessary and the gate should be tightened onto the whole
        //  boot -- which is why it is asserted rather than written down.
        Assert::IsTrue (fast.handoff * kDirectMustBeThisMuchFaster > slow.cycles,
            L"the controller ROM alone costs more than a quarter of a DOS 3.3 boot, so no "
            L"disk of any kind can reach its payload in under a quarter of one");
    }
};
