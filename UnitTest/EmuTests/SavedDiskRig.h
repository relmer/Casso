#pragma once

#include "Pch.h"

#include "Config/UserConfigStore.h"
#include "Core/JsonParser.h"
#include "Debugger/Reverse/KeyframeCodec.h"
#include "Debugger/Reverse/ReverseHost.h"
#include "Devices/BlockDevice/AppleScsiCard.h"
#include "Devices/BlockDevice/BlockDeviceCatalog.h"
#include "Devices/BlockDevice/BlockDeviceMedia.h"
#include "Devices/BlockDevice/ScsiHardDisk.h"
#include "Devices/Disk/DiskImage.h"
#include "Devices/Disk/DiskImageStore.h"
#include "Devices/Disk/ISavedImageDrive.h"
#include "Devices/Floppy35/Sony35Drive.h"
#include "EmuTests/FakeDiskFileIo.h"
#include "EmuTests/ShellHistoryRig.h"
#include "EmuTests/Woz35Builder.h"
#include "Floppy35Tests/Sony35TestDrive.h"
#include "Machines/Apple2/Common/NibbleFormat.h"
#include "Machines/Apple2/Common/Nibblizer.h"
#include "Shell/Components/ShellDisks.h"
#include "Shell/MachineStateFile.h"
#include "Shell/MachineStorage.h"
#include "Shell/SavedHistory.h"
#include "Ui/Settings/SettingsPanelState.h"
#include "Ui/Settings/SlotCards.h"
#include "UiTests/InMemoryFileSystem.h"





namespace SavedDiskRig
{
    using namespace Sony35TestDrive;

    using Microsoft::VisualStudio::CppUnitTestFramework::Assert;
    using ShellHistoryTests::kFrameCycles;
    using ShellHistoryTests::kStart;


    constexpr int           kDiskSlot     = 5;
    constexpr int           kDisk2Slot    = 6;
    constexpr int           kHardDiskSlot = 7;
    constexpr size_t        kHardDisk     = 4096 * BlockDeviceMedia::kBlockBytes;
    constexpr uint32_t      kBlock        = 5;
    constexpr int           kBudgetMb     = 16;
    constexpr const char  * kHardDiskPath = "C:\\Disks\\Hard Disk.hdv";
    constexpr const char  * kFloppyPath   = "C:\\Disks\\Floppy.po";
    constexpr const char  * kWozDiskPath  = "C:\\Disks\\Floppy.woz";
    constexpr const char  * kDisk2Path    = "C:\\Disks\\Floppy.dsk";
    constexpr Byte          kFirstWrite   = 0x51;
    constexpr Byte          kSecondWrite  = 0x52;
    constexpr Byte          kLaterWrite   = 0x53;
    constexpr Byte          kOtherMark    = 0x77;



    //  Which drive's file another program changed.
    enum class Drive
    {
        HardDisk,
        Floppy35,
        Woz35,
        Floppy525,
    };





    //  Each write changes the file's time, as on a real drive.
    struct TimedDiskFileIo : public FakeDiskFileIo
    {
        int64_t  now = 1000;



        void Touch (const std::string & path, HRESULT hr)
        {
            if (SUCCEEDED (hr))
            {
                stamps[path].modifiedUnix = ++now;
            }
        }


        HRESULT WriteAllBytes (const std::string & path, const std::vector<Byte> & bytes) override
        {
            HRESULT  hr = FakeDiskFileIo::WriteAllBytes (path, bytes);



            Touch (path, hr);
            return hr;
        }


        HRESULT WriteAt (const std::string & path, uint64_t offset, std::span<const Byte> bytes) override
        {
            HRESULT  hr = FakeDiskFileIo::WriteAt (path, offset, bytes);



            Touch (path, hr);
            return hr;
        }


