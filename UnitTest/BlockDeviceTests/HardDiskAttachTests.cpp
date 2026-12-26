#include "Pch.h"

#include "Devices/BlockDevice/AppleScsiCard.h"
#include "Devices/BlockDevice/BlockDeviceCatalog.h"
#include "Devices/BlockDevice/BlockWriteLog.h"
#include "Devices/BlockDevice/ProFileCard.h"
#include "Devices/BlockDevice/ScsiHardDisk.h"
#include "Debugger/Reverse/HistoryStatus.h"
#include "Debugger/Reverse/KeyframeTypes.h"
#include "Debugger/Reverse/ReverseController.h"
#include "Debugger/Reverse/ReverseHost.h"
#include "Devices/BlockDevice/SiderCard.h"
#include "Devices/Disk/PackedImage.h"
#include "Core/JsonParser.h"
#include "Core/JsonWriter.h"
#include "Core/StateReader.h"
#include "Core/StateWriter.h"
#include "Shell/EmulatorShell.h"
#include "Shell/MachineStateFile.h"
#include "Shell/SavedHistory.h"
#include "Shell/SavedImageLoader.h"
#include "Ui/Dialogs/DialogDefinition.h"
#include "Ui/Settings/SettingsPanelState.h"
#include "../EmuTests/FakeDiskFileIo.h"
#include "../EmuTests/ReverseSessionRig.h"
#include "../EmuTests/TestMachine.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





