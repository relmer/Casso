#include "Pch.h"

#include "Devices/BlockDevice/AppleScsiCard.h"
#include "Devices/BlockDevice/BlockDeviceCatalog.h"
#include "Devices/BlockDevice/BlockWriteLog.h"
#include "Devices/BlockDevice/ProFileCard.h"
#include "Devices/BlockDevice/ScsiHardDisk.h"
#include "Debugger/Reverse/ReverseController.h"
#include "Devices/BlockDevice/SiderCard.h"
#include "Core/JsonParser.h"
#include "Core/JsonWriter.h"
#include "Core/StateReader.h"
#include "Core/StateWriter.h"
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


    //  GOING ON FROM BEFORE A CHANGE WRITES THE OLD IMAGE'S FILE: the history
    //  after the point is cut, so the old image's file is put back to its
    //  content at the point, and the guest's writes from there are written
    //  to it.
    TEST_METHOD (History_GoingOnFromBeforeAChangeWritesTheOldFile)
    {
        FakeDiskFileIo     io;
        std::wstring       error;
        ReverseSettings    settings;
        ReverseResult      result;
        HRESULT            hr       = S_OK;
        HRESULT            reported = E_PENDING;
        uint64_t           before   = 0;
        std::string        reportedPath;
        std::vector<Byte>  later    (512, kLaterMark);
        std::vector<Byte>  after    (512, kAfterMark);



        AddFile (io, kOldPath, kHardDiskBlocks);
        AddFile (io, kNewPath, kHardDiskBlocks);

        TestMachine        machine    ("Apple2eEnhanced", TestMachine::Slots::Empty, { ScsiCard (kOldPath) }, io);
        ReverseController  controller (machine);

        machine.GetStorage().SetHardDiskReturnListener ([&] (int, int, const std::string & path, HRESULT returned)
        {
            reportedPath = path;
            reported     = returned;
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

        AssertSucceeded (reported, L"the old image went back to its file");
        Assert::AreEqual (std::string (kOldPath), reportedPath);
        Assert::AreEqual<Byte> (0, io.files[kOldPath][kLaterBlock * 512], L"the file has its content at the point");

        AssertSucceeded (Target (machine).GetMedia().WriteBlock (kAfterBlock, after), L"WriteBlock after going on");
        AssertSucceeded (Target (machine).GetMedia().Flush(), L"Flush");

        Assert::AreEqual (kAfterMark, io.files[kOldPath][kAfterBlock * 512], L"a write after going on is in the old file");
        Assert::AreEqual (std::string (kOldPath), FindPort (machine, kScsiSlot, 0).image, L"and the configuration has the old image");
        Assert::AreEqual<size_t> (0, Target (machine).GetMedia().GetRetainedCount(), L"the new image, from the dropped history, is released");
        Assert::IsFalse (BlockDeviceMedia::IsPathAttached (io, kNewPath), L"with its file");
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

        hr = machine.GetStorage().SaveHardDiskAs (kScsiSlot, 0, kSavedPath, error);
        AssertSucceeded (hr, L"SaveHardDiskAs");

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


    //  AN IMAGE THAT LEFT THE DRIVE BEFORE THE OLDEST HISTORY IS RELEASED,
    //  with its file, as a floppy that left its drive then is.
    TEST_METHOD (History_AReplacedImageIsReleasedOnceHistoryIsPastIt)
    {
        FakeDiskFileIo     io;
        std::wstring       error;
        ReverseSettings    settings;
        HRESULT            hr     = S_OK;
        uint64_t           change = 0;



        AddFile (io, kOldPath, kHardDiskBlocks);
        AddFile (io, kNewPath, kHardDiskBlocks);

        TestMachine        machine    ("Apple2eEnhanced", TestMachine::Slots::Empty, { ScsiCard (kOldPath) }, io);
        ReverseController  controller (machine);

        settings.keyframes.budgetBytes = kHistoryBudgetBytes;

        hr = controller.Start (settings);
        AssertSucceeded (hr, L"Start");

        machine.GetRunner().RunCycles (kRunCycles);

        change = machine.GetRunner().GetPosition();

        hr = machine.GetStorage().AttachHardDisk (kScsiSlot, 0, kNewPath, error);
        AssertSucceeded (hr, L"AttachHardDisk");

        Assert::AreEqual<size_t> (1, Target (machine).GetMedia().GetRetainedCount(), L"the old image is retained");

        machine.GetStorage().PruneRetainedHardDisks (change, change + kRunCycles);

        Assert::AreEqual<size_t> (1, Target (machine).GetMedia().GetRetainedCount(), L"while history has the change");

        machine.GetStorage().PruneRetainedHardDisks (change + 1, change + kRunCycles);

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
        Assert::IsTrue   (machine.GetStorage().GetBlockMediaProblems()[0].find (L"Sider 10 MB") != std::wstring::npos, machine.GetStorage().GetBlockMediaProblems()[0].c_str());
    }


    //  ANY OTHER SIZE is declined, with both sizes in the reason.
    TEST_METHOD (Sider_OtherSize_IsDeclined)
    {
        FakeDiskFileIo  io;



        AddFile (io, kSiderPath, kHardDiskBlocks);

        TestMachine  machine ("Apple2eEnhanced", TestMachine::Slots::Empty, { SiderCardFor (kpszSider20Device, kSiderPath) }, io);

        Assert::IsFalse  (Sider (machine).GetDrive().GetMedia().IsAttached());
        Assert::AreEqual ((size_t) 1, machine.GetStorage().GetBlockMediaProblems().size());
        Assert::IsTrue   (machine.GetStorage().GetBlockMediaProblems()[0].find (L"10,027,008") != std::wstring::npos);
        Assert::IsTrue   (machine.GetStorage().GetBlockMediaProblems()[0].find (L"20,054,016") != std::wstring::npos);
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
        machine.GetRunner().RunCycles (kBootCycles);

        for (const BlockDeviceEvent & event : sink.events)
        {
            isRead |= event.op == BlockDeviceOp::Read && event.firstBlock == 0;
        }

        Assert::IsTrue (isRead, L"the boot code reads sector 0");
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
