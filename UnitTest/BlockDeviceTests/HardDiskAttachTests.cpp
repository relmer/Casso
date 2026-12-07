#include "Pch.h"

#include "Devices/BlockDevice/AppleScsiCard.h"
#include "Devices/BlockDevice/BlockDeviceCatalog.h"
#include "Devices/BlockDevice/ProFileCard.h"
#include "Devices/BlockDevice/ScsiHardDisk.h"
#include "Devices/BlockDevice/SiderCard.h"
#include "Core/JsonParser.h"
#include "Core/JsonWriter.h"
#include "Shell/EmulatorShell.h"
#include "Ui/Dialogs/DialogDefinition.h"
#include "Ui/Settings/SettingsPanelState.h"
#include "../EmuTests/FakeDiskFileIo.h"
#include "../EmuTests/TestMachine.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





////////////////////////////////////////////////////////////////////////////////
//
//  HardDiskAttachTests
//
//  A hard disk's image changed while the machine runs, through
//  MachineHost::AttachHardDisk: an image dropped on the drive or chosen from
//  its file dialog, once the confirmation that the machine restarts is
//  accepted. The image takes the machine build's checks, and when it fails
//  them the drive has its image from before.
//
////////////////////////////////////////////////////////////////////////////////

TEST_CLASS (HardDiskAttachTests)
{
public:

    //  THE NEW IMAGE REPLACES THE OLD ONE, and the machine's configuration
    //  has it, so the next build attaches it too.
    TEST_METHOD (Attach_ReplacesTheImage)
    {
        FakeDiskFileIo  io;
        std::wstring    error;
        HRESULT         hr = S_OK;



        AddFile (io, kOldPath, kHardDiskBlocks);
        AddFile (io, kNewPath, kHardDiskBlocks);

        TestMachine  machine ("Apple2eEnhanced", TestMachine::Slots::Empty, { ScsiCard (kOldPath) }, io);

        hr = machine.AttachHardDisk (kScsiSlot, 0, kNewPath, error);

        AssertSucceeded (hr);
        Assert::AreEqual (std::string (kNewPath), Target (machine).GetMedia().GetPath());
        Assert::AreEqual (std::string (kNewPath), FindPort (machine, kScsiSlot, 0).image, L"the configuration has the new image");

        machine.PowerCycle();
        Assert::AreEqual (std::string (kNewPath), Target (machine).GetMedia().GetPath(), L"after the power cycle, the drive has the new image");
    }


    //  A FLOPPY IMAGE isn't attached to a hard disk, and the drive has its
    //  image from before.
    TEST_METHOD (Attach_FloppyImage_PutsTheOldImageBack)
    {
        FakeDiskFileIo  io;
        std::wstring    error;
        HRESULT         hr = S_OK;



        AddFile (io, kOldPath,    kHardDiskBlocks);
        AddFile (io, kFloppyPath, kFloppyBlocks);

        TestMachine  machine ("Apple2eEnhanced", TestMachine::Slots::Empty, { ScsiCard (kOldPath) }, io);

        hr = machine.AttachHardDisk (kScsiSlot, 0, kFloppyPath, error);

        Assert::IsTrue  (FAILED (hr));
        Assert::IsTrue  (error.find (L"floppy") != std::wstring::npos, error.c_str());
        Assert::IsTrue  (Target (machine).GetMedia().IsAttached());
        Assert::AreEqual (std::string (kOldPath), Target (machine).GetMedia().GetPath());
        Assert::AreEqual (std::string (kOldPath), FindPort (machine, kScsiSlot, 0).image);
    }


    //  WITH A MISSING FILE the drive has its image from before.
    TEST_METHOD (Attach_MissingFile_PutsTheOldImageBack)
    {
        FakeDiskFileIo  io;
        std::wstring    error;
        HRESULT         hr = S_OK;



        AddFile (io, kOldPath, kHardDiskBlocks);

        TestMachine  machine ("Apple2eEnhanced", TestMachine::Slots::Empty, { ScsiCard (kOldPath) }, io);

        hr = machine.AttachHardDisk (kScsiSlot, 0, "gone.po", error);

        Assert::IsTrue  (FAILED (hr));
        Assert::IsFalse (error.empty(), L"an error for the notice");
        Assert::AreEqual (std::string (kOldPath), Target (machine).GetMedia().GetPath());
    }


    //  A PROFILE'S IMAGE is changed the same way.
    TEST_METHOD (Attach_ProFile)
    {
        FakeDiskFileIo          io;
        std::wstring            error;
        HRESULT                 hr    = S_OK;
        TestMachine::BlockCard  card;



        AddFile (io, kOldPath, kHardDiskBlocks);
        AddFile (io, kNewPath, kHardDiskBlocks);

        card.slot   = kProFileSlot;
        card.device = kpszProFileCardDevice;
        card.ports.assign (1, PortConfig {});
        card.ports[0].device = kpszProFile5Device;
        card.ports[0].image  = kOldPath;

        TestMachine  machine ("Apple2eEnhanced", TestMachine::Slots::Empty, { card }, io);

        hr = machine.AttachHardDisk (kProFileSlot, 0, kNewPath, error);

        AssertSucceeded (hr);
        Assert::AreEqual (std::string (kNewPath), machine.GetRefs().proFileCards[0]->GetDrive().GetMedia().GetPath());
    }


    //  THE CONFIRMATION'S TEXT has the restart, the drive and the file.
    //  Restart is the default, and Cancel is the window's close.
    TEST_METHOD (ChangeDialog_SaysTheMachineRestarts)
    {
        DialogDefinition  def = EmulatorShell::MakeHardDiskChangeDialog (L"HD20SC, SCSI ID 6", L"big disk.hdv");
        std::wstring      body;



        for (const DialogTextRun & run : def.body)
        {
            body += run.text;
        }

        Assert::IsTrue (body.find (L"restarts the machine") != std::wstring::npos, body.c_str());
        Assert::IsTrue (body.find (L"HD20SC, SCSI ID 6")    != std::wstring::npos);
        Assert::IsTrue (body.find (L"big disk.hdv")         != std::wstring::npos);

        Assert::AreEqual ((size_t) 2, def.buttons.size());
        Assert::AreEqual (std::wstring (L"Restart"), def.buttons[0].label);
        Assert::AreEqual (EmulatorShell::kHardDiskChangeRestart, def.buttons[0].resultCode);
        Assert::IsTrue   (def.buttons[0].isDefault);
        Assert::AreEqual (std::wstring (L"Cancel"), def.buttons[1].label);
        Assert::IsTrue   (def.buttons[1].isCancel);
        Assert::AreNotEqual (EmulatorShell::kHardDiskChangeRestart, def.buttons[1].resultCode);
    }


    //  THE NEW IMAGE IS SAVED with the machine, set by its card's slot and
    //  the drive's port as the Machine tab sets it. A slot without a card
    //  fails.
    TEST_METHOD (SaveImage_ReplacesTheImageInTheMachineSettings)
    {
        SettingsPanelState   st;
        JsonValue            machine;
        JsonParseError       parseError;
        std::string          text;
        JsonWriter::Options  opts;
        const char         * json = R"JSON({
            "$cassoMachineVersion": 1,
            "name": "TestMachine",
            "internalDevices": [ { "type": "keyboard" } ],
            "slots": [ { "slot": 7, "device": "apple-scsi-card",
                         "ports": [ "", { "device": "hd20sc", "image": "C:/a.hdv" } ] } ]
        })JSON";



        AssertSucceeded (JsonParser::Parse (json, machine, parseError));
        AssertSucceeded (st.LoadFromMachine ("X", machine, machine));

        AssertSucceeded (st.SetSlotPortImage (7, 1, "C:/b.hdv"));
        Assert::AreEqual (HRESULT_FROM_WIN32 (ERROR_NOT_FOUND), st.SetSlotPortImage (5, 1, "C:/b.hdv"));

        opts.fPretty = false;
        AssertSucceeded (JsonWriter::Write (st.BuildCurrentJson(), opts, text));

        Assert::IsTrue (text.find ("\"image\":\"C:/b.hdv\"") != std::string::npos, L"the new image is saved");
        Assert::IsTrue (text.find ("C:/a.hdv") == std::string::npos, L"in place of the old one");
    }


    //  A SIDER'S NEW IMAGE IS SAVED the same way, on the drive's port.
    TEST_METHOD (SaveImage_Sider)
    {
        SettingsPanelState   st;
        JsonValue            machine;
        JsonParseError       parseError;
        std::string          text;
        JsonWriter::Options  opts;
        const char         * json = R"JSON({
            "$cassoMachineVersion": 1,
            "name": "TestMachine",
            "internalDevices": [ { "type": "keyboard" } ],
            "slots": [ { "slot": 7, "device": "sider-card",
                         "ports": [ { "device": "sider-20mb", "image": "C:/a.sider" },
                                    { "device": "sider-10mb", "image": "C:/b.sider" } ] } ]
        })JSON";



        AssertSucceeded (JsonParser::Parse (json, machine, parseError));
        AssertSucceeded (st.LoadFromMachine ("X", machine, machine));
        AssertSucceeded (st.SetSlotPortImage (7, 1, "C:/c.sider"));

        opts.fPretty = false;
        AssertSucceeded (JsonWriter::Write (st.BuildCurrentJson(), opts, text));

        Assert::IsTrue (text.find ("\"image\":\"C:/c.sider\"") != std::string::npos, L"the new image is saved");
        Assert::IsTrue (text.find ("C:/b.sider") == std::string::npos, L"in place of the second drive's old one");
        Assert::IsTrue (text.find ("C:/a.sider") != std::string::npos, L"the first drive's image stays");
    }


    //  A FLOPPY IMAGE isn't attached to a Sider, and the drive has its image
    //  from before.
    TEST_METHOD (Attach_Sider_FloppyImage_PutsTheOldImageBack)
    {
        FakeDiskFileIo  io;
        std::wstring    error;
        HRESULT         hr = S_OK;



        AddFile (io, kSiderPath,  BlockDeviceMedia::kSider20MbBlocks);
        AddFile (io, kFloppyPath, kFloppyBlocks);

        TestMachine  machine ("Apple2eEnhanced", TestMachine::Slots::Empty, { SiderCardFor (kpszSider20Device, kSiderPath) }, io);

        hr = machine.AttachHardDisk (kSiderSlot, 0, kFloppyPath, error);

        Assert::IsTrue   (FAILED (hr));
        Assert::AreEqual (std::string (kSiderPath), Sider (machine).GetDrive().GetMedia().GetPath());
        Assert::AreEqual (std::string (kSiderPath), FindPort (machine, kSiderSlot, 0).image);
    }


    //  A WRITE-PROTECTED SIDER IMAGE fails a write with a write fault, and the
    //  image has no change.
    TEST_METHOD (Sider_WriteProtected_FailsTheWrite)
    {
        FakeDiskFileIo  io;
        XebecS1410    * drive  = nullptr;
        Byte            status = 0;



        AddFile (io, kSiderPath, BlockDeviceMedia::kSider20MbBlocks);

        TestMachine  machine ("Apple2eEnhanced", TestMachine::Slots::Empty, { SiderCardFor (kpszSider20Device, kSiderPath) }, io);

        drive = &Sider (machine).GetDrive();
        drive->GetMedia().SetUserWriteProtected (true);
        drive->Select (XebecS1410::kIdBit);

        for (Byte value : { XebecS1410::kCmdWrite, (Byte) 0, (Byte) 0, (Byte) 0, (Byte) 1, (Byte) 0 })
        {
            drive->WriteByte (value);
        }

        for (size_t i = 0; i < XebecS1410::kSectorBytes; i++)
        {
            drive->WriteByte (0xA5);
        }

        status = drive->ReadByte();

        Assert::AreEqual (XebecS1410::kStatusError, status);
        Assert::AreEqual ((Byte) 0, io.files[kSiderPath][0], L"the image has no change");
    }


    //  A SLOT WITHOUT A HARD DISK fails.
    TEST_METHOD (Attach_NoHardDisk_Fails)
    {
        FakeDiskFileIo  io;
        std::wstring    error;
        HRESULT         hr = S_OK;



        AddFile (io, kNewPath, kHardDiskBlocks);

        TestMachine  machine ("Apple2eEnhanced", TestMachine::Slots::Empty, { ScsiCard (kOldPath) }, io);

        hr = machine.AttachHardDisk (kProFileSlot, 0, kNewPath, error);

        Assert::AreEqual (HRESULT_FROM_WIN32 (ERROR_NOT_FOUND), hr);
    }


    //  A SIDER IMAGE of the drive model's size mounts.
    TEST_METHOD (Sider_ModelSize_Mounts)
    {
        FakeDiskFileIo  io;



        AddFile (io, kSiderPath, BlockDeviceMedia::kSider20MbBlocks);

        TestMachine  machine ("Apple2eEnhanced", TestMachine::Slots::Empty, { SiderCardFor (kpszSider20Device, kSiderPath) }, io);

        Assert::IsTrue   (Sider (machine).GetDrive().GetMedia().IsAttached());
        Assert::AreEqual ((uint16_t) SiderCard::k20MbCylinders, Sider (machine).GetDrive().GetCylinders());
        Assert::IsTrue   (machine.GetBlockMediaProblems().empty());
    }


    //  THE OTHER MODEL'S SIZE changes the port's drive to that model, with a
    //  notice.
    TEST_METHOD (Sider_OtherModelSize_ChangesTheDrive)
    {
        FakeDiskFileIo  io;



        AddFile (io, kSiderPath, BlockDeviceMedia::kSider10MbBlocks);

        TestMachine  machine ("Apple2eEnhanced", TestMachine::Slots::Empty, { SiderCardFor (kpszSider20Device, kSiderPath) }, io);

        Assert::IsTrue   (Sider (machine).GetDrive().GetMedia().IsAttached());
        Assert::AreEqual ((uint16_t) SiderCard::k10MbCylinders, Sider (machine).GetDrive().GetCylinders());
        Assert::AreEqual (std::string (kpszSider10Device), FindPort (machine, kSiderSlot, 0).device);
        Assert::AreEqual ((size_t) 1, machine.GetBlockMediaProblems().size(), L"a notice");
        Assert::IsTrue   (machine.GetBlockMediaProblems()[0].find (L"Sider 10 MB") != std::wstring::npos, machine.GetBlockMediaProblems()[0].c_str());
    }


    //  ANY OTHER SIZE is declined, with both sizes in the reason.
    TEST_METHOD (Sider_OtherSize_IsDeclined)
    {
        FakeDiskFileIo  io;



        AddFile (io, kSiderPath, kHardDiskBlocks);

        TestMachine  machine ("Apple2eEnhanced", TestMachine::Slots::Empty, { SiderCardFor (kpszSider20Device, kSiderPath) }, io);

        Assert::IsFalse  (Sider (machine).GetDrive().GetMedia().IsAttached());
        Assert::AreEqual ((size_t) 1, machine.GetBlockMediaProblems().size());
        Assert::IsTrue   (machine.GetBlockMediaProblems()[0].find (L"10,027,008") != std::wstring::npos);
        Assert::IsTrue   (machine.GetBlockMediaProblems()[0].find (L"20,054,016") != std::wstring::npos);
    }


    //  AN EMPTY IMAGE leaves the drive attached and not ready.
    TEST_METHOD (Sider_NoImage_IsNotReady)
    {
        FakeDiskFileIo  io;
        XebecS1410    * drive = nullptr;



        TestMachine  machine ("Apple2eEnhanced", TestMachine::Slots::Empty, { SiderCardFor (kpszSider20Device, "") }, io);

        drive = &Sider (machine).GetDrive();
        drive->Select (XebecS1410::kIdBit);

        for (size_t i = 0; i < XebecS1410::kCommandBytes; i++)
        {
            drive->WriteByte (XebecS1410::kCmdTestDriveReady);
        }

        Assert::AreEqual (XebecS1410::kStatusError, drive->ReadByte());
    }


    //  A SIDER'S IMAGE is changed the same way.
    TEST_METHOD (Attach_Sider)
    {
        FakeDiskFileIo  io;
        std::wstring    error;



        AddFile (io, kSiderPath, BlockDeviceMedia::kSider20MbBlocks);
        AddFile (io, kNewPath,   BlockDeviceMedia::kSider10MbBlocks);

        TestMachine  machine ("Apple2eEnhanced", TestMachine::Slots::Empty, { SiderCardFor (kpszSider20Device, kSiderPath) }, io);

        AssertSucceeded (machine.AttachHardDisk (kSiderSlot, 0, kNewPath, error));
        Assert::AreEqual (std::string (kNewPath), Sider (machine).GetDrive().GetMedia().GetPath());
        Assert::AreEqual (std::string (kpszSider10Device), FindPort (machine, kSiderSlot, 0).device);
        Assert::AreEqual ((uint16_t) SiderCard::k10MbCylinders, Sider (machine).GetDrive().GetCylinders());
    }


    //  A SECOND PORT has a separate drive, model and image, and is changed by
    //  drive index 1.
    TEST_METHOD (Sider_SecondPort_HasItsOwnDrive)
    {
        FakeDiskFileIo           io;
        std::wstring             error;
        TestMachine::BlockCard   card = SiderCardFor (kpszSider20Device, kSiderPath);



        AddFile (io, kSiderPath, BlockDeviceMedia::kSider20MbBlocks);
        AddFile (io, kOldPath,   BlockDeviceMedia::kSider10MbBlocks);
        AddFile (io, kNewPath,   BlockDeviceMedia::kSider20MbBlocks);

        card.ports.push_back (PortConfig {});
        card.ports[1].device = kpszSider10Device;
        card.ports[1].image  = kOldPath;

        TestMachine  machine ("Apple2eEnhanced", TestMachine::Slots::Empty, { card }, io);

        Assert::IsTrue   (Sider (machine).HasDrive (1));
        Assert::AreEqual (std::string (kOldPath), Sider (machine).GetDrive (1).GetMedia().GetPath());
        Assert::AreEqual ((uint16_t) SiderCard::k10MbCylinders, Sider (machine).GetDrive (1).GetCylinders());
        Assert::AreEqual ((uint16_t) SiderCard::k20MbCylinders, Sider (machine).GetDrive (0).GetCylinders());

        AssertSucceeded (machine.AttachHardDisk (kSiderSlot, 1, kNewPath, error));
        Assert::AreEqual (std::string (kNewPath),   Sider (machine).GetDrive (1).GetMedia().GetPath());
        Assert::AreEqual (std::string (kSiderPath), Sider (machine).GetDrive (0).GetMedia().GetPath(), L"the first drive's image stays");
        Assert::AreEqual (std::string (kpszSider20Device), FindPort (machine, kSiderSlot, 1).device);
        Assert::AreEqual ((uint16_t) SiderCard::k20MbCylinders, Sider (machine).GetDrive (1).GetCylinders());
    }


    //  WITH ONE PORT the card has no second drive.
    TEST_METHOD (Sider_OnePort_HasNoSecondDrive)
    {
        FakeDiskFileIo  io;
        std::wstring    error;



        AddFile (io, kSiderPath, BlockDeviceMedia::kSider20MbBlocks);

        TestMachine  machine ("Apple2eEnhanced", TestMachine::Slots::Empty, { SiderCardFor (kpszSider20Device, kSiderPath) }, io);

        Assert::IsFalse  (Sider (machine).HasDrive (1));
        Assert::AreEqual (HRESULT_FROM_WIN32 (ERROR_NOT_FOUND), machine.AttachHardDisk (kSiderSlot, 1, kSiderPath, error));
    }


    //  THE CARD'S ROM BOOTS from the drive: power-on reads sector 0.
    TEST_METHOD (Sider_Boot_ReadsSectorZero)
    {
        class Sink : public IBlockDeviceEventSink
        {
        public:
            void OnBlockDeviceEvent (const BlockDeviceEvent & event) override { events.push_back (event); }

            std::vector<BlockDeviceEvent>  events;
        };

        constexpr uint64_t  kBootCycles = 2'000'000;
        FakeDiskFileIo      io;
        Sink                sink;
        bool                isRead      = false;



        AddFile (io, kSiderPath, BlockDeviceMedia::kSider20MbBlocks);

        TestMachine  machine ("Apple2eEnhanced", TestMachine::Slots::Empty, { SiderCardFor (kpszSider20Device, kSiderPath) }, io);

        Assert::IsTrue (Sider (machine).HasFirmware(), L"the fixture ROM is installed");

        Sider (machine).SetBlockDeviceEventSink (&sink);
        machine.RunCycles (kBootCycles);

        for (const BlockDeviceEvent & event : sink.events)
        {
            isRead |= event.op == BlockDeviceOp::Read && event.firstBlock == 0;
        }

        Assert::IsTrue (isRead, L"the boot code reads sector 0");
    }

