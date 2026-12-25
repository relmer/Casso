#include "Pch.h"

#include "TestMachine.h"
#include "Core/MemoryBus.h"
#include "Devices/RamDevice.h"
#include "Machines/Apple2/Common/Apple80ColTextMode.h"
#include "Machines/Apple2/Common/AppleDoubleHiResMode.h"
#include "Machines/Apple2/Common/AppleDoubleLoResMode.h"
#include "Machines/Apple2/Common/AppleHiResMode.h"
#include "Machines/Apple2/Common/AppleLoResMode.h"
#include "Machines/Apple2/Common/AppleTextMode.h"
#include "Machines/Apple2/Common/NtscColorTable.h"
#include "Machines/Apple2/Common/ScanlineSwitchTable.h"
#include "Video/VideoFrameComposer.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;

using Table = ScanlineSwitchTable;


//  One of every mode, with lo-res and hi-res twice.
static constexpr Byte  s_kEightBands[] =
{
    Table::k80Col,
    0,
    Table::kGraphics,
    Table::kGraphics | Table::k80Col | Table::kDoubleHires,
    Table::kGraphics | Table::kPage2,
    Table::kGraphics | Table::kHires,
    Table::kGraphics | Table::kHires | Table::kPage2,
    Table::kGraphics | Table::kHires | Table::k80Col | Table::kDoubleHires,
};





////////////////////////////////////////////////////////////////////////////////
//
//  VideoFrameComposerTests
//
//  A frame whose switches change partway down, compared with whole frames
//  drawn by each mode's Render. The //e is built and its switches written
//  with the cycle count moved between them. The CPU never runs.
//
////////////////////////////////////////////////////////////////////////////////

