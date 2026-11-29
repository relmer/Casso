#include "Pch.h"

#include "../EhmTestHelper.h"
#include "../EmuTests/GuestSession.h"
#include "../EmuTests/TestMachine.h"
#include "Core/JsonParser.h"
#include "Core/TextEncoding.h"
#include "DiskCheck/BootCheck.h"
#include "Devices/Disk/Containers/TwoImgContainer.h"
#include "Machines/Apple2/Common/HfsVolume.h"
#include "Machines/Apple2/Common/HfsWriter.h"
#include "Machines/Apple2/Common/ProDosSkeleton.h"
#include "Machines/Apple2/Common/ProDosVolume.h"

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

    //  The model the disk was captured from is first when Casso has it, then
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

        Assert::IsTrue (BootCheck::IsBetter (BootVerdict::Booted, BootVerdict::Unclear));
        Assert::IsTrue (BootCheck::IsBetter (BootVerdict::Unclear, BootVerdict::DidNotBoot));
        Assert::IsFalse (BootCheck::IsBetter (BootVerdict::DidNotBoot, BootVerdict::DidNotBoot));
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

    //  An 800K ProDOS volume, with a file in SYSTEM when one is given.
    static std::vector<Byte>  Make800K (const std::string & systemFile = std::string())
    {
        std::vector<Byte>  image (1600 * 512, 0);
        std::vector<Byte>  next;
        FilePayload        payload;



        AssertSucceeded (ProDosSkeleton::Write (image, "GAMES"));

        if (!systemFile.empty())
        {
            AssertSucceeded (ProDosVolume (image).CreateDirectory (FilePath::Parse ("SYSTEM"), next));
            image = next;

            payload.bytes.assign (600, 0x60);
            payload.type = ProDosVolume::kTypeSystem;
            AssertSucceeded (ProDosVolume (image).Write (FilePath::Parse ("SYSTEM/" + systemFile), payload, next));
            image = next;
        }

        return image;
    }

    //  A 3.5-inch disk's image is 800 or 1,600 blocks, in a 2MG or not.
    TEST_METHOD (IsBlockImage_IsTrueFor400KAnd800K)
    {
        std::vector<Byte>  wrapped;
        TwoImgHeader       header;



        header.blockCount = 1600;
        TwoImgContainer::Build (header, Make800K(), wrapped);

        Assert::IsTrue  (BootCheck::IsBlockImage (Make800K()));
        Assert::IsTrue  (BootCheck::IsBlockImage (std::vector<Byte> (800 * 512, 0)));
        Assert::IsTrue  (BootCheck::IsBlockImage (wrapped));
        Assert::IsFalse (BootCheck::IsBlockImage (std::vector<Byte> (143360, 0)), L"a 5.25-inch disk");
        Assert::IsFalse (BootCheck::IsBlockImage (std::vector<Byte> (65535 * 512, 0)), L"a hard disk");
    }

    //  GS/OS and ProDOS 16 are found by their files in SYSTEM.
    TEST_METHOD (IsForIIgs_FindsGsOsAndProDos16)
    {
        std::vector<Byte>  hfs;



        AssertSucceeded (HfsWriter::Format (hfs, 1600, "Untitled"));

        Assert::IsTrue  (BootCheck::IsForIIgs (Make800K ("START.GS.OS")));
        Assert::IsTrue  (BootCheck::IsForIIgs (Make800K ("P16")));
        Assert::IsFalse (BootCheck::IsForIIgs (Make800K ("PRODOS")), L"a SYSTEM folder of another program");
        Assert::IsFalse (BootCheck::IsForIIgs (Make800K()));
        Assert::IsFalse (BootCheck::IsForIIgs (hfs));
    }

    //  A GS/OS disk isn't booted, and is not bootable rather than a disk
    //  that did not boot.
    TEST_METHOD (RunBlocks_GsOsDisk_IsNotBootableWithNoBoot)
    {
        BootReport                report;
        std::string               machine;
        std::vector<std::string>  missing;
        bool                      isBuilt = false;
        BootCheck::MachineFn      build   = [&isBuilt] (const std::string & id, BootCheck::Built & outBuilt, std::string & outError)
        {
            isBuilt = true;
            return BuildFromFixtures (id, outBuilt, outError);
        };



        AssertSucceeded (BootCheck::RunBlocks (Make800K ("START.GS.OS"), BootProbe::Limits(), build, report, machine, missing));

        Assert::IsFalse  (isBuilt);
        Assert::IsTrue   (report.verdict == BootVerdict::NotBootable);
        Assert::AreEqual (std::string (BootCheck::kNeedsIIgs), report.reason);
    }

    //  An 800K image is booted on the //c Plus from its internal drive, whose
    //  motor the boot turns on.
    TEST_METHOD (RunBlocks_800KImage_BootsOnTheCPlusFromItsInternalDrive)
    {
        BootReport                report;
        std::string               machine;
        std::vector<std::string>  missing;
        BootProbe::Limits         limits;
        std::vector<Byte>         wrapped;
        TwoImgHeader              header;



        limits.slices = 10;

        AssertSucceeded (BootCheck::RunBlocks (Make800K(), limits, BuildFromFixtures, report, machine, missing));

        Assert::AreEqual (std::string ("Apple2cPlus"), machine);
        Assert::IsTrue   (report.reason.find ("never turned on the disk drive") == std::string::npos, TextEncoding::NarrowToWide (report.reason).c_str());

        header.blockCount = 1600;
        TwoImgContainer::Build (header, Make800K(), wrapped);

        AssertSucceeded (BootCheck::RunBlocks (wrapped, limits, BuildFromFixtures, report, machine, missing));

        Assert::IsTrue (report.reason.find ("never turned on the disk drive") == std::string::npos, L"a .2mg as well");
    }
};
