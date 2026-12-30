#include "Pch.h"

#include "Debugger/DeviceValueText.h"
#include "Debugger/DiagnosticsSnapshot.h"
#include "Debugger/IDiagnosticsProvider.h"
#include "Devices/BlockDevice/ScsiHardDisk.h"
#include "Devices/BlockDevice/XebecS1410.h"
#include "Devices/Disk/DiskImage.h"
#include "Devices/Printer/PrinterByteRing.h"
#include "Core/MachineConfig.h"
#include "Core/TextEncoding.h"
#include "EmuTests/FakeDiskFileIo.h"
#include "EmuTests/TestMachine.h"
#include "Machines/Apple2/Common/AppleSpeaker.h"
#include "Machines/Apple2/Common/PrinterCard.h"
#include "Machines/Apple2/Common/SuperSerialCard.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





////////////////////////////////////////////////////////////////////////////////
//
//  DevicePanelRowsTests
//
//  The rows that put a device's state in words: a tone's note, a key, the
//  memory on the screen, the disk in each drive, and who requests an interrupt.
//
////////////////////////////////////////////////////////////////////////////////

namespace DebuggerTests
{
    TEST_CLASS (DevicePanelRowsTests)
    {
    public:

        static std::string GetValue (const IDiagnosticsProvider & provider, const std::string & label)
        {
            DiagnosticsSnapshot  snapshot;



            provider.GetDiagnostics (snapshot);

            for (const DiagnosticsGroup & group : snapshot.groups)
            {
                for (const DiagnosticsRow & row : group.rows)
                {
                    if (row.label == label)
                    {
                        return row.value;
                    }
                }
            }

            Assert::Fail ((L"no row " + TextEncoding::NarrowToWide (label)).c_str());
            return {};
        }


        TEST_METHOD (ATonesTextHasItsRateAndNote)
        {
            Assert::AreEqual (std::string ("440 Hz (A4)"),     DeviceValueText::FormatTone (440.0));
            Assert::AreEqual (std::string ("55.0 Hz (A1)"),    DeviceValueText::FormatTone (55.0));
            Assert::AreEqual (std::string ("262 Hz (C4)"),     DeviceValueText::FormatTone (261.63));
            Assert::AreEqual (std::string ("20000 Hz"),        DeviceValueText::FormatTone (20000.0), L"past the last note");
            Assert::AreEqual (std::string ("none"),            DeviceValueText::FormatTone (0.0));
        }


        TEST_METHOD (AKeysTextIsItsCharacterOrName)
        {
            Assert::AreEqual (std::string ("'A'"),    DeviceValueText::FormatKey (0xC1));
            Assert::AreEqual (std::string ("Return"), DeviceValueText::FormatKey (0x8D));
            Assert::AreEqual (std::string ("Ctrl+C"), DeviceValueText::FormatKey (0x03));
        }


        TEST_METHOD (ElapsedTimeIsHoursMinutesAndSeconds)
        {
            Assert::AreEqual (std::string ("0:00:00.0"), DeviceValueText::FormatElapsed (0, 1000.0));
            Assert::AreEqual (std::string ("1:02:05.3"), DeviceValueText::FormatElapsed (3725300, 1000.0));
        }


        TEST_METHOD (AVolumeIsReadFromBlockTwo)
        {
            std::vector<Byte>  proDos (512, 0);
            std::vector<Byte>  hfs    (512, 0);
            std::string        name   = "Untitled";



            proDos[4] = 0xF4;
            proDos[5] = 'S';
            proDos[6] = 'C';
            proDos[7] = 'S';
            proDos[8] = 'I';

            hfs[0]  = 'B';
            hfs[1]  = 'D';
            hfs[36] = (Byte) name.size();
            std::copy (name.begin(), name.end(), hfs.begin() + 37);

            Assert::AreEqual (std::string ("/SCSI"), DeviceValueText::GetVolumeName (proDos));
            Assert::AreEqual (name,                  DeviceValueText::GetVolumeName (hfs));
            Assert::AreEqual (std::string(),         DeviceValueText::GetVolumeName (std::vector<Byte> (512, 0)));
        }


        TEST_METHOD (TheSpeakersToneIsTheLastFramesToggles)
        {
            constexpr uint64_t  kHalfCycle = 1024;
            constexpr int       kToggles   = 17;
            AppleSpeaker        speaker;
            uint64_t            cycle      = 0;



            speaker.SetCycleCounter (&cycle);
            speaker.BeginFrame();

            for (int i = 0; i < kToggles; i++)
            {
                cycle += kHalfCycle;
                (void) speaker.Read (0xC030);
            }

            speaker.ClearTimestamps();
            Assert::AreEqual (DeviceValueText::FormatTone (kAppleCpuClock / 2048.0), GetValue (speaker, "Tone"));

            speaker.BeginFrame();
            speaker.ClearTimestamps();
            Assert::AreEqual (std::string ("none"), GetValue (speaker, "Tone"), L"a frame with no toggles is silent");
        }


        TEST_METHOD (TheVideoPanelHasTheMemoryOnTheScreen)
        {
            TestMachine            machine ("Apple2e", TestMachine::Slots::Empty);
            AppleSoftSwitchBank  & video = *machine.GetRefs().softSwitches;



            machine.GetMemoryBus().WriteByte (0xC051, 0);   // TEXT
            Assert::AreEqual (std::string ("$0400-$07FF, main"), GetValue (video, "On screen"));

            machine.GetMemoryBus().WriteByte (0xC050, 0);   // graphics
            machine.GetMemoryBus().WriteByte (0xC057, 0);   // hi-res
            machine.GetMemoryBus().WriteByte (0xC053, 0);   // mixed
            machine.GetMemoryBus().WriteByte (0xC055, 0);   // page 2
            Assert::AreEqual (std::string ("$4000-$5FFF, main; text $0800-$0BFF, main"), GetValue (video, "On screen"));

            machine.GetMemoryBus().WriteByte (0xC001, 0);   // 80STORE
            machine.GetMemoryBus().WriteByte (0xC00D, 0);   // 80COL
            Assert::AreEqual (std::string ("$2000-$3FFF, main; text $0400-$07FF, main and aux"), GetValue (video, "On screen"));

            machine.GetMemoryBus().WriteByte (0xC05E, 0);   // DHIRES
            machine.GetMemoryBus().WriteByte (0xC052, 0);   // full screen
            Assert::AreEqual (std::string ("$2000-$3FFF, main and aux"), GetValue (video, "On screen"));
        }


        TEST_METHOD (TheMmuPanelHasEachRangesMemory)
        {
            TestMachine  machine ("Apple2e", TestMachine::Slots::Empty);



            machine.GetMemoryBus().WriteByte (0xC003, 0);   // RAMRD

            Assert::AreEqual (std::string ("main RAM"),                         GetValue (*machine.GetMmu(), "$0000-$01FF"));
            Assert::AreEqual (std::string ("read aux RAM, write main RAM"),     GetValue (*machine.GetMmu(), "$0200-$BFFF"));
        }


        TEST_METHOD (TheKeyboardPanelHasTheModifiersAndThePasteLeft)
        {
            TestMachine      machine  ("Apple2e", TestMachine::Slots::Empty);
            AppleKeyboard  & keyboard = *machine.GetRefs().keyboard;



            Assert::AreEqual (std::string ("none"), GetValue (keyboard, "Key"));

            keyboard.PressKey (0x0D);
            keyboard.SetPasteRemaining (12);

            Assert::AreEqual (std::string ("Return"), GetValue (keyboard, "Key"));
            Assert::AreEqual (std::string ("12"),     GetValue (keyboard, "Characters left to paste"));
            Assert::AreEqual (std::string ("off"),    GetValue (keyboard, "Open Apple"));

            machine.GetRefs().iieKeyboard->SetOpenApple (true);
            Assert::AreEqual (std::string ("on"),     GetValue (keyboard, "Open Apple"));
        }


        TEST_METHOD (ThePrinterPanelHasTheLastLine)
        {
            std::unique_ptr<PrinterCard>      card = std::make_unique<PrinterCard> (1);
            std::unique_ptr<PrinterByteRing>  ring = std::make_unique<PrinterByteRing>();



            Assert::AreEqual (std::string ("none"), GetValue (*card, "Printer"));

            card->SetByteRing (ring.get());

            for (char ch : std::string ("ONE\rTWO\r"))
            {
                card->Write (0xC090, (Byte) (ch | 0x80));
            }

            Assert::AreEqual (std::string ("ImageWriter II"), GetValue (*card, "Printer"));
            Assert::AreEqual (std::string ("TWO"),            GetValue (*card, "Last text"));
        }


        TEST_METHOD (TheNoSlotClocksTimeIsNotARead)
        {
            int           calls = 0;
            NoSlotClock   clock ([&calls] ()
            {
                HostTime  time;



                calls++;
                time.year   = 2026;
                time.month  = 12;
                time.day    = 28;
                time.hour   = 9;
                time.minute = 5;
                return time;
            });
            HostTime      expected;



            expected.year   = 2026;
            expected.month  = 12;
            expected.day    = 28;
            expected.hour   = 9;
            expected.minute = 5;
            expected        = HostClock::FromSeconds (HostClock::ToSeconds (expected), 0);

            Assert::AreEqual (HostClock::Format (expected), GetValue (clock, "Time now"));
            Assert::AreEqual (1, calls);
            Assert::AreEqual (std::string ("0"), GetValue (clock, "Bit"), L"the clock did not move");
        }


        TEST_METHOD (TheTimingPanelHasTheDevicesRequestingAnInterrupt)
        {
            TestMachine           machine    ("Apple2e", TestMachine::Slots::Empty);
            InterruptController & controller = machine.GetInterruptController();
            IrqSourceId           source     = 0;



            Assert::AreEqual (std::string ("none"), GetValue (machine.GetClockPanel(), "Interrupt requests"));

            Assert::AreEqual (S_OK, controller.RegisterSource (source));
            controller.DescribeSource (source, IrqDevice::Mockingboard, 4, 1);
            controller.Assert         (source);

            Assert::AreEqual (std::string ("Mockingboard 6522 1, slot 4"), GetValue (machine.GetClockPanel(), "Interrupt requests"));
        }


        TEST_METHOD (TheMeasuredSpeedIsAPercentOfTheClock)
        {
            Assert::AreEqual (std::string ("100%"),      MachineClockPanel::FormatSpeed (500, 0.5, 1000.0));
            Assert::AreEqual (std::string ("250%"),      MachineClockPanel::FormatSpeed (2500, 1.0, 1000.0));
            Assert::AreEqual (std::string ("measuring"), MachineClockPanel::FormatSpeed (0, 0.0, 1000.0));
        }


        TEST_METHOD (TheSerialCardsSwitchesAreInWords)
        {
            MemoryBus        bus;
            SuperSerialCard  card     (2, bus);
            SscSwitches      switches = SscSwitches::MakeDefault();



            switches.SetOn (SscBank::Sw1, 1, false);
            switches.SetOn (SscBank::Sw1, 2, false);
            switches.SetOn (SscBank::Sw1, 3, false);
            switches.SetOn (SscBank::Sw1, 4, true);
            switches.SetOn (SscBank::Sw1, 5, true);
            switches.SetOn (SscBank::Sw1, 6, true);
            switches.SetOn (SscBank::Sw2, 1, true);
            switches.SetOn (SscBank::Sw2, 2, false);
            switches.SetOn (SscBank::Sw2, 3, false);
            switches.SetOn (SscBank::Sw2, 4, false);
            card.SetSwitches (switches);

            Assert::AreEqual (std::string ("communications, 9600 baud, 7 data bits, even parity, 1 stop bit"), GetValue (card, "Switches"));
            Assert::AreEqual (std::string ("none"),                                                            GetValue (card, "Attachment"));

            switches.SetOn (SscBank::Sw1, 5, false);
            card.SetSwitches (switches);

            Assert::AreEqual (std::string ("printer, 9600 baud"), GetValue (card, "Switches"));
        }


        TEST_METHOD (TheDiskPanelHasTheDiskInEachDrive)
        {
            constexpr size_t       kDskBytes = 143360;
            TestMachine            machine ("Apple2e", TestMachine::Slots::DiskOnly);
            Disk2Controller                                & disk     = *machine.GetRefs().diskController;
            DiskImage                                        image;
            DiagnosticsSnapshot                              snapshot;
            std::vector<DiagnosticsGroup>::const_iterator    group;



            image.LoadFromBytes (DiskFormat::Dsk, std::vector<Byte> (kDskBytes, 0), "C:\\disks\\work.dsk");
            disk.SetExternalDisk (1, &image);
            disk.GetDiagnostics (snapshot);
            disk.SetExternalDisk (1, nullptr);

            group = std::ranges::find (snapshot.groups, std::string ("Disk in drive 1"), &DiagnosticsGroup::title);
            Assert::IsTrue   (group != snapshot.groups.end());
            Assert::AreEqual (std::string ("none"), group->rows[0].value);

            group = std::ranges::find (snapshot.groups, std::string ("Disk in drive 2"), &DiagnosticsGroup::title);
            Assert::IsTrue   (group != snapshot.groups.end());
            Assert::AreEqual (std::string ("work.dsk"),  group->rows[0].value);
            Assert::AreEqual (std::string ("DOS order"), group->rows[1].value);
            Assert::AreEqual (std::string ("off"),       group->rows[3].value, L"nothing written");
        }


        TEST_METHOD (AHardDisksLastBlockIsAProgramsAndNotThePanels)
        {
            constexpr size_t    kBlocks = 100;
            FakeDiskFileIo      io;
            ScsiHardDisk        disk    (6, 7);
            std::vector<Byte>   image   (kBlocks * BlockDeviceMedia::kBlockBytes, 0);
            std::array<Byte, BlockDeviceMedia::kBlockBytes>  block  = {};
            std::vector<Byte>                                read   = { 0x08, 0, 0, 64, 8, 0 };
            std::wstring                                     error;
            ScsiCommandResult                                result;



            io.files["h.po"]  = image;
            io.stamps["h.po"] = FileStamp { image.size(), 1 };
            Assert::AreEqual (S_OK, disk.GetMedia().Attach (io, "h.po", 65535, {}, error));

            Assert::AreEqual (std::string ("none"), disk.FormatLastCommand());
            Assert::AreEqual (S_OK, disk.GetMedia().PeekBlock (2, block));
            Assert::IsFalse  (disk.GetMedia().GetLastBlock().has_value());

            disk.BeginCommand (read, 0, result);

            Assert::AreEqual (std::string ("Read blocks 64 to 71"), disk.FormatLastCommand());
            Assert::AreEqual ((uint32_t) 71, disk.GetMedia().GetLastBlock().value());
        }
    };
}
