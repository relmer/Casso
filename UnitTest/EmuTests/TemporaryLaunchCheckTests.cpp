#include "Pch.h"

#include "Config/TemporaryLaunchCheck.h"
#include "Core/MachineConfig.h"
#include "Devices/BlockDevice/BlockDeviceCatalog.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





static constexpr const char  * s_kpszImage = "C:\\800.po";





////////////////////////////////////////////////////////////////////////////////
//
//  TemporaryLaunchCheckTests
//
////////////////////////////////////////////////////////////////////////////////

TEST_CLASS (TemporaryLaunchCheckTests)
{
public:

    //  A //e with the image on its UniDisk 3.5 card in slot 5 and another
    //  disk, without its ROM, in slot 7.
    static MachineConfig MakeConfig()
    {
        MachineConfig  config;
        SlotConfig     liron;
        SlotConfig     scsi;



        config.machineId = "Apple2eEnhanced";

        liron.slot   = 5;
        liron.device = kpszLironCardDevice;
        liron.ports.resize (1);
        liron.ports[0].device = kpszUniDisk35Device;
        liron.ports[0].image  = s_kpszImage;

        scsi.slot           = 7;
        scsi.device         = kpszAppleScsiCardDevice;
        scsi.firmwareStatus = SlotFirmwareStatus::Missing;
        scsi.ports.resize (1);
        scsi.ports[0].device = kpszHd20scDevice;
        scsi.ports[0].image  = "C:\\other.hdv";

        config.slots = { liron, scsi };
        return config;
    }


    TEST_METHOD (MissingRomsHaveHowToGetThem)
    {
        std::string  text = TemporaryLaunchCheck::FormatMissingRoms (L"Apple //e", { "a.rom", "b.rom" });



        Assert::AreEqual (std::string ("The Apple //e is missing these ROMs: a.rom, b.rom. To get them, start Casso once by hand and download them, "
                                       "or run scripts\\FetchRoms.ps1 in a source tree."),
                          text);
        Assert::AreEqual (std::string(), TemporaryLaunchCheck::FormatMissingRoms (L"Apple //e", {}));
    }


    TEST_METHOD (OnlyTheImagesDriveAndCardAreCheckedForRoms)
    {
        MachineConfig             config  = MakeConfig();
        std::vector<std::string>  missing;



        config.slots[0].firmwareStatus = SlotFirmwareStatus::Missing;
        missing = TemporaryLaunchCheck::ListMissingDriveRoms (config, s_kpszImage);

        Assert::AreEqual ((size_t) 2, missing.size(), L"the drive's ROM and the card's");
        Assert::AreEqual (std::string (BlockDeviceCatalog::FindDrive (kpszUniDisk35Device)->firmware),        missing[0]);
        Assert::AreEqual (std::string (BlockDeviceCatalog::FindCard  (kpszLironCardDevice)->defaultFirmware), missing[1]);

        config.slots[0].firmwareStatus        = SlotFirmwareStatus::Present;
        config.slots[0].ports[0].firmwarePath = "C:\\UniDisk35.rom";
        Assert::IsTrue (TemporaryLaunchCheck::ListMissingDriveRoms (config, s_kpszImage).empty());
    }


    TEST_METHOD (AUniDiskOnTheDiskPortIsCheckedForItsRom)
    {
        MachineConfig  config;
        PortConfig     port;
        PortConfig     drive;



        drive.device     = kpszUniDisk35Device;
        drive.image      = s_kpszImage;
        port.name        = "disk";
        port.chain       = { drive };
        config.machineId = "Apple2c";
        config.ports     = { port };

        Assert::AreEqual ((size_t) 1, TemporaryLaunchCheck::ListMissingDriveRoms (config, s_kpszImage).size());
    }
};





