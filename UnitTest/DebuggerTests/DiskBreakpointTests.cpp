#include "Pch.h"

#include "Debugger/Handlers/BreakpointHandlers.h"
#include "Debugger/Handlers/ConfigHandlers.h"
#include "Devices/Disk/DiskImageStore.h"
#include "HandlerTestRig.h"
#include "Machines/Apple2/Common/Disk2Controller.h"
#include "Machines/Apple2/Common/NibbleFormat.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





////////////////////////////////////////////////////////////////////////////////
//
//  DiskBreakpointTests
//
//  Disk breakpoints stopping a real machine: a //e with a Disk II and a
//  blank DOS 3.3 disk in drive 1, started at the boot ROM, which turns the
//  motor on, recalibrates the head against track 0, finds track 0 sector
//  0's address field and reads its data field.
//
////////////////////////////////////////////////////////////////////////////////

namespace DebuggerTests
{
    static constexpr Word      kBootEntry    = 0xC600;
    static constexpr Word      kRomSearch    = 0xC65E;    // the ROM's prologue search
    static constexpr Word      kRomChecksum  = 0xC6CB;    // its read of the data checksum nibble
    static constexpr uint64_t  kBudget       = 3'000'000;
    static constexpr Word      kWriterStart  = 0x0300;
    static constexpr Word      kSecondEntry  = 0xC500;    // the boot ROM of a second card, in slot 5
    static constexpr int       kSecondSlot   = 5;



