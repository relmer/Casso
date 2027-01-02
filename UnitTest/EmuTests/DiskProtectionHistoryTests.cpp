#include "Pch.h"

#include "Config/UserConfigStore.h"
#include "Core/JsonValue.h"
#include "EmuTests/ReverseSessionRig.h"
#include "HResultAssert.h"
#include "Debugger/Reverse/InputJournal.h"
#include "Devices/Disk/IImageWatcher.h"
#include "Machines/Apple2/Common/Disk2AudioSource.h"
#include "Machines/Apple2/Common/NibbleImageCodec.h"
#include "Shell/CpuManager.h"
#include "Shell/DiskManager.h"
#include "Ui/Chrome/DriveWidget.h"
#include "Ui/DriveWidgetController.h"
#include "Ui/DriveWidgetState.h"
#include "UiTests/InMemoryFileSystem.h"
#include "WasapiAudio.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





////////////////////////////////////////////////////////////////////////////////
//
//  DiskProtectionHistoryTests
//
//  A disk whose host file is read-only, under reverse execution. The rig's
//  guest writes to the disk every sixteenth pass, and the file's attribute is
//  cleared partway, as the Disk menu does it. A rewind to before the change
//  has the disk protected again, and a replay across it ends with the live
//  run's machine.
//
////////////////////////////////////////////////////////////////////////////////

namespace DiskProtectionHistoryTests
{
    static constexpr int              kSlot       = 6;
    static constexpr int              kDrive      = 0;
    static constexpr size_t           kNibPattern = 37;
    static constexpr Byte             kHighBit    = 0x80;
    static constexpr uint64_t         kRunCycles  = 120000;
    static constexpr const char     * kpszImage   = "C:\\Disks\\locked.nib";
    static constexpr const wchar_t  * kpszWide    = L"C:\\Disks\\locked.nib";





    ////////////////////////////////////////////////////////////////////////////////
    //
    //  Session
    //
    //  The rig's loop on a //e, recording, with the shell's disk manager over
    //  an in-memory file system and a read-only disk in slot 6, drive 1.
    //
    ////////////////////////////////////////////////////////////////////////////////

    struct Session
    {
        TestMachine                                              machine { "Apple2e" };
        std::vector<std::unique_ptr<Disk2AudioSource>>           audioSources;
        WasapiAudio                                              audio;
        DriveWidgetController                                    widgets;
        std::array<DriveWidgetState, DiskBayTable::kDriveCount>  widgetState;
        std::array<DriveWidget, DiskBayTable::kDriveCount>       chrome;
        CpuManager                                               cpuManager;
        std::wstring                                             machineName;
        UserConfigStore                                          config { L"C:\\Casso\\User" };
        InMemoryFileSystem                                       files;
        std::array<bool, DiskBayTable::kDriveCount>              writeProtect {};
        std::string                                              workingDirectory;
        DiskManager                                              manager { machine, machine.GetDiskStore(), audioSources, audio, widgets, widgetState,
                                                                           chrome, cpuManager, machineName, config, files, writeProtect, workingDirectory };
        ReverseController                                        controller { machine };

        Session()
        {
            DiskImageStore  & store = machine.GetDiskStore();
            HRESULT           hr    = S_OK;



            ReverseSessionRig::Prepare (machine);

            hr = files.WriteAllText (kpszWide, "a disk's bytes");
            AssertSucceeded (hr, L"WriteAllText");
            AssertSucceeded (files.SetReadOnlyAttribute (kpszWide, true), L"SetReadOnlyAttribute");

            store.SetImageReader    ([] (const std::string &, std::vector<Byte> & bytes) { bytes = MakeImage(); return S_OK; });
            store.SetIdentityReader ([] (const std::string &) { return ImageIdentity(); });

            //  The manager's reaction to a mount, over the readers above.
            manager.InstallSharedImageSupport (true);
            store.SetFileIo  (nullptr);
            store.SetIoQueue (nullptr);

            hr = store.Mount (kSlot, kDrive, kpszImage);
            AssertSucceeded (hr, L"Mount");

            //  The mount reads the attribute of the file on the host, which
            //  has no such file.
            store.SetFileWriteProtect (kSlot, kDrive, true, false);

            hr = controller.Start (ReverseSessionRig::MakeSettings (KeyframeSettings::kDefaultFrames));
            AssertSucceeded (hr, L"Start");
        }

