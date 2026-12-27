#include "Pch.h"

#include "../EhmTestHelper.h"
#include "../EmuTests/FixtureProvider.h"
#include "../EmuTests/GuestSession.h"
#include "../EmuTests/TestMachine.h"
#include "Core/JsonParser.h"
#include "Core/TextEncoding.h"
#include "DiskCheck/BootCheck.h"
#include "DiskCheck/BootImage.h"
#include "Machines/Apple2/Common/NibbleFormat.h"
#include "Machines/Apple2/Common/ThirteenSectorCodec.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





////////////////////////////////////////////////////////////////////////////////
//
//  BootCheckTests
//
//  The machines an image is booted on, in order, and the report from the
//  best of them.
//
////////////////////////////////////////////////////////////////////////////////

TEST_CLASS (BootCheckTests)
{
public:

    //  A machine from the unit tests' fixtures, as BootCheck's builder.
    static HRESULT  BuildFromFixtures (const std::string & machineId, BootCheck::Built & outBuilt, std::string & outError)
    {
        std::shared_ptr<TestMachine>  machine = std::make_shared<TestMachine> (machineId);



        outError.clear();

        outBuilt.builder = &machine->GetBuilder();
        outBuilt.host    = machine;

        return S_OK;
    }

    //  As BuildFromFixtures, but only the 13-sector machine: the ][+ with
    //  the 13-sector boot ROM on its Disk II card, as BootMachine builds it.
    //  Any other machine fails, as a machine whose ROMs are not installed.
    static HRESULT  BuildThirteenFromFixtures (const std::string & machineId, BootCheck::Built & outBuilt, std::string & outError)
    {
        std::string  suffix = BootCheck::kThirteen;
        HRESULT      hr     = E_FAIL;



        if (machineId.ends_with (suffix))
        {
            std::shared_ptr<TestMachine>  machine = std::make_shared<TestMachine> (machineId.substr (0, machineId.size() - suffix.size()), [] (MachineConfig & config)
            {
                FixtureProvider  fixtures;

                for (SlotConfig & slot : config.slots)
                {
                    if (slot.slot == BootProbe::kDiskSlot)
                    {
                        slot.rom              = BootCheck::kRom13;
                        slot.resolvedRomPath  = (fs::path (fixtures.GetRoot()) / BootCheck::kRom13).string();
                    }
                }
            });

            outError.clear();

            outBuilt.builder = &machine->GetBuilder();
            outBuilt.host    = machine;
            hr               = S_OK;
        }

        return hr;
    }    //  The model the disk was captured from is first when Casso has it, then
    //  the enhanced //e and the ][+, with no machine twice.
    TEST_METHOD (TheMachines_BeginWithTheModelCapturedFrom)
    {
        std::vector<std::string>  fromC     = { "Apple2c", "Apple2eEnhanced", "Apple2Plus" };
        std::vector<std::string>  fromNone  = { "Apple2eEnhanced", "Apple2Plus" };
        std::vector<std::string>  fromPlus  = { "Apple2Plus", "Apple2eEnhanced" };
        std::vector<std::string>  fromCPlus = { "Apple2cPlus", "Apple2eEnhanced", "Apple2Plus" };



        Assert::IsTrue (BootCheck::GetMachines ("Apple //c (ROM 3)") == fromC);
        Assert::IsTrue (BootCheck::GetMachines ("") == fromNone);
        Assert::IsTrue (BootCheck::GetMachines ("Apple //e enhanced") == fromNone, L"The enhanced //e once");
        Assert::IsTrue (BootCheck::GetMachines ("Apple ][+") == fromPlus);
        Assert::IsTrue (BootCheck::GetMachines ("Apple IIgs") == fromNone, L"A model Casso lacks");
        Assert::IsTrue (BootCheck::GetMachines ("Apple //c Plus") == fromCPlus);
        Assert::AreEqual (std::string ("Apple //c Plus"), BootCheck::GetMachineName ("Apple2cPlus"));

        //  A 13-sector disk's machine is a ][+ with the 13-sector Disk II first.
        Assert::IsTrue (BootCheck::GetMachines ("Apple //c (ROM 3)", true) == std::vector<std::string> { "Apple2Plus/13", "Apple2c", "Apple2eEnhanced", "Apple2Plus" });
        Assert::AreEqual (std::string ("Apple ][ plus with a 13-sector Disk II"), BootCheck::GetMachineName ("Apple2Plus/13"));

        //  A 3.5-inch disk's machine is the //c Plus, the one with a 3.5-inch
        //  drive it boots at power on, whatever the disk was captured from.
        Assert::IsTrue (BootCheck::GetMachines ("Apple //c (ROM 3)", false, true) == std::vector<std::string> { "Apple2cPlus" });

        //  A hard disk's machine is the enhanced //e with a SCSI card, as
        //  --launch places a hard disk.
        Assert::IsTrue (BootCheck::GetMachines ("Apple //c (ROM 3)", false, false, true) == std::vector<std::string> { "Apple2eEnhanced/hd" });
        Assert::AreEqual (std::string ("enhanced Apple //e with a SCSI card"), BootCheck::GetMachineName ("Apple2eEnhanced/hd"));

        //  An Apple /// disk's machine is the Apple ///, whatever it was
        //  captured from, and an Apple II disk is never booted on one.
        Assert::IsTrue (BootCheck::GetMachines ("Apple //e enhanced", false, false, false, true) == std::vector<std::string> { "Apple3" });
        Assert::IsTrue (BootCheck::GetMachines ("Apple ///") == fromNone);
        Assert::AreEqual (std::string ("Apple3"),    BootCheck::GetMachineId   ("Apple /// Plus"));
        Assert::AreEqual (std::string ("Apple ///"), BootCheck::GetMachineName ("Apple3"));

        Assert::IsTrue (BootCheck::IsBetter (BootVerdict::Booted, BootVerdict::Unclear));
        Assert::IsTrue (BootCheck::IsBetter (BootVerdict::Unclear, BootVerdict::DidNotBoot));
        Assert::IsFalse (BootCheck::IsBetter (BootVerdict::DidNotBoot, BootVerdict::DidNotBoot));
        Assert::IsTrue  (BootCheck::IsBetter (BootVerdict::NotTested, BootVerdict::NotBootable));
        Assert::IsTrue  (BootCheck::IsBetter (BootVerdict::Booted, BootVerdict::NotTested));
        Assert::IsTrue  (BootCheck::IsFinal (BootVerdict::NotTested));
        Assert::IsFalse (BootCheck::IsFinal (BootVerdict::Unclear));
    }

    //  A boot's machine has only its Disk II cards: a card this build can't
    //  make, as a newer build's, doesn't fail the machine.
    TEST_METHOD (KeepDiskSlots_DropsEveryCardButTheDiskII)
    {
        std::string  json = R"({ "name": "Apple //e", "slots": [
                                   { "slot": 4, "device": "mockingboard-c" },
                                   { "slot": 5, "device": "liron-card", "rom": "Liron.rom" },
                                   { "slot": 6, "device": "disk-ii", "rom": "Disk2.rom" } ] })";
        JsonValue          root;
        JsonParseError     error;
        const JsonValue  * slots = nullptr;
        std::string        device;



        AssertSucceeded (BootMachine::KeepDiskSlots (json));
        AssertSucceeded (JsonParser::Parse (json, root, error));

        Assert::IsTrue (root.HasArray ("slots", slots));
        Assert::AreEqual ((size_t) 1, slots->GetArraySize());
        Assert::IsTrue (slots->GetArrayElement (0).HasString ("device", device));
        Assert::AreEqual (std::string ("disk-ii"), device);
        Assert::IsTrue (root.HasString ("name", device), L"The other fields are as they were");
    }

    //  For a 13-sector disk, the Disk II's ROM is the 13-sector one, and its
    //  other fields are as they were.
    TEST_METHOD (KeepDiskSlots_ForThirteenSectors_UsesThe13SectorRom)
    {
        std::string        json = R"({ "slots": [ { "slot": 6, "device": "disk-ii", "rom": "Disk2.rom", "ports": [ "disk-ii-drive" ] } ] })";
        JsonValue          root;
        JsonParseError     error;
        const JsonValue  * slots = nullptr;
        std::string        rom;



        AssertSucceeded (BootMachine::KeepDiskSlots (json, true));
        AssertSucceeded (JsonParser::Parse (json, root, error));

        Assert::IsTrue (root.HasArray ("slots", slots));
        Assert::IsTrue (slots->GetArrayElement (0).HasString ("rom", rom));
        Assert::AreEqual (std::string ("Disk2_13Sector.rom"), rom);
        Assert::IsTrue (slots->GetArrayElement (0).HasString ("device", rom));
        Assert::AreEqual (std::string ("disk-ii"), rom);
    }


    //  A .d13 goes through BootImage::GetDisk to a WOZ stamped 13-sector, and
    //  the boot check boots it on the ][+ with the 13-sector Disk II ROM. The
    //  ROM loads sector 0 at $300 and runs it at $301. The program, written
    //  for this test, puts a marker on the text screen, turns the motor off
    //  and waits for a key.
    TEST_METHOD (ADos32SectorImage_Boots_OnThe13SectorMachine)
    {
        std::vector<Byte>         woz;
        DiskFormat                format = DiskFormat::Po;
        BootReport                report;
        BootProbe::Limits         limits;
        std::string               machine;
        std::vector<std::string>  missing;
        std::vector<Byte>         disk   = MakeThirteenBootDisk ({
            0xA2, 0x00,             //  $301  LDX #0
            0xBD, 0x1A, 0x03,       //  $303  LDA marker,X
            0xF0, 0x07,             //  $306  BEQ $30F
            0x9D, 0x00, 0x04,       //  $308  STA $0400,X
            0xE8,                   //  $30B  INX
            0x4C, 0x03, 0x03,       //  $30C  JMP $0303
            0xAD, 0xE8, 0xC0,       //  $30F  LDA $C0E8, the drive's motor off
            0xAD, 0x00, 0xC0,       //  $312  LDA KBD
            0x10, 0xFB,             //  $315  BPL $312
            0x4C, 0x12, 0x03,       //  $317  JMP $0312
            0xC2, 0xCF, 0xCF, 0xD4, 0xA0, 0xCF, 0xCB, 0x00,    //  $31A  "BOOT OK"
        });



        AssertSucceeded (BootImage::GetDisk ("Boot.d13", disk, woz, format));
        Assert::IsTrue (BootCheck::IsThirteenSector (woz, format));

        AssertSucceeded (BootCheck::Run (woz, format, "Apple ][+", limits, BuildThirteenFromFixtures, report, machine, missing));

        Assert::AreEqual (std::string ("Apple2Plus/13"), machine);
        Assert::IsTrue (report.verdict == BootVerdict::Booted, TextEncoding::NarrowToWide (report.reason).c_str());
        Assert::IsTrue (report.rows[0].starts_with ("BOOT OK"), TextEncoding::NarrowToWide (report.rows[0]).c_str());
    }

    //  A boot sector that loads and jumps to itself does not get to the
    //  marker: the screen stays as it was when the drive started, and the
    //  verdict is that the disk did not boot.
    TEST_METHOD (ADos32SectorImageThatHangs_DoesNotBoot_OnThe13SectorMachine)
    {
        std::vector<Byte>         woz;
        DiskFormat                format = DiskFormat::Po;
        BootReport                report;
        BootProbe::Limits         limits;
        std::string               machine;
        std::vector<std::string>  missing;
        std::vector<Byte>         disk   = MakeThirteenBootDisk ({ 0x4C, 0x01, 0x03 });    //  $301  JMP $301



        limits.slices = 40;

        AssertSucceeded (BootImage::GetDisk ("Hangs.d13", disk, woz, format));
        AssertSucceeded (BootCheck::Run (woz, format, "Apple ][+", limits, BuildThirteenFromFixtures, report, machine, missing));

        Assert::IsTrue (report.verdict == BootVerdict::DidNotBoot, TextEncoding::NarrowToWide (report.reason).c_str());
    }

    //  A .d13 of zeros has no boot sector: the 13-sector ROM jumps to the
    //  monitor's ERR routine, which prints ERR. The processor then runs
    //  through zeroed memory, where each BRK goes through the monitor and
    //  back to address zero, so the screen has ERR and no prompt.
    TEST_METHOD (AZeroFilled13SectorImage_DoesNotBoot_OnThe13SectorMachine)
    {
        std::vector<Byte>         woz;
        DiskFormat                format = DiskFormat::Po;
        BootReport                report;
        BootProbe::Limits         limits;
        std::string               machine;
        std::vector<std::string>  missing;
        std::vector<Byte>         disk (ThirteenSectorCodec::kImageByteSize, 0);



        limits.slices = 40;

        AssertSucceeded (BootImage::GetDisk ("Zeros.d13", disk, woz, format));
        AssertSucceeded (BootCheck::Run (woz, format, "Apple ][+", limits, BuildThirteenFromFixtures, report, machine, missing));

        Assert::IsTrue (report.verdict == BootVerdict::DidNotBoot, TextEncoding::NarrowToWide (report.reason).c_str());
    }

    //  A machine that can't be built is passed over and listed, and the
    //  image is booted on the next; with no machine built there is no
    //  report.
    TEST_METHOD (AMachineThatCantBeBuilt_IsPassedOver_AndListed)
    {
        constexpr Byte  kProgram[] =
        {
            0x01,                    //  one sector to load
            0x20, 0x58, 0xFC,        //  $801  JSR HOME
            0xA9, 0xC1,              //  $804  LDA #'A'
            0xA2, 0x27,              //  $806  LDX #39
            0x9D, 0x00, 0x04,        //  $808  STA $0400,X
            0xCA,                    //  $80B  DEX
            0x10, 0xFA,              //  $80C  BPL $808
            0xAD, 0xE8, 0xC0,        //  $80E  LDA MOTOROFF
            0xAD, 0x00, 0xC0,        //  $811  LDA KBD
            0x4C, 0x11, 0x08,        //  $814  JMP $0811
        };

        std::vector<Byte>         disk (NibbleFormat::kImageByteSize, 0);
        HRESULT                   hrNone = S_OK;
        BootReport                report;
        BootProbe::Limits         limits;
        std::string               machine;
        std::vector<std::string>  missing;
        std::vector<std::string>  built;
        auto                      noC    = [&built] (const std::string & id, BootCheck::Built & outBuilt, std::string & outError)
        {
            built.push_back (id);

            if (id == "Apple2c")
            {
                outError = "Apple2c's ROM isn't installed.";
                return HRESULT_FROM_WIN32 (ERROR_FILE_NOT_FOUND);
            }

            return BuildFromFixtures (id, outBuilt, outError);
        };
        auto                      none   = [] (const std::string &, BootCheck::Built &, std::string & outError)
        {
            outError = "No ROM is installed.";
            return HRESULT_FROM_WIN32 (ERROR_FILE_NOT_FOUND);
        };



        std::copy (std::begin (kProgram), std::end (kProgram), disk.begin());

        limits.sliceCycles   = 100'000;
        limits.settledSlices = 2;
        limits.bootedSlices  = 1;

        AssertSucceeded (BootCheck::Run (disk, DiskFormat::Dsk, "Apple //c", limits, noC, report, machine, missing));

        Assert::IsTrue (report.verdict == BootVerdict::Booted, TextEncoding::NarrowToWide (report.reason).c_str());
        Assert::AreEqual (std::string ("Apple2eEnhanced"), machine);
        Assert::AreEqual ((size_t) report.width * (size_t) report.height, report.frame.size(), L"The frame is the machine's size");
        Assert::IsTrue (report.width > 0 && report.height > 0);
        Assert::AreEqual ((size_t) BootProbe::kTextRows, report.rows.size());
        Assert::IsTrue (report.isTextMode);
        Assert::AreEqual ((size_t) 1, missing.size());
        Assert::AreEqual ((size_t) 3, built.size(), L"Each machine is built, as they boot at once");

        hrNone = BootCheck::Run (disk, DiskFormat::Dsk, "", limits, none, report, machine, missing);

        Assert::IsTrue (FAILED (hrNone), L"No report with no machine");
        Assert::AreEqual ((size_t) 2, missing.size());
    }

    //  A disk whose first sector has SOS's loader is booted on the Apple ///
    //  alone. With its ROM missing there is no report, and the machine is the
    //  one that wasn't built.
    TEST_METHOD (AnAppleIIIDisk_WithNoAppleIIIRom_HasNoReport)
    {
        std::vector<Byte>         disk   (NibbleFormat::kImageByteSize, 0);
        const Byte                kSos[] = { 0x4C, 0x6E, 0xA0, 'S', 'O', 'S', ' ', 'B', 'O', 'O', 'T' };
        HRESULT                   hr     = S_OK;
        BootReport                report;
        std::string               machine;
        std::vector<std::string>  missing;
        std::vector<std::string>  built;
        BootCheck::MachineFn      none   = [&built] (const std::string & id, BootCheck::Built &, std::string & outError)
        {
            built.push_back (id);
            outError = "Apple3.rom isn't installed.";
            return HRESULT_FROM_WIN32 (ERROR_FILE_NOT_FOUND);
        };



        std::copy (std::begin (kSos), std::end (kSos), disk.begin());

        hr = BootCheck::Run (disk, DiskFormat::Dsk, "Apple //e enhanced", BootProbe::Limits(), none, report, machine, missing);

        Assert::IsTrue   (FAILED (hr));
        Assert::IsTrue   (built == std::vector<std::string> { BootCheck::kApple3 });
        Assert::IsTrue   (missing == std::vector<std::string> { "Apple3.rom isn't installed." });
        Assert::AreEqual (std::string (BootCheck::kApple3), machine);
    }

    //  The Apple /// ROM loads block 0 at $A000 and runs it there. The
    //  program, written for this test, puts a marker on the text screen, turns
    //  the drive's motor off and waits for a key.
    TEST_METHOD (AnAppleIIIDisk_Boots_OnTheAppleIII)
    {
        constexpr Byte  kProgram[] =
        {
            0xA2, 0x00,             //  $A000  LDX #0
            0xBD, 0x19, 0xA0,       //  $A002  LDA marker,X
            0xF0, 0x07,             //  $A005  BEQ $A00E
            0x9D, 0x00, 0x04,       //  $A007  STA $0400,X
            0xE8,                   //  $A00A  INX
            0x4C, 0x02, 0xA0,       //  $A00B  JMP $A002
            0xAD, 0xE8, 0xC0,       //  $A00E  LDA $C0E8, the drive's motor off
            0xAD, 0x00, 0xC0,       //  $A011  LDA $C000
            0x10, 0xFB,             //  $A014  BPL $A011
            0x4C, 0x11, 0xA0,       //  $A016  JMP $A011
            0xC2, 0xCF, 0xCF, 0xD4, 0xA0, 0xCF, 0xCB, 0x00,    //  $A019  "BOOT OK"
        };

        std::vector<Byte>         disk (NibbleFormat::kImageByteSize, 0);
        BootReport                report;
        BootProbe::Limits         limits;
        std::string               machine;
        std::vector<std::string>  missing;



        std::copy (std::begin (kProgram), std::end (kProgram), disk.begin());

        limits.settledSlices = 4;
        limits.bootedSlices  = 1;

        AssertSucceeded (BootCheck::Run (disk, DiskFormat::Dsk, "", limits, BuildFromFixtures, report, machine, missing));

        Assert::AreEqual (std::string (BootCheck::kApple3), machine);
        Assert::IsTrue   (report.verdict == BootVerdict::Booted, TextEncoding::NarrowToWide (report.reason).c_str());
        Assert::IsTrue   (report.rows[0].starts_with ("BOOT OK"), TextEncoding::NarrowToWide (report.rows[0]).c_str());
        Assert::IsTrue   (report.isTextMode);
    }

    //  A .d13 as the 13-sector boot ROM reads it. The ROM decodes the first
    //  153 bytes of a sector, in three passes of 51, from file offsets
    //  250 + pass - 5 * index, into $300, and runs $301 when the byte at
    //  $300 equals the count it decoded, 153. The program is the bytes from
    //  $301.
    static std::vector<Byte>  MakeThirteenBootDisk (const std::vector<Byte> & program)
    {
        static constexpr size_t  kPasses     = 3;
        static constexpr size_t  kPerPass    = 51;
        static constexpr size_t  kLastOffset = 250;
        static constexpr Byte    kCount      = kPasses * kPerPass;

        std::vector<Byte>  disk (ThirteenSectorCodec::kImageByteSize, 0);



        Assert::IsTrue (program.size() < kPasses * kPerPass);

        for (size_t at = 0; at <= program.size(); at++)
        {
            disk[kLastOffset + at / kPerPass - 5 * (at % kPerPass)] = at == 0 ? kCount : program[at - 1];
        }

        return disk;
    }};