    TEST_CLASS (DiskBreakpointTests)
    {
    public:

        using Rig = MachineHandlerRig<BreakpointHandlers>;

        static std::unique_ptr<Rig> MakeRig (bool isMounted = true)
        {
            auto               rig   = std::make_unique<Rig> ("Apple2e", TestMachine::Slots::DiskOnly);
            std::vector<Byte>  blank (NibbleFormat::kImageByteSize, 0);
            DiskImage        * image = nullptr;



            rig->machine.GetDiskStore().SetFlushSink ([] (const std::string &, const std::vector<Byte> &) { return S_OK; });

            if (isMounted)
            {
                Assert::AreEqual (S_OK, rig->machine.GetDiskStore().MountFromBytes (6, 0, "blank.dsk", DiskFormat::Dsk, blank));
                image = rig->machine.GetDiskStore().GetImage (6, 0);
                rig->machine.GetRefs().diskController->SetExternalDisk (0, image);
            }

            rig->machine.GetCpu()->SetPC (kBootEntry);
            rig->session.SetBudget (kBudget);
            return rig;
        }

        //  Disk II cards in slots 5 and 6, with a disk in drive 1 of slot 5
        //  alone, started at slot 5's boot ROM.
        static std::unique_ptr<Rig> MakeTwoCardRig (bool isMounted = true)
        {
            std::vector<Byte>  blank (NibbleFormat::kImageByteSize, 0);
            auto               rig   = std::make_unique<Rig> ("Apple2e", TestMachine::Slots::DiskOnly, [] (MachineConfig & config, MachineBuildServices &)
            {
                SlotConfig  second = config.slots.front();

                second.slot = kSecondSlot;
                config.slots.push_back (second);
            });



            rig->machine.GetDiskStore().SetFlushSink ([] (const std::string &, const std::vector<Byte> &) { return S_OK; });

            if (isMounted)
            {
                Assert::AreEqual (S_OK, rig->machine.GetDiskStore().MountFromBytes (kSecondSlot, 0, "second.dsk", DiskFormat::Dsk, blank));
            }

            rig->machine.GetCpu()->SetPC (kSecondEntry);
            rig->session.SetBudget (kBudget);
            return rig;
        }


        static const StopEvent & Go (Rig & rig)
        {
            rig.RunOk ("G");
            return rig.LastStop();
        }

        static const Breakpoint & Entry (Rig & rig)
        {
            return rig.session.GetBreakpoints().GetAll().at (0);
        }


        TEST_METHOD (TheBootRomsReadOfTrackZeroSectorZeroStops)
        {
            auto       rig = MakeRig();
            StopEvent  stop;



            rig->RunOk ("BPDISK READ 0 0");
            stop = Go (*rig);

            Assert::IsTrue   (stop.reason == StopReason::Disk, L"a disk stop");
            Assert::IsTrue   (stop.disk.has_value() && stop.disk->field.has_value());
            Assert::AreEqual ((Byte) 0,     stop.disk->field->track);
            Assert::AreEqual ((Byte) 0,     stop.disk->field->sector);
            Assert::IsFalse  (stop.disk->field->isPassed, L"the ROM read it");
            Assert::AreEqual (kRomSearch,   stop.disk->field->addressInstruction);
            Assert::AreEqual (kRomChecksum, stop.disk->instruction, L"after the instruction that read the checksum nibble");
            Assert::IsTrue   (stop.disk->isMotorOn);
            Assert::AreEqual (0, stop.disk->drive);
            Assert::AreEqual (6, stop.disk->slot);
            Assert::AreEqual (1u, Entry (*rig).hits);
        }

        //  The boot ROM's read of track 0 sector 0 is DOS 3.3's logical sector
        //  0, which is physical sector 0.
        TEST_METHOD (ADosSectorStopsOnItsPhysicalSector)
        {
            auto       rig = MakeRig();
            StopEvent  stop;



            rig->RunOk ("BPDISK DOS 0 0");
            stop = Go (*rig);

            Assert::IsTrue   (stop.reason == StopReason::Disk);
            Assert::AreEqual ((Byte) 0, stop.disk->logicalSector.value_or (0xFF));
            Assert::IsTrue   (stop.disk->physicalSectors == std::vector<Byte> { 0 });
            Assert::IsTrue   (stop.disk->order == DiskSectorOrder::Dos33);
        }

        TEST_METHOD (AnAddressFieldStopsAfterItsChecksum)
        {
            auto       rig = MakeRig();
            StopEvent  stop;



            rig->RunOk ("BPDISK ADDRESS 0");
            stop = Go (*rig);

            Assert::IsTrue   (stop.reason == StopReason::Disk);
            Assert::IsTrue   (stop.disk->field->kind == DiskFieldEventKind::AddressField);
            Assert::AreEqual ((Byte) 0, stop.disk->field->track);
            Assert::IsFalse  (stop.disk->field->isWrongTrack, L"the head is on track 0");
        }

        TEST_METHOD (TheMotorStartingStops)
        {
            auto       rig = MakeRig();
            StopEvent  stop;



            rig->RunOk ("BPDISK MOTOR ON");
            stop = Go (*rig);

            Assert::IsTrue (stop.reason == StopReason::Disk);
            Assert::IsTrue (stop.disk->motorEvent == DiskMotorEvent::On);
            Assert::IsTrue (stop.disk->instruction >= kBootEntry && stop.disk->instruction <= 0xC6FF, L"the boot ROM turned it on");
        }

        //  The ROM recalibrates by stepping outward against track 0: a bump at
        //  quarter track 0, which HEAD QT 0 BUMP stops on and a bump at the
        //  outer stop's breakpoint does not.
        TEST_METHOD (HeadBumpStopsOnlyAtItsPosition)
        {
            auto       zero  = MakeRig();
            auto       outer = MakeRig();
            StopEvent  stop;



            zero->RunOk ("BPDISK HEAD QT 0 BUMP");
            stop = Go (*zero);

            Assert::IsTrue   (stop.reason == StopReason::Disk);
            Assert::IsTrue   (stop.disk->isBump);
            Assert::AreEqual (0, stop.disk->quarterTrack);

            outer->RunOk ("BPDISK HEAD QT 8B BUMP");
            outer->RunOk ("BPDISK READ 0 0");
            Assert::AreEqual (1, Go (*outer).breakpointId.value_or (-1), L"the sector read, not a bump at track 0");
        }

        //  The ROM reads the checksum nibble at $C6CB only for the sector it
        //  reads: from a stop just before it, a read watchpoint on the latch
        //  taking a whole nibble and a sector read breakpoint both match the
        //  read of the checksum nibble. The
        //  stop is the watchpoint's, with the disk report beside it (FR-153).
        TEST_METHOD (AWatchpointAndADiskBreakpointOnOneInstruction)
        {
            auto       rig = MakeRig();
            StopEvent  stop;



            rig->RunOk ("BP C6CB");
            stop = Go (*rig);
            Assert::AreEqual (kRomChecksum, stop.pc, L"before the checksum read");

            rig->RunOk ("BPC 0");
            rig->RunOk ("BPMR C0EC IF VALUE >= 80");
            rig->RunOk ("BPDISK READ 0 0");
            stop = Go (*rig);

            Assert::IsTrue   (stop.reason == StopReason::Watchpoint, L"the watchpoint's stop");
            Assert::IsTrue   (stop.disk.has_value(), L"with the disk report");
            Assert::AreEqual (2,  stop.disk->breakpointId);
            Assert::AreEqual (1u, rig->session.GetBreakpoints().GetAll().at (0).hits, L"the disk entry counted the hit");
        }

        TEST_METHOD (AFalseConditionNeitherStopsNorCounts)
        {
            auto  rig = MakeRig();



            rig->RunOk ("BPDISK READ 0 0 IF 1 == 2");

            Assert::IsTrue   (Go (*rig).reason == StopReason::Budget);
            Assert::AreEqual (0u, Entry (*rig).hits);
        }

        TEST_METHOD (ACountOnlyEntryCountsAndRunsOn)
        {
            auto  rig = MakeRig();



            rig->RunOk ("BPDISK READ 0 0");
            rig->session.GetBreakpoints().TrySetFlags (Entry (*rig).id, false, false);
            rig->session.OnStopConditionsChanged();

            Assert::IsTrue (Go (*rig).reason == StopReason::Budget);
            Assert::IsTrue (Entry (*rig).hits >= 1, L"counted");
        }

        TEST_METHOD (DriveAndDiskFiltersStopNothingElse)
        {
            auto  driveTwo = MakeRig();
            auto  noDisk   = MakeRig (false);



            driveTwo->RunOk ("BPDISK D2 READ 0 0");
            noDisk->RunOk   ("BPDISK READ 0 0");

            Assert::IsTrue (Go (*driveTwo).reason == StopReason::Budget, L"the ROM reads drive 1");
            Assert::IsTrue (Go (*noDisk).reason   == StopReason::Budget, L"no disk, no field");
        }

        TEST_METHOD (APowerCycleKeepsDiskBreakpoints)
        {
            auto  rig = MakeRig();



            rig->RunOk ("BPDISK READ 0 0");
            Assert::IsTrue (Go (*rig).reason == StopReason::Disk);

            rig->machine.PowerCycle();
            rig->machine.GetRefs().diskController->SetExternalDisk (0, rig->machine.GetDiskStore().GetImage (6, 0));
            rig->machine.GetCpu()->SetPC (kBootEntry);

            Assert::AreEqual ((size_t) 1, rig->session.GetBreakpoints().GetAll().size());
            Assert::IsTrue   (Go (*rig).reason == StopReason::Disk, L"it stops again");
        }


        //  A kind the other tests don't cover, on the boot ROM's run: it
        //  selects drive 1, which SELECT EVERY stops on and SELECT alone, for
        //  a change of drive, doesn't.
        TEST_METHOD (TheBootSelectsDriveOne)
        {
            auto  select   = MakeRig();
            auto  change   = MakeRig();
            auto  driveTwo = MakeRig();



            select->RunOk   ("BPDISK SELECT EVERY");
            change->RunOk   ("BPDISK SELECT");
            driveTwo->RunOk ("BPDISK D2 SELECT EVERY");

            Assert::IsTrue (Go (*select).reason   == StopReason::Disk,   L"the ROM selects drive 1");
            Assert::IsTrue (Go (*change).reason   == StopReason::Budget, L"drive 1 was already the drive selected");
            Assert::IsTrue (Go (*driveTwo).reason == StopReason::Budget, L"and never drive 2");
        }


        //  A program that switches the drive to write mode and loads the
        //  latch without checking the protect sense, at $0300: motor on, Q7
        //  high, then a load (Q6 high) and a shift (Q6 low) over and over.
        static void PutWriter (Rig & rig)
        {
            static constexpr Byte  kWriter[] = { 0xAD, 0xE9, 0xC0,     // LDA $C0E9   motor on
                                                 0xA9, 0xFF,           // LDA #$FF
                                                 0x8D, 0xEF, 0xC0,     // STA $C0EF   Q7 high
                                                 0x8D, 0xED, 0xC0,     // STA $C0ED   Q6 high: load the latch
                                                 0x0D, 0xEC, 0xC0,     // ORA $C0EC   Q6 low: shift
                                                 0x4C, 0x08, 0x03 };   // JMP $0308

            for (size_t at = 0; at < std::size (kWriter); at++)
            {
                Assert::IsTrue (rig.session.GetTarget().TryPoke ((Word) (kWriterStart + at), kWriter[at]));
            }

            rig.machine.GetCpu()->SetPC (kWriterStart);
        }


        //  Writing to a write-protected disk: the first load the protection
        //  dropped stops BPDISK WRITE BLOCKED; on a disk that isn't
        //  protected, write mode stops BPDISK WRITE and nothing is blocked.
        TEST_METHOD (AWriteToAProtectedDiskStopsAsBlocked)
        {
            auto  blocked     = MakeRig();
            auto  unprotected = MakeRig();
            auto  writeMode   = MakeRig();



            blocked->machine.GetDiskStore().GetImage (6, 0)->SetWriteProtected (true);

            for (Rig * rig : { blocked.get(), unprotected.get(), writeMode.get() })
            {
                PutWriter (*rig);
            }

            blocked->RunOk     ("BPDISK WRITE BLOCKED");
            unprotected->RunOk ("BPDISK WRITE BLOCKED");
            writeMode->RunOk   ("BPDISK WRITE");

            Assert::IsTrue   (Go (*blocked).reason == StopReason::Disk, L"the protection dropped a load");
            Assert::IsTrue   (blocked->LastStop().disk.has_value() && blocked->LastStop().disk->event == DiskEvent::WriteBlocked);
            Assert::AreEqual (1u, Entry (*blocked).hits);
            Assert::IsTrue   (Go (*unprotected).reason == StopReason::Budget, L"nothing blocked on a disk that isn't protected");
            Assert::IsTrue   (Go (*writeMode).reason == StopReason::Disk, L"write mode");
            Assert::IsTrue   (writeMode->LastStop().disk->event == DiskEvent::WriteMode);
        }


        //  An entry with no drive is for every card, and its report has the
        //  card's slot and state.
        TEST_METHOD (ASecondCardsReadStops)
        {
            auto       rig = MakeTwoCardRig();
            StopEvent  stop;



            rig->RunOk ("BPDISK READ 0 0");
            stop = Go (*rig);

            Assert::IsTrue   (stop.reason == StopReason::Disk, L"a disk stop");
            Assert::IsTrue   (stop.disk.has_value() && stop.disk->field.has_value());
            Assert::AreEqual (kSecondSlot, stop.disk->slot);
            Assert::IsTrue   (stop.disk->isSecondCard);
            Assert::AreEqual (0, stop.disk->drive);
            Assert::IsTrue   (stop.disk->isMotorOn, L"the second card's motor");
            Assert::AreEqual (std::string ("second.dsk"), stop.disk->imageName);
            Assert::AreEqual (1u, Entry (*rig).hits);
        }


        //  D1 and D2 are the main card's drives.
        TEST_METHOD (ADriveFilterIsForTheMainCard)
        {
            auto  second = MakeTwoCardRig();



            second->RunOk ("BPDISK D1 READ 0 0");

            Assert::IsTrue   (Go (*second).reason == StopReason::Budget, L"slot 5 reads its drive 1");
            Assert::AreEqual (0u, Entry (*second).hits);
        }


        //  With a slot, a drive is that card's, and the other card's reads
        //  don't match.
        TEST_METHOD (ASlotFilterIsForItsCard)
        {
            auto  second = MakeTwoCardRig();
            auto  other  = MakeTwoCardRig();



            second->RunOk ("BPDISK S5 D1 READ 0 0");
            Assert::IsTrue   (Go (*second).reason == StopReason::Disk, L"slot 5 reads its drive 1");
            Assert::AreEqual (kSecondSlot, second->LastStop().disk->slot);

            other->RunOk ("BPDISK S6 READ 0 0");
            other->RunOk ("BPDISK S5 D2 READ 0 0");
            Assert::IsTrue   (Go (*other).reason == StopReason::Budget, L"slot 6 and slot 5's drive 2 read nothing");
            Assert::AreEqual (0u, Entry (*other).hits);
        }


        //  A slot with no Disk II card is an error, in a new breakpoint and an
        //  edit, and the edited breakpoint is as it was.
        TEST_METHOD (ASlotWithNoCardIsAnError)
        {
            auto   rig   = MakeRig();
            Reply  reply;



            reply = rig->RunFails ("BPDISK S5 READ 0 0", "no Disk II controller");
            Assert::AreEqual (std::string ("Slot 5 has no Disk II controller."), reply.error.detail);

            rig->RunOk ("BPDISK S6 READ 0 0");
            reply = rig->RunFails ("BPEDIT 0 BPDISK S4 READ 0 0", "no Disk II controller");
            Assert::AreEqual (std::string ("Slot 4 has no Disk II controller."), reply.error.detail);
            Assert::AreEqual (6, Entry (*rig).disk->slot.value_or (0));
        }


        //  A condition tested against a second card's event has that card's
        //  values: slot 6's motor is off.
        TEST_METHOD (ASecondCardsConditionHasItsValues)
        {
            auto  rig = MakeTwoCardRig();



            rig->RunOk ("BPDISK READ 0 0 IF DISK.MOTOR == 1 && DISK.INSERTED == 1");

            Assert::IsTrue (Go (*rig).reason == StopReason::Disk);
        }


        //  An Apple ///'s program selects each external drive with the drive
        //  lines, turns its motor on and steps its head a track, and the hits
        //  are that drive's.
        TEST_METHOD (EachExternalDriveOfAnApple3HasItsHits)
        {
            static constexpr Word          kStart      = 0xB000;
            static constexpr Word          kLoop       = 0xB015;
            static constexpr int           kDriveCount = 4;
            static constexpr const char *  kKinds[]    = { "SELECT", "MOTOR ON", "HEAD" };

            struct External
            {
                int           drive;
                Byte          line1;      // $C0D0 or $C0D1
                Byte          line2;      // $C0D2 or $C0D3
                const char  * quarterTrack;
            };

            for (const External & external : { External { 2, 0xD1, 0xD2, "DISK.QTRACK2" }, External { 3, 0xD0, 0xD3, "DISK.QTRACK3" }, External { 4, 0xD1, 0xD3, "DISK.QTRACK4" } })
            {
                auto            rig = std::make_unique<Rig> ("Apple3", TestMachine::Slots::Empty, [] (MachineConfig & config, MachineBuildServices &) { config.externalDrives = kDriveCount - 1; });
                ConfigHandlers  calc;
                std::wstring    at  = std::format (L"drive {}", external.drive);



                rig->session.AddHandler (&calc);

                for (int drive = 1; drive <= kDriveCount; drive++)
                {
                    for (const char * kind : kKinds)
                    {
                        rig->RunOk (std::format ("BPDISK D{} {}", drive, kind));
                        rig->session.GetBreakpoints().TrySetFlags (rig->session.GetBreakpoints().GetAll().back().id, false, false);
                    }
                }

                rig->session.OnStopConditionsChanged();
                rig->RunOk (std::format ("BPX {:04X}", kLoop));

                rig->Load (kStart,
                {
                    0xAD, external.line1, 0xC0,    // LDA $C0D0 or $C0D1
                    0xAD, external.line2, 0xC0,    // LDA $C0D2 or $C0D3
                    0xAD, 0xEB, 0xC0,              // LDA $C0EB, the external drive
                    0xAD, 0xE9, 0xC0,              // LDA $C0E9, the motor
                    0xAD, 0xE1, 0xC0,              // LDA $C0E1, phase 0 on
                    0xAD, 0xE3, 0xC0,              // LDA $C0E3, phase 1 on
                    0xAD, 0xE0, 0xC0,              // LDA $C0E0, phase 0 off
                    0x4C, 0x15, 0xB0,              // JMP *
                }, kStart);

                Assert::AreEqual (kLoop, Go (*rig).pc, at.c_str());

                for (const Breakpoint & entry : rig->session.GetBreakpoints().GetAll())
                {
                    if (entry.disk.has_value())
                    {
                        Assert::AreEqual (DiskBreakSpec::GetDriveNumber (entry.disk->drive) == external.drive, entry.hits > 0, at.c_str());
                    }
                }

                Assert::IsTrue (std::get<CalcData> (rig->RunOk (std::string ("CALC ") + external.quarterTrack).data).value > 0, at.c_str());
            }
        }


        //  A disk put in a drive while the machine is paused stops nothing
        //  when the machine runs again: the change is reported instead.
        TEST_METHOD (APausedInsertStopsNothing)
        {
            auto               insert = MakeRig (false);
            std::vector<Byte>  blank (NibbleFormat::kImageByteSize, 0);



            insert->RunOk ("BPDISK INSERT");
            Assert::AreEqual (S_OK, insert->machine.GetDiskStore().MountFromBytes (6, 0, "blank.dsk", DiskFormat::Dsk, blank));
            insert->machine.GetRefs().diskController->SetExternalDisk (0, insert->machine.GetDiskStore().GetImage (6, 0));

            Assert::IsTrue   (Go (*insert).reason == StopReason::Budget, L"nothing stops");
            Assert::AreEqual (0u, Entry (*insert).hits);
        }
    };
}