TEST_CLASS (VideoFrameComposerTests)
{
public:

    TEST_METHOD (EightBands_EachMatchTheirModesWholeFrame)
    {
        TestMachine  machine ("Apple2eEnhanced", TestMachine::Slots::Empty);
        Picture      actual;
        Picture      expected;
        Picture      previous;
        int          band = 0;



        FillScreens (machine);
        PlayBands  (machine, s_kEightBands);

        Assert::IsFalse (machine.GetScanlineSwitches().IsUniform());

        Compose (machine, actual);

        for (Byte state : s_kEightBands)
        {
            RenderWhole (machine, state, expected);
            CheckLines  (expected, actual, band * kBandLines, (band + 1) * kBandLines);

            Assert::IsFalse (band > 0 && AreLinesEqual (expected, previous, band * kBandLines, (band + 1) * kBandLines),
                             L"the band above has a different mode, or the comparison proves nothing");

            previous = expected;
            band++;
        }
    }


    TEST_METHOD (AfterASplitFrame_TheActiveModeIsTheLiveOne)
    {
        TestMachine  machine ("Apple2eEnhanced", TestMachine::Slots::Empty);
        Picture      actual;



        FillScreens (machine);
        PlayBands  (machine, s_kEightBands);
        Compose    (machine, actual);

        Assert::IsTrue (machine.GetRefs().activeVideoMode == machine.GetRefs().doubleHiRes);
        Assert::IsTrue (machine.GetSoftSwitchMirror().hiresMode);
    }


    TEST_METHOD (AChangeInVerticalBlanking_ShowsInTheNextFrame)
    {
        TestMachine  machine ("Apple2eEnhanced", TestMachine::Slots::Empty);
        Picture      actual;
        Picture      expected;



        FillScreens (machine);
        Advance    (machine, kFrameCycles + kDisplayCycles);
        SetSwitches (machine, Table::kGraphics);

        Compose     (machine, actual);
        RenderWhole (machine, 0, expected);
        Assert::IsTrue (machine.GetRefs().activeVideoMode == machine.GetRefs().text40, L"the frame was drawn as text");
        CheckLines  (expected, actual, 0, Table::kLineCount);

        Advance     (machine, kFrameCycles);
        Compose     (machine, actual);
        RenderWhole (machine, Table::kGraphics, expected);
        CheckLines  (expected, actual, 0, Table::kLineCount);
    }


    TEST_METHOD (OneState_MatchesTheModeAndItsMixedTextRows)
    {
        static constexpr Byte  kStates[] = { 0,
                                             Table::kPage2,
                                             Table::k80Col | Table::kAltCharSet,
                                             Table::kGraphics | Table::kMixed,
                                             Table::kGraphics | Table::kMixed | Table::k80Col,
                                             Table::kGraphics | Table::kMixed | Table::kHires | Table::kPage2 };

        constexpr int  kFirstTextRow = 20;
        constexpr int  kEndTextRow   = 24;

        TestMachine  machine ("Apple2eEnhanced", TestMachine::Slots::Empty);
        Picture      actual;
        Picture      expected;



        FillScreens (machine);

        for (Byte state : kStates)
        {
            SetSwitches (machine, state);
            Advance     (machine, 2 * kFrameCycles);
            Compose     (machine, actual);

            Assert::IsTrue (machine.GetScanlineSwitches().IsUniform());

            RenderWhole (machine, state, expected);

            if ((state & Table::kMixed) != 0 && (state & Table::k80Col) != 0)
            {
                machine.GetRefs().text80->RenderRowRange (kFirstTextRow, kEndTextRow, nullptr, expected.data(), kWidth, kHeight);
            }
            else if ((state & Table::kMixed) != 0)
            {
                machine.GetRefs().text40->SetPage2       ((state & Table::kPage2) != 0);
                machine.GetRefs().text40->RenderRowRange (kFirstTextRow, kEndTextRow, nullptr, expected.data(), kWidth, kHeight);
            }

            CheckLines (expected, actual, 0, Table::kLineCount);
        }
    }


    TEST_METHOD (MixedGraphicsInASplitFrame_ShowsTextFromLine160)
    {
        constexpr Byte  kMixedHires = Table::kGraphics | Table::kMixed | Table::kHires;

        TestMachine  machine ("Apple2eEnhanced", TestMachine::Slots::Empty);
        Picture      actual;
        Picture      lores;
        Picture      hires;
        Picture      text;



        FillScreens (machine);
        PlaySplit   (machine, Table::kGraphics, kMixedHires, 64);
        Compose     (machine, actual);
        RenderWhole (machine, Table::kGraphics,                 lores);
        RenderWhole (machine, Table::kGraphics | Table::kHires, hires);
        RenderWhole (machine, 0,                                text);

        CheckLines (lores, actual, 0,   64);
        CheckLines (hires, actual, 64,  160);
        CheckLines (text,  actual, 160, Table::kLineCount);
    }


    TEST_METHOD (ASplitInsideACharacterRow_CutsTheGlyphs)
    {
        constexpr int  kSplitLine = 101;

        TestMachine  machine ("Apple2eEnhanced", TestMachine::Slots::Empty);
        Picture      actual;
        Picture      text40;
        Picture      text80;



        FillScreens (machine);
        PlaySplit   (machine, 0, Table::k80Col, kSplitLine);
        Compose     (machine, actual);
        RenderWhole (machine, 0,             text40);
        RenderWhole (machine, Table::k80Col, text80);

        CheckLines (text40, actual, 0,          kSplitLine);
        CheckLines (text80, actual, kSplitLine, Table::kLineCount);
    }


    //  The text modes skip a row that is the same as the last frame's, which
    //  is wrong after a frame that had another mode over it.
    TEST_METHOD (TextAfterASplitFrame_IsDrawnInFull)
    {
        TestMachine  machine ("Apple2eEnhanced", TestMachine::Slots::Empty);
        Picture      actual;
        Picture      expected;



        FillScreens (machine);
        Advance    (machine, kFrameCycles);
        Compose    (machine, actual);

        PlaySplit  (machine, 0, Table::kGraphics, 96);
        Compose    (machine, actual);

        Advance     (machine, kFrameCycles - kDisplayCycles);
        SetSwitches (machine, 0);
        Advance     (machine, 2 * kFrameCycles);
        Compose     (machine, actual);

        RenderWhole (machine, 0, expected);
        CheckLines  (expected, actual, 0, Table::kLineCount);
    }


    TEST_METHOD (DoubleLoRes_NeedsAn3Off)
    {
        TestMachine       machine ("Apple2eEnhanced", TestMachine::Slots::Empty);
        MachineBuilder  & builder = machine.GetBuilder();



        Assert::IsTrue (builder.PrepareVideoMode (Table::kGraphics | Table::k80Col | Table::kDoubleHires) == machine.GetRefs().doubleLoRes);
        Assert::IsTrue (builder.PrepareVideoMode (Table::kGraphics | Table::k80Col)                       == machine.GetRefs().loRes);
        Assert::IsTrue (builder.PrepareVideoMode (Table::kGraphics | Table::kDoubleHires)                 == machine.GetRefs().loRes);
    }


    //  Main nibbles are color numbers, and aux nibbles are color numbers
    //  rotated right one bit.
    TEST_METHOD (DoubleLoRes_ShowsTheColorsOfBothBanks)
    {
        constexpr Word  kSecondByte = 0x0401;
        constexpr int   kColumn     = 7;
        constexpr int   kHighBlock  = 4;

        MemoryBus             bus;
        std::vector<Byte>     mainRam (0x10000);
        std::vector<Byte>     auxRam  (0x10000);
        Picture               picture (kPixelCount);
        AppleDoubleLoResMode  mode (bus);



        mainRam[0x0400]      = 0x91;
        auxRam[0x0400]       = 0xC8;
        mainRam[kSecondByte] = 0xF2;
        auxRam[kSecondByte]  = 0x31;

        mode.SetMainMemory (mainRam.data());
        mode.SetAuxMemory  (auxRam.data());
        mode.Render        (nullptr, picture.data(), kWidth, kHeight);

        CheckBlock (picture, 0 * kColumn, 0,          kAppleColors[1]);    // aux $8
        CheckBlock (picture, 1 * kColumn, 0,          kAppleColors[1]);    // main $1
        CheckBlock (picture, 2 * kColumn, 0,          kAppleColors[2]);    // aux $1
        CheckBlock (picture, 3 * kColumn, 0,          kAppleColors[2]);    // main $2
        CheckBlock (picture, 0 * kColumn, kHighBlock, kAppleColors[9]);    // aux $C
        CheckBlock (picture, 1 * kColumn, kHighBlock, kAppleColors[9]);    // main $9
        CheckBlock (picture, 2 * kColumn, kHighBlock, kAppleColors[6]);    // aux $3
        CheckBlock (picture, 3 * kColumn, kHighBlock, kAppleColors[15]);   // main $F
    }


    //  Not a pass or fail: the cost of a frame and of a switch access,
    //  written to the test log.
    TEST_METHOD (ComposeCostIsMeasured)
    {
        constexpr int  kFrames = 10;
        constexpr int  kCalls  = 100'000;

        TestMachine          machine ("Apple2eEnhanced", TestMachine::Slots::Empty);
        Picture              picture;
        ScanlineSwitchTable  table;
        double               textMs    = 0.0;
        double               hiresMs   = 0.0;
        double               bandsMs   = 0.0;
        double               changeMs  = 0.0;
        double               sameMs    = 0.0;
        uint64_t             cycle     = 0;
        uint32_t             signature = 0;



        FillScreens (machine);
        Advance    (machine, kFrameCycles);
        Compose    (machine, picture);
        textMs = TimeMs ([&] { for (int i = 0; i < kFrames; i++) { Compose (machine, picture); } }) / kFrames;

        SetSwitches (machine, Table::kGraphics | Table::kHires);
        Advance     (machine, 2 * kFrameCycles);
        hiresMs = TimeMs ([&] { for (int i = 0; i < kFrames; i++) { Compose (machine, picture); } }) / kFrames;

        AdvanceToFrameTop (machine);
        PlayBands         (machine, s_kEightBands);
        bandsMs = TimeMs ([&] { for (int i = 0; i < kFrames; i++) { Compose (machine, picture); } }) / kFrames;

        changeMs = TimeMs ([&]
        {
            for (int i = 0; i < kCalls; i++)
            {
                cycle += kLineCycles;
                table.SetState (static_cast<Byte> (1 + (i & 1)), static_cast<uint32_t> (cycle % kFrameCycles), cycle);
            }
        });

        signature = table.GetSignature();

        sameMs = TimeMs ([&]
        {
            for (int i = 0; i < kCalls; i++)
            {
                cycle += kLineCycles;
                table.SetState (table.GetCurrentState(), static_cast<uint32_t> (cycle % kFrameCycles), cycle);
            }
        });

        Assert::AreEqual (signature, table.GetSignature());

        Logger::WriteMessage (std::format ("video frame: steady text {:.3f} ms, hi-res {:.3f} ms, eight bands {:.3f} ms; "
                                           "a switch change {:.1f} ns, no change {:.1f} ns\n",
                                           textMs, hiresMs, bandsMs, changeMs * 1e6 / kCalls, sameMs * 1e6 / kCalls).c_str());
    }


private:

    using Picture = std::vector<uint32_t>;

    static constexpr int       kWidth         = 560;
    static constexpr int       kHeight        = 384;
    static constexpr size_t    kPixelCount    = static_cast<size_t> (kWidth) * kHeight;
    static constexpr int       kBandLines     = 24;
    static constexpr uint32_t  kLineCycles    = 65;
    static constexpr uint32_t  kFrameCycles   = 17030;
    static constexpr uint32_t  kDisplayCycles = 192 * kLineCycles;


    template <typename Work>
    static double TimeMs (Work work)
    {
        LARGE_INTEGER  start = {};
        LARGE_INTEGER  end   = {};
        LARGE_INTEGER  freq  = {};



        QueryPerformanceFrequency (&freq);
        QueryPerformanceCounter   (&start);
        work();
        QueryPerformanceCounter   (&end);

        return (double) (end.QuadPart - start.QuadPart) * 1000.0 / (double) freq.QuadPart;
    }


    //  The text and hi-res pages of both banks, with no two rows alike.
    static void FillScreens (TestMachine & machine)
    {
        constexpr size_t    kFirst      = 0x0400;
        constexpr size_t    kEnd        = 0x6000;
        constexpr uint32_t  kMultiplier = 1103515245u;
        constexpr uint32_t  kIncrement  = 12345u;
        constexpr int       kMainShift  = 16;
        constexpr int       kAuxShift   = 24;

        Byte      * mainRam = machine.GetRefs().mainRamDev->GetData();
        Byte      * auxRam  = machine.GetMmu()->GetAuxBuffer();
        uint32_t    value   = 1;



        for (size_t address = kFirst; address < kEnd; address++)
        {
            value            = value * kMultiplier + kIncrement;
            mainRam[address] = static_cast<Byte> (value >> kMainShift);
            auxRam[address]  = static_cast<Byte> (value >> kAuxShift);
        }
    }


    static void Advance (TestMachine & machine, uint32_t cycles)
    {
        constexpr uint32_t  kLargest = 200;



        while (cycles > 0)
        {
            Byte  step = static_cast<Byte> (std::min (cycles, kLargest));

            machine.GetCpu()->AddCycles (step);
            cycles -= step;
        }
    }


    static void AdvanceToFrameTop (TestMachine & machine)
    {
        Advance (machine, (kFrameCycles - machine.GetVideoTiming()->GetCycleInFrame()) % kFrameCycles);
    }


    static void SetSwitches (TestMachine & machine, Byte state)
    {
        MemoryBus  & bus = machine.GetMemoryBus();



        bus.WriteByte ((state & Table::kGraphics)    != 0 ? 0xC050 : 0xC051, 0);
        bus.WriteByte ((state & Table::kMixed)       != 0 ? 0xC053 : 0xC052, 0);
        bus.WriteByte ((state & Table::kPage2)       != 0 ? 0xC055 : 0xC054, 0);
        bus.WriteByte ((state & Table::kHires)       != 0 ? 0xC057 : 0xC056, 0);
        bus.WriteByte ((state & Table::k80Col)       != 0 ? 0xC00D : 0xC00C, 0);
        bus.WriteByte ((state & Table::kDoubleHires) != 0 ? 0xC05E : 0xC05F, 0);
        bus.WriteByte ((state & Table::kAltCharSet)  != 0 ? 0xC00F : 0xC00E, 0);

        Assert::AreEqual (state, machine.GetScanlineSwitches().GetCurrentState(), L"the switches reached the table");
    }


    //  From the top of a frame to the end of its display.
    static void PlayBands (TestMachine & machine, std::span<const Byte> bands)
    {
        Assert::AreEqual (0u, machine.GetVideoTiming()->GetCycleInFrame(), L"at the top of a frame");

        for (Byte state : bands)
        {
            SetSwitches (machine, state);
            Advance     (machine, kBandLines * kLineCycles);
        }
    }


    static void PlaySplit (TestMachine & machine, Byte upper, Byte lower, uint32_t splitLine)
    {
        AdvanceToFrameTop (machine);
        SetSwitches       (machine, upper);
        Advance           (machine, splitLine * kLineCycles);
        SetSwitches       (machine, lower);
        Advance           (machine, kDisplayCycles - splitLine * kLineCycles);
    }


    static void Compose (TestMachine & machine, Picture & picture)
    {
        picture.resize (kPixelCount);
        VideoFrameComposer::Compose (machine, machine.GetBuilder(), picture.data(), kWidth, kHeight);
    }


    //  The mode's full-frame Render, with no mixed-mode text.
    static void RenderWhole (TestMachine & machine, Byte state, Picture & picture)
    {
        picture.assign (kPixelCount, 0);

        machine.GetRefs().text40->InvalidateCache();
        machine.GetRefs().text80->InvalidateCache();
        machine.GetBuilder().PrepareVideoMode (state)->Render (nullptr, picture.data(), kWidth, kHeight);
        machine.GetRefs().text40->InvalidateCache();
        machine.GetRefs().text80->InvalidateCache();
    }


    static bool AreLinesEqual (const Picture & expected, const Picture & actual, int firstLine, int endLine)
    {
        size_t  first = static_cast<size_t> (firstLine) * 2 * kWidth;
        size_t  end   = static_cast<size_t> (endLine)   * 2 * kWidth;



        return std::equal (expected.begin() + first, expected.begin() + end, actual.begin() + first);
    }


    static void CheckLines (const Picture & expected, const Picture & actual, int firstLine, int endLine)
    {
        for (int line = firstLine; line < endLine; line++)
        {
            Assert::IsTrue (AreLinesEqual (expected, actual, line, line + 1), std::format (L"line {}", line).c_str());
        }
    }


    //  A block is 7 pixels wide and 4 lines high.
    static void CheckBlock (const Picture & picture, int left, int line, uint32_t color)
    {
        constexpr int  kBlockWidth = 7;
        constexpr int  kBlockRows  = 8;



        for (int y = line * 2; y < line * 2 + kBlockRows; y++)
        {
            for (int x = left; x < left + kBlockWidth; x++)
            {
                Assert::AreEqual (color, picture[static_cast<size_t> (y) * kWidth + x], std::format (L"pixel {}, {}", x, y).c_str());
            }
        }
    }
};