////////////////////////////////////////////////////////////////////////////////
//
//  HardDiskAttachTests
//
//  A hard disk's image changed while the machine runs, through
//  MachineStorage::AttachHardDisk: an image dropped on the drive or chosen from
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

        hr = machine.GetStorage().AttachHardDisk (kScsiSlot, 0, kNewPath, error);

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

        hr = machine.GetStorage().AttachHardDisk (kScsiSlot, 0, kFloppyPath, error);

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

        hr = machine.GetStorage().AttachHardDisk (kScsiSlot, 0, "gone.po", error);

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

        hr = machine.GetStorage().AttachHardDisk (kProFileSlot, 0, kNewPath, error);

        AssertSucceeded (hr);
        Assert::AreEqual (std::string (kNewPath), machine.GetRefs().proFileCards[0]->GetDrive().GetMedia().GetPath());
    }


    //  THE CONFIRMATION'S TEXT has the reboot, the drive, the file and the
    //  machine. Reboot is the default, and Cancel is the window's close.
    TEST_METHOD (ChangeDialog_RequiresAReboot)
    {
        DialogDefinition  def = EmulatorShell::MakeHardDiskChangeDialog (L"HD20SC, SCSI ID 6", L"big disk.hdv");



        Assert::AreEqual (std::wstring (L"Change hard disk image"), def.title);
        Assert::AreEqual ((size_t) 1, def.body.size(), L"one line");
        Assert::AreEqual (std::wstring (L"Changing the image in HD20SC, SCSI ID 6 to big disk.hdv requires a reboot."), def.body[0].text);
        Assert::IsTrue   (def.bodyExtra == nullptr, L"no timeline");

        Assert::AreEqual ((size_t) 2, def.buttons.size());
        Assert::AreEqual (std::wstring (L"Reboot"), def.buttons[0].label);
        Assert::AreEqual (EmulatorShell::kHardDiskChangeReboot, def.buttons[0].resultCode);
        Assert::IsTrue   (def.buttons[0].isDefault);
        Assert::AreEqual (std::wstring (L"Cancel"), def.buttons[1].label);
        Assert::IsTrue   (def.buttons[1].isCancel);
        Assert::AreNotEqual (EmulatorShell::kHardDiskChangeReboot, def.buttons[1].resultCode);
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

        hr = machine.GetStorage().AttachHardDisk (kSiderSlot, 0, kFloppyPath, error);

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

        hr = machine.GetStorage().AttachHardDisk (kProFileSlot, 0, kNewPath, error);

        Assert::AreEqual (HRESULT_FROM_WIN32 (ERROR_NOT_FOUND), hr);
    }


    //  HISTORY HAS THE IMAGE IN THE DRIVE AT EACH POINT: seeking back
    //  before a change puts the old image back, with its blocks, and seeking
    //  forward across it puts the new one in, with the machine as it was live.
    TEST_METHOD (History_SeekingAcrossAChangeHasTheImageOfEachSide)
    {
        FakeDiskFileIo     io;
        std::wstring       error;
        ReverseSettings    settings;
        ReverseResult      result;
        HRESULT            hr       = S_OK;
        uint64_t           before   = 0;
        uint64_t           liveEnd  = 0;
        std::vector<Byte>  block (512, 0);



        AddFile (io, kOldPath, kHardDiskBlocks);
        AddFile (io, kNewPath, kHardDiskBlocks);
        io.files[kOldPath][0] = kOldMark;
        io.files[kNewPath][0] = kNewMark;

        TestMachine        machine    ("Apple2eEnhanced", TestMachine::Slots::Empty, { ScsiCard (kOldPath) }, io);
        ReverseController  controller (machine);

        settings.keyframes.budgetBytes = kHistoryBudgetBytes;

        hr = controller.Start (settings);
        AssertSucceeded (hr, L"Start");

        machine.GetRunner().RunCycles (kRunCycles);

        before = machine.GetRunner().GetPosition();

        machine.GetRunner().StepOne();

        hr = machine.GetStorage().AttachHardDisk (kScsiSlot, 0, kNewPath, error);
        AssertSucceeded (hr, L"AttachHardDisk");

        machine.Reboot();
        machine.GetRunner().RunCycles (kRunCycles);

        liveEnd = machine.GetRunner().GetPosition();

        hr = controller.GetSeeker().SeekToPosition (before, result);
        AssertSucceeded (hr, L"SeekToPosition before the change");

        Assert::AreEqual (std::string (kOldPath), Target (machine).GetMedia().GetPath(), L"the old image is back in the drive");
        AssertSucceeded (Target (machine).GetMedia().ReadBlock (0, block));
        Assert::AreEqual (kOldMark, block[0], L"with the old image's blocks");
        Assert::AreEqual (std::string (kOldPath), FindPort (machine, kScsiSlot, 0).image, L"and the configuration has it");

        hr = controller.GetSeeker().SeekToPosition (liveEnd, result);
        AssertSucceeded (hr, L"SeekToPosition across the change");

        Assert::IsTrue   (result.outcome == ReverseOutcome::Moved, L"the replay matched every keyframe");
        Assert::AreEqual<uint64_t> (liveEnd, machine.GetRunner().GetPosition());
        Assert::AreEqual (std::string (kNewPath), Target (machine).GetMedia().GetPath(), L"the new image is in the drive again");
        AssertSucceeded (Target (machine).GetMedia().ReadBlock (0, block));
        Assert::AreEqual (kNewMark, block[0], L"with the new image's blocks");
    }


    //  An image attached to an empty drive: history from before the attach has
    //  the empty drive, and history after it has the image with its writes.
    TEST_METHOD (History_SeekingAcrossAnAttachToAnEmptyDrive)
    {
        FakeDiskFileIo     io;
        std::wstring       error;
        ReverseSettings    settings;
        ReverseResult      result;
        HRESULT            hr      = S_OK;
        uint64_t           before  = 0;
        uint64_t           liveEnd = 0;
        std::vector<Byte>  block (512, kLaterMark);



        AddFile (io, kNewPath, kHardDiskBlocks);

        TestMachine        machine    ("Apple2eEnhanced", TestMachine::Slots::Empty, { ScsiCard (std::string()) }, io);
        ReverseController  controller (machine);

        settings.keyframes.budgetBytes = kHistoryBudgetBytes;

        hr = controller.Start (settings);
        AssertSucceeded (hr, L"Start");

        machine.GetRunner().RunCycles (kRunCycles);

        before = machine.GetRunner().GetPosition();

        machine.GetRunner().StepOne();

        hr = machine.GetStorage().AttachHardDisk (kScsiSlot, 0, kNewPath, error);
        AssertSucceeded (hr, L"AttachHardDisk");

        machine.Reboot();
        AssertSucceeded (Target (machine).GetMedia().WriteBlock (kLaterBlock, block));
        hr = controller.GetSeeker().OnMachineChanged();
        AssertSucceeded (hr, L"OnMachineChanged");
        machine.GetRunner().RunCycles (kRunCycles);

        liveEnd = machine.GetRunner().GetPosition();

        hr = controller.GetSeeker().SeekToPosition (before, result);
        AssertSucceeded (hr, L"SeekToPosition before the attach");
        Assert::IsFalse  (Target (machine).GetMedia().IsAttached(), L"the drive is empty again");
        Assert::AreEqual (std::string(), FindPort (machine, kScsiSlot, 0).image, L"and in the configuration");

        hr = controller.GetSeeker().SeekToPosition (liveEnd, result);
        AssertSucceeded (hr, L"SeekToPosition across the attach");

        Assert::IsTrue   (result.outcome == ReverseOutcome::Moved, L"the replay matched every keyframe");
        Assert::AreEqual (std::string (kNewPath), Target (machine).GetMedia().GetPath(), L"the image is in the drive again");
        block.assign (512, 0);
        AssertSucceeded (Target (machine).GetMedia().ReadBlock (kLaterBlock, block));
        Assert::AreEqual (kLaterMark, block[0], L"with the write made after the attach");
    }

    //  A machine that runs on from before the attach has no history with the
    //  image, so its file is released and another drive can have it.
    TEST_METHOD (History_RunningOnFromBeforeAnAttachReleasesTheImage)
    {
        FakeDiskFileIo     io;
        std::wstring       error;
        ReverseSettings    settings;
        ReverseResult      result;
        HRESULT            hr     = S_OK;
        uint64_t           before = 0;
        BlockDeviceMedia   other;



        AddFile (io, kNewPath, kHardDiskBlocks);

        TestMachine        machine    ("Apple2eEnhanced", TestMachine::Slots::Empty, { ScsiCard (std::string()) }, io);
        ReverseController  controller (machine);

        settings.keyframes.budgetBytes = kHistoryBudgetBytes;

        hr = controller.Start (settings);
        AssertSucceeded (hr, L"Start");

        machine.GetRunner().RunCycles (kRunCycles);
        before = machine.GetRunner().GetPosition();
        machine.GetRunner().StepOne();

        hr = machine.GetStorage().AttachHardDisk (kScsiSlot, 0, kNewPath, error);
        AssertSucceeded (hr, L"AttachHardDisk");
        machine.Reboot();
        machine.GetRunner().RunCycles (kRunCycles);

        hr = controller.GetSeeker().SeekToPosition (before, result);
        AssertSucceeded (hr, L"SeekToPosition before the attach");

        controller.GetSeeker().BecomeLive();
        hr = controller.GetSeeker().OnMachineChanged();
        AssertSucceeded (hr, L"OnMachineChanged");

        Assert::AreEqual<size_t> (0, Target (machine).GetMedia().GetRetainedCount(), L"no history has the image");

        hr = other.Attach (io, kNewPath, kHardDiskBlocks, {}, error);
        AssertSucceeded (hr, L"another drive takes the image");
    }


    //  A replay machine loads a state from before the attach to an empty
    //  drive.
    TEST_METHOD (History_AReplayMachineLoadsAnEmptyDriveFromBeforeAnAttach)
    {
        FakeDiskFileIo                 io;
        std::wstring                   error;
        ReverseSettings                settings;
        StateWriter                    before;
        HRESULT                        hr = S_OK;
        std::vector<ReplayBlockMedia>  copies;
        std::vector<ReplayBlockMedia>  mounted;



        AddFile (io, kNewPath, kHardDiskBlocks);

        TestMachine        machine    ("Apple2eEnhanced", TestMachine::Slots::Empty, { ScsiCard (std::string()) }, io);
        TestMachine        replay     ("Apple2eEnhanced", TestMachine::Slots::Empty, { ScsiCard (std::string()) }, io);
        ReverseController  controller (machine);

        settings.keyframes.budgetBytes = kHistoryBudgetBytes;

        hr = controller.Start (settings);
        AssertSucceeded (hr, L"Start");

        Target (machine).GetMedia().SaveState (before);

        hr = machine.GetStorage().AttachHardDisk (kScsiSlot, 0, kNewPath, error);
        AssertSucceeded (hr, L"AttachHardDisk");

        hr = machine.GetStorage().CopyReplayMedia (copies);
        AssertSucceeded (hr, L"CopyReplayMedia");

        hr = replay.GetStorage().MountReplayMedia (copies, mounted);
        AssertSucceeded (hr, L"MountReplayMedia");
        Assert::IsTrue  (Target (replay).GetMedia().IsAttached());

        StateReader  reader (before.GetBytes());

        hr = Target (replay).GetMedia().LoadState (reader);
        AssertSucceeded (hr, L"the replay machine loads the state from before the attach");
        Assert::IsFalse (Target (replay).GetMedia().IsAttached(), L"with the drive empty");

        hr = replay.GetStorage().CopyReplayMedia (copies);
        AssertSucceeded (hr, L"CopyReplayMedia from the empty drive");
        Assert::AreEqual<size_t> (1, copies[0].retained.size(), L"an empty drive's copy has the image attached later");
    }


    //  History saved with an image attached partway through loads into another
    //  machine, where each keyframe has the drive as it was then.
    TEST_METHOD (History_SavedWithAnAttachToAnEmptyDriveLoads)
    {
        FakeDiskFileIo     io;
        FakeDiskFileIo     otherIo;
        std::wstring       error;
        ReverseSettings    settings;
        SavedKeyframes     saved;
        ReverseResult      result;
        HRESULT            hr      = S_OK;
        uint64_t           before  = 0;
        uint64_t           liveEnd = 0;
        std::vector<Byte>  state;



        AddFile (io,      kNewPath, kHardDiskBlocks);
        AddFile (otherIo, kNewPath, kHardDiskBlocks);

        TestMachine        source    ("Apple2eEnhanced", TestMachine::Slots::Empty, { ScsiCard (std::string()) }, io);
        TestMachine        target    ("Apple2eEnhanced", TestMachine::Slots::Empty, { ScsiCard (kNewPath) }, otherIo);
        ReverseController  recorded  (source);
        ReverseController  restored  (target);

        settings.keyframes.budgetBytes    = kHistoryBudgetBytes;
        settings.keyframes.intervalCycles = KeyframeSettings::kFrameCycles;

        hr = recorded.Start (settings);
        AssertSucceeded (hr, L"Start");

        source.GetRunner().RunCycles (kRunCycles);
        before = source.GetRunner().GetPosition();
        source.GetRunner().StepOne();

        hr = source.GetStorage().AttachHardDisk (kScsiSlot, 0, kNewPath, error);
        AssertSucceeded (hr, L"AttachHardDisk");
        source.Reboot();
        source.GetRunner().RunCycles (kRunCycles);
        liveEnd = source.GetRunner().GetPosition();

        hr = recorded.SaveHistory (saved);
        AssertSucceeded (hr, L"SaveHistory");

        state = ReverseSessionRig::Save (source);

        StateReader  reader (state);

        hr = target.GetStateStream().LoadState (reader);
        AssertSucceeded (hr, L"LoadState");
        hr = restored.StartFromSaved (settings, saved);
        AssertSucceeded (hr, L"StartFromSaved");

        hr = restored.GetSeeker().SeekToPosition (before, result);
        AssertSucceeded (hr, L"SeekToPosition before the attach");
        Assert::IsFalse (Target (target).GetMedia().IsAttached(), L"the drive is empty");

        hr = restored.GetSeeker().SeekToPosition (liveEnd, result);
        AssertSucceeded  (hr, L"SeekToPosition across the attach");
        Assert::AreEqual (std::string (kNewPath), Target (target).GetMedia().GetPath());
    }

    //  THE IMAGE A CHANGE REPLACED IS IN MEMORY, as a retired floppy is:
    //  after its file is deleted, seeking back before the change reads its
    //  blocks.
    TEST_METHOD (History_TheReplacedImageIsKeptWhenItsFileIsGone)
    {
        FakeDiskFileIo     io;
        std::wstring       error;
        ReverseSettings    settings;
        ReverseResult      result;
        HRESULT            hr       = S_OK;
        uint64_t           before   = 0;
        std::vector<Byte>  block (512, 0);



        AddFile (io, kOldPath, kHardDiskBlocks);
        AddFile (io, kNewPath, kHardDiskBlocks);
        io.files[kOldPath][0] = kOldMark;

        TestMachine        machine    ("Apple2eEnhanced", TestMachine::Slots::Empty, { ScsiCard (kOldPath) }, io);
        ReverseController  controller (machine);

        settings.keyframes.budgetBytes = kHistoryBudgetBytes;

        hr = controller.Start (settings);
        AssertSucceeded (hr, L"Start");

        machine.GetRunner().RunCycles (kRunCycles);

        before = machine.GetRunner().GetPosition();

        machine.GetRunner().StepOne();

        hr = machine.GetStorage().AttachHardDisk (kScsiSlot, 0, kNewPath, error);
        AssertSucceeded (hr, L"AttachHardDisk");

        machine.Reboot();
        machine.GetRunner().RunCycles (kRunCycles);

        io.files.erase (kOldPath);
        io.stamps.erase (kOldPath);

        hr = controller.GetSeeker().SeekToPosition (before, result);
        AssertSucceeded (hr, L"SeekToPosition before the change");

        AssertSucceeded (Target (machine).GetMedia().ReadBlock (0, block));
        Assert::AreEqual (kOldMark, block[0], L"the old image's blocks, from memory");
    }


    //  Going on from before a change has the old image. Its file has a write from
    //  after the point, so the file isn't written, and the image is in memory.
    TEST_METHOD (History_GoingOnFromBeforeAChangeLeavesTheOldFile)
    {
        FakeDiskFileIo     io;
        std::wstring       error;
        ReverseSettings    settings;
        ReverseResult      result;
        HRESULT            hr       = S_OK;
        uint64_t           before   = 0;
        std::string        reported;
        std::vector<Byte>  block    (512, 0);
        std::vector<Byte>  later    (512, kLaterMark);
        std::vector<Byte>  after    (512, kAfterMark);



        AddFile (io, kOldPath, kHardDiskBlocks);
        AddFile (io, kNewPath, kHardDiskBlocks);

        TestMachine        machine    ("Apple2eEnhanced", TestMachine::Slots::Empty, { ScsiCard (kOldPath) }, io);
        ReverseController  controller (machine);

        machine.GetStorage().SetImageListener ([&reported] (const RestoredImage & image)
        {
            reported = (image.file == RestoredImageFile::FileNewer) ? image.path : std::string();
        });

        settings.keyframes.budgetBytes = kHistoryBudgetBytes;

        hr = controller.Start (settings);
        AssertSucceeded (hr, L"Start");

        machine.GetRunner().RunCycles (kRunCycles);

        before = machine.GetRunner().GetPosition();

        machine.GetRunner().StepOne();

        //  A write after the point, in the future that the cut drops.
        AssertSucceeded (Target (machine).GetMedia().WriteBlock (kLaterBlock, later), L"WriteBlock after the point");

        hr = machine.GetStorage().AttachHardDisk (kScsiSlot, 0, kNewPath, error);
        AssertSucceeded (hr, L"AttachHardDisk");

        Assert::AreEqual (kLaterMark, io.files[kOldPath][kLaterBlock * 512], L"the write is in the old file before the change");

        machine.Reboot();
        machine.GetRunner().RunCycles (kRunCycles);

        hr = controller.GetSeeker().SeekToPosition (before, result);
        AssertSucceeded (hr, L"SeekToPosition before the change");

        hr = controller.GetSeeker().OnMachineChanged();
        AssertSucceeded (hr, L"OnMachineChanged");

        Assert::AreEqual (std::string (kOldPath), reported);
        Assert::IsTrue   (Target (machine).GetMedia().IsInMemoryCopy());
        AssertSucceeded  (Target (machine).GetMedia().ReadBlock (kLaterBlock, block));
        Assert::AreEqual<Byte> (0, block[0], L"the image has its content at the point");

        AssertSucceeded (Target (machine).GetMedia().WriteBlock (kAfterBlock, after), L"WriteBlock after going on");
        AssertSucceeded (Target (machine).GetMedia().Flush(), L"Flush");

        Assert::AreEqual (kLaterMark, io.files[kOldPath][kLaterBlock * 512], L"the file has the later write");
        Assert::AreEqual<Byte> (0, io.files[kOldPath][kAfterBlock * 512]);
        Assert::AreEqual<size_t> (1, Target (machine).GetMedia().GetRetainedCount(), L"the branch left behind has the new image");
        Assert::IsFalse (BlockDeviceMedia::IsPathAttached (io, kNewPath), L"in memory, with its file released");

        controller.GetKeyframes().DropBranchesForkedAfter (0);
        controller.GetCapturer().PruneRetainedMedia();
        Assert::AreEqual<size_t> (0, Target (machine).GetMedia().GetRetainedCount(), L"and it goes with the branch");
    }


    //  AN IMAGE ATTACHED AGAIN AFTER ANOTHER ONE: each point in history has the
    //  blocks of the time the image was in the drive then.
    TEST_METHOD (History_AttachingAnEarlierImageAgain)
    {
        FakeDiskFileIo     io;
        TwoTurns           at;
        ReverseResult      result;
        std::vector<Byte>  block (512, 0);



        AddFile (io, kOldPath, kHardDiskBlocks);
        AddFile (io, kNewPath, kHardDiskBlocks);
        io.isTimeChangedByWrites = true;

        TestMachine        machine    ("Apple2eEnhanced", TestMachine::Slots::Empty, { ScsiCard (kOldPath) }, io);
        ReverseController  controller (machine);

        AttachTwice (machine, controller, io, false, at);
        Assert::AreEqual (kAfterMark, io.files[kOldPath][kLaterBlock * 512], L"the file has the last write");

        for (uint64_t position : { at.firstTurn, at.secondTurn, at.firstTurn, at.liveEnd })
        {
            AssertSucceeded (controller.GetSeeker().SeekToPosition (position, result), L"SeekToPosition");
            Assert::IsTrue  (result.outcome == ReverseOutcome::Moved, L"the replay matched every keyframe");

            Assert::AreEqual (std::string (kOldPath), Target (machine).GetMedia().GetPath());
            AssertSucceeded  (Target (machine).GetMedia().ReadBlock (kLaterBlock, block));
            Assert::AreEqual (position == at.firstTurn ? kLaterMark : kAfterMark, block[0], L"the block at the point");
        }

        Assert::AreEqual (kAfterMark, io.files[kOldPath][kLaterBlock * 512], L"and the file still has the last write");
    }


    //  After going on from the first time, the file has its later content, and
    //  the image is in memory. Only Casso wrote to the file since.
    TEST_METHOD (History_GoingOnFromBeforeAnImageWasAttachedAgain)
    {
        FakeDiskFileIo     io;
        TwoTurns           at;
        ReverseResult      result;
        std::vector<Byte>  block (512, 0);



        AddFile (io, kOldPath, kHardDiskBlocks);
        AddFile (io, kNewPath, kHardDiskBlocks);
        io.isTimeChangedByWrites = true;

        TestMachine        machine    ("Apple2eEnhanced", TestMachine::Slots::Empty, { ScsiCard (kOldPath) }, io);
        ReverseController  controller (machine);

        AttachTwice (machine, controller, io, false, at);

        AssertSucceeded  (controller.GetSeeker().SeekToPosition (at.firstTurn, result), L"SeekToPosition");
        AssertSucceeded  (controller.GetSeeker().OnMachineChanged(), L"OnMachineChanged");
        AssertSucceeded  (Target (machine).GetMedia().ReadBlock (kLaterBlock, block));
        Assert::AreEqual (kLaterMark, block[0], L"the image has its content at the point");
        Assert::IsTrue   (Target (machine).GetMedia().IsInMemoryCopy());
        Assert::AreEqual (kAfterMark, io.files[kOldPath][kLaterBlock * 512], L"the file has its later content");
        Assert::AreEqual<size_t> (2, Target (machine).GetMedia().GetRetainedCount(), L"the branch has the new image and the old one's second time");

        controller.GetKeyframes().DropBranchesForkedAfter (0);
        controller.GetCapturer().PruneRetainedMedia();
        Assert::AreEqual<size_t> (0, Target (machine).GetMedia().GetRetainedCount(), L"and they go with the branch");
        Assert::AreEqual (kAfterMark, io.files[kOldPath][kLaterBlock * 512], L"the release doesn't write the file");
    }


    //  Another program changed the file while the other image was in the drive,
    //  so going on from the first time doesn't write the file.
    TEST_METHOD (History_GoingOnDoesNotReplaceAnotherProgramsChange)
    {
        FakeDiskFileIo  io;
        TwoTurns        at;
        ReverseResult   result;
        int             reports = 0;



        AddFile (io, kOldPath, kHardDiskBlocks);
        AddFile (io, kNewPath, kHardDiskBlocks);
        io.isTimeChangedByWrites = true;

        TestMachine        machine    ("Apple2eEnhanced", TestMachine::Slots::Empty, { ScsiCard (kOldPath) }, io);
        ReverseController  controller (machine);

        machine.GetStorage().SetImageListener ([&reports] (const RestoredImage & image) { reports += image.isInMemory ? 1 : 0; });

        AttachTwice (machine, controller, io, true, at);

        AssertSucceeded  (controller.GetSeeker().SeekToPosition (at.firstTurn, result), L"SeekToPosition");
        AssertSucceeded  (controller.GetSeeker().OnMachineChanged(), L"OnMachineChanged");
        Assert::AreEqual (1, reports, L"the changed file is reported");
        Assert::AreEqual (kOldMark,   io.files[kOldPath][0], L"the file has the other program's change");
        Assert::AreEqual (kAfterMark, io.files[kOldPath][kLaterBlock * 512]);
        Assert::IsTrue   (Target (machine).GetMedia().IsInMemoryCopy(), L"and the image is in memory");
    }


    //  A disk that is in memory since its file changed was reported then. Going
    //  on from the past doesn't report it again, or count it as written to,
    //  which would save a copy when the user picks the changed file.
    TEST_METHOD (History_GoingOnWithAnUnsavedDiskDoesNotReportItAgain)
    {
        FakeDiskFileIo   io;
        ReverseSettings  settings;
        ReverseResult    result;
        HRESULT          hr      = S_OK;
        int              reports = 0;
        uint64_t         before  = 0;
        size_t           files   = 0;
        std::string      newPath;
        ImageMoveReason  reason  = ImageMoveReason::FileChanged;



        AddFile (io, kOldPath, kHardDiskBlocks);

        TestMachine        machine    ("Apple2eEnhanced", TestMachine::Slots::Empty, { ScsiCard (kOldPath) }, io);
        ReverseController  controller (machine);

        machine.GetStorage().SetHardDiskReturnListener ([&reports] (int, int, const std::string &, HRESULT) { reports++; });

        settings.keyframes.budgetBytes = kHistoryBudgetBytes;

        hr = controller.Start (settings);
        AssertSucceeded (hr, L"Start");

        machine.GetRunner().RunCycles (kRunCycles);
        before = machine.GetRunner().GetPosition();
        machine.GetRunner().RunCycles (kRunCycles);

        io.files[kOldPath][0]             = kLaterMark;
        io.stamps[kOldPath].modifiedUnix += 50;
        files                             = io.files.size();
        AssertSucceeded (Target (machine).GetMedia().MoveToMemory (io), L"MoveToMemory");

        hr = controller.GetSeeker().SeekToPosition (before, result);
        AssertSucceeded (hr, L"SeekToPosition");

        hr = controller.GetSeeker().OnMachineChanged();
        AssertSucceeded (hr, L"OnMachineChanged");

        Assert::AreEqual (0, reports);
        Assert::IsTrue   (Target (machine).GetMedia().IsInMemoryCopy());

        AssertSucceeded (Target (machine).GetMedia().FlushOrSaveBeside (io, ImageFlush::Writes, newPath, reason), L"FlushOrSaveBeside");
        Assert::IsTrue   (newPath.empty(), L"no new writes, so no copy");
        Assert::AreEqual (files, io.files.size());
    }


    //  WITH THE OLD FILE GONE, THE IMAGE STAYS IN MEMORY AFTER GOING ON FROM
    //  BEFORE A CHANGE, and the failure is reported, for a notice.
    TEST_METHOD (History_GoingOnWithTheOldFileGoneKeepsTheImageInMemory)
    {
        FakeDiskFileIo     io;
        std::wstring       error;
        ReverseSettings    settings;
        ReverseResult      result;
        HRESULT            hr       = S_OK;
        HRESULT            reported = S_OK;
        uint64_t           before   = 0;
        std::vector<Byte>  block    (512, 0);
        std::vector<Byte>  after    (512, kAfterMark);



        AddFile (io, kOldPath, kHardDiskBlocks);
        AddFile (io, kNewPath, kHardDiskBlocks);
        io.files[kOldPath][0] = kOldMark;

        TestMachine        machine    ("Apple2eEnhanced", TestMachine::Slots::Empty, { ScsiCard (kOldPath) }, io);
        ReverseController  controller (machine);

        machine.GetStorage().SetHardDiskReturnListener ([&] (int, int, const std::string &, HRESULT returned)
        {
            reported = returned;
        });

        settings.keyframes.budgetBytes = kHistoryBudgetBytes;

        hr = controller.Start (settings);
        AssertSucceeded (hr, L"Start");

        machine.GetRunner().RunCycles (kRunCycles);

        before = machine.GetRunner().GetPosition();

        machine.GetRunner().StepOne();

        hr = machine.GetStorage().AttachHardDisk (kScsiSlot, 0, kNewPath, error);
        AssertSucceeded (hr, L"AttachHardDisk");

        machine.Reboot();
        machine.GetRunner().RunCycles (kRunCycles);

        io.files.erase (kOldPath);
        io.stamps.erase (kOldPath);

        hr = controller.GetSeeker().SeekToPosition (before, result);
        AssertSucceeded (hr, L"SeekToPosition before the change");

        hr = controller.GetSeeker().OnMachineChanged();
        AssertSucceeded (hr, L"OnMachineChanged");

        Assert::IsTrue (FAILED (reported), L"the failure to reopen the file is reported");

        AssertSucceeded (Target (machine).GetMedia().ReadBlock (0, block));
        Assert::AreEqual (kOldMark, block[0], L"the old image's blocks, from memory");

        AssertSucceeded (Target (machine).GetMedia().WriteBlock (kAfterBlock, after), L"WriteBlock in memory");
        AssertSucceeded (Target (machine).GetMedia().ReadBlock (kAfterBlock, block));
        Assert::AreEqual (kAfterMark, block[0], L"and a write is read back");
    }


    //  SAVING AN IMAGE WHOSE FILE IS GONE: the image in memory goes to a new
    //  file, writes go to that file, and a state from before the save, with
    //  the old path, loads.
    TEST_METHOD (History_SavingAnImageWhoseFileIsGoneWritesANewFile)
    {
        FakeDiskFileIo     io;
        std::wstring       error;
        ReverseSettings    settings;
        ReverseResult      result;
        HRESULT            hr       = S_OK;
        uint64_t           before   = 0;
        std::vector<Byte>  block    (512, 0);
        std::vector<Byte>  after    (512, kAfterMark);
        std::vector<Byte>  later    (512, kLaterMark);



        AddFile (io, kOldPath, kHardDiskBlocks);
        AddFile (io, kNewPath, kHardDiskBlocks);
        io.files[kOldPath][0] = kOldMark;

        TestMachine        machine    ("Apple2eEnhanced", TestMachine::Slots::Empty, { ScsiCard (kOldPath) }, io);
        ReverseController  controller (machine);

        settings.keyframes.budgetBytes = kHistoryBudgetBytes;

        hr = controller.Start (settings);
        AssertSucceeded (hr, L"Start");

        machine.GetRunner().RunCycles (kRunCycles);

        before = machine.GetRunner().GetPosition();

        machine.GetRunner().StepOne();

        hr = machine.GetStorage().AttachHardDisk (kScsiSlot, 0, kNewPath, error);
        AssertSucceeded (hr, L"AttachHardDisk");

        machine.Reboot();
        machine.GetRunner().RunCycles (kRunCycles);

        io.files.erase (kOldPath);
        io.stamps.erase (kOldPath);

        hr = controller.GetSeeker().SeekToPosition (before, result);
        AssertSucceeded (hr, L"SeekToPosition before the change");

        hr = controller.GetSeeker().OnMachineChanged();
        AssertSucceeded (hr, L"OnMachineChanged");

        Assert::IsTrue (Target (machine).GetMedia().IsInMemoryCopy(), L"the old image is in memory");

        AssertSucceeded (Target (machine).GetMedia().WriteBlock (kAfterBlock, after), L"WriteBlock in memory");

        hr = machine.GetStorage().SaveImageAs (true, kScsiSlot, 0, kSavedPath, error);
        AssertSucceeded (hr, L"SaveImageAs");

        Assert::IsFalse (Target (machine).GetMedia().IsInMemoryCopy(), L"the image is on the new file");
        Assert::AreEqual (std::string (kSavedPath), Target (machine).GetMedia().GetPath());
        Assert::AreEqual (std::string (kSavedPath), FindPort (machine, kScsiSlot, 0).image, L"and the configuration has it");
        Assert::AreEqual (kOldMark,   io.files[kSavedPath][0],                 L"the file has the image's blocks");
        Assert::AreEqual (kAfterMark, io.files[kSavedPath][kAfterBlock * 512], L"and the write made in memory");
        Assert::IsTrue (BlockDeviceMedia::IsPathAttached (io, kSavedPath), L"the new file is attached");
        Assert::IsFalse (BlockDeviceMedia::IsPathAttached (io, kOldPath), L"and the old path is not");

        AssertSucceeded (Target (machine).GetMedia().WriteBlock (kLaterBlock, later), L"WriteBlock after the save");
        AssertSucceeded (Target (machine).GetMedia().Flush(), L"Flush");
        Assert::AreEqual (kLaterMark, io.files[kSavedPath][kLaterBlock * 512], L"a later write is in the new file");

        machine.GetRunner().RunCycles (kRunCycles);

        hr = controller.GetSeeker().SeekToPosition (before, result);
        AssertSucceeded (hr, L"SeekToPosition to a state with the old path");

        Assert::AreEqual (std::string (kSavedPath), Target (machine).GetMedia().GetPath(), L"the drive has the new file");
        AssertSucceeded (Target (machine).GetMedia().ReadBlock (0, block));
        Assert::AreEqual (kOldMark, block[0], L"with the image's blocks at the point");
    }


    //  A REPLAY MACHINE LOADS A STATE FROM BEFORE A CHANGE: the debugger's
    //  background replays copy the running machine's disks, and the copy
    //  includes the image the change replaced.
    TEST_METHOD (History_AReplayMachineLoadsAStateFromBeforeAChange)
    {
        FakeDiskFileIo                 io;
        std::wstring                   error;
        ReverseSettings                settings;
        StateWriter                    before;
        HRESULT                        hr     = S_OK;
        std::vector<ReplayBlockMedia>  copies;
        std::vector<ReplayBlockMedia>  mounted;
        std::vector<Byte>              block  (512, 0);



        AddFile (io, kOldPath, kHardDiskBlocks);
        AddFile (io, kNewPath, kHardDiskBlocks);
        io.files[kOldPath][0] = kOldMark;
        io.files[kNewPath][0] = kNewMark;

        TestMachine        machine    ("Apple2eEnhanced", TestMachine::Slots::Empty, { ScsiCard (kOldPath) }, io);
        TestMachine        replay     ("Apple2eEnhanced", TestMachine::Slots::Empty, { ScsiCard (std::string()) }, io);
        ReverseController  controller (machine);

        settings.keyframes.budgetBytes = kHistoryBudgetBytes;

        hr = controller.Start (settings);
        AssertSucceeded (hr, L"Start");

        Target (machine).GetMedia().SaveState (before);

        hr = machine.GetStorage().AttachHardDisk (kScsiSlot, 0, kNewPath, error);
        AssertSucceeded (hr, L"AttachHardDisk");

        hr = machine.GetStorage().CopyReplayMedia (copies);
        AssertSucceeded (hr, L"CopyReplayMedia");

        hr = replay.GetStorage().MountReplayMedia (copies, mounted);
        AssertSucceeded (hr, L"MountReplayMedia");

        StateReader  reader (before.GetBytes());

        hr = Target (replay).GetMedia().LoadState (reader);
        AssertSucceeded (hr, L"the replay machine loads the state from before the change");

        AssertSucceeded (Target (replay).GetMedia().ReadBlock (0, block));
        Assert::AreEqual (kOldMark, block[0], L"with the old image's blocks");
    }


    //  A REPLAY WITH A HARD DISK MATCHES EACH KEYFRAME IT ARRIVES AT: running
    //  on from the past to live, which checks each one, doesn't cut the
    //  history. Stopping empties the disk's write log.
    TEST_METHOD (History_AReplayWithAHardDiskMatchesItsKeyframes)
    {
        FakeDiskFileIo       io;
        ReverseSettings      settings;
        ReverseResult        result;
        HRESULT              hr      = S_OK;
        uint64_t             liveEnd = 0;
        std::vector<Byte>    written (512, kLaterMark);
        std::vector<Byte>    block   (512, 0);



        AddFile (io, kOldPath, kHardDiskBlocks);

        TestMachine        machine    ("Apple2eEnhanced", TestMachine::Slots::Empty, { ScsiCard (kOldPath) }, io);
        ReverseController  controller (machine);

        AssertSucceeded (Target (machine).GetMedia().WriteBlock (kLaterBlock, written));

        settings.keyframes.budgetBytes    = kHistoryBudgetBytes;
        settings.keyframes.intervalCycles = KeyframeSettings::kFrameCycles;

        hr = controller.Start (settings);
        AssertSucceeded (hr, L"Start");

        machine.GetRunner().RunCycles (kRunCycles);

        liveEnd = machine.GetRunner().GetPosition();

        hr = controller.GetSeeker().SeekToPosition (1, result);
        AssertSucceeded (hr, L"SeekToPosition near the start");

        AssertSucceeded (Target (machine).GetMedia().ReadBlock (kLaterBlock, block));
        Assert::AreEqual (kLaterMark, block[0], L"a block written before history began");

        while (machine.GetRunner().GetPosition() < liveEnd)
        {
            machine.GetRunner().StepOne();
        }

        Assert::IsTrue   (controller.GetKeyframes().GetArena().GetCount() > 2, L"the run passed several keyframes");
        Assert::AreEqual<size_t> (0, controller.GetSeeker().GetCutCount(), L"the replay matched every keyframe");

        AssertSucceeded (Target (machine).GetMedia().WriteBlock (kAfterBlock, written));
        Assert::AreEqual<size_t> (1, Target (machine).GetMedia().GetWriteLog()->GetEntryCount());

        controller.Stop();

        AssertSucceeded (Target (machine).GetMedia().WriteBlock (kAfterBlock, written));
        Assert::AreEqual<size_t> (0, Target (machine).GetMedia().GetWriteLog()->GetEntryCount(), L"no write is added with history off");
    }


    //  A GUEST'S DISK WRITES REPLAY AS THEY WERE MADE: from a point in the
    //  past, running on to live makes the same writes, with the machine, the
    //  image and its file as they were. Each keyframe loads its blocks after.
    TEST_METHOD (History_AGuestsWritesReplayTheSame)
    {
        FakeDiskFileIo     io;
        BlocksByPosition   blocksAt;
        ReverseResult      result;
        HRESULT            hr         = S_OK;
        uint64_t           middle     = 0;
        uint64_t           middleSum  = 0;
        uint64_t           liveEnd    = 0;
        uint64_t           liveSum    = 0;
        std::vector<Byte>  middleBlocks;
        std::vector<Byte>  liveBlocks;



        AddFile (io, kOldPath, kHardDiskBlocks);

        TestMachine        machine    ("Apple2eEnhanced", TestMachine::Slots::Empty, { ScsiCard (kOldPath) }, io);
        ReverseController  controller (machine);

        StartGuest (machine, controller, blocksAt);

        RunGuest (machine, kRunCycles);
        middle       = machine.GetRunner().GetPosition();
        middleSum    = ReverseSessionRig::Checksum (machine);
        middleBlocks = ReadGuestBlocks (machine);

        RunGuest (machine, kRunCycles);
        machine.GetRefs().keyboard->PressKey (kGuestKey);
        RunGuest (machine, kRunCycles);

        liveEnd    = machine.GetRunner().GetPosition();
        liveSum    = ReverseSessionRig::Checksum (machine);
        liveBlocks = ReadGuestBlocks (machine);

        CheckGuestBlocks (machine);
        Assert::IsTrue (controller.GetKeyframes().GetArena().GetCount() > kManyKeyframes);
        Assert::IsTrue (liveBlocks != middleBlocks);

        hr = controller.GetSeeker().SeekToPosition (middle, result);
        AssertSucceeded (hr, L"SeekToPosition to the middle");

        Assert::AreEqual (middleSum, ReverseSessionRig::Checksum (machine));
        Assert::IsTrue   (ReadGuestBlocks (machine) == middleBlocks);

        while (machine.GetRunner().GetPosition() < liveEnd)
        {
            machine.GetRunner().StepOne();
        }

        Assert::AreEqual<size_t> (0, controller.GetSeeker().GetCutCount(), L"the replay matched every keyframe");
        Assert::AreEqual (liveSum, ReverseSessionRig::Checksum (machine));
        Assert::IsTrue   (ReadGuestBlocks (machine) == liveBlocks);

        CheckFileMatches  (machine, io);
        CheckEachKeyframe (machine, controller, blocksAt);

        hr = controller.GetSeeker().SeekToPosition (liveEnd, result);
        AssertSucceeded (hr, L"SeekToPosition to live");
        Assert::AreEqual (liveSum, ReverseSessionRig::Checksum (machine));
    }


    //  A REWIND RUNS THE GUEST'S CODE AGAIN, with the status calls that save its
    //  writes. The file has the later blocks after it.
    TEST_METHOD (History_AGuestsSavesInAReplayDoNotWriteTheFile)
    {
        FakeDiskFileIo     io;
        BlocksByPosition   blocksAt;
        ReverseResult      result;
        HRESULT            hr      = S_OK;
        uint64_t           middle  = 0;
        uint64_t           liveEnd = 0;
        std::vector<Byte>  middleBlocks;
        std::vector<Byte>  liveBlocks;
        std::vector<Byte>  file;



        AddFile (io, kOldPath, kHardDiskBlocks);

        TestMachine        machine    ("Apple2eEnhanced", TestMachine::Slots::Empty, { ScsiCard (kOldPath) }, io);
        ReverseController  controller (machine);

        StartGuest    (machine, controller, blocksAt);
        AddStatusCall (machine);
        controller.OnMachineEdited (machine);

        RunGuest (machine, kRunCycles);
        middle       = machine.GetRunner().GetPosition();
        middleBlocks = ReadGuestBlocks (machine);

        RunGuest (machine, kRunCycles);
        liveEnd    = machine.GetRunner().GetPosition();
        liveBlocks = ReadGuestBlocks (machine);
        file       = io.files[kOldPath];

        Assert::IsTrue (liveBlocks != middleBlocks);
        Assert::IsTrue (std::equal (liveBlocks.begin(), liveBlocks.end(), file.begin() + kGuestFirstBlock * 512), L"the status call saved the writes");

        hr = controller.GetSeeker().SeekToPosition (middle, result);
        AssertSucceeded (hr, L"SeekToPosition to the middle");

        Assert::IsTrue (ReadGuestBlocks (machine) == middleBlocks);
        Assert::IsTrue (io.files[kOldPath] == file, L"the file after the rewind");

        hr = controller.GetStepper().StepBack (result);
        AssertSucceeded (hr, L"StepBack");
        Assert::IsTrue  (io.files[kOldPath] == file, L"the file after a step back");

        hr = controller.GetSeeker().SeekToPosition (liveEnd, result);
        AssertSucceeded (hr, L"SeekToPosition to live");

        Assert::IsTrue   (ReadGuestBlocks (machine) == liveBlocks);
        CheckFileMatches (machine, io);
    }


    //  A RUN THAT GOES ANOTHER WAY FROM THE PAST WRITES OTHER BLOCKS: the
    //  image and its new file have them, keyframes from before the change load the
    //  blocks they had, and those after it load the new run's.
    TEST_METHOD (History_AGuestsOtherWritesReplaceTheFuture)
    {
        FakeDiskFileIo     io;
        BlocksByPosition   blocksAt;
        ReverseResult      result;
        std::wstring       error;
        HRESULT            hr      = S_OK;
        uint64_t           middle  = 0;
        uint64_t           liveEnd = 0;
        size_t             before  = 0;
        std::vector<Byte>  firstRun;
        std::vector<Byte>  liveBlocks;



        AddFile (io, kOldPath, kHardDiskBlocks);

        TestMachine        machine    ("Apple2eEnhanced", TestMachine::Slots::Empty, { ScsiCard (kOldPath) }, io);
        ReverseController  controller (machine);

        StartGuest (machine, controller, blocksAt);

        RunGuest (machine, kRunCycles);
        middle = machine.GetRunner().GetPosition();
        RunGuest (machine, kRunCycles);

        firstRun = ReadGuestBlocks (machine);

        hr = controller.GetSeeker().SeekToPosition (middle, result);
        AssertSucceeded (hr, L"SeekToPosition to the middle");

        blocksAt.erase (blocksAt.lower_bound (middle), blocksAt.end());
        before = blocksAt.size();

        machine.GetMemoryBus().WriteByte (kGuestMask, kOtherMask);

        hr = controller.GetSeeker().OnMachineChanged();
        AssertSucceeded (hr, L"OnMachineChanged");

        hr = machine.GetStorage().SaveImageAs (true, kScsiSlot, 0, kSavedPath, error);
        AssertSucceeded (hr, L"SaveImageAs");

        RunGuest (machine, kRunCycles);

        liveEnd    = machine.GetRunner().GetPosition();
        liveBlocks = ReadGuestBlocks (machine);

        CheckGuestBlocks (machine);
        CheckFileMatches (machine, io, kSavedPath);

        Assert::IsTrue (liveBlocks != firstRun);
        Assert::IsTrue (before > kManyKeyframes);
        Assert::IsTrue (blocksAt.size() > before + kManyKeyframes);

        CheckEachKeyframe (machine, controller, blocksAt);

        hr = controller.GetSeeker().SeekToPosition (liveEnd, result);
        AssertSucceeded (hr, L"SeekToPosition to live");
        Assert::IsTrue   (ReadGuestBlocks (machine) == liveBlocks);
        CheckFileMatches (machine, io, kSavedPath);
    }


    //  A SWITCH TO THE BRANCH LEFT BEHIND puts back the blocks its run wrote,
    //  in the drive and in its file, and each of its keyframes loads. So does
    //  a switch back to the other branch, whose disk is on a new file.
    TEST_METHOD (History_ASwitchPutsBackTheBranchsWrites)
    {
        FakeDiskFileIo     io;
        BlocksByPosition   blocksAt;
        BlocksByPosition   firstAt;
        ReverseResult      result;
        std::wstring       error;
        HRESULT            hr      = S_OK;
        uint64_t           middle  = 0;
        std::vector<Byte>  firstRun;
        std::vector<Byte>  secondRun;



        AddFile (io, kOldPath, kHardDiskBlocks);

        TestMachine        machine    ("Apple2eEnhanced", TestMachine::Slots::Empty, { ScsiCard (kOldPath) }, io);
        ReverseController  controller (machine);

        StartGuest (machine, controller, blocksAt);

        RunGuest (machine, kRunCycles);
        middle = machine.GetRunner().GetPosition();
        RunGuest (machine, kRunCycles);

        firstRun = ReadGuestBlocks (machine);

        hr = controller.GetSeeker().SeekToPosition (middle, result);
        AssertSucceeded (hr, L"SeekToPosition to the middle");

        firstAt = blocksAt;
        blocksAt.erase (blocksAt.lower_bound (middle), blocksAt.end());

        machine.GetMemoryBus().WriteByte (kGuestMask, kOtherMask);

        hr = controller.GetSeeker().OnMachineChanged();
        AssertSucceeded (hr, L"OnMachineChanged");

        hr = machine.GetStorage().SaveImageAs (true, kScsiSlot, 0, kSavedPath, error);
        AssertSucceeded (hr, L"SaveImageAs");

        RunGuest (machine, kRunCycles);
        secondRun = ReadGuestBlocks (machine);

        for (int pass = 0; pass < 2; pass++)
        {
            SwitchToOtherBranch (controller);
            Assert::IsTrue    (ReadGuestBlocks (machine) == firstRun, L"the first run's blocks");
            CheckGuestBlocks  (machine);
            CheckFileMatches  (machine, io);
            CheckEachKeyframe (machine, controller, firstAt);

            SwitchToOtherBranch (controller);
            Assert::IsTrue    (ReadGuestBlocks (machine) == secondRun, L"the second run's blocks");
            CheckGuestBlocks  (machine);
            CheckFileMatches  (machine, io, kSavedPath);
            CheckEachKeyframe (machine, controller, blocksAt);
        }

        Assert::AreEqual<size_t> (1, controller.GetKeyframes().GetArena().GetBranchCount());
    }





    //  A SWITCH TO A BRANCH WITH ANOTHER IMAGE puts that image in the drive,
    //  on its file, with the blocks written there. Until the switch its file
    //  can be attached to another drive.
    TEST_METHOD (History_ASwitchPutsBackTheBranchsImage)
    {
        FakeDiskFileIo     io;
        std::wstring       error;
        ReverseSettings    settings;
        ReverseResult      result;
        HRESULT            hr     = S_OK;
        uint64_t           before = 0;
        std::vector<Byte>  later  (512, kLaterMark);
        std::vector<Byte>  after  (512, kAfterMark);
        std::vector<Byte>  block  (512, 0);



        AddFile (io, kOldPath, kHardDiskBlocks);
        AddFile (io, kNewPath, kHardDiskBlocks);

        TestMachine        machine    ("Apple2eEnhanced", TestMachine::Slots::Empty, { ScsiCard (kOldPath) }, io);
        ReverseController  controller (machine);

        settings.keyframes.budgetBytes = kHistoryBudgetBytes;

        hr = controller.Start (settings);
        AssertSucceeded (hr, L"Start");

        machine.GetRunner().RunCycles (kRunCycles);
        before = machine.GetRunner().GetPosition();
        machine.GetRunner().StepOne();

        hr = machine.GetStorage().AttachHardDisk (kScsiSlot, 0, kNewPath, error);
        AssertSucceeded (hr, L"AttachHardDisk");

        machine.GetRunner().RunCycles (kRunCycles);
        AssertSucceeded (Target (machine).GetMedia().WriteBlock (kLaterBlock, later), L"WriteBlock to the new image");
        machine.GetRunner().RunCycles (kRunCycles);

        hr = controller.GetSeeker().SeekToPosition (before, result);
        AssertSucceeded (hr, L"SeekToPosition before the change");

        hr = controller.GetSeeker().OnMachineChanged();
        AssertSucceeded (hr, L"OnMachineChanged");

        Assert::AreEqual (std::string (kOldPath), Target (machine).GetMedia().GetPath());
        Assert::IsFalse  (BlockDeviceMedia::IsPathAttached (io, kNewPath), L"the new image's file is released");

        AssertSucceeded (Target (machine).GetMedia().WriteBlock (kAfterBlock, after), L"WriteBlock to the old image");
        machine.GetRunner().RunCycles (kRunCycles);

        SwitchToOtherBranch (controller);

        Assert::AreEqual (std::string (kNewPath), Target (machine).GetMedia().GetPath());
        Assert::IsFalse  (Target (machine).GetMedia().IsInMemoryCopy(), L"the new image is on its file");
        Assert::IsFalse  (BlockDeviceMedia::IsPathAttached (io, kOldPath), L"the old image's file is released");
        AssertSucceeded  (Target (machine).GetMedia().ReadBlock (kLaterBlock, block));
        Assert::AreEqual (kLaterMark, block[0], L"with the block written there");
        Assert::AreEqual (kLaterMark, io.files[kNewPath][kLaterBlock * 512], L"in the file too");

        SwitchToOtherBranch (controller);

        Assert::AreEqual (std::string (kOldPath), Target (machine).GetMedia().GetPath());
        AssertSucceeded  (Target (machine).GetMedia().ReadBlock (kAfterBlock, block));
        Assert::AreEqual (kAfterMark, block[0], L"the old image has its write");
    }





    //  THE SAME IMAGE ATTACHED ON BOTH BRANCHES is two images in history: each
    //  branch has the blocks written there, in a file that the other branch's
    //  saves don't go to.
    TEST_METHOD (History_OneImageAttachedOnTwoBranchesIsTwo)
    {
        FakeDiskFileIo     io;
        std::wstring       error;
        ReverseSettings    settings;
        ReverseResult      result;
        HRESULT            hr       = S_OK;
        uint64_t           before   = 0;
        std::vector<Byte>  first    (512, kLaterMark);
        std::vector<Byte>  second   (512, kAfterMark);
        std::vector<Byte>  block    (512, 0);
        std::string        firstPath;

        std::vector<MachineStorage::UnsavedImage>  unsaved;



        AddFile (io, kOldPath, kHardDiskBlocks);
        AddFile (io, kNewPath, kHardDiskBlocks);

        TestMachine        machine    ("Apple2eEnhanced", TestMachine::Slots::Empty, { ScsiCard (kOldPath) }, io);
        ReverseController  controller (machine);

        settings.keyframes.budgetBytes = kHistoryBudgetBytes;

        hr = controller.Start (settings);
        AssertSucceeded (hr, L"Start");

        machine.GetRunner().RunCycles (kRunCycles);
        before = machine.GetRunner().GetPosition();
        machine.GetRunner().StepOne();

        for (const std::vector<Byte> & written : { first, second })
        {
            hr = machine.GetStorage().AttachHardDisk (kScsiSlot, 0, kNewPath, error);
            AssertSucceeded (hr, L"AttachHardDisk");

            AssertSucceeded (Target (machine).GetMedia().WriteBlock (kLaterBlock, written), L"WriteBlock");
            machine.GetRunner().RunCycles (kRunCycles);

            if (written == first)
            {
                hr = controller.GetSeeker().SeekToPosition (before, result);
                AssertSucceeded (hr, L"SeekToPosition before the change");

                hr = controller.GetSeeker().OnMachineChanged();
                AssertSucceeded (hr, L"OnMachineChanged");

                machine.GetRunner().RunCycles (kRunCycles);
            }
        }

        for (Byte mark : { kLaterMark, kAfterMark, kLaterMark })
        {
            SwitchToOtherBranch (controller);

            AssertSucceeded  (Target (machine).GetMedia().ReadBlock (kLaterBlock, block));
            Assert::AreEqual (mark, block[0], L"the branch's block");
            AssertSucceeded  (machine.GetStorage().FlushImages (ImageFlush::Whole, unsaved), L"FlushImages");
            Assert::AreEqual (mark, io.files[Target (machine).GetMedia().GetPath()][kLaterBlock * 512], L"in the file too");
            Assert::AreEqual (kAfterMark, io.files[kNewPath][kLaterBlock * 512], L"the second branch's file");

            if (mark == kAfterMark)
            {
                Assert::AreEqual (std::string (kNewPath), Target (machine).GetMedia().GetPath());
            }
            else
            {
                Assert::AreNotEqual (std::string (kNewPath), Target (machine).GetMedia().GetPath(), L"the first branch has another file");
                Assert::IsTrue      (firstPath.empty() || firstPath == Target (machine).GetMedia().GetPath(), L"the same file at each switch");
                firstPath = Target (machine).GetMedia().GetPath();
            }
        }
    }





    //  A STATE LOADED WHILE HISTORY IS ON: a point from before the load is in
    //  history after it, with the blocks from then.
    TEST_METHOD (History_AStateLoadLeavesEarlierWritesInHistory)
    {
        FakeDiskFileIo     io;
        BlocksByPosition   blocksAt;
        ReverseResult      result;
        HRESULT            hr      = S_OK;
        uint64_t           middle  = 0;
        uint64_t           cycles  = 0;
        std::vector<Byte>  middleBlocks;
        std::vector<Byte>  state;



        AddFile (io, kOldPath, kHardDiskBlocks);

        TestMachine        machine    ("Apple2eEnhanced", TestMachine::Slots::Empty, { ScsiCard (kOldPath) }, io);
        ReverseController  controller (machine);

        StartGuest (machine, controller, blocksAt);
        RunGuest   (machine, kRunCycles);
        state = ReverseSessionRig::Save (machine);

        RunGuest (machine, kRunCycles);
        middle       = machine.GetRunner().GetPosition();
        middleBlocks = ReadGuestBlocks (machine);
        RunGuest (machine, kRunCycles);

        //  The history cycles go on from before the load, as ShellHistory
        //  has them.
        cycles = machine.GetCpu()->GetHistoryCycles();

        StateReader  reader (state);

        hr = machine.GetStateStream().LoadState (reader);
        AssertSucceeded (hr, L"LoadState");
        machine.GetCpu()->AdvanceHistoryCycles (cycles);

        hr = controller.GetSeeker().OnMachineChanged();
        AssertSucceeded (hr, L"OnMachineChanged");

        RunGuest (machine, kRunCycles);

        hr = controller.GetSeeker().SeekToPosition (middle, result);
        AssertSucceeded (hr, L"SeekToPosition before the load");
        Assert::IsTrue  (ReadGuestBlocks (machine) == middleBlocks, L"the blocks from then");
    }





    //  A STATE FILE LOADED WHILE HISTORY IS ON replaces the drive's media with
    //  the file's image. A point from before the load is in history after
    //  it, with the blocks from then, and so is a point after the load.
    TEST_METHOD (History_AStateFileLoadLeavesEarlierWritesInHistory)
    {
        FakeDiskFileIo              io;
        BlocksByPosition            blocksAt;
        ReverseResult               result;
        MachineStateContents        contents;
        MachineStateError           error;
        HRESULT                     hr      = S_OK;
        uint64_t                    middle  = 0;
        uint64_t                    after   = 0;
        uint64_t                    cycles  = 0;
        std::vector<Byte>           middleBlocks;
        std::vector<Byte>           afterBlocks;
        std::vector<Byte>           file;
        std::vector<RestoredImage>  restored;



        AddFile (io, kOldPath, kHardDiskBlocks);

        TestMachine        machine    ("Apple2eEnhanced", TestMachine::Slots::Empty, { ScsiCard (kOldPath) }, io);
        ReverseController  controller (machine);

        StartGuest (machine, controller, blocksAt);
        RunGuest   (machine, kRunCycles);

        hr = MachineStateFile::Build (machine, file, error);
        AssertSucceeded (hr, L"Build");

        RunGuest (machine, kRunCycles);
        middle       = machine.GetRunner().GetPosition();
        middleBlocks = ReadGuestBlocks (machine);
        RunGuest (machine, kRunCycles);

        cycles = machine.GetCpu()->GetHistoryCycles();

        hr = MachineStateFile::Parse (file, contents, error);
        AssertSucceeded (hr, L"Parse");

        hr = MachineStateFile::Apply (machine, contents, restored, error);
        AssertSucceeded (hr, L"Apply");
        machine.GetCpu()->AdvanceHistoryCycles (cycles);

        hr = controller.GetSeeker().OnMachineChanged();
        AssertSucceeded (hr, L"OnMachineChanged");

        RunGuest (machine, kRunCycles);
        after       = machine.GetRunner().GetPosition();
        afterBlocks = ReadGuestBlocks (machine);
        RunGuest (machine, kRunCycles);

        hr = controller.GetSeeker().SeekToPosition (middle, result);
        AssertSucceeded (hr, L"SeekToPosition before the load");
        Assert::IsTrue  (ReadGuestBlocks (machine) == middleBlocks, L"the blocks from then");

        hr = controller.GetSeeker().SeekToPosition (after, result);
        AssertSucceeded (hr, L"SeekToPosition after the load");
        Assert::IsTrue  (ReadGuestBlocks (machine) == afterBlocks, L"the blocks after the load");
    }





    //  HISTORY SAVED WITH A HARD DISK ATTACHED loads into another machine,
    //  where the disk is in every keyframe and a switch to the branch works.
    //  Writes after the load are in the history that goes on from it.
    TEST_METHOD (History_SavedWithAHardDiskLoadsIntoAnotherMachine)
    {
        FakeDiskFileIo     io;
        FakeDiskFileIo     otherIo;
        ReverseSettings    settings;
        SavedKeyframes     saved;
        ReverseResult      result;
        HRESULT            hr    = S_OK;
        uint64_t           there = 0;
        std::vector<Byte>  state;
        std::vector<Byte>  block (512, kLaterMark);



        AddFile (io,      kOldPath, kHardDiskBlocks);
        AddFile (otherIo, kOldPath, kHardDiskBlocks);

        TestMachine        source    ("Apple2eEnhanced", TestMachine::Slots::Empty, { ScsiCard (kOldPath) }, io);
        TestMachine        target    ("Apple2eEnhanced", TestMachine::Slots::Empty, { ScsiCard (kOldPath) }, otherIo);
        ReverseController  recorded  (source);
        ReverseController  restored  (target);

        settings.keyframes.budgetBytes    = kHistoryBudgetBytes;
        settings.keyframes.intervalCycles = KeyframeSettings::kFrameCycles;

        hr = recorded.Start (settings);
        AssertSucceeded (hr, L"Start");

        source.GetRunner().RunCycles (kRunCycles);
        there = source.GetRunner().GetPosition() / 2;

        hr = recorded.GetSeeker().SeekToPosition (there, result);
        AssertSucceeded (hr, L"SeekToPosition");
        hr = recorded.GetSeeker().OnMachineChanged();
        AssertSucceeded (hr, L"OnMachineChanged");
        source.GetRunner().RunCycles (kRunCycles);

        hr = recorded.SaveHistory (saved);
        AssertSucceeded (hr, L"SaveHistory");
        Assert::IsTrue  (saved.images.hardDisks[0].writes.version != 0, L"SCSI ID 0 has the image");

        state = ReverseSessionRig::Save (source);

        StateReader  reader (state);

        hr = target.GetStateStream().LoadState (reader);
        AssertSucceeded (hr, L"LoadState");
        hr = restored.StartFromSaved (settings, saved);
        AssertSucceeded (hr, L"StartFromSaved");

        SwitchToOtherBranch (restored);
        SwitchToOtherBranch (restored);

        AssertSucceeded (Target (target).GetMedia().WriteBlock (kLaterBlock, block));
        hr = restored.GetSeeker().OnMachineChanged();
        AssertSucceeded (hr, L"OnMachineChanged");

        SwitchToOtherBranch (restored);
        AssertSucceeded  (Target (target).GetMedia().ReadBlock (kLaterBlock, block));
        Assert::AreEqual ((Byte) 0, block[0], L"the branch doesn't have the write");

        SwitchToOtherBranch (restored);
        AssertSucceeded  (Target (target).GetMedia().ReadBlock (kLaterBlock, block));
        Assert::AreEqual (kLaterMark, block[0], L"and the path it was made on has it");
    }





    //  A HARD DISK WRITTEN DURING THE HISTORY is saved with it in a state
    //  file. In another machine, each keyframe and each point between them has
    //  the blocks from then, from before the first write to the live end.
    TEST_METHOD (History_SavedWithAWrittenHardDiskHasTheBlocksOfEachPoint)
    {
        constexpr int               kRounds  = 3;
        FakeDiskFileIo              io;
        FakeDiskFileIo              otherIo;
        BlocksByPosition            blocksAt;
        BlocksByPosition            pointsAt;
        SavedHistoryContents        saved;
        SavedHistoryContents        parsed;
        MachineStateContents        contents;
        MachineStateError           error;
        ReverseResult               result;
        HRESULT                     hr       = S_OK;
        uint64_t                    liveEnd  = 0;
        std::vector<Byte>           unwritten (kGuestBlocks * 512, 0);
        std::vector<Byte>           section;
        std::vector<Byte>           file;
        std::vector<RestoredImage>  images;



        AddFile (io, kOldPath, kHardDiskBlocks);

        TestMachine        source   ("Apple2eEnhanced", TestMachine::Slots::Empty, { ScsiCard (kOldPath) }, io);
        ReverseController  recorded (source);

        StartGuest (source, recorded, blocksAt);
        pointsAt[source.GetRunner().GetPosition()] = ReadGuestBlocks (source);

        for (int i = 0; i < kRounds; i++)
        {
            RunGuest (source, kRunCycles / kRounds);
            liveEnd           = source.GetRunner().GetPosition();
            pointsAt[liveEnd] = ReadGuestBlocks (source);
        }

        Assert::IsTrue (pointsAt.begin()->second == unwritten,       L"the first point is before every write");
        Assert::IsTrue (pointsAt[liveEnd]        != unwritten,       L"the guest wrote the disk");

        hr = recorded.SaveHistory (saved.keyframes);
        AssertSucceeded (hr, L"SaveHistory");
        hr = SavedHistory::Build (saved, section);
        AssertSucceeded (hr, L"Build the history");
        hr = MachineStateFile::Build (source, file, error);
        AssertSucceeded (hr, L"Build the state");

        //  The other machine's file has the writes, as it does when Casso
        //  starts again after an exit.
        AssertSucceeded (Target (source).GetMedia().Flush(), L"Flush");
        otherIo.files[kOldPath]  = io.files[kOldPath];
        otherIo.stamps[kOldPath] = io.stamps[kOldPath];

        TestMachine        target   ("Apple2eEnhanced", TestMachine::Slots::Empty, { ScsiCard (kOldPath) }, otherIo);
        ReverseController  restored (target);

        hr = target.GetRefs().scsiCards[0]->UseCassoFirmware();
        AssertSucceeded (hr, L"UseCassoFirmware");

        hr = MachineStateFile::Parse (file, contents, error);
        AssertSucceeded (hr, L"Parse the state");
        hr = MachineStateFile::Apply (target, contents, images, error);
        AssertSucceeded (hr, L"Apply");
        hr = SavedHistory::Parse (section.data(), section.size(), parsed);
        AssertSucceeded (hr, L"Parse the history");

        StartFromSavedGuest (target, restored, parsed.keyframes, blocksAt);

        for (const auto & [position, blocks] : pointsAt)
        {
            hr = restored.GetSeeker().SeekToPosition (position, result);
            AssertSucceeded (hr, L"SeekToPosition");
            Assert::IsTrue  (ReadGuestBlocks (target) == blocks, std::format (L"the blocks at position {}", position).c_str());
        }

        CheckEachKeyframe (target, restored, blocksAt);

        hr = restored.GetSeeker().SeekToPosition (liveEnd, result);
        AssertSucceeded  (hr, L"SeekToPosition to live");
        Assert::IsTrue   (ReadGuestBlocks (target) == pointsAt[liveEnd], L"the latest blocks");
        CheckFileMatches (target, otherIo);
    }





    //  A HARD DISK WRITTEN ON TWO BRANCHES has each branch's blocks after the
    //  history is saved and loaded, and the disk's blocks from before the
    //  writes at the oldest keyframe of either. The other machine's file is
    //  the disk without the writes.
    TEST_METHOD (History_SavedWithAHardDiskWrittenOnTwoBranches)
    {
        FakeDiskFileIo     io;
        FakeDiskFileIo     otherIo;
        BlocksByPosition   blocksAt;
        BlocksByPosition   firstAt;
        ReverseResult      result;
        SavedKeyframes     saved;
        HRESULT            hr     = S_OK;
        uint64_t           middle = 0;
        std::vector<Byte>  firstRun;
        std::vector<Byte>  secondRun;
        std::vector<Byte>  state;



        AddFile (io,      kOldPath, kHardDiskBlocks);
        AddFile (otherIo, kOldPath, kHardDiskBlocks);

        TestMachine        source   ("Apple2eEnhanced", TestMachine::Slots::Empty, { ScsiCard (kOldPath) }, io);
        TestMachine        target   ("Apple2eEnhanced", TestMachine::Slots::Empty, { ScsiCard (kOldPath) }, otherIo);
        ReverseController  recorded (source);
        ReverseController  restored (target);

        StartGuest (source, recorded, blocksAt);

        RunGuest (source, kRunCycles / 2);
        middle = source.GetRunner().GetPosition();
        RunGuest (source, kRunCycles / 2);
        firstRun = ReadGuestBlocks (source);

        hr = recorded.GetSeeker().SeekToPosition (middle, result);
        AssertSucceeded (hr, L"SeekToPosition to the middle");

        firstAt = blocksAt;
        blocksAt.erase (blocksAt.lower_bound (middle), blocksAt.end());

        source.GetMemoryBus().WriteByte (kGuestMask, kOtherMask);

        hr = recorded.GetSeeker().OnMachineChanged();
        AssertSucceeded (hr, L"OnMachineChanged");

        RunGuest (source, kRunCycles / 2);
        secondRun = ReadGuestBlocks (source);
        Assert::IsTrue (firstRun != secondRun);

        hr = recorded.SaveHistory (saved);
        AssertSucceeded (hr, L"SaveHistory");

        state = ReverseSessionRig::Save (source);

        StateReader  reader (state);

        hr = target.GetRefs().scsiCards[0]->UseCassoFirmware();
        AssertSucceeded (hr, L"UseCassoFirmware");
        hr = target.GetStateStream().LoadState (reader);
        AssertSucceeded (hr, L"LoadState");

        StartFromSavedGuest (target, restored, saved, blocksAt);

        SwitchToOtherBranch (restored);
        Assert::IsTrue    (ReadGuestBlocks (target) == firstRun, L"the first branch's blocks");
        CheckGuestBlocks  (target);
        CheckEachKeyframe (target, restored, firstAt);

        SwitchToOtherBranch (restored);
        Assert::IsTrue    (ReadGuestBlocks (target) == secondRun, L"the second branch's blocks");
        CheckGuestBlocks  (target);
        CheckFileMatches  (target, otherIo);
        CheckEachKeyframe (target, restored, blocksAt);
    }





    //  A DAMAGED RETAINED DISK doesn't load, and the drive's log is as it was.
    TEST_METHOD (History_ADamagedRetainedDiskIsBadData)
    {
        FakeDiskFileIo                   io;
        SavedImageHistory                images;
        SavedImageHistory                damaged;
        SavedImageHistory::RetainedDisk  disk;
        uint64_t                         revision = 0;
        std::vector<Byte>                partial  (100, kLaterMark);



        AddFile (io, kOldPath, kHardDiskBlocks);

        TestMachine  machine ("Apple2eEnhanced", TestMachine::Slots::Empty, { ScsiCard (kOldPath) }, io);

        AssertSucceeded (machine.GetStorage().SaveImageHistory ({}, images));

        revision   = Target (machine).GetMedia().GetWriteLog()->GetRevision();
        disk.paths = { kOldPath };

        damaged = images;
        damaged.hardDisks[0].retained.push_back (disk);
        Assert::AreEqual (HRESULT_FROM_WIN32 (ERROR_INVALID_DATA), machine.GetStorage().RestoreImageHistory (1, 0, damaged), L"no image");

        AssertSucceeded (PackedImage::Pack (partial, disk.image));

        damaged = images;
        damaged.hardDisks[0].retained.push_back (disk);
        Assert::AreEqual (HRESULT_FROM_WIN32 (ERROR_INVALID_DATA), machine.GetStorage().RestoreImageHistory (1, 0, damaged), L"part of a block");

        partial.assign  (BlockDeviceMedia::kBlockBytes, 0);
        AssertSucceeded (PackedImage::Pack (partial, disk.image));

        damaged = images;
        damaged.hardDisks[0].retained.push_back (disk);
        Assert::AreEqual (HRESULT_FROM_WIN32 (ERROR_INVALID_DATA), machine.GetStorage().RestoreImageHistory (1, 0, damaged), L"no write log");

        Assert::AreEqual (revision, Target (machine).GetMedia().GetWriteLog()->GetRevision(), L"the log is as it was");
        Assert::AreEqual<size_t> (0, Target (machine).GetMedia().GetRetainedCount());
    }





    //  A DAMAGED WRITE LOG doesn't load, and the drive's log is as it was. A
    //  disk with writes and no keyframe yet loads.
    TEST_METHOD (History_ADamagedWriteLogIsBadData)
    {
        FakeDiskFileIo     io;
        FakeDiskFileIo     otherIo;
        SavedImageHistory  images;
        SavedImageHistory  damaged;
        uint64_t           revision = 0;
        std::vector<Byte>  block (512, kLaterMark);



        AddFile (io,      kOldPath, kHardDiskBlocks);
        AddFile (otherIo, kOldPath, kHardDiskBlocks);

        TestMachine  source ("Apple2eEnhanced", TestMachine::Slots::Empty, { ScsiCard (kOldPath) }, io);
        TestMachine  target ("Apple2eEnhanced", TestMachine::Slots::Empty, { ScsiCard (kOldPath) }, otherIo);

        AssertSucceeded (Target (source).GetMedia().WriteBlock (kLaterBlock, block));
        AssertSucceeded (source.GetStorage().SaveImageHistory ({}, images));

        revision = Target (target).GetMedia().GetWriteLog()->GetRevision();

        damaged = images;
        damaged.hardDisks[0].writes.log.pop_back();
        Assert::AreEqual (HRESULT_FROM_WIN32 (ERROR_INVALID_DATA), target.GetStorage().RestoreImageHistory (1, 0, damaged), L"cut short");

        damaged = images;
        damaged.hardDisks[0].writes.log.push_back (0);
        Assert::AreEqual (HRESULT_FROM_WIN32 (ERROR_INVALID_DATA), target.GetStorage().RestoreImageHistory (1, 0, damaged), L"run long");

        damaged = images;
        damaged.hardDisks[0].writes.version++;
        Assert::AreEqual (HRESULT_FROM_WIN32 (ERROR_INVALID_DATA), target.GetStorage().RestoreImageHistory (1, 0, damaged), L"a version not in the log");

        damaged = images;
        damaged.hardDisks[0].writes.keyframeVersions.push_back (1);
        Assert::AreEqual (HRESULT_FROM_WIN32 (ERROR_INVALID_DATA), target.GetStorage().RestoreImageHistory (1, 1, damaged), L"a keyframe's version not in the log");

        Assert::AreEqual (revision, Target (target).GetMedia().GetWriteLog()->GetRevision(), L"the log is as it was");

        AssertSucceeded (target.GetStorage().RestoreImageHistory (1, 0, images));
        Assert::IsTrue  (Target (target).GetMedia().GetWriteLog()->HasVersion (images.hardDisks[0].writes.version));
    }





    //  HISTORY SAVED WITH A HARD DISK doesn't load into a machine with none.
    TEST_METHOD (History_SavedWithAHardDiskFailsWithoutOne)
    {
        FakeDiskFileIo     io;
        SavedImageHistory  images;



        AddFile (io, kOldPath, kHardDiskBlocks);

        TestMachine  source ("Apple2eEnhanced", TestMachine::Slots::Empty, { ScsiCard (kOldPath) }, io);
        TestMachine  bare   ("Apple2eEnhanced");

        AssertSucceeded  (source.GetStorage().SaveImageHistory ({}, images));
        Assert::AreEqual (HRESULT_FROM_WIN32 (ERROR_INVALID_DATA), bare.GetStorage().RestoreImageHistory (1, 0, images));
    }





    //  STEPPING BACK OVER THE INSTRUCTION THAT WROTE A BLOCK puts the block
    //  back, with the later one in the file, and stepping forward again writes it.
    TEST_METHOD (History_SteppingAcrossAGuestsWrite)
    {
        FakeDiskFileIo     io;
        BlocksByPosition   blocksAt;
        ReverseResult      result;
        HRESULT            hr      = S_OK;
        uint64_t           written = 0;
        std::vector<Byte>  before;
        std::vector<Byte>  after;
        std::vector<Byte>  file;



        AddFile (io, kOldPath, kHardDiskBlocks);

        TestMachine        machine    ("Apple2eEnhanced", TestMachine::Slots::Empty, { ScsiCard (kOldPath) }, io);
        ReverseController  controller (machine);

        StartGuest (machine, controller, blocksAt);
        RunGuest   (machine, kRunCycles);

        before = ReadGuestBlocks (machine);
        after  = before;

        for (int i = 0; after == before && i < kGuestPassSteps; i++)
        {
            machine.GetRunner().StepOne();
            after = ReadGuestBlocks (machine);
        }

        Assert::IsTrue (after != before, L"the guest wrote a block");

        written = machine.GetRunner().GetPosition();
        CheckFileMatches (machine, io);
        file = io.files[kOldPath];

        hr = controller.GetStepper().StepBack (result);
        AssertSucceeded (hr, L"StepBack");

        Assert::AreEqual (written - 1, machine.GetRunner().GetPosition());
        Assert::IsTrue   (ReadGuestBlocks (machine) == before, L"the block from before the write");

        hr = Target (machine).GetMedia().Flush();
        AssertSucceeded (hr, L"Flush behind live");
        Assert::IsTrue  (io.files[kOldPath] == file, L"the file has the block written");

        hr = controller.GetSeeker().StepForward (result);
        AssertSucceeded (hr, L"StepForward");

        Assert::AreEqual (written, machine.GetRunner().GetPosition());
        Assert::IsTrue   (ReadGuestBlocks (machine) == after, L"the block written");
        CheckFileMatches (machine, io);

        RunGuest (machine, kRunCycles);

        Assert::AreEqual<size_t> (0, controller.GetSeeker().GetCutCount());
        CheckGuestBlocks  (machine);
        CheckEachKeyframe (machine, controller, blocksAt);
    }


    //  DISK WRITES COUNT TOWARD THE HISTORY'S BUDGET: a guest that writes many
    //  times the budget has less history, and the keyframes and the write log
    //  together are within the budget at each keyframe.
    TEST_METHOD (History_DiskWritesCountTowardTheBudget)
    {
        constexpr size_t   kSmallBudget = 2 * 1024 * 1024;
        constexpr int      kFrames      = 120;
        FakeDiskFileIo     io;
        BlocksByPosition   blocksAt;
        size_t             most         = 0;
        uint64_t           firstWrite   = 0;
        uint64_t           lastWrite    = 0;



        AddFile (io, kOldPath, kHardDiskBlocks);

        TestMachine        machine    ("Apple2eEnhanced", TestMachine::Slots::Empty, { ScsiCard (kOldPath) }, io);
        ReverseController  controller (machine);

        StartGuest (machine, controller, blocksAt, kSmallBudget);

        controller.GetCapturer().SetKeyframeListener (&most, [&] (uint64_t)
        {
            most = std::max (most, controller.GetKeyframes().GetArena().GetByteCount() + machine.GetStorage().GetImageHistoryBytes());
        });

        firstWrite = Target (machine).GetMedia().GetWriteLog()->GetLastVersion();
        RunGuest (machine, KeyframeSettings::kFrameCycles * kFrames);
        lastWrite = Target (machine).GetMedia().GetWriteLog()->GetLastVersion();

        Assert::IsTrue (lastWrite - firstWrite > 2 * kSmallBudget / BlockDeviceMedia::kBlockBytes, L"the guest wrote more than the budget");
        Assert::IsTrue (most > kSmallBudget / 2);
        Assert::IsTrue (most <= kSmallBudget, std::format (L"{} bytes at most", most).c_str());
        Assert::IsTrue (controller.GetKeyframes().GetArena().GetInfo (0).position > 0, L"the oldest history is dropped");

        CheckGuestBlocks  (machine);
        CheckEachKeyframe (machine, controller, blocksAt);
    }


    //  THE MEMORY METER has the disk writes in it: each one adds a block to the
    //  budget's used bytes.
    TEST_METHOD (History_TheStatusCountsDiskWrites)
    {
        constexpr int      kBudgetMb = 16;
        constexpr size_t   kWrites   = 40;
        FakeDiskFileIo     io;
        HistoryStatus      before;
        HistoryStatus      after;
        HRESULT            hr        = S_OK;
        std::vector<Byte>  block (512, kLaterMark);



        AddFile (io, kOldPath, kHardDiskBlocks);

        TestMachine  machine ("Apple2eEnhanced", TestMachine::Slots::Empty, { ScsiCard (kOldPath) }, io);
        ReverseHost  host    (machine);

        hr = host.StartRecording (ReverseHost::MakeSettings (kBudgetMb, 1));
        AssertSucceeded (hr, L"StartRecording");

        before = host.GetStatus();

        for (size_t i = 0; i < kWrites; i++)
        {
            AssertSucceeded (Target (machine).GetMedia().WriteBlock (kLaterBlock, block));
        }

        after = host.GetStatus();

        Assert::AreEqual (before.usedBytes   + kWrites * 512, after.usedBytes);
        Assert::AreEqual (before.storedBytes + kWrites * 512, after.storedBytes);
    }


    //  AN IMAGE THAT LEFT THE DRIVE BEFORE THE OLDEST HISTORY IS RELEASED,
    //  with its file, as a floppy that left its drive then is.
    TEST_METHOD (History_AReplacedImageIsReleasedOnceHistoryIsPastIt)
    {
        FakeDiskFileIo         io;
        std::wstring           error;
        ReverseSettings        settings;
        HRESULT                hr       = S_OK;
        std::vector<uint64_t>  ids;



        AddFile (io, kOldPath, kHardDiskBlocks);
        AddFile (io, kNewPath, kHardDiskBlocks);

        TestMachine        machine    ("Apple2eEnhanced", TestMachine::Slots::Empty, { ScsiCard (kOldPath) }, io);
        ReverseController  controller (machine);

        settings.keyframes.budgetBytes = kHistoryBudgetBytes;

        hr = controller.Start (settings);
        AssertSucceeded (hr, L"Start");

        machine.GetRunner().RunCycles (kRunCycles);

        hr = machine.GetStorage().AttachHardDisk (kScsiSlot, 0, kNewPath, error);
        AssertSucceeded (hr, L"AttachHardDisk");

        Assert::AreEqual<size_t> (1, Target (machine).GetMedia().GetRetainedCount(), L"the old image is retained");

        hr = controller.GetSeeker().OnMachineChanged();
        AssertSucceeded (hr, L"OnMachineChanged");

        controller.GetKeyframes().GetArena().CollectIds (ids);
        machine.GetStorage().PruneRetainedImages (ids);

        Assert::AreEqual<size_t> (1, Target (machine).GetMedia().GetRetainedCount(), L"while history has the change");

        machine.GetStorage().PruneRetainedImages (std::span<const uint64_t> (&ids.back(), 1));

        Assert::AreEqual<size_t> (0, Target (machine).GetMedia().GetRetainedCount(), L"and released once history is past it");
        Assert::IsFalse (BlockDeviceMedia::IsPathAttached (io, kOldPath), L"with its file");
    }


    //  A SIDER IMAGE of the drive model's size mounts.
    TEST_METHOD (Sider_ModelSize_Mounts)
    {
        FakeDiskFileIo  io;



        AddFile (io, kSiderPath, BlockDeviceMedia::kSider20MbBlocks);

        TestMachine  machine ("Apple2eEnhanced", TestMachine::Slots::Empty, { SiderCardFor (kpszSider20Device, kSiderPath) }, io);

        Assert::IsTrue   (Sider (machine).GetDrive().GetMedia().IsAttached());
        Assert::AreEqual (SiderCard::k20MbHeads, Sider (machine).GetDrive().GetHeads());
        Assert::IsTrue   (machine.GetStorage().GetBlockMediaProblems().empty());
    }


    //  THE OTHER MODEL'S SIZE changes the port's drive to that model, with a
    //  notice.
    TEST_METHOD (Sider_OtherModelSize_ChangesTheDrive)
    {
        FakeDiskFileIo  io;



        AddFile (io, kSiderPath, BlockDeviceMedia::kSider10MbBlocks);

        TestMachine  machine ("Apple2eEnhanced", TestMachine::Slots::Empty, { SiderCardFor (kpszSider20Device, kSiderPath) }, io);

        Assert::IsTrue   (Sider (machine).GetDrive().GetMedia().IsAttached());
        Assert::AreEqual (SiderCard::k10MbHeads, Sider (machine).GetDrive().GetHeads());
        Assert::AreEqual (std::string (kpszSider10Device), FindPort (machine, kSiderSlot, 0).device);
        Assert::AreEqual ((size_t) 1, machine.GetStorage().GetBlockMediaProblems().size(), L"a notice");
        Assert::IsTrue   (machine.GetStorage().GetBlockMediaProblems()[0].text.find (L"Sider 10 MB") != std::wstring::npos, machine.GetStorage().GetBlockMediaProblems()[0].text.c_str());
    }


    //  ANY OTHER SIZE is declined, with both sizes in the reason.
    TEST_METHOD (Sider_OtherSize_IsDeclined)
    {
        FakeDiskFileIo  io;



        AddFile (io, kSiderPath, kHardDiskBlocks);

        TestMachine  machine ("Apple2eEnhanced", TestMachine::Slots::Empty, { SiderCardFor (kpszSider20Device, kSiderPath) }, io);

        Assert::IsFalse  (Sider (machine).GetDrive().GetMedia().IsAttached());
        Assert::AreEqual ((size_t) 1, machine.GetStorage().GetBlockMediaProblems().size());
        Assert::IsTrue   (machine.GetStorage().GetBlockMediaProblems()[0].text.find (L"10,027,008") != std::wstring::npos);
        Assert::IsTrue   (machine.GetStorage().GetBlockMediaProblems()[0].text.find (L"20,054,016") != std::wstring::npos);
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

        AssertSucceeded (machine.GetStorage().AttachHardDisk (kSiderSlot, 0, kNewPath, error));
        Assert::AreEqual (std::string (kNewPath), Sider (machine).GetDrive().GetMedia().GetPath());
        Assert::AreEqual (std::string (kpszSider10Device), FindPort (machine, kSiderSlot, 0).device);
        Assert::AreEqual (SiderCard::k10MbHeads, Sider (machine).GetDrive().GetHeads());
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
        Assert::AreEqual (SiderCard::k10MbHeads, Sider (machine).GetDrive (1).GetHeads());
        Assert::AreEqual (SiderCard::k20MbHeads, Sider (machine).GetDrive (0).GetHeads());

        AssertSucceeded (machine.GetStorage().AttachHardDisk (kSiderSlot, 1, kNewPath, error));
        Assert::AreEqual (std::string (kNewPath),   Sider (machine).GetDrive (1).GetMedia().GetPath());
        Assert::AreEqual (std::string (kSiderPath), Sider (machine).GetDrive (0).GetMedia().GetPath(), L"the first drive's image stays");
        Assert::AreEqual (std::string (kpszSider20Device), FindPort (machine, kSiderSlot, 1).device);
        Assert::AreEqual (SiderCard::k20MbHeads, Sider (machine).GetDrive (1).GetHeads());
    }


    //  WITH ONE PORT the card has no second drive.
    TEST_METHOD (Sider_OnePort_HasNoSecondDrive)
    {
        FakeDiskFileIo  io;
        std::wstring    error;



        AddFile (io, kSiderPath, BlockDeviceMedia::kSider20MbBlocks);

        TestMachine  machine ("Apple2eEnhanced", TestMachine::Slots::Empty, { SiderCardFor (kpszSider20Device, kSiderPath) }, io);

        Assert::IsFalse  (Sider (machine).HasDrive (1));
        Assert::AreEqual (HRESULT_FROM_WIN32 (ERROR_NOT_FOUND), machine.GetStorage().AttachHardDisk (kSiderSlot, 1, kSiderPath, error));
    }


    //  HISTORY HAS THE SIDER'S IMAGE AT EACH POINT: seeking back before a
    //  change puts the old image back, with its blocks, and seeking forward
    //  across it puts the new one in.
    TEST_METHOD (Sider_History_SeekingAcrossAChangeHasTheImageOfEachSide)
    {
        FakeDiskFileIo     io;
        std::wstring       error;
        ReverseSettings    settings;
        ReverseResult      result;
        HRESULT            hr       = S_OK;
        uint64_t           before   = 0;
        uint64_t           liveEnd  = 0;
        std::vector<Byte>  block (512, 0);



        AddFile (io, kOldPath, BlockDeviceMedia::kSider20MbBlocks);
        AddFile (io, kNewPath, BlockDeviceMedia::kSider20MbBlocks);
        io.files[kOldPath][0] = kOldMark;
        io.files[kNewPath][0] = kNewMark;

        TestMachine        machine    ("Apple2eEnhanced", TestMachine::Slots::Empty, { SiderCardFor (kpszSider20Device, kOldPath) }, io);
        ReverseController  controller (machine);

        settings.keyframes.budgetBytes = kHistoryBudgetBytes;

        hr = controller.Start (settings);
        AssertSucceeded (hr, L"Start");

        machine.GetRunner().RunCycles (kRunCycles);

        before = machine.GetRunner().GetPosition();

        machine.GetRunner().StepOne();

        hr = machine.GetStorage().AttachHardDisk (kSiderSlot, 0, kNewPath, error);
        AssertSucceeded (hr, L"AttachHardDisk");

        machine.Reboot();
        machine.GetRunner().RunCycles (kRunCycles);

        liveEnd = machine.GetRunner().GetPosition();

        hr = controller.GetSeeker().SeekToPosition (before, result);
        AssertSucceeded (hr, L"SeekToPosition before the change");

        Assert::AreEqual (std::string (kOldPath), Sider (machine).GetDrive().GetMedia().GetPath(), L"the old image is back in the drive");
        AssertSucceeded (Sider (machine).GetDrive().GetMedia().ReadBlock (0, block));
        Assert::AreEqual (kOldMark, block[0], L"with the old image's blocks");

        hr = controller.GetSeeker().SeekToPosition (liveEnd, result);
        AssertSucceeded (hr, L"SeekToPosition across the change");

        Assert::IsTrue   (result.outcome == ReverseOutcome::Moved, L"the replay matched every keyframe");
        Assert::AreEqual (std::string (kNewPath), Sider (machine).GetDrive().GetMedia().GetPath(), L"the new image is in the drive again");
        AssertSucceeded (Sider (machine).GetDrive().GetMedia().ReadBlock (0, block));
        Assert::AreEqual (kNewMark, block[0], L"with the new image's blocks");
    }


    //  THE SIDER'S STATE HAS ITS DISK'S WRITES: a block written after a
    //  state is saved reads as it was once the state loads.
    TEST_METHOD (Sider_State_LoadsTheBlocksAsTheyWere)
    {
        FakeDiskFileIo     io;
        StateWriter        saved;
        HRESULT            hr     = S_OK;
        std::vector<Byte>  block  (512, 0);



        AddFile (io, kSiderPath, BlockDeviceMedia::kSider20MbBlocks);

        TestMachine  machine ("Apple2eEnhanced", TestMachine::Slots::Empty, { SiderCardFor (kpszSider20Device, kSiderPath) }, io);

        block[0] = kOldMark;
        AssertSucceeded (Sider (machine).GetDrive().GetMedia().WriteBlock (kLaterBlock, block));

        hr = Sider (machine).SaveState (saved);
        AssertSucceeded (hr, L"SaveState");

        block[0] = kNewMark;
        AssertSucceeded (Sider (machine).GetDrive().GetMedia().WriteBlock (kLaterBlock, block));

        StateReader  reader (saved.GetBytes());

        hr = Sider (machine).LoadState (reader);
        AssertSucceeded (hr, L"LoadState");

        AssertSucceeded (Sider (machine).GetDrive().GetMedia().ReadBlock (kLaterBlock, block));
        Assert::AreEqual (kOldMark, block[0], L"the block as it was when the state was saved");
    }


    //  A STATE WITH ONE DRIVE DOESN'T LOAD into a card with two.
    TEST_METHOD (Sider_State_WithAnotherDriveCount_IsBadData)
    {
        FakeDiskFileIo  io;
        StateWriter     saved;
        HRESULT         hr = S_OK;



        AddFile (io, kSiderPath, BlockDeviceMedia::kSider20MbBlocks);

        TestMachine  machine ("Apple2eEnhanced", TestMachine::Slots::Empty, { SiderCardFor (kpszSider20Device, kSiderPath) }, io);

        hr = Sider (machine).SaveState (saved);
        AssertSucceeded (hr, L"SaveState");

        Sider (machine).AddSecondDrive();

        StateReader  reader (saved.GetBytes());

        hr = Sider (machine).LoadState (reader);
        Assert::AreEqual (HRESULT_FROM_WIN32 (ERROR_INVALID_DATA), hr);
    }


    //  A REPLAY COPIES THE SIDER'S DRIVE, so a replay machine reads its
    //  blocks without the file.
    TEST_METHOD (Sider_Replay_CopiesTheDrive)
    {
        FakeDiskFileIo                 io;
        HRESULT                        hr = S_OK;
        std::vector<ReplayBlockMedia>  copies;
        std::vector<ReplayBlockMedia>  mounted;
        std::vector<Byte>              block (512, 0);



        AddFile (io, kSiderPath, BlockDeviceMedia::kSider20MbBlocks);
        io.files[kSiderPath][0] = kOldMark;

        TestMachine  machine ("Apple2eEnhanced", TestMachine::Slots::Empty, { SiderCardFor (kpszSider20Device, kSiderPath) }, io);
        TestMachine  replay  ("Apple2eEnhanced", TestMachine::Slots::Empty, { SiderCardFor (kpszSider20Device, std::string()) }, io);

        hr = machine.GetStorage().CopyReplayMedia (copies);
        AssertSucceeded (hr, L"CopyReplayMedia");
        Assert::AreEqual<size_t> (1, copies.size(), L"the Sider's drive");

        io.files.erase (kSiderPath);

        hr = replay.GetStorage().MountReplayMedia (copies, mounted);
        AssertSucceeded (hr, L"MountReplayMedia");

        AssertSucceeded (Sider (replay).GetDrive().GetMedia().ReadBlock (0, block));
        Assert::AreEqual (kOldMark, block[0]);
    }