        static std::vector<Byte>  MakeImage()
        {
            std::vector<Byte>  bytes (NibbleImageCodec::kNibImageSize, 0);
            size_t             i     = 0;



            for (i = 0; i < bytes.size(); i++)
            {
                bytes[i] = static_cast<Byte> ((i * kNibPattern) | kHighBit);
            }

            return bytes;
        }

        const DiskImage &  GetImage()
        {
            return *machine.GetDiskStore().GetImage (kSlot, kDrive);
        }

        uint64_t  GetMediaSum()
        {
            uint64_t  sum = 0;



            for (int track = 0; track < GetImage().GetTrackCount(); track++)
            {
                sum = sum * kNibPattern + KeyframeCodec::ComputeChecksum (GetImage().GetTrackBits (track).data(), GetImage().GetTrackBits (track).size());
            }

            return sum;
        }
    };





    TEST_CLASS (DiskProtectionHistoryTests)
    {
    public:

        TEST_METHOD (AReplayAcrossAnAttributeChangeGivesTheLiveMachine)
        {
            std::unique_ptr<Session>   session   = std::make_unique<Session>();
            uint64_t                   start     = session->machine.GetRunner().GetPosition();
            uint64_t                   blank     = session->GetMediaSum();
            uint64_t                   middle    = 0;
            uint64_t                   middleSum = 0;
            uint64_t                   end       = 0;
            uint64_t                   endSum    = 0;
            HRESULT                    hr        = S_OK;
            ReverseResult              result;



            Assert::IsTrue (session->GetImage().GetWriteProtectInfo().readOnlyFile, L"the file is read-only at the mount");

            session->machine.GetRunner().RunCycles (kRunCycles);
            middle    = session->machine.GetRunner().GetPosition();
            middleSum = ReverseSessionRig::Checksum (session->machine);
            Assert::AreEqual (blank, session->GetMediaSum(), L"the guest's writes left the protected disk alone");

            session->machine.GetRunner().StepOne();
            session->machine.GetHostInput().Record (InputKind::ImageWriteProtect, kDrive, 0, "");
            hr = session->manager.ToggleImageWriteProtect (kSlot, kDrive);
            AssertSucceeded (hr, L"ToggleImageWriteProtect");
            Assert::IsFalse (session->GetImage().IsWriteProtected(), L"the attribute is off");

            session->machine.GetRunner().RunCycles (kRunCycles);
            end    = session->machine.GetRunner().GetPosition();
            endSum = ReverseSessionRig::Checksum (session->machine);
            Assert::AreNotEqual (blank, session->GetMediaSum(), L"and the guest's writes are on the disk");

            hr = session->controller.GetSeeker().SeekToPosition (start, result);
            AssertSucceeded (hr, L"SeekToPosition the start");
            Assert::IsTrue (session->GetImage().GetWriteProtectInfo().readOnlyFile, L"protected at the start of history");

            hr = session->controller.GetSeeker().SeekToPosition (middle, result);
            AssertSucceeded (hr, L"SeekToPosition before the change");
            Assert::AreEqual (middleSum, ReverseSessionRig::Checksum (session->machine), L"the machine before the change");
            Assert::AreEqual (blank, session->GetMediaSum(), L"the replay's writes left the disk alone too");

            hr = session->controller.GetSeeker().SeekToPosition (end, result);
            AssertSucceeded (hr, L"SeekToPosition past the change");
            Assert::IsTrue   (result.outcome == ReverseOutcome::Moved, L"the replay matched every keyframe");
            Assert::AreEqual (endSum, ReverseSessionRig::Checksum (session->machine), L"the machine at the end");
            Assert::IsFalse  (session->GetImage().IsWriteProtected());
        }
    };
}
