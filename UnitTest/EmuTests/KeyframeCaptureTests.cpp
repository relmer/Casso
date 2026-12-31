#include "Pch.h"

#include "TestMachine.h"
#include "HResultAssert.h"
#include "Core/StateReader.h"
#include "Core/StateWriter.h"
#include "Debugger/Reverse/KeyframeStore.h"
#include "Devices/Disk/DiskImageStore.h"
#include "Machines/Apple2/Common/Disk2Controller.h"
#include "Machines/Apple2/Common/NibbleFormat.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;


static constexpr int     s_kKeyframeDisk  = 6;
static constexpr int     s_kKeyframeDrive = 0;
static constexpr size_t  s_kDiskPattern   = 11;





////////////////////////////////////////////////////////////////////////////////
//
//  KeyframeCaptureTests
//
//  Keyframes of a running //e: each one loads back exactly, and the byte
//  budget fills before the oldest is dropped.
//
////////////////////////////////////////////////////////////////////////////////

TEST_CLASS (KeyframeCaptureTests)
{
public:

    TEST_METHOD (CapturedMachineKeyframesLoadBackExactly)
    {
        constexpr uint64_t  kFrames = 120;
        TestMachine         machine ("Apple2e");
        KeyframeStore      store;
        KeyframeSettings   settings;
        std::vector<Byte>  restored;
        std::vector<Byte>  reSaved;
        StateWriter        writer;
        LARGE_INTEGER      frequency    = {};
        LARGE_INTEGER      start        = {};
        LARGE_INTEGER      stop         = {};
        int64_t            captureTicks = 0;
        size_t             captures     = 0;
        uint64_t           frame        = 0;
        size_t             i            = 0;
        HRESULT            hr           = S_OK;



        MountPatternDisk (machine);

        settings.intervalCycles = KeyframeSettings::kFrameCycles;
        store.Configure (settings);

        QueryPerformanceFrequency (&frequency);

        for (frame = 0; frame < kFrames; frame++)
        {
            machine.GetRunner().RunCycles (KeyframeSettings::kFrameCycles);

            if (!store.IsDue (machine.GetCpu()->GetTotalCycles()))
            {
                continue;
            }

            QueryPerformanceCounter (&start);
            hr = store.Capture (machine, frame);
            QueryPerformanceCounter (&stop);
            AssertSucceeded (hr, L"Capture");

            captureTicks += stop.QuadPart - start.QuadPart;
            captures++;
        }

        Assert::IsTrue (captures >= kFrames - 1, L"one keyframe per frame");

        Logger::WriteMessage (std::format ("{} keyframes, {} bytes stored, {:.1f} us per capture, state {} bytes\n",
                                           captures,
                                           store.GetArena().GetByteCount(),
                                           captureTicks * 1e6 / frequency.QuadPart / captures,
                                           store.GetArena().GetInfo (0).stateBytes).c_str());

        for (i = 0; i < store.GetArena().GetCount(); i += 17)
        {
            hr = store.Restore (i, restored);
            AssertSucceeded (hr, L"Restore");

            {
                StateReader  reader (restored);

                hr = machine.GetStateStream().LoadState (reader);
                AssertSucceeded (hr, L"LoadState of a restored keyframe");
            }

            writer = StateWriter();
            hr     = machine.GetStateStream().SaveState (writer);
            AssertSucceeded (hr, L"SaveState");

            Assert::IsTrue (store.DoesStateMatch (i, writer.GetBytes()), L"the loaded machine must match the keyframe's checksum");
            Assert::AreEqual<uint64_t> (store.GetArena().GetInfo (i).cycle, machine.GetCpu()->GetTotalCycles(), L"cycle count");
        }
    }


    TEST_METHOD (TheBudgetIsFullOnceTheOldestIsDropped)
    {
        //  Room for several groups, enough for the oldest to be dropped; an idle
        //  //e changes little a frame, so each megabyte took many frames to fill.
        constexpr size_t    kBudget    = 512 * 1024;
        constexpr uint64_t  kMaxFrames = 200000;
        TestMachine         machine ("Apple2e");
        KeyframeStore       store;
        KeyframeSettings    settings;
        uint64_t            beginCycle = 0;
        uint64_t            frame      = 0;
        size_t              keyframes  = 0;
        size_t              before     = 0;
        bool                isDropping = false;
        HRESULT             hr         = S_OK;



        machine.PowerCycle();

        settings.intervalCycles = KeyframeSettings::kFrameCycles;
        settings.budgetBytes    = kBudget;
        store.Configure (settings);

        for (frame = 0; frame < kMaxFrames && !isDropping; frame++)
        {
            machine.GetRunner().RunCycles (KeyframeSettings::kFrameCycles);

            if (!store.IsDue (machine.GetCpu()->GetTotalCycles()))
            {
                continue;
            }

            before = store.GetArena().GetByteCount() + store.GetArena().GetCapacity() * KeyframeArena::GetEntryBytes();

            hr = store.Capture (machine, frame);
            AssertSucceeded (hr, L"Capture");

            keyframes++;

            if (keyframes == 1)
            {
                beginCycle = store.GetArena().GetInfo (0).cycle;
            }

            isDropping = store.GetArena().GetInfo (0).cycle != beginCycle;
        }

        Assert::IsTrue (isDropping, L"the budget must fill and the oldest group go");

        Logger::WriteMessage (std::format ("first drop after {} keyframes: {} held of {} slots, {} bytes before the drop ({:.1f}% of the budget), "
                                           "{} after, {} reserved, {:.0f} bytes a keyframe\n",
                                           keyframes,
                                           store.GetArena().GetCount(),
                                           store.GetArena().GetCapacity(),
                                           before,
                                           100.0 * before / kBudget,
                                           store.GetArena().GetByteCount(),
                                           store.GetReservedBytes(),
                                           (double) before / (keyframes - 1)).c_str());

        Assert::IsTrue   (before >= kBudget * 2 / 3,     L"the keyframes must use most of the budget before the oldest go, not stop at the table's count");
        Assert::IsTrue   (store.GetArena().IsFull(),                L"a store that has dropped its oldest for room is full");
        Assert::AreEqual (kBudget, store.GetArena().GetUsedBytes (store.GetSettings().budgetBytes), L"a full store reports its whole budget used");
    }


private:

    static void MountPatternDisk (TestMachine & machine)
    {
        std::vector<Byte>  raw (NibbleFormat::kImageByteSize, 0);
        HRESULT            hr = S_OK;
        size_t             i  = 0;



        machine.PowerCycle();

        for (i = 0; i < raw.size(); i++)
        {
            raw[i] = static_cast<Byte> (i * s_kDiskPattern);
        }

        hr = machine.GetDiskStore().MountFromBytes (s_kKeyframeDisk, s_kKeyframeDrive, "keyframe.dsk", DiskFormat::Dsk, raw);
        AssertSucceeded (hr, L"MountFromBytes");

        machine.GetRefs().diskController->SetExternalDisk (s_kKeyframeDrive, machine.GetDiskStore().GetImage (s_kKeyframeDisk, s_kKeyframeDrive));
    }
};