private:

    static constexpr Byte          kLaterMark          = 0xAA;
    static constexpr Byte          kAfterMark          = 0xBB;
    static constexpr uint32_t      kLaterBlock         = 5;
    static constexpr uint32_t      kAfterBlock         = 7;
    static constexpr Byte          kOldMark            = 0x0D;
    static constexpr Byte          kNewMark            = 0x4E;
    static constexpr uint64_t      kRunCycles          = 200000;
    static constexpr size_t        kHistoryBudgetBytes = 64 * 1024 * 1024;
    static constexpr int           kScsiSlot           = 7;
    static constexpr int           kProFileSlot        = 4;
    static constexpr size_t        kHardDiskBlocks     = 4096;
    static constexpr size_t        kFloppyBlocks       = 1600;
    static constexpr const char *  kOldPath            = "old.po";
    static constexpr const char *  kNewPath            = "new.po";
    static constexpr const char *  kSavedPath          = "saved.po";
    static constexpr const char *  kFloppyPath         = "floppy.po";
    static constexpr const char *  kSiderPath          = "sider.img";
    static constexpr int           kSiderSlot          = 7;


    //  A point in each of the two times the old image was in the drive, and
    //  the end of history.
    struct TwoTurns
    {
        uint64_t  firstTurn  = 0;
        uint64_t  secondTurn = 0;
        uint64_t  liveEnd    = 0;
    };


    //  The old image, then the new one, then the old one again. The block at
    //  kLaterBlock has kLaterMark the first time and kAfterMark the second.
    static void AttachTwice (
        TestMachine        & machine,
        ReverseController  & controller,
        FakeDiskFileIo     & io,
        bool                 isChangedByOther,
        TwoTurns           & outAt)
    {
        std::wstring       error;
        ReverseSettings    settings;
        std::vector<Byte>  later    (512, kLaterMark);
        std::vector<Byte>  after    (512, kAfterMark);



        settings.keyframes.budgetBytes = kHistoryBudgetBytes;

        AssertSucceeded (controller.Start (settings), L"Start");
        machine.GetRunner().RunCycles (kRunCycles);

        AssertSucceeded (Target (machine).GetMedia().WriteBlock (kLaterBlock, later), L"WriteBlock the first time");
        AssertSucceeded (controller.GetCapturer().CaptureBoundary(), L"a keyframe after the write");
        machine.GetRunner().RunCycles (kRunCycles);
        outAt.firstTurn = machine.GetRunner().GetPosition();
        machine.GetRunner().StepOne();

        AssertSucceeded (machine.GetStorage().AttachHardDisk (kScsiSlot, 0, kNewPath, error), error.c_str());
        machine.GetRunner().RunCycles (kRunCycles);

        if (isChangedByOther)
        {
            io.files[kOldPath][0] = kOldMark;
            io.stamps[kOldPath].modifiedUnix++;
        }

        AssertSucceeded (machine.GetStorage().AttachHardDisk (kScsiSlot, 0, kOldPath, error), error.c_str());
        AssertSucceeded (Target (machine).GetMedia().WriteBlock (kLaterBlock, after), L"WriteBlock the second time");
        AssertSucceeded (Target (machine).GetMedia().Flush(), L"Flush");
        AssertSucceeded (controller.GetCapturer().CaptureBoundary(), L"a keyframe after the write");
        machine.GetRunner().RunCycles (kRunCycles);
        outAt.secondTurn = machine.GetRunner().GetPosition();
        machine.GetRunner().RunCycles (kRunCycles);
        outAt.liveEnd = machine.GetRunner().GetPosition();
    }


    //  The guest program's blocks at each keyframe, as it was taken.
    using BlocksByPosition = std::map<uint64_t, std::vector<Byte>>;

    static constexpr Word          kGuestTop           = 0x0800;
    static constexpr Word          kGuestPass          = 0x0006;
    static constexpr Word          kGuestMask          = 0x0007;
    static constexpr Word          kGuestKeySeen       = 0x0008;
    static constexpr Word          kGuestErrors        = 0x0009;
    static constexpr Word          kGuestBuffer        = 0x1000;
    static constexpr uint32_t      kGuestFirstBlock    = 16;
    static constexpr uint32_t      kGuestBlocks        = 8;
    static constexpr Byte          kFirstMask          = 0x00;
    static constexpr Byte          kOtherMask          = 0x5A;
    static constexpr Byte          kGuestKey           = 'A';
    static constexpr size_t        kManyKeyframes      = 4;

    //  More instructions than one pass of the loop.
    static constexpr int           kGuestPassSteps     = 200;


    //  A guest loop on the card's ProDOS entry, with Casso's firmware, and
    //  recording started with a keyframe each frame. Each pass adds 1 to $06
    //  and writes a buffer whose first byte is $06, the byte at $07 and the
    //  key at $C000 exclusive-ORed, to one of eight blocks in turn.
    static void StartGuest (
        TestMachine        & machine,
        ReverseController  & controller,
        BlocksByPosition   & blocksAt,
        size_t               budgetBytes = kHistoryBudgetBytes)
    {
        static constexpr Byte  kLoop[] =
        {
            0xAD, 0x00, 0xC0,       // 0800  LDA $C000
            0x85, 0x08,             // 0803  STA $08
            0xE6, 0x06,             // 0805  INC $06
            0xA5, 0x06,             // 0807  LDA $06
            0x45, 0x07,             // 0809  EOR $07
            0x45, 0x08,             // 080B  EOR $08
            0x8D, 0x00, 0x10,       // 080D  STA $1000
            0xA5, 0x06,             // 0810  LDA $06
            0x29, 0x07,             // 0812  AND #$07
            0x09, 0x10,             // 0814  ORA #$10
            0x85, 0x46,             // 0816  STA $46      block, low byte
            0xA9, 0x00,             // 0818  LDA #$00
            0x85, 0x47,             // 081A  STA $47      block, high byte
            0x85, 0x44,             // 081C  STA $44      buffer, low byte
            0xA9, 0x10,             // 081E  LDA #$10
            0x85, 0x45,             // 0820  STA $45      buffer, high byte
            0xA9, 0x70,             // 0822  LDA #$70
            0x85, 0x43,             // 0824  STA $43      slot 7, drive 1
            0xA9, 0x02,             // 0826  LDA #$02
            0x85, 0x42,             // 0828  STA $42      write
            0x20, 0x00, 0xC7,       // 082A  JSR $C700    the entry, set below
            0x90, 0x02,             // 082D  BCC $0831
            0xE6, 0x09,             // 082F  INC $09
            0x4C, 0x00, 0x08,       // 0831  JMP $0800
        };
        constexpr Word    kEntryAt = 0x082B;
        constexpr Word    kLastRom = 0xC7FF;
        AppleScsiCard   & card     = *machine.GetRefs().scsiCards[0];
        ReverseSettings   settings;
        HRESULT           hr       = card.UseCassoFirmware();



        AssertSucceeded (hr, L"UseCassoFirmware");

        machine.PowerCycle();

        for (size_t i = 0; i < sizeof (kLoop); i++)
        {
            machine.GetMemoryBus().WriteByte ((Word) (kGuestTop + i), kLoop[i]);
        }

        machine.GetMemoryBus().WriteByte (kEntryAt,     card.OnSlotPageAccess (kLastRom, false, 0));
        machine.GetMemoryBus().WriteByte (kGuestPass,   0);
        machine.GetMemoryBus().WriteByte (kGuestMask,   kFirstMask);
        machine.GetMemoryBus().WriteByte (kGuestErrors, 0);
        machine.GetCpu()->SetPC (kGuestTop);

        controller.GetCapturer().SetKeyframeListener (&blocksAt, [&machine, &blocksAt] (uint64_t position)
        {
            blocksAt[position] = ReadGuestBlocks (machine);
        });

        settings.keyframes.budgetBytes    = budgetBytes;
        settings.keyframes.intervalCycles = KeyframeSettings::kFrameCycles;

        hr = controller.Start (settings);
        AssertSucceeded (hr, L"Start");
    }


    //  Recording started from saved history with StartGuest's settings. The
    //  blocks at each keyframe taken from then on are added to blocksAt.
    static void StartFromSavedGuest (
        TestMachine           & machine,
        ReverseController     & controller,
        const SavedKeyframes  & saved,
        BlocksByPosition      & blocksAt)
    {
        HRESULT          hr = S_OK;
        ReverseSettings  settings;



        settings.keyframes.budgetBytes    = kHistoryBudgetBytes;
        settings.keyframes.intervalCycles = KeyframeSettings::kFrameCycles;

        controller.GetCapturer().SetKeyframeListener (&blocksAt, [&machine, &blocksAt] (uint64_t position)
        {
            blocksAt[position] = ReadGuestBlocks (machine);
        });

        hr = controller.StartFromSaved (settings, saved);
        AssertSucceeded (hr, L"StartFromSaved");
    }


    //  A status call at the end of the guest's loop.
    static void AddStatusCall (TestMachine & machine)
    {
        constexpr Word  kLoopEnd   = 0x0831;
        constexpr Word  kEntryAt   = 0x082B;
        const Byte      kStatus[]  =
        {
            0xA9, 0x00,                                                 // 0831  LDA #$00
            0x85, 0x42,                                                 // 0833  STA $42      status
            0x20, machine.GetMemoryBus().ReadByte (kEntryAt), 0xC7,     // 0835  JSR the entry
            0x4C, 0x00, 0x08,                                           // 0838  JMP $0800
        };



        for (size_t i = 0; i < sizeof (kStatus); i++)
        {
            machine.GetMemoryBus().WriteByte ((Word) (kLoopEnd + i), kStatus[i]);
        }
    }


    //  Runs the guest, and then on to the top of its loop, where the blocks
    //  match its counter.
    static void RunGuest (TestMachine & machine, uint64_t cycles)
    {
        int  steps = 0;



        machine.GetRunner().RunCycles (cycles);

        while (machine.GetCpu()->GetPC() != kGuestTop)
        {
            Assert::IsTrue (steps++ < kGuestPassSteps, std::format (L"the guest is in its loop, not at {:04X}", machine.GetCpu()->GetPC()).c_str());
            machine.GetRunner().StepOne();
        }
    }


    static std::vector<Byte> ReadGuestBlocks (TestMachine & machine)
    {
        std::vector<Byte>  blocks (kGuestBlocks * 512, 0);
        HRESULT            hr = S_OK;



        for (uint32_t i = 0; i < kGuestBlocks; i++)
        {
            hr = Target (machine).GetMedia().ReadBlock (kGuestFirstBlock + i, std::span<Byte> (blocks.data() + (size_t) i * 512, 512));
            AssertSucceeded (hr, L"ReadBlock");
        }

        return blocks;
    }


    //  At the top of the loop: each block has the byte its last pass wrote.
    static void CheckGuestBlocks (TestMachine & machine)
    {
        std::vector<Byte>  blocks = ReadGuestBlocks (machine);
        Byte               pass   = machine.GetMemoryBus().ReadByte (kGuestPass);
        Byte               mask   = machine.GetMemoryBus().ReadByte (kGuestMask);
        Byte               key    = machine.GetMemoryBus().ReadByte (kGuestKeySeen);



        Assert::AreEqual ((Byte) 0, machine.GetMemoryBus().ReadByte (kGuestErrors), L"no write failed");

        for (uint32_t i = 0; i < kGuestBlocks; i++)
        {
            Assert::AreEqual ((Byte) (pass ^ mask ^ key), blocks[(size_t) (pass % kGuestBlocks) * 512]);
            pass--;
        }
    }


    static void CheckFileMatches (TestMachine & machine, FakeDiskFileIo & io, const char * path = kOldPath)
    {
        std::vector<Byte>  blocks = ReadGuestBlocks (machine);
        HRESULT            hr     = Target (machine).GetMedia().Flush();



        AssertSucceeded (hr, L"Flush");
        Assert::IsTrue (std::equal (blocks.begin(), blocks.end(), io.files[path].begin() + kGuestFirstBlock * 512), L"the file has the drive's blocks");
    }


    //  Each keyframe in history loads the blocks noted when it was taken, the
    //  newest first and then the oldest first. The seek from live stores the
    //  live end as a keyframe, so they are counted after it.
    static void CheckEachKeyframe (
        TestMachine             & machine,
        ReverseController       & controller,
        const BlocksByPosition  & blocksAt)
    {
        const KeyframeArena  & arena  = controller.GetKeyframes().GetArena();
        size_t                 cuts   = controller.GetSeeker().GetCutCount();
        size_t                 count  = 0;
        uint64_t               at     = 0;
        size_t                 index  = 0;
        HRESULT                hr     = S_OK;
        ReverseResult          result;



        //  Leaving live takes a keyframe, so the count is from after that.
        hr = controller.GetSeeker().LeaveLive();
        AssertSucceeded (hr, L"LeaveLive");

        count = arena.GetCount();
        Assert::IsTrue (count > kManyKeyframes);

        for (size_t i = 0; i < 2 * count; i++)
        {
            index = (i < count) ? count - 1 - i : i - count;
            at    = arena.GetInfo (index).position;

            hr = controller.GetSeeker().SeekToPosition (at, result);
            AssertSucceeded (hr, L"SeekToPosition to a keyframe");

            Assert::AreEqual (at, machine.GetRunner().GetPosition());
            Assert::IsTrue   (blocksAt.contains (at));
            Assert::IsTrue   (ReadGuestBlocks (machine) == blocksAt.at (at), L"the keyframe's blocks");
        }

        Assert::AreEqual (cuts, controller.GetSeeker().GetCutCount(), L"no replay diverged");
        Assert::AreEqual (count, arena.GetCount());
    }


    //  The one branch left behind is the active path after this.
    static void SwitchToOtherBranch (ReverseController & controller)
    {
        std::vector<KeyframeBranch>  branches;
        ReverseResult                result;
        HRESULT                      hr = S_OK;



        controller.GetKeyframes().GetArena().GetBranches (branches);
        Assert::AreEqual<size_t> (1, branches.size(), L"a branch left behind");

        hr = controller.GetSeeker().SwitchBranch (branches[0].id, result);
        AssertSucceeded (hr, L"SwitchBranch");
        Assert::IsTrue  (result.outcome == ReverseOutcome::Moved);
    }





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