        HRESULT ReplaceAtomically (const std::string & tempPath, const std::string & targetPath) override
        {
            HRESULT  hr = FakeDiskFileIo::ReplaceAtomically (tempPath, targetPath);



            Touch (targetPath, hr);
            return hr;
        }
    };




    //  The machine's saved settings are in memory.
    struct ClientShell : public EmulatorShell
    {
        using EmulatorShell::RequestExitForTest;

        SettingsPanelState  settings;



        HRESULT EditSavedMachine (const std::function<HRESULT (SettingsPanelState & state)> & edit) override
        {
            return edit (settings);
        }



        void LoadSettings (const std::string & hardDisk, const std::string & floppy)
        {
            JsonValue       machine;
            JsonParseError  parseError;
            std::string     text       = std::format (R"JSON({{
                "$cassoMachineVersion": 1,
                "name": "TestMachine",
                "internalDevices": [ {{ "type": "keyboard" }} ],
                "slots": [ {{ "slot": {}, "device": "{}", "ports": [ {{ "device": "{}", "image": "{}" }} ] }},
                           {{ "slot": {}, "device": "{}", "ports": [ {{ "device": "{}", "image": "{}" }} ] }} ]
            }})JSON", kHardDiskSlot, kpszAppleScsiCardDevice, kpszHd20scDevice,    Escape (hardDisk),
                      kDiskSlot,     kpszLironCardDevice,     kpszUniDisk35Device, Escape (floppy));



            AssertSucceeded (JsonParser::Parse (text, machine, parseError), L"Parse");
            AssertSucceeded (settings.LoadFromMachine ("TestMachine", machine, machine), L"LoadFromMachine");
        }



        std::string GetSavedImage (int slot) const
        {
            return settings.GetHardware()[(size_t) SlotCards::FindSlot (settings.GetHardware(), slot)].portImages[0];
        }

    private:

        static std::string Escape (const std::string & path)
        {
            std::string  escaped;



            for (char ch : path)
            {
                escaped.append ((ch == '\\') ? 2 : 1, ch);
            }

            return escaped;
        }
    };





    ////////////////////////////////////////////////////////////////////////////////
    //
    //  Rig
    //
    //  A shell over an enhanced //e running a loop with history on. It has a
    //  hard disk in slot 7 and a 3.5-inch disk in slot 5, or a 5.25-inch disk
    //  in slot 6, on files in memory.
    //  Every block of the file has one byte value, which is also the file's
    //  modification time.
    //
    ////////////////////////////////////////////////////////////////////////////////

    class Rig
    {
    public:
        TimedDiskFileIo                 io;
        MachineBuildServices            services;
        std::unique_ptr<ClientShell>    shell    = std::make_unique<ClientShell>();
        MachineBuilder                  builder  { shell->GetMachine(), services };
        Drive                           kind     = Drive::HardDisk;



        //  With a configured image, `files` has the files in the folder.
        Rig (Drive drive, Byte mark, const std::string & configured = std::string(), const FakeDiskFileIo * files = nullptr) : kind (drive)
        {
            static constexpr Byte  kLoop[] = { 0xE8, 0x4C, 0x00, 0x08 };   // INX; JMP $0800
            MachineHost          & machine = shell->GetMachine();
            MachineConfig          config;
            std::string            image   = configured.empty() ? GetPath() : configured;
            HRESULT                hr      = S_OK;



            SetFile (mark);

            if (files != nullptr)
            {
                io.files  = files->files;
                io.stamps = files->stamps;
            }

            shell->LoadSettings (kind == Drive::HardDisk ? image : std::string(), Is35() ? image : std::string());

            TestMachine::LoadConfig ("Apple2eEnhanced", config);

            if (kind == Drive::Floppy525)
            {
                std::erase_if (config.slots, [] (const SlotConfig & entry) { return entry.slot != kDisk2Slot; });
            }
            else
            {
                config.slots.clear();
            }

            config.slots.insert (config.slots.end(),
            {
                MakeCard (kHardDiskSlot, kpszAppleScsiCardDevice, kpszHd20scDevice,    kind == Drive::HardDisk ? image : std::string()),
                MakeCard (kDiskSlot,     kpszLironCardDevice,     kpszUniDisk35Device, Is35() ? image : std::string()),
            });

            machine.GetStorage().SetBlockMediaFileIo (&io);
            machine.GetStorage().SetStockImageFolder ("C:\\Casso\\Disks");
            machine.SetPrng               (std::make_unique<Prng> (TestMachine::kSeed));
            machine.SetVideoTiming        (std::make_unique<VideoTiming>());
            machine.SetCurrentMachineName (L"Apple2eEnhanced");
            machine.GetConfig() = config;

            hr = builder.Build (config);
            AssertSucceeded (hr, L"the shell's machine builds");

            machine.PowerCycle();

            for (size_t i = 0; i < sizeof (kLoop); i++)
            {
                machine.GetMemoryBus().WriteByte (static_cast<Word> (kStart + i), kLoop[i]);
            }

            machine.GetCpu()->SetPC (kStart);

            shell->GetDebugger().PrepareFramebuffers();
            shell->GetDisks().Initialize (s_config, s_fileSystem, true);

            //  An insert and an eject finish before the command returns.
            GetStore().SetIoQueue (nullptr);

            if (kind == Drive::Floppy525)
            {
                MountDisk2 (image);
            }

            Dispatch (IDM_DEBUG_REVERSE_OPTIONS, std::string(), [] (IDebugCommandTarget & target) { target.ApplyReverseOptions (true, kBudgetMb); });
        }



        std::string GetPath() const
        {
            switch (kind)
            {
                case Drive::HardDisk:   return kHardDiskPath;
                case Drive::Woz35:      return kWozDiskPath;
                case Drive::Floppy525:  return kDisk2Path;
                default:                return kFloppyPath;
            }
        }



        bool Is35() const
        {
            return kind == Drive::Floppy35 || kind == Drive::Woz35;
        }



        DiskImageStore & GetStore()
        {
            return shell->GetMachine().GetDiskStore();
        }



        //  The 5.25-inch disks' files are in `io` too.
        void MountDisk2 (const std::string & path)
        {
            GetStore().SetFileIo      (&io);
            GetStore().SetImageReader ([this] (const std::string & file, std::vector<Byte> & bytes) { return io.ReadAllBytes (file, bytes); });
            GetStore().SetFlushSink   ([this] (const std::string & file, const std::vector<Byte> & bytes) { return io.WriteAllBytes (file, bytes); });

            GetStore().SetIdentityReader ([this] (const std::string & file)
            {
                ImageIdentity  identity;



                identity.recorded = io.files.contains (file);
                identity.stamp    = io.stamps[file];

                return identity;
            });

            AssertSucceeded (GetStore().Mount (kDisk2Slot, 0, path), L"Mount");
        }



        //  The first track of a 5.25-inch disk, with one byte value in it.
        void WriteDisk2 (Byte mark, bool isFlushed)
        {
            DiskImage    source;
            DiskImage  * image  = GetStore().GetImage (kDisk2Slot, 0);



            AssertSucceeded  (Nibblizer::NibblizeDsk (std::vector<Byte> (NibbleFormat::kImageByteSize, mark), source), L"NibblizeDsk");
            Assert::AreEqual (source.GetTrackBitCount (0), image->GetTrackBitCount (0));

            for (size_t i = 0; i < source.GetTrackBitCount (0); i++)
            {
                image->WriteBit (0, i, source.ReadBit (0, i));
            }

            if (isFlushed)
            {
                AssertSucceeded (GetStore().GetFlusher().Flush (kDisk2Slot, 0), L"Flush");
            }

            GetStore().NotifyMediaChanged();
        }



        void SetFile (Byte mark)
        {
            SetFile (GetPath(), mark);
        }



        void SetFile (const std::string & path, Byte mark)
        {
            size_t             size  = (kind == Drive::HardDisk) ? kHardDisk : Is35() ? kDiskBytes : NibbleFormat::kImageByteSize;
            std::vector<Byte>  bytes (size, mark);



            if (kind == Drive::Woz35)
            {
                bytes = Woz35Builder::Build (bytes);
            }

            io.stamps[path] = FileStamp { bytes.size(), mark };
            io.files[path]  = std::move (bytes);
        }



        ISavedImageDrive & GetDrive()
        {
            ISavedImageDrive  * drive = shell->GetMachine().GetStorage().FindImageDrive (kind == Drive::HardDisk, GetSlot(), 0);



            Assert::IsNotNull (drive);
            return *drive;
        }



        Sony35Drive & GetSony()
        {
            return *shell->GetMachine().GetStorage().FindFloppy35 (kDiskSlot, 0);
        }



        BlockDeviceMedia & GetMedia()
        {
            return shell->GetMachine().GetRefs().scsiCards[0]->GetTarget (0).GetMedia();
        }



        //  A byte of the disk in the drive: of kBlock of a hard disk, and of
        //  the start of a floppy disk.
        Byte ReadDisk()
        {
            std::vector<Byte>  block (BlockDeviceMedia::kBlockBytes, 0);



            if (kind == Drive::Floppy525)
            {
                AssertSucceeded (GetStore().GetImage (kDisk2Slot, 0)->Serialize (block), L"Serialize");
                return block.at (0);
            }

            if (Is35())
            {
                return ReadMark (GetSony());
            }

            AssertSucceeded (GetMedia().ReadBlock (kBlock, block), L"ReadBlock");
            return block[0];
        }



        //  A write to the hard disk between two instructions, which history
        //  has in a boundary keyframe.
        void WriteHardDisk (Byte mark, bool isFlushed)
        {
            std::vector<Byte>  block (BlockDeviceMedia::kBlockBytes, mark);



            AssertSucceeded (GetMedia().WriteBlock (kBlock, block), L"WriteBlock");

            if (isFlushed)
            {
                AssertSucceeded (GetMedia().Flush(), L"Flush");
            }

            shell->GetMachine().GetDiskStore().NotifyMediaChanged();
        }



        //  A write to the disk in the drive between two instructions. A write
        //  to a 3.5-inch disk that isn't flushed is a track in the drive, with
        //  the motor on.
        void Write (Byte mark, bool isFlushed)
        {
            if (kind == Drive::HardDisk)
            {
                WriteHardDisk (mark, isFlushed);
                return;
            }

            if (kind == Drive::Floppy525)
            {
                WriteDisk2 (mark, isFlushed);
                return;
            }

            WriteTrack (GetSony(), mark, isFlushed);
            shell->GetMachine().GetDiskStore().NotifyMediaChanged();
        }



        //  The byte ReadDisk returns, of the disk in a file.
        Byte ReadFile (const std::string & path)
        {
            Sony35Drive     drive (0);
            Byte            mark  = 0;
            FakeDiskFileIo  copy;
            std::wstring    error;



            if (kind == Drive::HardDisk)
            {
                return io.files.at (path).at (kBlock * BlockDeviceMedia::kBlockBytes);
            }

            if (kind == Drive::Floppy525)
            {
                return io.files.at (path).at (0);
            }

            copy.files[path]  = io.files.at (path);
            copy.stamps[path] = io.stamps.at (path);

            AssertSucceeded (drive.Insert (copy, path, {}, error), L"Insert");
            mark = ReadMark (drive);
            AssertSucceeded (drive.Eject(), L"Eject");

            return mark;
        }


        void Dispatch (WORD id, const std::string & payload, DebugCall call = nullptr)
        {
            EmulatorCommand  command;



            command.id      = id;
            command.payload = payload;
            command.call    = std::move (call);

            shell->DispatchCpuCommand (command);
        }



        //  Another file put in the drive from the menu.
        void Insert (const std::string & path)
        {
            if (kind == Drive::Floppy525)
            {
                Dispatch (IDM_DISK_INSERT1, path);
                Assert::AreEqual (path, GetStore().GetSourcePath (kDisk2Slot, 0));
                return;
            }

            Dispatch (kind == Drive::HardDisk ? IDM_HARDDISK_ATTACH : IDM_FLOPPY35_INSERT, std::format ("{} 0 {}", GetSlot(), path));
            Assert::AreEqual (path, GetDrive().GetImagePath());
        }



        //  The floppy disk ejected from the menu.
        void Eject()
        {
            if (kind == Drive::Floppy525)
            {
                Dispatch (IDM_DISK_EJECT1, std::string());
                Assert::IsFalse (GetStore().IsMounted (kDisk2Slot, 0));
                return;
            }

            Dispatch (IDM_FLOPPY35_EJECT, std::format ("{} 0", kDiskSlot));
            Assert::IsFalse (GetDrive().HasImage());
        }



        //  The machine goes on from a point behind live, and the disk is
        //  written after it.
        void GoOnFrom (uint64_t position)
        {
            Seek (position);
            AssertSucceeded (GetController().GetSeeker().OnMachineChanged(), L"OnMachineChanged");
            shell->GetMachine().GetRunner().StepOne();
            Write (kLaterWrite, true);
        }


        uint64_t GetImageId()
        {
            return shell->GetMachine().GetStorage().GetImageId (kind == Drive::HardDisk, GetSlot(), 0);
        }



        //  The user's answer to the prompt about the changed file.
        void Answer (ChangeAction action)
        {
            Dispatch (IDM_DISK_RESOLVE_SAVED, std::format ("{} {} 0 {} {} {}", kind == Drive::HardDisk ? 1 : 0, GetSlot(), (int) action, GetImageId(), GetPath()));
        }



        //  The file the user picked for a 3.5-inch disk.
        void SaveAs (const std::string & path)
        {
            Dispatch (IDM_HARDDISK_SAVE_AS, std::format ("0 {} 0 {} {}", GetSlot(), GetImageId(), path));
        }



        void Run (int frames)
        {
            for (int i = 0; i < frames; i++)
            {
                shell->GetHistory().RecordFrame();
                shell->GetMachine().GetRunner().RunCycles (kFrameCycles);
            }
        }



        void Reverse (ReverseCommand command, uint64_t argument = 0)
        {
            Dispatch (IDM_DEBUG_REVERSE, std::string(), [command, argument] (IDebugCommandTarget & target) { target.RunReverseCommand (command, argument); });
        }



        void Seek (uint64_t position)
        {
            Reverse (ReverseCommand::Seek, position);
            Assert::AreEqual (position, GetPosition(), L"the seek went there");
        }



        ReverseController & GetController()
        {
            return shell->GetHistory().GetReverseHost()->GetController();
        }



        const KeyframeArena  & GetArena    ()       { return GetController().GetKeyframes().GetArena(); }
        uint64_t               GetPosition ()       { return shell->GetMachine().GetRunner().GetPosition(); }
        uint64_t               GetOldest   ()       { return GetController().GetSeeker().GetOldestPosition(); }
        size_t                 GetCutCount ()       { return GetController().GetSeeker().GetCutCount(); }
        int                    GetSlot     () const { return (kind == Drive::HardDisk) ? kHardDiskSlot : kDiskSlot; }



        //  Of the machine's state in a keyframe, which has no file's identity.
        uint64_t GetChecksum()
        {
            StateWriter  writer;
            HRESULT      hr = S_OK;



            writer.SetKeyframe (true);

            hr = shell->GetMachine().GetStateStream().SaveState (writer);
            AssertSucceeded (hr, L"SaveState");

            return KeyframeCodec::ComputeChecksum (writer.GetBytes().data(), writer.GetBytes().size());
        }



        //  The machine as a state file, with its history. With
        //  isEarlierVersion, the history has the version before this one.
        std::vector<Byte> Save (bool isEarlierVersion = false)
        {
            constexpr size_t   kVersionAt = 4;
            std::vector<Byte>  history;
            std::vector<Byte>  bytes;
            uint64_t           resumeAt   = 0;
            MachineStateError  error;



            AssertSucceeded (shell->GetHistory().BuildSavedHistory (history, resumeAt), L"BuildSavedHistory");
            Assert::IsFalse (history.empty(), L"the state has history");

            if (isEarlierVersion)
            {
                history[kVersionAt] = SavedHistory::kVersion - 1;
            }

            AssertSucceeded (MachineStateFile::Build (shell->GetMachine(), std::vector<Byte>(), history, bytes, error), L"Build");

            return bytes;
        }



        void Load (const std::vector<Byte> & bytes)
        {
            MachineStateError     error;
            MachineStateContents  contents;



            AssertSucceeded (MachineStateFile::Parse (bytes, contents, error), L"Parse");
            AssertSucceeded (shell->ApplyMachineState (contents, error), L"ApplyMachineState");
        }



        //  Runs forward from the past to the live end, where every keyframe on
        //  the way is checked against the machine.
        void ReplayToLive()
        {
            uint64_t  live = GetController().GetSeeker().GetLiveEndPosition();
            size_t    cuts = GetCutCount();



            while (shell->GetHistory().IsBehindLive() && GetPosition() < live)
            {
                shell->GetMachine().GetRunner().StepOne();
            }

            Assert::AreEqual (cuts, GetCutCount(),  L"each keyframe matched");
            Assert::AreEqual (live, GetPosition(), L"at the live end");
            Assert::IsFalse  (shell->GetHistory().IsBehindLive());
        }

    private:

        static inline UserConfigStore     s_config { L"C:\\Casso\\User" };
        static inline InMemoryFileSystem  s_fileSystem;



        static SlotConfig MakeCard (int slot, const char * device, const char * drive, const std::string & image)
        {
            const BlockCardSpec  * spec = BlockDeviceCatalog::FindCard (device);
            SlotConfig             card;
            PortConfig             port;



            Assert::IsNotNull (spec);

            port.device   = drive;
            port.image    = image;
            card.slot     = slot;
            card.device   = device;
            card.ports    = { port };
            card.firmware = spec->defaultFirmware;

            TestMachine::ResolveCard ("Apple2eEnhanced", card);

            return card;
        }
    };





    //  A second disk of the same kind.
    inline std::string GetOtherPath (Drive kind)
    {
        switch (kind)
        {
            case Drive::HardDisk:   return "C:\\Disks\\Other.hdv";
            case Drive::Woz35:      return "C:\\Disks\\Other.woz";
            case Drive::Floppy525:  return "C:\\Disks\\Other.dsk";
            default:                return "C:\\Disks\\Other.po";
        }
    }





    //  A command that isn't a write, and a bus reset, each flush a hard
    //  disk. Stopping the motor flushes a 3.5-inch disk.
    inline void FlushAsTheGuest (Rig & rig)
    {
        static constexpr Byte  kTestUnitReady[] = { 0, 0, 0, 0, 0, 0 };
        ScsiCommandResult      result;



        if (rig.kind == Drive::HardDisk)
        {
            rig.shell->GetMachine().GetRefs().scsiCards[0]->GetTarget (0).BeginCommand (kTestUnitReady, 0, result);
            rig.shell->GetMachine().GetRefs().scsiCards[0]->GetTarget (0).ResetTarget();
            return;
        }

        rig.GetSony().SetEnabled (true);
        Command (rig.GetSony(), kCmdMotorOn);
        Command (rig.GetSony(), kCmdMotorOff);
    }
}
