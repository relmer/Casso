#include "Pch.h"

#include "Core/StateReader.h"
#include "Core/StateWriter.h"
#include "Machines/Apple2/Common/ScanlineSwitchTable.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





////////////////////////////////////////////////////////////////////////////////
//
//  ScanlineSwitchTableTests
//
//  Which lines a switch change applies to, for a change on a given cycle of
//  the frame.
//
////////////////////////////////////////////////////////////////////////////////

TEST_CLASS (ScanlineSwitchTableTests)
{
public:

    TEST_METHOD (Reset_SetsEveryLineAndTheCurrentState)
    {
        ScanlineSwitchTable  table;



        table.Reset (kNew);

        CheckLines (table, 0, kLines, kNew);
        Assert::AreEqual (kNew, table.GetCurrentState());
        Assert::IsTrue   (table.IsUniform());
    }


    TEST_METHOD (AChange_AppliesFromTheBeamDown)
    {
        ScanlineSwitchTable  table = MakeAtFrameTop();



        table.SetState (kNew, 100 * kLineCycles, 100 * kLineCycles);
        table.Advance  (kDisplayEnd, kDisplayEnd);

        CheckLines (table, 0,   100,    kOld);
        CheckLines (table, 100, kLines, kNew);
        Assert::IsFalse (table.IsUniform());
    }


    TEST_METHOD (AChange_OnTheLastBlankingCycle_AppliesToThatLine)
    {
        constexpr uint32_t   kCycle = 50 * kLineCycles + 24;
        ScanlineSwitchTable  table  = MakeAtFrameTop();



        table.SetState (kNew, kCycle, kCycle);
        table.Advance  (kDisplayEnd, kDisplayEnd);

        CheckLines (table, 0,  50,     kOld);
        CheckLines (table, 50, kLines, kNew);
    }


    TEST_METHOD (AChange_OnTheFirstDisplayedCycle_AppliesFromTheNextLine)
    {
        constexpr uint32_t   kCycle = 50 * kLineCycles + 25;
        ScanlineSwitchTable  table  = MakeAtFrameTop();



        table.SetState (kNew, kCycle, kCycle);
        table.Advance  (kDisplayEnd, kDisplayEnd);

        CheckLines (table, 0,  51,     kOld);
        CheckLines (table, 51, kLines, kNew);
    }


    TEST_METHOD (LinesTheBeamHasNotDrawn_HaveTheLastFramesState)
    {
        ScanlineSwitchTable  table = MakeAtFrameTop();



        table.SetState (kNew, 10 * kLineCycles, 10 * kLineCycles);
        table.Advance  (20 * kLineCycles, 20 * kLineCycles);

        CheckLines (table, 0,  10,     kOld);
        CheckLines (table, 10, 20,     kNew);
        CheckLines (table, 20, kLines, kOld);
    }


    TEST_METHOD (AChange_NearTheFrameEnd_WrapsToTheTopLines)
    {
        constexpr uint32_t   kStart = 180 * kLineCycles;
        constexpr uint32_t   kEnd   = 10 * kLineCycles;
        ScanlineSwitchTable  table;



        table.Reset    (kOld);
        table.Advance  (kStart, kStart);
        table.SetState (kNew, kStart, kStart);
        table.Advance  (kEnd, kFrameCycles + kEnd);

        CheckLines (table, 0,   10,     kNew);
        CheckLines (table, 10,  180,    kOld);
        CheckLines (table, 180, kLines, kNew);
    }


    TEST_METHOD (AGapOfAFrame_CoversEveryLine)
    {
        constexpr uint32_t   kCycle = 60 * kLineCycles;
        ScanlineSwitchTable  table  = MakeAtFrameTop();



        table.SetState (kNew, kCycle, kCycle);
        table.Advance  (kCycle, kCycle + kFrameCycles);

        CheckLines (table, 0, kLines, kNew);
    }


    TEST_METHOD (AGapOneCycleShortOfAFrame_MissesNoLineButTheOneItStartedOn)
    {
        constexpr uint32_t   kCycle = 60 * kLineCycles + 25;
        ScanlineSwitchTable  table  = MakeAtFrameTop();



        table.SetState (kNew, kCycle, kCycle);
        table.Advance  (kCycle - 1, kCycle + kFrameCycles - 1);

        CheckLines (table, 0,  60,     kNew);
        CheckLines (table, 60, 61,     kOld);
        CheckLines (table, 61, kLines, kNew);
    }


    TEST_METHOD (TheSameState_IsIgnored)
    {
        ScanlineSwitchTable  table  = MakeAtFrameTop();
        uint32_t             before = 0;



        table.SetState (kNew, 100 * kLineCycles, 100 * kLineCycles);
        before = table.GetSignature();

        table.SetState (kNew, 150 * kLineCycles, 150 * kLineCycles);

        Assert::AreEqual (before, table.GetSignature(), L"no line was written");
        CheckLines (table, 100, 150, kOld);
    }


    //  The //c Plus's accelerator: an access can appear to be a few cycles
    //  earlier than the last one.
    TEST_METHOD (AnAccessAFewCyclesBack_WritesNoLine)
    {
        ScanlineSwitchTable  table = MakeAtFrameTop();



        table.SetState (kNew, 1000, 1000);
        table.Advance  (997, 997);

        CheckLines (table, 16, kLines, kOld);
    }


    TEST_METHOD (ARestartedCycleCount_CoversEveryLine)
    {
        ScanlineSwitchTable  table = MakeAtFrameTop();



        table.SetState (kNew, 1000, 1000);
        table.Advance  (1200, 5);

        CheckLines (table, 0, kLines, kNew);
    }


    TEST_METHOD (Signature_FollowsTheLines)
    {
        ScanlineSwitchTable  first  = MakeAtFrameTop();
        ScanlineSwitchTable  second = MakeAtFrameTop();
        ScanlineSwitchTable  same   = MakeAtFrameTop();
        uint32_t             plain  = first.GetSignature();



        MakeSplit (first,  100);
        MakeSplit (second, 101);
        MakeSplit (same,   100);

        Assert::AreNotEqual (plain,                 first.GetSignature(),  L"a split differs from one state");
        Assert::AreNotEqual (first.GetSignature(),  second.GetSignature(), L"a split that moved a line differs");
        Assert::AreEqual    (first.GetSignature(),  same.GetSignature(),   L"the same split has the same signature");
    }


    TEST_METHOD (ALoadedTable_HasTheSavedLinesAndFillsFromTheSavedPosition)
    {
        constexpr uint32_t   kSaved = 120 * kLineCycles;
        constexpr uint32_t   kLater = 150 * kLineCycles;
        ScanlineSwitchTable  source = MakeAtFrameTop();
        ScanlineSwitchTable  target;
        HRESULT              hr     = S_OK;



        source.SetState (kNew, 100 * kLineCycles, 100 * kLineCycles);
        source.Advance  (kSaved, kSaved);
        target.Reset    (kNew);

        hr = Load (target, Save (source));

        Assert::AreEqual (S_OK, hr);
        Assert::AreEqual (kNew, target.GetCurrentState());
        CheckLines (target, 0,   100,    kOld);
        CheckLines (target, 100, 120,    kNew);
        CheckLines (target, 120, kLines, kOld);

        target.Advance (kLater, kLater);

        CheckLines (target, 0,   100,    kOld);
        CheckLines (target, 100, 150,    kNew);
        CheckLines (target, 150, kLines, kOld);
    }


    TEST_METHOD (ADamagedTable_FailsToLoadAndChangesNothing)
    {
        constexpr size_t     kCurrentOffset = kLines;
        constexpr size_t     kCycleOffset   = kCurrentOffset + 2;      // after the current state and the has-time flag
        ScanlineSwitchTable  source         = MakeAtFrameTop();
        std::vector<Byte>    good;
        std::vector<Byte>    bytes;



        MakeSplit (source, 100);
        good = Save (source);

        bytes     = good;
        bytes[50] = 0x80;
        CheckRejected (bytes, L"a line");

        bytes                 = good;
        bytes[kCurrentOffset] = 0x80;
        CheckRejected (bytes, L"the current state");

        bytes                   = good;
        bytes[kCycleOffset]     = static_cast<Byte> (kFrameCycles & 0xFF);
        bytes[kCycleOffset + 1] = static_cast<Byte> (kFrameCycles >> 8);
        CheckRejected (bytes, L"the cycle in the frame");

        bytes = good;
        bytes.pop_back();
        CheckRejected (bytes, L"a missing byte");
    }


private:

    static constexpr Byte      kOld         = ScanlineSwitchTable::kAltCharSet;
    static constexpr Byte      kNew         = ScanlineSwitchTable::kGraphics;
    static constexpr int       kLines       = ScanlineSwitchTable::kLineCount;
    static constexpr uint32_t  kLineCycles  = 65;
    static constexpr uint32_t  kFrameCycles = 17030;
    static constexpr uint32_t  kDisplayEnd  = 192 * kLineCycles;


    static ScanlineSwitchTable MakeAtFrameTop()
    {
        ScanlineSwitchTable  table;



        table.Reset   (kOld);
        table.Advance (0, 0);

        return table;
    }


    static void MakeSplit (ScanlineSwitchTable & table, uint32_t line)
    {
        table.SetState (kNew, line * kLineCycles, line * kLineCycles);
        table.Advance  (kDisplayEnd, kDisplayEnd);
    }


    static std::vector<Byte> Save (const ScanlineSwitchTable & table)
    {
        StateWriter  writer;



        table.SaveState (writer);

        return writer.GetBytes();
    }


    static HRESULT Load (ScanlineSwitchTable & table, const std::vector<Byte> & bytes)
    {
        StateReader  reader (bytes);



        return table.LoadState (reader);
    }


    static void CheckRejected (const std::vector<Byte> & bytes, const wchar_t * damage)
    {
        ScanlineSwitchTable  table  = MakeAtFrameTop();
        std::vector<Byte>    before;
        HRESULT              hr     = S_OK;



        MakeSplit (table, 30);
        before = Save (table);

        hr = Load (table, bytes);

        Assert::AreEqual (HRESULT_FROM_WIN32 (ERROR_INVALID_DATA), hr, damage);
        Assert::IsTrue   (before == Save (table), damage);
    }


    static void CheckLines (const ScanlineSwitchTable & table, int firstLine, int endLine, Byte expected)
    {
        for (int line = firstLine; line < endLine; line++)
        {
            Assert::AreEqual (expected, table.GetLineState (line), std::format (L"line {}", line).c_str());
        }
    }
};