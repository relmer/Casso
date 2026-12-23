#include "Pch.h"

#include "GuestProgramRig.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





////////////////////////////////////////////////////////////////////////////////
//
//  GuestStartupProgramTests
//
//  DOS 3.3 and ProDOS boot a disk on which `disk boot` set the startup
//  program, and that program runs with nothing typed. Each disk has a second
//  program that prints a different line, so a disk that always ran one of them
//  fails a test.
//
////////////////////////////////////////////////////////////////////////////////

TEST_CLASS (GuestStartupProgramTests)
{
public:

    static constexpr const char *  kChosen       = "CASSO BOOT";
    static constexpr const char *  kOther        = "OTHER PROGRAM";
    static constexpr const char *  kDosProgram   = "GREET";
    static constexpr const char *  kDosDefault   = "HELLO";
    static constexpr const char *  kProProgram   = "CASSO.SYSTEM";
    static constexpr const char *  kProDefault   = "BASIC.SYSTEM";


    TEST_METHOD (Dos33_ADiskSetToBootAProgram_RunsItWithNothingTyped)
    {
        std::vector<Byte>         image = MakeDosDisk();
        std::vector<std::string>  rows;



        GuestProgramRig::SetStartup (image, kDosProgram);
        rows = BootFloppy (image);

        Assert::IsTrue  (GuestSession::AnyRowIs (rows, kChosen), L"the program that was set ran");
        Assert::IsFalse (GuestSession::AnyRowIs (rows, kOther),  L"the disk's first greeting didn't");
    }


    TEST_METHOD (Dos33_AProgramPlacedButNotSet_DoesNotRun)
    {
        std::vector<std::string>  rows = BootFloppy (MakeDosDisk());



        Assert::IsTrue  (GuestSession::AnyRowIs (rows, kOther),  L"the disk's greeting ran");
        Assert::IsFalse (GuestSession::AnyRowIs (rows, kChosen), L"the placed program didn't");
    }


    //  DOS RUNs its greeting, so with a binary there it stops at the prompt.
    //  `disk boot` fails with a binary for that reason, and here the name goes
    //  into the greeting field directly. Applesoft prints one prompt as DOS
    //  starts it and another when the RUN fails. BRUN then runs the binary, so
    //  nothing else is wrong with the disk.
    TEST_METHOD (Dos33_ABinaryAsTheGreeting_DoesNotRun)
    {
        constexpr int     kGreetingTrack  = 1;
        constexpr int     kGreetingSector = 9;
        constexpr size_t  kGreetingOffset = 0x75;
        constexpr size_t  kNameBytes      = 30;
        constexpr Byte    kHighBit        = 0x80;
        constexpr Word    kLoadAddress    = 0x6000;

        TestMachine                      machine ("Apple2e", TestMachine::Slots::DiskOnly);
        std::vector<Byte>                image   = GuestProgramRig::MakeDos33Disk();
        size_t                           at      = Dos33Skeleton::GetSectorOffset (kGreetingTrack, kGreetingSector) + kGreetingOffset;
        std::string                      name    = kDosProgram;
        CommandLineOptions::DiskOptions  binary;



        binary.path           = kDosProgram;
        binary.typeName       = "B";
        binary.loadAddress    = kLoadAddress;
        binary.hasLoadAddress = true;
        GuestProgramRig::Put (image, MakeSystemProgram (kLoadAddress), binary);

        name.resize (kNameBytes, ' ');

        for (size_t i = 0; i < kNameBytes; i++)
        {
            image[at + i] = (Byte) (name[i] | kHighBit);
        }

        GuestSession::Mount (machine, image);
        GuestRun::RunUntil  (machine, [&machine] () { return GuestProgramRig::GetRows (machine).size() == 2 && GuestSession::IsAtBarePrompt (machine); },
                             GuestProgramRig::kBootCap, L"DOS starts Applesoft and the greeting ends at the prompt");

        Assert::IsFalse (GuestProgramRig::HasSignature (machine), L"the binary didn't run");

        GuestProgramRig::Type           (machine, "BRUN GREET\r");
        GuestProgramRig::RunUntilSigned (machine, L"BRUN runs it");
    }


    TEST_METHOD (ProDos_ADiskSetToBootASystemProgram_LaunchesItAndNotBasic)
    {
        std::vector<Byte>  image = MakeProDosDisk();



        GuestProgramRig::SetStartup (image, kProDefault);
        GuestProgramRig::SetStartup (image, kProProgram);

        GuestHardDisk             disk (image);
        std::vector<std::string>  rows;

        GuestProgramRig::RunUntilSigned (disk.GetMachine(), L"a startup program runs");
        rows = GuestProgramRig::GetRows (disk.GetMachine());

        Assert::IsTrue  (GuestSession::AnyRowIs (rows, kChosen), L"the system program that was set ran");
        Assert::IsFalse (GuestSession::AnyRowIs (rows, kOther),  L"BASIC.SYSTEM didn't");
    }


    //  The same disk set the other way. A new file can be ahead of
    //  BASIC.SYSTEM with nothing set, so a disk without `disk boot` isn't the
    //  other half of the test above.
    TEST_METHOD (ProDos_TheSameDiskSetToBasic_LaunchesBasic)
    {
        std::vector<Byte>  image = MakeProDosDisk();



        GuestProgramRig::SetStartup (image, kProProgram);
        GuestProgramRig::SetStartup (image, kProDefault);

        GuestHardDisk             disk (image);
        std::vector<std::string>  rows;

        GuestProgramRig::RunUntilSigned (disk.GetMachine(), L"a startup program runs");
        rows = GuestProgramRig::GetRows (disk.GetMachine());

        Assert::IsTrue  (GuestSession::AnyRowIs (rows, kOther),  L"BASIC.SYSTEM ran STARTUP");
        Assert::IsFalse (GuestSession::AnyRowIs (rows, kChosen), L"the placed system program didn't run");
    }


private:

    static std::string  MakeGreeting (const char * banner)
    {
        return std::format ("10 PRINT \"{}\"\n20 {}\n", banner, GuestProgramRig::kSign);
    }


    //  A DOS 3.3 disk that runs HELLO, with the test's program on it too.
    static std::vector<Byte>  MakeDosDisk()
    {
        std::vector<Byte>                image   = GuestProgramRig::MakeDos33Disk();
        std::string                      listing = MakeGreeting (kChosen);
        CommandLineOptions::DiskOptions  basic;



        GuestProgramRig::WriteDos33Basic (image, kDosDefault, MakeGreeting (kOther));

        basic.path     = kDosProgram;
        basic.encoding = CommandLineOptions::DiskOptions::Encoding::Basic;
        GuestProgramRig::Put (image, std::vector<Byte> (listing.begin(), listing.end()), basic);

        return image;
    }


    //  A ProDOS disk whose STARTUP prints the other line, with a system
    //  program on it that prints the test's.
    static std::vector<Byte>  MakeProDosDisk()
    {
        constexpr Word  kLoadAddress = 0x2000;

        std::vector<Byte>                image = GuestProgramRig::MakeProDosDisk();
        CommandLineOptions::DiskOptions  system;



        GuestProgramRig::WriteProDosBasic (image, "STARTUP", MakeGreeting (kOther));

        system.path     = kProProgram;
        system.typeName = "SYS";
        GuestProgramRig::Put (image, MakeSystemProgram (kLoadAddress), system);

        return image;
    }


    static std::vector<std::string>  BootFloppy (const std::vector<Byte> & image)
    {
        TestMachine  machine ("Apple2e", TestMachine::Slots::DiskOnly);



        GuestSession::Mount (machine, image);
        GuestProgramRig::RunUntilSigned (machine, L"a greeting runs");

        return GuestProgramRig::GetRows (machine);
    }


    //  6502 that prints the test's line, stores the signature and stops. It
    //  sets up the text screen, since the kernel jumps to a system program
    //  with its splash screen up. COUT1 is the monitor's output routine
    //  itself, with no hook in front of it.
    static std::vector<Byte>  MakeSystemProgram (Word loadAddress)
    {
        constexpr Byte  kHighBit    = 0x80;
        constexpr Byte  kReturnChar = 0x8D;
        constexpr Word  kTextOffset = 0x20;
        constexpr Word  kHangOffset = 0x1D;

        const Word         text = (Word) (loadAddress + kTextOffset);
        const Word         hang = (Word) (loadAddress + kHangOffset);
        std::vector<Byte>  code =
        {
            0x20, 0x39, 0xFB,                                        //        JSR SETTXT
            0x20, 0x58, 0xFC,                                        //        JSR HOME
            0xA2, 0x00,                                              //        LDX #$00
            0xBD, (Byte) (text & 0xFF), (Byte) (text >> 8),          // print: LDA text,X
            0xF0, 0x06,                                              //        BEQ done
            0x20, 0xF0, 0xFD,                                        //        JSR COUT1
            0xE8,                                                    //        INX
            0xD0, 0xF5,                                              //        BNE print
            0xA9, GuestProgramRig::kSignatureFirst,                  // done:  LDA #
            0x8D, 0x00, 0x03,                                        //        STA $0300
            0xA9, GuestProgramRig::kSignatureSecond,                 //        LDA #
            0x8D, 0x01, 0x03,                                        //        STA $0301
            0x4C, (Byte) (hang & 0xFF), (Byte) (hang >> 8),          //        JMP itself
        };



        Assert::AreEqual ((size_t) kTextOffset, code.size(), L"the text is where the code reads it");

        for (char c : std::string (kChosen))
        {
            code.push_back ((Byte) (c | kHighBit));
        }

        code.push_back (kReturnChar);
        code.push_back (0);

        return code;
    }
};
