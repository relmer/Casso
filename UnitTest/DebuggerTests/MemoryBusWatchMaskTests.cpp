#include "Pch.h"

#include "Core/IWatchSink.h"
#include "Core/MemoryBus.h"
#include "Core/MemoryBusCpu.h"
#include "Core/MemoryDevice.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





////////////////////////////////////////////////////////////////////////////////
//
//  MemoryBusWatchMaskTests
//
//  The bus's per-page watch mask. A watched page is published as null so the
//  CPU's inline read falls through to the bus, the MMU's pointer is kept in a
//  shadow table, and every access to the page reaches the watch sink.
//
////////////////////////////////////////////////////////////////////////////////

namespace DebuggerTests
{
    TEST_CLASS (MemoryBusWatchMaskTests)
    {
    public:

        struct Access
        {
            Word                 address;
            Byte                 value;
            BusAccess            access;
            std::optional<Byte>  previous;
        };

        class RecordingSink : public IWatchSink
        {
        public:
            std::vector<Access> accesses;

            void OnWatchedAccess (Word address, Byte value, BusAccess access, std::optional<Byte> previous) override
            {
                accesses.push_back ({ address, value, access, previous });
            }
        };

        class CountingDevice : public MemoryDevice
        {
        public:
            int   reads  = 0;
            int   writes = 0;
            Word  end    = 0xC0FF;

            Byte Read  (Word) override        { ++reads; return 0x5A; }
            void Write (Word, Byte) override  { ++writes; }
            Word GetStart() const override    { return 0xC000; }
            Word GetEnd() const override      { return end; }
            void Reset() override             {}
        };

        class CountingIoSink : public IIoAccessSink
        {
        public:
            int  reads  = 0;
            int  writes = 0;

            void OnIoAccess (Word, Byte, bool isWrite) override { (isWrite ? writes : reads)++; }
        };

        static constexpr int  kPageSize = 0x100;



        TEST_METHOD (EmptyMask_PublishesPointers)
        {
            MemoryBus          bus;
            std::vector<Byte>  page (kPageSize, 0);



            bus.SetReadPage  (0x03, page.data());
            bus.SetWritePage (0x03, page.data());

            Assert::IsTrue (bus.GetReadPageTable()[0x03] == page.data());
            Assert::IsTrue (bus.GetReadPage  (0x0300)    == page.data());
            Assert::IsTrue (bus.GetWritePage (0x0300)    == page.data());
        }



        TEST_METHOD (WatchedPage_PublishesNull_KeepsShadow)
        {
            MemoryBus          bus;
            std::vector<Byte>  first  (kPageSize, 0);
            std::vector<Byte>  second (kPageSize, 0);



            bus.SetReadPage    (0x03, first.data());
            bus.SetWritePage   (0x03, first.data());
            bus.SetWatchedPage (0x03, true);

            Assert::IsTrue (bus.GetReadPageTable()[0x03]   == nullptr);
            Assert::IsTrue (bus.GetWritePage (0x0300)      == nullptr);
            Assert::IsTrue (bus.GetShadowReadPage (0x0300) == first.data());

            bus.SetReadPage  (0x03, second.data());
            bus.SetWritePage (0x03, second.data());

            Assert::IsTrue (bus.GetReadPageTable()[0x03]    == nullptr);
            Assert::IsTrue (bus.GetShadowReadPage  (0x0300) == second.data());
            Assert::IsTrue (bus.GetShadowWritePage (0x0300) == second.data());

            bus.SetWatchedPage (0x03, false);

            Assert::IsTrue (bus.GetReadPageTable()[0x03] == second.data());
            Assert::IsTrue (bus.GetWritePage (0x0300)    == second.data());
        }



        TEST_METHOD (WatchedPage_ReadsAndWritesThroughSlowPath)
        {
            MemoryBus          bus;
            RecordingSink      sink;
            std::vector<Byte>  page (kPageSize, 0);



            page[0x10] = 0x77;
            bus.SetReadPage    (0x03, page.data());
            bus.SetWritePage   (0x03, page.data());
            bus.SetWatchSink   (&sink);
            bus.SetWatchedPage (0x03, true);

            Assert::AreEqual ((Byte) 0x77, bus.ReadByte (0x0310));
            bus.WriteByte (0x0311, 0x99);
            Assert::AreEqual ((Byte) 0x99, page[0x11]);

            Assert::AreEqual ((size_t) 2,        sink.accesses.size());
            Assert::AreEqual ((Word) 0x0310,     sink.accesses[0].address);
            Assert::AreEqual ((Byte) 0x77,       sink.accesses[0].value);
            Assert::IsTrue   (sink.accesses[0].access == BusAccess::Read);
            Assert::AreEqual ((Word) 0x0311,     sink.accesses[1].address);
            Assert::AreEqual ((Byte) 0x99,       sink.accesses[1].value);
            Assert::IsTrue   (sink.accesses[1].access == BusAccess::Write);
        }



        TEST_METHOD (WatchedWrite_ReportsReplacedByte_MemoryOnly)
        {
            MemoryBus          bus;
            RecordingSink      sink;
            CountingDevice     device;
            std::vector<Byte>  page (kPageSize, 0);



            page[0x20] = 0xA0;
            bus.SetReadPage    (0x03, page.data());
            bus.SetWritePage   (0x03, page.data());
            bus.AddDevice      (&device);
            bus.SetWatchSink   (&sink);
            bus.SetWatchedPage (0x03, true);
            bus.SetWatchedPage (0xC0, true);

            bus.WriteByte (0x0320, 0x41);
            bus.ReadByte  (0x0320);
            bus.WriteByte (0xC010, 0x01);

            Assert::AreEqual ((size_t) 3, sink.accesses.size());
            Assert::IsTrue   (sink.accesses[0].previous.has_value());
            Assert::AreEqual ((Byte) 0xA0, *sink.accesses[0].previous);
            Assert::AreEqual ((Byte) 0x41, sink.accesses[0].value);
            Assert::IsFalse  (sink.accesses[1].previous.has_value());
            Assert::IsFalse  (sink.accesses[2].previous.has_value());
        }



        TEST_METHOD (AStoreWatchedPageReportsItsStoresButNeitherReadsNorPushes)
        {
            MemoryBus          bus;
            RecordingSink      sink;
            std::vector<Byte>  first  (kPageSize, 0);
            std::vector<Byte>  second (kPageSize, 0);



            first[0x10] = 0x77;
            bus.SetReadPage         (0x01, first.data());
            bus.SetWritePage        (0x01, first.data());
            bus.SetWatchSink        (&sink);
            bus.SetStoreWatchedPage (0x01, true);

            Assert::IsTrue   (bus.GetReadPageTable()[0x01] == first.data(), L"the CPU reads the page directly");
            Assert::AreEqual (0,           bus.GetWatchedPageCount());
            Assert::AreEqual ((Byte) 0x77, bus.ReadByte (0x0110));
            bus.WritePushed (0x0111, 0x22);
            Assert::AreEqual ((Byte) 0x22, first[0x11]);
            Assert::AreEqual ((size_t) 0,  sink.accesses.size());

            bus.WriteByte (0x0110, 0x99);
            Assert::AreEqual ((Byte) 0x99,   first[0x10]);
            Assert::AreEqual ((size_t) 1,    sink.accesses.size());
            Assert::AreEqual ((Word) 0x0110, sink.accesses[0].address);
            Assert::IsTrue   (sink.accesses[0].access   == BusAccess::Write);
            Assert::IsTrue   (sink.accesses[0].previous == (Byte) 0x77);

            bus.SetWritePage (0x01, second.data());
            bus.WriteByte    (0x0112, 0x33);
            Assert::AreEqual ((Byte) 0x33, second[0x12], L"the page mapped since");
            Assert::AreEqual ((size_t) 2,  sink.accesses.size());

            bus.SetStoreWatchedPage (0x01, false);
            bus.WriteByte           (0x0112, 0x44);
            Assert::AreEqual ((Byte) 0x44, second[0x12]);
            Assert::AreEqual ((size_t) 2,  sink.accesses.size());
            Assert::IsTrue   (bus.GetWritePage (0x0100) == second.data());
        }



        //  A page watched for both gets one report for each access, and the
        //  store watch goes on when the other ends.
        TEST_METHOD (AStoreWatchAndAFullWatchOfOnePageComeAndGoSeparately)
        {
            MemoryBus          bus;
            RecordingSink      sink;
            std::vector<Byte>  page (kPageSize, 0);



            bus.SetReadPage         (0x01, page.data());
            bus.SetWritePage        (0x01, page.data());
            bus.SetWatchSink        (&sink);
            bus.SetStoreWatchedPage (0x01, true);
            bus.SetWatchedPage      (0x01, true);

            bus.ReadByte    (0x0110);
            bus.WriteByte   (0x0110, 0x01);
            bus.WritePushed (0x0110, 0x02);
            Assert::AreEqual ((size_t) 3, sink.accesses.size(), L"the full watch takes the read and the push too");

            bus.SetWatchedPage (0x01, false);
            bus.ReadByte    (0x0110);
            bus.WriteByte   (0x0110, 0x03);
            bus.WritePushed (0x0110, 0x04);
            Assert::AreEqual ((size_t) 4, sink.accesses.size(), L"the store");
            Assert::AreEqual ((Byte) 0x04, page[0x10]);
        }



        TEST_METHOD (WatchedVideoPage_RaisesVideoDirty)
        {
            MemoryBus          bus;
            std::vector<Byte>  page (kPageSize, 0);



            bus.SetReadPage       (0x04, page.data());
            bus.SetWritePage      (0x04, page.data());
            bus.SetVideoWatchPage (0x04, true);
            bus.SetWatchedPage    (0x04, true);

            bus.ClearVideoDirty();
            bus.WriteByte (0x0400, 0xC1);
            Assert::IsTrue (bus.IsVideoDirty());

            bus.ClearVideoDirty();
            bus.WriteByte (0x0478, 0xC1);
            Assert::IsFalse (bus.IsVideoDirty());

            bus.WriteByte (0x0400, 0xC1);
            Assert::IsFalse (bus.IsVideoDirty());
        }



        TEST_METHOD (WatchedIoPage_CallsDeviceOnce)
        {
            MemoryBus       bus;
            RecordingSink   sink;
            CountingDevice  device;



            bus.AddDevice      (&device);
            bus.SetWatchSink   (&sink);
            bus.SetWatchedPage (0xC0, true);

            Assert::AreEqual ((Byte) 0x5A, bus.ReadByte (0xC000));
            bus.WriteByte (0xC010, 0x01);

            Assert::AreEqual (1,          device.reads);
            Assert::AreEqual (1,          device.writes);
            Assert::AreEqual ((size_t) 2, sink.accesses.size());
        }



        //  The Apple /// maps RAM at its I/O and VIA addresses, and a write
        //  there is the device's whether or not the page is watched.
        TEST_METHOD (WatchedDevicePageWithRamMapped_WritesTheDevice)
        {
            MemoryBus          bus;
            CountingDevice     device;
            std::vector<Byte>  page (kPageSize, 0);



            device.end = 0xFFFF;
            bus.AddDevice (&device);

            for (int index : { 0xC0, 0xFF })
            {
                Word  address = (Word) ((index << 8) | 0xDF);



                device.writes = 0;
                bus.SetWritePage (index, page.data());
                bus.WriteByte    (address, 0x77);
                Assert::AreEqual (1, device.writes, L"unwatched");

                bus.SetWatchedPage (index, true);
                bus.WriteByte      (address, 0x77);
                bus.SetWatchedPage (index, false);
                Assert::AreEqual   (2, device.writes, L"watched");

                bus.SetAllPagesWatched (true);
                bus.WriteByte          (address, 0x77);
                bus.SetAllPagesWatched (false);
                Assert::AreEqual       (3, device.writes, L"every page watched");
                Assert::AreEqual       ((Byte) 0, page[0xDF], L"the RAM isn't written");
            }
        }



        TEST_METHOD (UnwatchedPage_ReportsNothing)
        {
            MemoryBus          bus;
            RecordingSink      sink;
            std::vector<Byte>  page (kPageSize, 0);



            bus.SetReadPage    (0x05, page.data());
            bus.SetWritePage   (0x05, page.data());
            bus.SetWatchSink   (&sink);
            bus.SetWatchedPage (0x03, true);

            bus.ReadByte  (0x0500);
            bus.WriteByte (0x0501, 0x01);

            Assert::AreEqual ((size_t) 0, sink.accesses.size());
        }



        //  With no watch and no listener the bus takes a path that tests for
        //  neither, so a listener set between two accesses must move the next
        //  one off it.
        TEST_METHOD (AnIoListenerSetWhileRunningGetsTheNextAccess)
        {
            MemoryBus       bus;
            CountingDevice  device;
            CountingIoSink  sink;
            IoAccessFilter  filter;



            filter.AddReads  (0xC000, 0xC0FF);
            filter.AddWrites (0xC000, 0xC0FF);
            bus.AddDevice (&device);

            bus.ReadByte  (0xC030);
            bus.WriteByte (0xC030, 0);
            Assert::AreEqual (0, sink.reads + sink.writes, L"no listener is set");

            bus.SetIoAccessSink (ObserverSlot::History, &sink, filter);
            bus.ReadByte  (0xC030);
            bus.WriteByte (0xC030, 0);
            Assert::AreEqual (1, sink.reads);
            Assert::AreEqual (1, sink.writes);

            bus.SetIoAccessSink (ObserverSlot::History, nullptr, IoAccessFilter());
            bus.ReadByte  (0xC030);
            bus.WriteByte (0xC030, 0);
            Assert::AreEqual (1, sink.reads,  L"cleared");
            Assert::AreEqual (1, sink.writes, L"cleared");
            Assert::AreEqual (3, device.reads);
            Assert::AreEqual (3, device.writes);
        }



        //  A listener gets the reads or writes it takes and no others, in its
        //  pages and outside them, and the device gets every access.
        TEST_METHOD (AnIoListenerGetsOnlyTheAddressesItTakes)
        {
            MemoryBus       bus;
            CountingDevice  device;
            CountingIoSink  speaker;
            CountingIoSink  board;
            IoAccessFilter  speakerFilter;
            IoAccessFilter  boardFilter;



            device.end = 0xC4FF;
            speakerFilter.AddReads (0xC030, 0xC03F);
            boardFilter.AddWrites  (0xC400, 0xC4FF);
            bus.AddDevice (&device);
            bus.SetIoAccessSink (ObserverSlot::Panel,   &speaker, speakerFilter);
            bus.SetIoAccessSink (ObserverSlot::History, &board,   boardFilter);

            for (Word address : { (Word) 0xC000, (Word) 0xC030, (Word) 0xC0FF })
            {
                bus.ReadByte  (address);
                bus.WriteByte (address, 0);
            }

            Assert::AreEqual (1, speaker.reads,  L"the one read of $C030");
            Assert::AreEqual (0, speaker.writes, L"it takes no writes");
            Assert::AreEqual (0, board.reads + board.writes);
            Assert::AreEqual (3, device.reads);
            Assert::AreEqual (3, device.writes);

            bus.WriteByte (0xC400, 0);
            Assert::AreEqual (1, board.writes);

            bus.SetIoAccessSink (ObserverSlot::Panel, nullptr, IoAccessFilter());
            bus.ReadByte  (0xC030);
            bus.WriteByte (0xC4FF, 0);
            Assert::AreEqual (1, speaker.reads, L"cleared");
            Assert::AreEqual (2, board.writes,  L"set while the other is cleared");
        }



        //  A page watched twice and cleared once is not watched. An I/O
        //  listener gets accesses with no page watched, and a watch gets them
        //  with no listener set.
        TEST_METHOD (WatchesAndIoListenersComeAndGoSeparately)
        {
            MemoryBus       bus;
            CountingDevice  device;
            CountingIoSink  ioSink;
            RecordingSink   sink;
            IoAccessFilter  filter;



            filter.AddReads (0xC000, 0xC0FF);
            bus.AddDevice (&device);
            bus.SetWatchSink (&sink);
            bus.SetIoAccessSink (ObserverSlot::History, &ioSink, filter);

            bus.SetWatchedPage (0xC0, true);
            bus.SetWatchedPage (0xC0, true);
            Assert::AreEqual (1, bus.GetWatchedPageCount());

            bus.ReadByte (0xC010);
            Assert::AreEqual (1,          ioSink.reads);
            Assert::AreEqual ((size_t) 1, sink.accesses.size());

            bus.SetWatchedPage (0xC0, false);
            Assert::AreEqual (0, bus.GetWatchedPageCount());

            bus.ReadByte (0xC010);
            Assert::AreEqual (2,          ioSink.reads,         L"the listener, with no watch left");
            Assert::AreEqual ((size_t) 1, sink.accesses.size());

            bus.SetWatchedPage (0xC0, true);
            bus.SetIoAccessSink (ObserverSlot::History, nullptr, IoAccessFilter());

            bus.ReadByte (0xC010);
            Assert::AreEqual (2,          ioSink.reads);
            Assert::AreEqual ((size_t) 2, sink.accesses.size(), L"the watch, with no listener left");
        }



        //  The CPU's reads and writes go to an access sink from the next
        //  instruction after it is set.
        TEST_METHOD (AnAccessSinkSetWhileTheCpuRunsGetsTheNextInstruction)
        {
            static constexpr Byte  kProgram[] = { 0xAD, 0x00, 0xC0, 0x8D, 0x00, 0xC0 };    // LDA $C000 / STA $C000
            MemoryBus              bus;
            MemoryBusCpu           cpu (bus);
            CountingDevice         device;
            RecordingSink          sink;
            Word                   address    = 0x0300;



            bus.AddDevice (&device);

            for (int copy = 0; copy < 2; copy++)
            {
                for (Byte value : kProgram)
                {
                    cpu.PokeByte (address++, value);
                }
            }

            cpu.SetPC (0x0300);
            cpu.StepOne();
            cpu.StepOne();
            Assert::AreEqual ((size_t) 0, sink.accesses.size());

            bus.SetAllPagesWatched (true);
            cpu.SetAccessSink (&sink);
            cpu.StepOne();
            Assert::AreEqual ((size_t) 4,    sink.accesses.size(), L"the instruction's three bytes and the load");
            Assert::AreEqual ((Word) 0xC000, sink.accesses[3].address);
            Assert::AreEqual ((Byte) 0x5A,   sink.accesses[3].value);
            Assert::IsTrue   (sink.accesses[3].access == BusAccess::Read);

            cpu.StepOne();
            Assert::AreEqual ((size_t) 8, sink.accesses.size());
            Assert::IsTrue   (sink.accesses[7].access == BusAccess::Write);
            Assert::AreEqual (2, device.reads);
            Assert::AreEqual (2, device.writes);
        }


        //  STA abs,X reads its target on the cycle before the write. In RAM
        //  nothing can detect that read, so a watchpoint must not stop for it.
        TEST_METHOD (IndexedStore_ToWatchedRam_ReportsNoRead)
        {
            constexpr Word    kTarget = 0x0510;
            constexpr Byte    kIndex  = 0x04;
            const Byte        kCode[] = { 0xA2, kIndex,              // LDX #$04
                                          0x9D, 0x0C, 0x05 };        // STA $050C,X
            MemoryBus         bus;
            MemoryBusCpu      cpu     (bus);
            RecordingSink     sink;
            Word              address = 0x0300;



            for (Byte value : kCode)
            {
                cpu.PokeByte (address++, value);
            }

            bus.SetWatchSink   (&sink);
            bus.SetWatchedPage (kTarget >> 8, true);

            cpu.SetPC (0x0300);
            cpu.StepOne();
            cpu.StepOne();

            Assert::AreEqual ((size_t) 1, sink.accesses.size());
            Assert::AreEqual (kTarget,    sink.accesses[0].address);
            Assert::IsTrue   (sink.accesses[0].access == BusAccess::Write);
        }
    };
}
