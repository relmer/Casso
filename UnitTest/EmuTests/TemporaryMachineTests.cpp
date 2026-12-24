#include "Pch.h"

#include "Config/TemporaryMachine.h"
#include "Core/MachineCards.h"
#include "Core/MachineConfig.h"
#include "Devices/BlockDevice/BlockDeviceCatalog.h"
#include "HResultAssert.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





////////////////////////////////////////////////////////////////////////////////
//
//  TemporaryMachineTests
//
//  A temporary copy of a machine with a hard disk card in slot 7, and its
//  rebuild after a settings change.
//
////////////////////////////////////////////////////////////////////////////////

TEST_CLASS (TemporaryMachineTests)
{
public:

    TEST_METHOD (TheCopyHasNoneOfTheSavedMachinesImages)
    {
        MachineConfig  saved = MakeSaved();
        MachineConfig  copy  = TemporaryMachine::MakeCopy (saved);



        Assert::IsTrue   (copy.isTemporary);
        Assert::AreEqual (MachineCards::Write (saved), copy.savedCards);
        Assert::AreEqual (std::string(), copy.slots[1].ports[0].image);
        Assert::AreEqual (std::string(), copy.ports[0].chain[0].image);
        Assert::AreEqual (std::string (kpszHd20scDevice), copy.slots[1].ports[0].device, L"the drive is there, empty");
    }


    //  The card added for the image, and its firmware, are there after a
    //  rebuild with no card changed in settings.
    TEST_METHOD (ARebuildHasTheRunningCopysCards)
    {
        MachineConfig  saved   = MakeSaved();
        MachineConfig  running = MakeRunning (saved);
        std::string    cards;
        MachineConfig  rebuilt;



        AssertSucceeded  (TemporaryMachine::ChooseCards (running, MachineCards::Write (saved), cards), L"ChooseCards");
        Assert::AreEqual (MachineCards::Write (running), cards);

        rebuilt = running;
        rebuilt.isTemporary           = false;
        rebuilt.bootSlot              = 0;
        rebuilt.slots[1].firmwarePath = std::string();

        TemporaryMachine::CompleteRebuild (running, MachineCards::Write (saved), false, rebuilt);

        Assert::IsTrue   (rebuilt.isTemporary);
        Assert::AreEqual (kImageSlot, rebuilt.bootSlot);
        Assert::AreEqual (std::string (kFirmware), rebuilt.slots[1].firmwarePath);
        Assert::AreEqual (std::string (kLaunched), rebuilt.slots[1].ports[0].image);
        Assert::AreEqual (std::string(), rebuilt.slots[2].ports[0].image);
    }


    TEST_METHOD (ARebuildHasACardChangedInSettings)
    {
        MachineConfig  saved    = MakeSaved();
        MachineConfig  running  = MakeRunning (saved);
        MachineConfig  settings = saved;
        MachineConfig  expected = running;
        std::string    cards;



        settings.slots[0].device = "mouse";
        expected.slots[0].device = "mouse";

        AssertSucceeded  (TemporaryMachine::ChooseCards (running, MachineCards::Write (settings), cards), L"ChooseCards");
        Assert::AreEqual (MachineCards::Write (expected), cards);
    }


    //  The user changes the hard disk card in settings: the drives are the ones
    //  in settings. The saved machine's image is not attached, and one the user
    //  added is.
    TEST_METHOD (AChangedHardDiskCardDoesNotAttachTheSavedImage)
    {
        MachineConfig  saved    = MakeSaved();
        MachineConfig  running  = MakeRunning (saved);
        MachineConfig  settings = saved;
        MachineConfig  rebuilt;
        std::string    cards;
        PortConfig     added;



        settings.slots[1].ports[0].realTiming = true;

        AssertSucceeded (TemporaryMachine::ChooseCards (running, MachineCards::Write (settings), cards), L"ChooseCards");

        added.device = kpszHd20scDevice;
        added.image  = "C:\\Disks\\Added.hdv";
        rebuilt      = settings;
        rebuilt.slots[1].ports.push_back (added);

        TemporaryMachine::CompleteRebuild (running, MachineCards::Write (settings), false, rebuilt);

        Assert::AreEqual (std::string(), rebuilt.slots[1].ports[0].image);
        Assert::AreEqual (added.image,   rebuilt.slots[1].ports[1].image);
        Assert::AreEqual (std::string(), rebuilt.ports[0].chain[0].image);
    }


    //  A state with a disk that neither the saved machine nor the running copy
    //  has. The copy's image from its launch is attached.
    TEST_METHOD (ARebuildForAStateAttachesOnlyTheRunningImages)
    {
        MachineConfig  saved   = MakeSaved();
        MachineConfig  running = MakeRunning (saved);
        MachineConfig  rebuilt = running;
        PortConfig     added;



        added.device = kpszHd20scDevice;
        added.image  = "C:\\Disks\\State.hdv";
        rebuilt.slots[2].ports.push_back (added);

        TemporaryMachine::CompleteRebuild (running, MachineCards::Write (saved), true, rebuilt);

        Assert::IsTrue   (rebuilt.isTemporary);
        Assert::AreEqual (std::string (kLaunched), rebuilt.slots[1].ports[0].image);
        Assert::AreEqual (std::string(), rebuilt.slots[2].ports[1].image);
    }


private:

    static constexpr int           kImageSlot = 5;
    static constexpr const char  * kLaunched  = "C:\\Disks\\Launched.po";
    static constexpr const char  * kFirmware  = "C:\\Roms\\Liron.rom";


    static MachineConfig MakeSaved()
    {
        MachineConfig  config;
        SlotConfig     sound;
        SlotConfig     scsi;
        PortConfig     hardDisk;
        PortConfig     floppy;
        PortConfig     diskPort;



        sound.slot   = 4;
        sound.device = "mockingboard-c";

        hardDisk.device = kpszHd20scDevice;
        hardDisk.image  = "C:\\Disks\\Saved.hdv";

        scsi.slot   = 7;
        scsi.device = kpszAppleScsiCardDevice;
        scsi.ports  = { hardDisk };

        floppy.device = kpszUniDisk35Device;
        floppy.image  = "C:\\Disks\\Saved.po";

        diskPort.name  = "disk";
        diskPort.chain = { floppy };

        config.slots = { sound, scsi };
        config.ports = { diskPort };
        return config;
    }


    //  The copy with a 3.5-inch drive and controller added for the image.
    static MachineConfig MakeRunning (const MachineConfig & saved)
    {
        MachineConfig  config = TemporaryMachine::MakeCopy (saved);
        SlotConfig     card;
        PortConfig     drive;



        drive.device = kpszUniDisk35Device;
        drive.image  = kLaunched;

        card.slot         = kImageSlot;
        card.device       = kpszLironCardDevice;
        card.ports        = { drive };
        card.firmwarePath = kFirmware;

        config.bootSlot = kImageSlot;
        config.slots.insert (config.slots.begin() + 1, card);
        return config;
    }
};
