#include "Pch.h"

#include "BootMarker.h"
#include "../EhmTestHelper.h"
#include "FakeDiskFileIo.h"
#include "LaunchBootRig.h"
#include "TestMachine.h"
#include "Config/LaunchPlacement.h"
#include "Config/StockMachines.h"
#include "Core/TextEncoding.h"
#include "Devices/BlockDevice/AppleScsiCard.h"
#include "Devices/BlockDevice/ScsiHardDisk.h"
#include "DiskCheck/BootCheck.h"
#include "DiskCheck/BootProbe.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





////////////////////////////////////////////////////////////////////////////////
//
//  LaunchBootTests
//
//  An image opened on each stock model, in the temporary machine `--launch`
//  builds: LaunchPlacement places the image on the model's stock config, and
//  the machine boots it. A 140K disk, an 800K disk, a 3.5-inch WOZ and a
//  32 MB hard disk, on every model, as File Explorer's Open in Casso on menu
//  opens them. A model with nowhere to put the image gets a refusal instead.
//  Each image has only a boot program. The //c's ROM waits for a disk in the
//  internal drive before it starts the UniDisk on the disk port, so the //c's
//  3.5-inch boots take the longest.
//
////////////////////////////////////////////////////////////////////////////////

TEST_CLASS (LaunchBootTests)
{
public:

    TEST_METHOD (A140KDisk_BootsOnTheII)         { LaunchBootRig::Boot140K ("Apple2");          }
    TEST_METHOD (A140KDisk_BootsOnTheIIPlus)     { LaunchBootRig::Boot140K ("Apple2Plus");      }
    TEST_METHOD (A140KDisk_BootsOnTheIIe)        { LaunchBootRig::Boot140K ("Apple2e");         }
    TEST_METHOD (A140KDisk_BootsOnTheEnhanced)   { LaunchBootRig::Boot140K ("Apple2eEnhanced"); }
    TEST_METHOD (A140KDisk_BootsOnTheIIc)        { LaunchBootRig::Boot140K ("Apple2c");         }
    TEST_METHOD (A140KDisk_BootsOnTheIIcPlus)    { LaunchBootRig::Boot140K ("Apple2cPlus");     }

    TEST_METHOD (An800KDisk_BootsOnTheIIPlus)    { LaunchBootRig::Boot800K ("Apple2Plus");      }
    TEST_METHOD (An800KDisk_BootsOnTheIIe)       { LaunchBootRig::Boot800K ("Apple2e");         }
    TEST_METHOD (An800KDisk_BootsOnTheEnhanced)  { LaunchBootRig::Boot800K ("Apple2eEnhanced"); }
    TEST_METHOD (An800KDisk_BootsOnTheIIc)       { LaunchBootRig::Boot800K ("Apple2c");         }
    TEST_METHOD (An800KDisk_BootsOnTheIIcPlus)   { LaunchBootRig::Boot800K ("Apple2cPlus");     }

    TEST_METHOD (A35InchWoz_BootsOnTheIIPlus)    { LaunchBootRig::BootWoz ("Apple2Plus");       }
    TEST_METHOD (A35InchWoz_BootsOnTheIIe)       { LaunchBootRig::BootWoz ("Apple2e");          }
    TEST_METHOD (A35InchWoz_BootsOnTheEnhanced)  { LaunchBootRig::BootWoz ("Apple2eEnhanced");  }
    TEST_METHOD (A35InchWoz_BootsOnTheIIc)       { LaunchBootRig::BootWoz ("Apple2c");          }
    TEST_METHOD (A35InchWoz_BootsOnTheIIcPlus)   { LaunchBootRig::BootWoz ("Apple2cPlus");      }

    TEST_METHOD (A32MBHardDisk_BootsOnTheII)       { LaunchBootRig::Boot32MB ("Apple2");          }
    TEST_METHOD (A32MBHardDisk_BootsOnTheIIPlus)   { LaunchBootRig::Boot32MB ("Apple2Plus");      }
    TEST_METHOD (A32MBHardDisk_BootsOnTheIIe)      { LaunchBootRig::Boot32MB ("Apple2e");         }
    TEST_METHOD (A32MBHardDisk_BootsOnTheEnhanced) { LaunchBootRig::Boot32MB ("Apple2eEnhanced"); }


    //  A 3.5-inch image on a ][, and a hard disk on the two machines with no
    //  slots, have no drive to go in.
    TEST_METHOD (AnImageWithNoDriveForIt_IsRefused)
    {
        FakeDiskFileIo  io;



        LaunchBootRig::AddFile (io, LaunchBootRig::kPoPath,  BootMarker::MakeDisk (LaunchBootRig::kBlocks800K * LaunchBootRig::kBlockBytes));
        LaunchBootRig::AddFile (io, LaunchBootRig::kWozPath, LaunchBootRig::MakeWoz());
        LaunchBootRig::AddFile (io, LaunchBootRig::kHdvPath, BootMarker::MakeDisk (LaunchBootRig::kBlocks32M * LaunchBootRig::kBlockBytes));

        LaunchBootRig::AssertRefused (io, LaunchBootRig::kPoPath,  "Apple2");
        LaunchBootRig::AssertRefused (io, LaunchBootRig::kWozPath, "Apple2");
        LaunchBootRig::AssertRefused (io, LaunchBootRig::kHdvPath, "Apple2c");
        LaunchBootRig::AssertRefused (io, LaunchBootRig::kHdvPath, "Apple2cPlus");
    }


    //  The boot check's hard disk machine: the enhanced //e with the card
    //  the placement adds and no image on it. BootProbe attaches the image
    //  from memory and judges the boot.
    TEST_METHOD (A32MBHardDisk_BootChecks_OnThePlacedCard)
    {
        constexpr Byte  kProgram[] =
        {
            0x01,                    //  one block to load
            0xA9, 0x20,              //  $801  LDA #$20
            0x20, 0xA8, 0xFC,        //  $803  JSR WAIT
            0xA9, 0xC1,              //  $806  LDA #'A'
            0xA2, 0x27,              //  $808  LDX #39
            0x9D, 0x00, 0x04,        //  $80A  STA $0400,X
            0xCA,                    //  $80D  DEX
            0x10, 0xFA,              //  $80E  BPL $80A
            0xAD, 0x00, 0xC0,        //  $810  LDA KBD
            0x10, 0xFB,              //  $813  BPL $810
            0x4C, 0x10, 0x08,        //  $815  JMP $0810
        };

        FakeDiskFileIo                       io;
        std::vector<Byte>                    disk   (LaunchBootRig::kBlocks32M * LaunchBootRig::kBlockBytes, 0);
        MachineConfig                        stock;
        DiskImageFacts                       facts;
        LaunchPlan                           plan;
        std::vector<TestMachine::BlockCard>  cards;
        BootProbe::Limits                    limits;
        BootReport                           report;



        std::copy (std::begin (kProgram), std::end (kProgram), disk.begin());

        facts.kind   = LaunchImageKind::HardDisk;
        facts.blocks = (uint32_t) LaunchBootRig::kBlocks32M;

        TestMachine::LoadConfig (BootCheck::kEnhanced, stock);
        plan = LaunchPlacement::Place (facts, BootCheck::kHdImage, *StockMachines::Find (BootCheck::kEnhanced), stock);
        Assert::IsFalse (plan.IsRefused());

        for (SlotConfig & entry : plan.config.slots)
        {
            for (PortConfig & port : entry.ports)
            {
                port.image.clear();
            }

            if (std::ranges::find (plan.addedSlots, entry.slot) != plan.addedSlots.end() && !entry.cassoFirmware)
            {
                cards.push_back (TestMachine::BlockCard { entry.slot, entry.device, entry.ports, entry.cassoFirmware });
            }
        }

        TestMachine  machine (BootCheck::kEnhanced, TestMachine::Slots::AsShipped, cards, io,
                              [&plan] (MachineConfig & config, MachineBuildServices &) { config = plan.config; });

        limits.sliceCycles   = 50'000;
        limits.settledSlices = 2;
        limits.bootedSlices  = 2;

        AssertSucceeded (BootProbe::Probe (machine, machine.GetBuilder(), disk, DiskFormat::Po, limits, report));

        Assert::IsTrue (report.verdict == BootVerdict::Booted, TextEncoding::NarrowToWide (report.reason).c_str());
        Assert::IsTrue (report.rows[0].starts_with ("AAAA"), L"the boot program's row is on the screen");

        //  The blocks came from the drive at the placed SCSI ID, not from
        //  another ID on the card.
        Assert::AreEqual ((size_t) 1, machine.GetRefs().scsiCards.size());

        for (int id = 0; id < AppleScsiCard::kTargets; id++)
        {
            const std::vector<Byte> & log   = machine.GetRefs().scsiCards.front()->GetTarget (id).GetCommandLog();
            bool                      reads = std::ranges::any_of (log, [] (Byte op) { return op == kRead6 || op == kRead10; });

            Assert::AreEqual (id == BootProbe::FindScsiDrive (plan.config), reads, std::format (L"reads at SCSI ID {}", id).c_str());
        }
    }

private:
    static constexpr Byte  kRead6  = 0x08;
    static constexpr Byte  kRead10 = 0x28;
};
