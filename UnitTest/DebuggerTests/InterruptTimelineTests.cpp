#include "Pch.h"

#include "Ui/Debugger/Panes/InterruptLanes.h"
#include "Ui/Debugger/Panes/InterruptTimeline.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





////////////////////////////////////////////////////////////////////////////////
//
//  InterruptTimelineTests
//
//  An interrupt's parts and its lanes, from the log's entries.
//
////////////////////////////////////////////////////////////////////////////////

TEST_CLASS (InterruptTimelineTests)
{
    using Rows = std::vector<IoLogRow>;

    static constexpr Byte  kTimer  = (Byte) IrqDevice::Mockingboard;
    static constexpr Byte  kVbl    = (Byte) IrqDevice::MouseVbl;
    static constexpr Word  kVector = 0x6000;


    static IoLogRow  Row (uint64_t position, const IoEvent & event, DebugLogRowKind kind = DebugLogRowKind::Event)
    {
        return { .kind = kind, .position = position, .cycle = event.cycle, .event = event };
    }


    //  The entries in order, each at the next position.
    static Rows  MakeRows (std::initializer_list<IoEvent> events)
    {
        Rows  rows;



        for (const IoEvent & event : events)
        {
            rows.push_back (Row (rows.size() + 1, event));
        }

        return rows;
    }


    static InterruptTimeline  Build (const Rows & rows)
    {
        InterruptTimeline  timeline;



        for (size_t i = 0; i < rows.size(); i++)
        {
            if (rows[i].kind == DebugLogRowKind::Event)
            {
                (void) timeline.Add (rows, i);
            }
            else
            {
                timeline.Break();
            }
        }

        return timeline;
    }


    static IoEvent  Request (uint64_t cycle, Byte device = kTimer) { return { .cycle = cycle, .kind = IoEventKind::InterruptOn,  .chip = device }; }
    static IoEvent  End     (uint64_t cycle, Byte device = kTimer) { return { .cycle = cycle, .kind = IoEventKind::InterruptOff, .chip = device }; }
    static IoEvent  Mask    (uint64_t cycle, bool isDisabled)      { return { .cycle = cycle, .kind = IoEventKind::InterruptMask, .control = (Byte) (isDisabled ? 0 : 1), .lines = (Byte) (isDisabled ? 1 : 0) }; }
    static IoEvent  Return  (uint64_t cycle, Byte sp, uint16_t stack = 0) { return { .cycle = cycle, .kind = IoEventKind::InterruptReturn, .reg = sp, .control = 1, .length = stack }; }


    static IoEvent  Irq (uint64_t cycle, Byte sp, Byte count = 1)
    {
        return { .cycle = cycle, .kind = IoEventKind::InterruptTaken, .turnedOn = kVector, .chip = count, .reg = sp, .lines = 1 };
    }


    static const CommLane &  GetLane (const std::vector<CommLane> & lanes, const wchar_t * name)
    {
        std::vector<CommLane>::const_iterator  found = std::ranges::find (lanes, name, &CommLane::name);



        Assert::IsTrue (found != lanes.end(), name);
        return *found;
    }


    static std::vector<CommLane>  MakeLanes (const Rows & rows, uint64_t first, uint64_t last)
    {
        std::vector<CommLane>  lanes;



        InterruptLanes::Build (rows, Build (rows), UINT64_MAX, first, last, lanes);
        return lanes;
    }


    static std::wstring  GetNoteAt (const CommLane & lane, uint64_t cycle)
    {
        const CommSegment  * segment = CommGraph::FindSegment (lane, cycle);



        return (segment != nullptr) ? segment->note : lane.restNote;
    }


public:

    TEST_METHOD (AnInterruptsPartsAreMeasuredFromTheHandlersFirstInstruction)
    {
        InterruptTimeline  timeline = Build (MakeRows ({ Request (1000), Irq (1005, 0xF0), End (1050), Return (1094, 0xF0, 9) }));
        InterruptRequest   request  = timeline.GetRequests()[0];



        Assert::AreEqual ((uint64_t) 12, *timeline.GetLatency (request));
        Assert::AreEqual ((uint64_t) 38, *timeline.GetAcknowledged (request));
        Assert::AreEqual ((uint64_t) 88, *InterruptTimeline::GetHandlerTime (*timeline.GetService (request)));
    }


    TEST_METHOD (TheRomsPartEndsAtItsJumpToTheHandler)
    {
        IoEvent  irq  = Irq (1005, 0xF0);
        IoEvent  jump = { .cycle = 1060, .kind = IoEventKind::InterruptHandler, .address = 0x0300, .length = 5 };



        irq.turnedOn  = 0xFA40;
        irq.turnedOff = 0x0300;

        InterruptTimeline  waiting = Build (MakeRows ({ Request (1000), irq }));
        InterruptTimeline  jumped  = Build (MakeRows ({ Request (1000), irq, jump }));

        Assert::IsFalse  (waiting.GetLatency (waiting.GetRequests()[0]).has_value(), L"the ROM hasn't jumped to the handler");
        Assert::AreEqual ((uint64_t) 65, *jumped.GetLatency (jumped.GetRequests()[0]));
    }


    //  The ROM's jump has the ROM's bytes on the stack, and the handler's RTI
    //  returns to the ROM.
    TEST_METHOD (TheHandlersTimeEndsAtItsRtiToTheRom)
    {
        Rows                      rows = MakeRows ({ Request (1000), Irq (1005, 0xF0), End (1063), Return (1064, 0xE9), Return (1200, 0xF0) });
        InterruptTimeline         timeline;
        InterruptTimeline::Added  added;



        rows.insert (rows.begin() + 2, Row (2, { .cycle = 1055, .kind = IoEventKind::InterruptHandler, .address = 0x0300, .reg = 0xE6, .length = 5 }));
        rows[1].event.turnedOn  = 0xFA40;
        rows[1].event.turnedOff = 0x0300;

        for (size_t i = 0; i + 1 < rows.size(); i++)
        {
            added = timeline.Add (rows, i);
        }

        Assert::AreEqual ((size_t) 0, added.first, L"the request's row changed");
        Assert::AreEqual ((uint64_t) 3,  *timeline.GetAcknowledged (timeline.GetRequests()[0]));
        Assert::AreEqual ((uint64_t) 10, *InterruptTimeline::GetHandlerTime (timeline.GetServices()[0]));
        Assert::IsFalse  (timeline.GetServices()[0].returned.has_value());

        (void) timeline.Add (rows, rows.size() - 1);

        Assert::AreEqual ((uint64_t) 10,   *InterruptTimeline::GetHandlerTime (timeline.GetServices()[0]));
        Assert::AreEqual ((uint64_t) 136,  InterruptTimeline::GetExitCycles   (timeline.GetServices()[0]));
        Assert::AreEqual ((uint64_t) 1206, *timeline.GetServices()[0].returned);

        const std::vector<CommLane>  lanes   = MakeLanes (rows, 1000, 1300);
        const CommLane             & handler = GetLane (lanes, L"In handler");

        Assert::AreEqual (std::wstring (L"IRQ at $0000, in the ROM before the handler at $0300"), GetNoteAt (handler, 1030));
        Assert::IsTrue   (GetNoteAt (handler, 1065).ends_with (L"9.8 microseconds"));
        Assert::AreEqual (std::wstring (L"IRQ at $0000, in the ROM after the handler at $0300"),  GetNoteAt (handler, 1150));
        Assert::AreEqual (CommGraph::FindSegment (handler, 1030)->argb, CommGraph::FindSegment (handler, 1150)->argb);
    }


    TEST_METHOD (ALongTimeIsInMilliseconds)
    {
        Assert::AreEqual (std::wstring (L"1 cycle, 1.0 microseconds"),   InterruptTimeline::FormatCycles (1));
        Assert::AreEqual (std::wstring (L"26 cycles, 25.5 microseconds"), InterruptTimeline::FormatCycles (26));
        Assert::AreEqual (std::wstring (L"65,536 cycles, 64.2 ms"),       InterruptTimeline::FormatCycles (65'536));
    }


    TEST_METHOD (AnRtiInsideAHandlerDoesNotEndIt)
    {
        InterruptTimeline  timeline = Build (MakeRows ({ Request (1000), Irq (1005, 0xF0), Return (1050, 0xED), Return (1100, 0xF0) }));



        Assert::AreEqual ((uint64_t) 1106, *timeline.GetServices()[0].returned);
    }


    TEST_METHOD (ANestedHandlerIsOneLevelDeeper)
    {
        IoEvent            nmi      = Irq (1040, 0xE8);
        InterruptTimeline  timeline;



        nmi.value = 1;
        timeline  = Build (MakeRows ({ Request (1000), Irq (1005, 0xF0), nmi, Return (1060, 0xE8), Return (1100, 0xF0) }));

        Assert::AreEqual (2, timeline.GetServices()[1].depth);
        Assert::AreEqual ((uint64_t) 1066, *timeline.GetServices()[1].returned);
        Assert::AreEqual ((uint64_t) 1106, *timeline.GetServices()[0].returned);
    }


    TEST_METHOD (AHandlerWhoseReturnAddressIsGoneEndsAtTheNextInterrupt)
    {
        InterruptTimeline  timeline = Build (MakeRows ({ Request (1000), Irq (1005, 0xE0), End (1010), Request (2000), Irq (2005, 0xF0) }));



        Assert::IsFalse  (timeline.GetServices()[0].returned.has_value());
        Assert::AreEqual ((uint64_t) 2005, *timeline.GetServices()[0].abandoned);
        Assert::AreEqual (1, timeline.GetServices()[1].depth);
    }


    TEST_METHOD (OneIrqIsForEveryRequestThatIsOn)
    {
        Rows                      rows     = MakeRows ({ Request (1000), Request (1002, kVbl), Irq (1005, 0xF0) });
        InterruptTimeline         timeline;
        InterruptTimeline::Added  added;



        (void) timeline.Add (rows, 0);
        (void) timeline.Add (rows, 1);
        added = timeline.Add (rows, 2);

        Assert::AreEqual ((size_t) 0, added.first);
        Assert::IsTrue   (added.others == std::vector<size_t> { 1 }, L"the other request's row changed too");
        Assert::AreEqual ((uint64_t) 10, *timeline.GetLatency (timeline.GetRequests()[1]));
    }


    TEST_METHOD (TheCyclesWithInterruptsDisabledAreCounted)
    {
        InterruptTimeline  timeline = Build (MakeRows ({ Mask (1000, true), Mask (1300, false), Mask (2000, true) }));



        Assert::AreEqual ((uint64_t) 300, timeline.GetDisabledCycles (900, 1900));
        Assert::AreEqual ((uint64_t) 100, timeline.GetDisabledCycles (1100, 1200));
        Assert::AreEqual ((uint64_t) 200, timeline.GetDisabledCycles (1200, 2100));
    }


    TEST_METHOD (TheFirstEntryAfterAResetHasTheMaskSinceTheReset)
    {
        Rows               rows     = { Row (1, { .cycle = 500 }, DebugLogRowKind::Reset), Row (2, Request (800)), Row (3, Mask (1000, false)) };
        InterruptTimeline  timeline = Build (rows);



        Assert::AreEqual ((size_t) 1, timeline.GetDisabled().size());
        Assert::AreEqual ((uint64_t) 500,  timeline.GetDisabled()[0].first);
        Assert::AreEqual ((uint64_t) 1000, *timeline.GetDisabled()[0].last);
    }


    TEST_METHOD (AnIrqThatWaitsForCliHasItsOwnColorInTheMaskLane)
    {
        std::vector<CommLane>  lanes = MakeLanes (MakeRows ({ Mask (1000, true), Request (1100), Mask (1300, false), Irq (1302, 0xF0) }), 900, 1400);
        const CommLane       & mask  = GetLane (lanes, L"Interrupts disabled");



        Assert::AreEqual (std::wstring (L"enabled"),                 GetNoteAt (mask, 950));
        Assert::AreEqual (std::wstring (L"disabled"),                GetNoteAt (mask, 1050));
        Assert::AreEqual (std::wstring (L"disabled, IRQ pending"),   GetNoteAt (mask, 1200));
        Assert::AreEqual (0u,                                       CommGraph::FindSegment (mask, 1050)->argb);
        Assert::AreNotEqual (0u,                                    CommGraph::FindSegment (mask, 1200)->argb);
    }


    TEST_METHOD (TheHandlerLaneIsAsHighAsTheHandlersAreDeep)
    {
        IoEvent                nmi = Irq (1040, 0xE8);
        std::vector<CommLane>  lanes;



        nmi.value = 1;
        lanes     = MakeLanes (MakeRows ({ Request (1000), Irq (1005, 0xF0), nmi, Return (1060, 0xE8), Return (1100, 0xF0) }), 1000, 1200);

        const CommLane  & handler = GetLane (lanes, L"In handler");

        Assert::AreEqual (2, handler.maxLevel);
        Assert::AreEqual (1, CommGraph::FindSegment (handler, 1020)->level);
        Assert::AreEqual (2, CommGraph::FindSegment (handler, 1050)->level);
        Assert::AreEqual (1, CommGraph::FindSegment (handler, 1080)->level, L"the IRQ's handler goes on after the NMI's");
        Assert::IsNull   (CommGraph::FindSegment (handler, 1150));
        Assert::AreEqual (std::wstring (L"In handler 50.5%"), handler.label);
    }


    //  Each level lasts until the next interrupt, and the lane's height is
    //  from the least latency to the most.
    TEST_METHOD (TheLatencyLaneHasEachInterruptsLatency)
    {
        std::vector<CommLane>  lanes = MakeLanes (MakeRows ({ Request (1000), Irq (1005, 0xF0), End (1020), Return (1030, 0xF0),
                                                              Request (2000), Irq (2025, 0xF0), End (2040), Return (2050, 0xF0),
                                                              Request (3000), Irq (3005, 0xF0), End (3020), Return (3030, 0xF0) }), 900, 3400);
        const CommLane       & latency = GetLane (lanes, L"Latency");



        Assert::AreEqual (std::wstring (L"Latency 12-32"), latency.label);
        Assert::AreEqual ((size_t) 3, latency.segments.size());
        Assert::IsNull   (CommGraph::FindSegment (latency, 1005), L"none before the first");
        Assert::IsTrue   (GetNoteAt (latency, 1500).ends_with (L", 12 cycles, 11.8 microseconds"));
        Assert::IsTrue   (GetNoteAt (latency, 2500).ends_with (L", 32 cycles, 31.4 microseconds"));
        Assert::IsTrue   (CommGraph::FindSegment (latency, 1500)->level == CommGraph::FindSegment (latency, 3100)->level);
        Assert::IsTrue   (CommGraph::FindSegment (latency, 1500)->level * 2 < CommGraph::FindSegment (latency, 2500)->level);
        Assert::IsTrue   (CommGraph::FindSegment (latency, 2500)->level < latency.maxLevel);
    }


    TEST_METHOD (TheWarningsLaneHasWhatCanBeAMistake)
    {
        IoEvent                unclaimed = Irq (3000, 0xF0, 0);
        IoEvent                memory    = Irq (4000, 0xF0);
        IoEvent                missed    = { .cycle = 5000, .kind = IoEventKind::InterruptMissed, .chip = kTimer };
        IoEvent                end       = End (5100);
        std::vector<CommLane>  lanes;



        memory.length = IoEventLog::kMapAltZp;
        end.length    = 3;

        lanes = MakeLanes (MakeRows ({ Request (1000), Irq (1005, 0xF0), Return (1100, 0xF0), Irq (1106, 0xF0), End (1150), Return (1200, 0xF0),
                                       unclaimed, Return (3050, 0xF0), memory, Return (4050, 0xF0), Request (4500), missed, end }), 1000, 6000);

        const CommLane  & warnings = GetLane (lanes, L"Warnings");

        Assert::AreEqual ((size_t) 4, warnings.segments.size());
        Assert::IsTrue   (GetNoteAt (warnings, 1106).contains (L"handler returned without clearing the request"));
        Assert::IsTrue   (GetNoteAt (warnings, 3000).contains (L"spurious IRQ"));
        Assert::IsTrue   (GetNoteAt (warnings, 4000).contains (L"(ALTZP)"));
        Assert::AreEqual (std::wstring (L"3 missed timer ticks"), GetNoteAt (warnings, 5000));
    }


    //  The two devices have a request at once, and each handler ends one.
    TEST_METHOD (TwoDevicesOneAfterTheOtherAreNoWarning)
    {
        std::vector<CommLane>  lanes = MakeLanes (MakeRows ({ Request (1000), Request (1001, kVbl), Irq (1005, 0xF0), End (1050), Return (1100, 0xF0),
                                                              Irq (1106, 0xF0), End (1150, kVbl), Return (1200, 0xF0) }), 1000, 2000);



        Assert::IsTrue (GetLane (lanes, L"Warnings").segments.empty());
    }


    TEST_METHOD (ABrkAndAResetAreMarkedOnceTheLogHasOne)
    {
        Rows  rows = MakeRows ({ Request (1000) });



        Assert::IsFalse (std::ranges::contains (MakeLanes (rows, 900, 2000), std::wstring (L"BRK and reset"), &CommLane::name));

        rows.push_back (Row (2, { .cycle = 1500, .kind = IoEventKind::InterruptBreak, .address = 0x0812, .turnedOn = kVector, .reg = 0xF0, .lines = 1 }));
        rows.push_back (Row (3, { .cycle = 1800 }, DebugLogRowKind::Reset));

        Assert::AreEqual (std::wstring (L"BRK at $0812"), GetNoteAt (GetLane (MakeLanes (rows, 900, 2000), L"BRK and reset"), 1500));
        Assert::AreEqual (std::wstring (L"reset"),        GetNoteAt (GetLane (MakeLanes (rows, 900, 2000), L"BRK and reset"), 1800));
    }
};
