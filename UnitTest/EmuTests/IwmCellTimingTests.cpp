#include "Pch.h"

#include "Core/MachineConfig.h"
#include "Machines/Apple2/Common/Disk2Controller.h"

// Disk2Controller has two DiskImage instances; a stack frame with one
// exceeds the C6262 budget.
#pragma warning (disable: 6262)

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





////////////////////////////////////////////////////////////////////////////////
//
//  IwmCellTimingTests
//
//  The //c's 5.25-inch cells on the IWM's clock, which counts real
//  nanoseconds: with the drive lag off, each cell ends on the CPU cycle a
//  Disk II card's would, every four cycles from the enable.
//
////////////////////////////////////////////////////////////////////////////////

TEST_CLASS (IwmCellTimingTests)
{
public:

    static constexpr int       kSlot     = 6;
    static constexpr Word      kMotorOn  = 0xC0E9;
    static constexpr size_t    kDskBytes = 143360;
    static constexpr uint64_t  kCells    = 200'000;


    //  The first cycle after the enable at which the cells read differ from
    //  a cell every four cycles, or 0.
    static uint64_t FindLateCell (uint64_t enableCycle)
    {
        auto       controller = std::make_unique<Disk2Controller> (kSlot);
        DiskImage  disk;
        uint64_t   cycles     = 0;
        size_t     start      = 0;
        size_t     trackBits  = 0;
        uint64_t   late       = 0;



        disk.LoadFromBytes (DiskFormat::Dsk, vector<Byte> (kDskBytes, 0), "blank.dsk");
        controller->SetExternalDisk (0, &disk);
        controller->SetIwmMode (true);
        controller->SetDriveLag (false);
        controller->SetCpuCycleSource (&cycles, kAppleCpuClock);

        cycles = enableCycle;
        controller->Read (kMotorOn);

        start     = controller->GetDrive (0).GetEngine().GetBitPosition();
        trackBits = controller->GetDrive (0).GetEngine().GetCurrentTrackBits();

        for (uint64_t n = 1; n <= kCells * Disk2NibbleEngine::kCyclesPerBit && late == 0; n++)
        {
            cycles++;
            controller->Tick (1);

            if (controller->GetDrive (0).GetEngine().GetBitPosition() != (start + n / Disk2NibbleEngine::kCyclesPerBit) % trackBits)
            {
                late = n;
            }
        }

        return late;
    }


    TEST_METHOD (CellsEndEveryFourCycles)
    {
        static constexpr uint64_t  kEnableCycles[] = { 1, 2, 3, 1'234'567, 987'654'321 };



        for (uint64_t enableCycle : kEnableCycles)
        {
            Assert::AreEqual<uint64_t> (0, FindLateCell (enableCycle), std::format (L"enabled at cycle {}", enableCycle).c_str());
        }
    }
};