private:

    static constexpr int           kScsiSlot       = 7;
    static constexpr int           kProFileSlot    = 4;
    static constexpr size_t        kHardDiskBlocks = 4096;
    static constexpr size_t        kFloppyBlocks   = 1600;
    static constexpr const char *  kOldPath        = "old.po";
    static constexpr const char *  kNewPath        = "new.po";
    static constexpr const char *  kFloppyPath     = "floppy.po";
    static constexpr const char *  kSiderPath      = "sider.img";
    static constexpr int           kSiderSlot      = 7;


    static void AddFile (FakeDiskFileIo & io, const std::string & path, size_t blocks)
    {
        io.files[path]  = std::vector<Byte> (blocks * 512, 0);
        io.stamps[path] = FileStamp { blocks * 512, 1 };
    }


    //  The SCSI card in slot 7 with an HD20SC at SCSI ID 0 on `image`.
    static TestMachine::BlockCard ScsiCard (const std::string & image)
    {
        TestMachine::BlockCard  card;



        card.slot   = kScsiSlot;
        card.device = kpszAppleScsiCardDevice;
        card.ports.assign (1, PortConfig {});
        card.ports[0].device = kpszHd20scDevice;
        card.ports[0].image  = image;

        return card;
    }


    static TestMachine::BlockCard SiderCardFor (const char * device, const std::string & image)
    {
        TestMachine::BlockCard  card;



        card.slot   = kSiderSlot;
        card.device = kpszSiderCardDevice;
        card.ports.assign (1, PortConfig {});
        card.ports[0].device = device;
        card.ports[0].image  = image;

        return card;
    }


    static SiderCard & Sider (TestMachine & machine)
    {
        return *machine.GetRefs().siderCards[0];
    }


    static ScsiHardDisk & Target (TestMachine & machine)
    {
        return machine.GetRefs().scsiCards[0]->GetTarget (0);
    }


    static const PortConfig & FindPort (TestMachine & machine, int slot, size_t port)
    {
        for (const SlotConfig & entry : machine.GetConfig().slots)
        {
            if (entry.slot == slot && port < entry.ports.size())
            {
                return entry.ports[port];
            }
        }

        Assert::Fail (L"the slot has the port");
    }
};
