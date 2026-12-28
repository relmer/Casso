#include "Pch.h"

#include "Core/IIoAccessSink.h"
#include "Debugger/Events/IoEventDecoder.h"
#include "Devices/Ssi263.h"
#include "EmuTests/TestMachine.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





namespace IoEventDecoderTests
{
    ////////////////////////////////////////////////////////////////////////////////
    //
    //  DecodingSink
    //
    //  The bus's I/O accesses on the History slot, decoded as they come, and
    //  each access counted.
    //
    ////////////////////////////////////////////////////////////////////////////////

    class DecodingSink : public IIoAccessSink
    {
    public:
        explicit DecodingSink (MachineHost & machine) : m_machine (machine) {}

        IoEventDecoder        decoder;
        std::vector<IoEvent>  events;
        std::vector<Word>     accesses;

        void  OnIoAccess (Word address, Byte value, bool isWrite) override
        {
            IoEventDecoder::Events  decoded = {};
            size_t                  count   = decoder.Decode (m_machine, address, value, isWrite, decoded);



            accesses.push_back (address);
            events.insert (events.end(), decoded.begin(), decoded.begin() + (ptrdiff_t) count);
        }

    private:
        MachineHost  & m_machine;
    };





    ////////////////////////////////////////////////////////////////////////////////
    //
    //  IoEventDecoderTests
    //
    //  The bus reports what a device at $C000-$CFFF decoded, and the decoder
    //  makes the video and sound logs' entries of it: a video switch only
    //  when the mode changes, the speaker, and the Mockingboard's writes with
    //  the AY write its port B control lines make.
    //
    ////////////////////////////////////////////////////////////////////////////////

    TEST_CLASS (IoEventDecoderTests)
    {
    public:

        static constexpr Word  kOrb  = 0xC400;
        static constexpr Word  kOra  = 0xC401;
        static constexpr Word  kDdrb = 0xC402;
        static constexpr Word  kDdra = 0xC403;


        //  Port A all output and port B's control lines output, as a player
        //  sets them up: two 6522 writes.
        static void  SetUpPorts (MachineHost & machine)
        {
            machine.GetMemoryBus().WriteByte (kDdra, 0xFF);
            machine.GetMemoryBus().WriteByte (kDdrb, 0x07);
        }


        static void  AddSecondBoard (MachineConfig & config)
        {
            SlotConfig  second;



            second.slot   = 5;
            second.device = "mockingboard";
            std::erase_if (config.slots, [] (const SlotConfig & slot) { return slot.slot == 5; });
            config.slots.push_back (second);
        }


        struct Rig
        {
            TestMachine    machine;
            DecodingSink   sink    { machine };

            IoAccessFilter  filter;

            //  The whole I/O space, or the decoder's filter; and with
            //  isTwoBoards a second Mockingboard in slot 5.
            explicit Rig (bool isWhole = true, bool isTwoBoards = false) :
                machine ("Apple2e", TestMachine::Slots::AsShipped, [isTwoBoards] (MachineConfig & config, MachineBuildServices &)
                {
                    if (isTwoBoards)
                    {
                        AddSecondBoard (config);
                    }
                })
            {
                machine.PowerCycle();
                sink.decoder.Seed (machine);

                if (isWhole)
                {
                    filter.AddReads  (0xC000, 0xCFFF);
                    filter.AddWrites (0xC000, 0xCFFF);
                }
                else
                {
                    sink.decoder.GetFilter (filter);
                }

                machine.GetMemoryBus().SetIoAccessSink (ObserverSlot::History, &sink, filter);
            }

            ~Rig()
            {
                machine.GetMemoryBus().SetIoAccessSink (ObserverSlot::History, nullptr, IoAccessFilter());
            }
        };


        TEST_METHOD (TheBusReportsOnlyWhatADeviceInTheIoSpaceDecoded)
        {
            Rig  rig;



            (void) rig.machine.GetMemoryBus().ReadByte (0xC030);
            (void) rig.machine.GetMemoryBus().ReadByte (0xE000);
            rig.machine.GetMemoryBus().WriteByte (0x0300, 0x12);

            Assert::AreEqual ((size_t) 1, rig.sink.accesses.size(), L"the speaker; not ROM, not RAM");
            Assert::AreEqual ((Word) 0xC030, rig.sink.accesses[0]);
        }


        //  The decoder's filter: the bus does not call it for a keyboard poll,
        //  and does for a write to the card's page.
        TEST_METHOD (TheDecodersFilterPassesOnlyWhatTheLogsTake)
        {
            Rig  rig (false);



            (void) rig.machine.GetMemoryBus().ReadByte (0xC000);
            (void) rig.machine.GetMemoryBus().ReadByte (0xC00C);
            (void) rig.machine.GetMemoryBus().ReadByte (0xC030);
            rig.machine.GetMemoryBus().WriteByte (0xC00D, 0);
            rig.machine.GetMemoryBus().WriteByte (kOra, 0);

            Assert::AreEqual ((size_t) 3, rig.sink.accesses.size(), L"the speaker, the 80COL write and the card");
            Assert::AreEqual ((Word) 0xC030, rig.sink.accesses[0]);
            Assert::AreEqual ((Word) 0xC00D, rig.sink.accesses[1]);
            Assert::AreEqual (kOra,          rig.sink.accesses[2]);
        }


        TEST_METHOD (AVideoSwitchMakesAnEntryOnlyWhenTheModeChanges)
        {
            Rig  rig;



            rig.machine.GetMemoryBus().WriteByte (0xC050, 0);     // graphics
            rig.machine.GetMemoryBus().WriteByte (0xC054, 0);     // page 1, already on
            rig.machine.GetMemoryBus().WriteByte (0xC057, 0);     // hires

            Assert::AreEqual ((size_t) 2, rig.sink.events.size());
            Assert::IsTrue   (rig.sink.events[0].kind == IoEventKind::VideoMode);
            Assert::AreEqual ((int) IoEventLog::kText,  (int) rig.sink.events[0].turnedOff);
            Assert::AreEqual ((int) IoEventLog::kHires, (int) rig.sink.events[1].turnedOn);
        }


        //  The Apple ///'s switches at the same addresses are its color, 80
        //  column, page and graphics switches.
        TEST_METHOD (AnApple3sSwitchesMakeEntriesOfItsModes)
        {
            TestMachine     machine ("Apple3");
            DecodingSink    sink    (machine);
            IoAccessFilter  filter;



            machine.PowerCycle();
            sink.decoder.Seed      (machine);
            sink.decoder.GetFilter (filter);
            machine.GetMemoryBus().SetIoAccessSink (ObserverSlot::History, &sink, filter);

            for (Word address : { 0xC051, 0xC053, 0xC055, 0xC057, 0xC0D9 })
            {
                machine.GetMemoryBus().WriteByte (address, 0);
            }

            machine.GetMemoryBus().SetIoAccessSink (ObserverSlot::History, nullptr, IoAccessFilter());

            Assert::AreEqual ((size_t) 5, sink.events.size());
            Assert::AreEqual (std::string ("COLOR on"),  IoEventLog::FormatEvent (sink.events[0]));
            Assert::AreEqual (std::string ("80COL on"),  IoEventLog::FormatEvent (sink.events[1]));
            Assert::AreEqual (std::string ("PAGE2 on"),  IoEventLog::FormatEvent (sink.events[2]));
            Assert::AreEqual (std::string ("TEXT off"),  IoEventLog::FormatEvent (sink.events[3]));
            Assert::AreEqual (std::string ("SCROLL on"), IoEventLog::FormatEvent (sink.events[4]));
        }


        //  With 80STORE on, PAGE2 selects the memory the CPU accesses and page
        //  1 stays on the screen, so it isn't a mode change. Turning 80STORE
        //  off with PAGE2 on displays page 2.
        TEST_METHOD (Page2IsAModeOnlyWhile80StoreIsOff)
        {
            Rig                   rig;
            std::vector<IoEvent>  modes;



            rig.machine.GetMemoryBus().WriteByte (0xC001, 0);     // 80STORE on
            rig.machine.GetMemoryBus().WriteByte (0xC055, 0);     // PAGE2 on
            rig.machine.GetMemoryBus().WriteByte (0xC054, 0);     // PAGE2 off
            rig.machine.GetMemoryBus().WriteByte (0xC055, 0);     // PAGE2 on
            rig.machine.GetMemoryBus().WriteByte (0xC000, 0);     // 80STORE off
            rig.machine.GetMemoryBus().WriteByte (0xC001, 0);     // 80STORE on

            std::ranges::copy_if (rig.sink.events, std::back_inserter (modes), [] (const IoEvent & event) { return event.kind == IoEventKind::VideoMode; });

            Assert::AreEqual ((size_t) 3, modes.size());
            Assert::AreEqual ((int) IoEventLog::k80Store, (int) modes[0].turnedOn);
            Assert::AreEqual ((int) IoEventLog::kPage2,   (int) modes[1].turnedOn,  L"page 2 is displayed now");
            Assert::AreEqual ((int) IoEventLog::k80Store, (int) modes[1].turnedOff);
            Assert::AreEqual ((int) IoEventLog::k80Store, (int) modes[2].turnedOn);
            Assert::AreEqual ((int) IoEventLog::kPage2,   (int) modes[2].turnedOff, L"and page 1 again");
        }


        //  A machine whose mode was set before the decoder was seeded: an access
        //  that does not change it makes no entry.
        TEST_METHOD (TheSeedTakesTheModeTheMachineIsIn)
        {
            Rig  rig;



            rig.machine.GetMemoryBus().SetIoAccessSink (ObserverSlot::History, nullptr, IoAccessFilter());
            rig.machine.GetMemoryBus().WriteByte (0xC050, 0);

            rig.sink.decoder.Seed (rig.machine);
            rig.machine.GetMemoryBus().SetIoAccessSink (ObserverSlot::History, &rig.sink, rig.filter);
            rig.machine.GetMemoryBus().WriteByte (0xC050, 0);

            Assert::IsTrue (rig.sink.events.empty());
        }


        //  ORA = 7, latch, inactive, ORA = $38, write: the AY's register 7
        //  takes $38.
        TEST_METHOD (APortBWriteToWriteMakesTheAyWriteOfPortA)
        {
            Rig  rig;



            SetUpPorts (rig.machine);
            rig.machine.GetMemoryBus().WriteByte (kOra, 0x07);
            rig.machine.GetMemoryBus().WriteByte (kOrb, 0x07);
            rig.machine.GetMemoryBus().WriteByte (kOrb, 0x04);
            rig.machine.GetMemoryBus().WriteByte (kOra, 0x38);
            rig.machine.GetMemoryBus().WriteByte (kOrb, 0x06);

            Assert::AreEqual ((size_t) 8, rig.sink.events.size(), L"seven 6522 writes and one AY write");
            Assert::IsTrue   (rig.sink.events[7].kind == IoEventKind::AyWrite);
            Assert::AreEqual ((int) 7,    (int) rig.sink.events[7].reg);
            Assert::AreEqual ((int) 0x38, (int) rig.sink.events[7].value);
            Assert::AreEqual ((int) 0,    (int) rig.sink.events[7].chip);
        }


        //  Mockingboards in slots 4 and 5: each card's writes have its slot,
        //  and each AY write follows its card's control lines.
        TEST_METHOD (EachMockingboardsWritesHaveItsSlot)
        {
            static constexpr Word    kSecondOffset = 0x0100;
            static constexpr Byte    kLatch[]      = { 0x07, 0x04 };
            std::unique_ptr<Rig>     rig           = std::make_unique<Rig> (false, true);
            MemoryBus              & bus           = rig->machine.GetMemoryBus();
            std::vector<IoEvent>     ay;



            for (Word base : { (Word) 0, kSecondOffset })
            {
                bus.WriteByte ((Word) (kDdra + base), 0xFF);
                bus.WriteByte ((Word) (kDdrb + base), 0x07);
                bus.WriteByte ((Word) (kOra  + base), (Byte) (0x07 + (base >> 8)));

                for (Byte control : kLatch)
                {
                    bus.WriteByte ((Word) (kOrb + base), control);
                }
            }

            bus.WriteByte (kOra,                           0x11);
            bus.WriteByte ((Word) (kOra + kSecondOffset),  0x22);
            bus.WriteByte (kOrb,                           0x06);
            bus.WriteByte ((Word) (kOrb + kSecondOffset),  0x06);

            for (const IoEvent & event : rig->sink.events)
            {
                if (event.kind == IoEventKind::AyWrite)
                {
                    ay.push_back (event);
                }
                else
                {
                    Assert::AreEqual ((event.address >> 8) & 0x0F, (int) event.slot, L"a 6522 write's slot");
                }
            }

            Assert::AreEqual ((size_t) 2, ay.size());
            Assert::AreEqual (4,    (int) ay[0].slot);
            Assert::AreEqual (0x07, (int) ay[0].reg);
            Assert::AreEqual (0x11, (int) ay[0].value);
            Assert::AreEqual (5,    (int) ay[1].slot);
            Assert::AreEqual (0x08, (int) ay[1].reg);
            Assert::AreEqual (0x22, (int) ay[1].value);
        }



        TEST_METHOD (ResetLowMakesNoAyWrite)
        {
            Rig  rig;



            SetUpPorts (rig.machine);
            rig.machine.GetMemoryBus().WriteByte (kOra, 0x07);
            rig.machine.GetMemoryBus().WriteByte (kOrb, 0x02);    // write with reset low: no AY write

            Assert::AreEqual ((size_t) 4, rig.sink.events.size(), L"four 6522 writes and no AY write");
        }


        //  A write in the speech socket's range is a tap: the 6522 at the same
        //  register takes it too, so it makes both entries.
        TEST_METHOD (AWriteToTheSpeechChipMakesItsEntry)
        {
            constexpr Word  kSpeechFilter = 0xC444;
            Rig             rig;



            rig.machine.GetMemoryBus().WriteByte (kSpeechFilter, 0xE6);

            Assert::AreEqual ((size_t) 2, rig.sink.events.size(), L"the 6522's and the speech chip's");
            Assert::IsTrue   (rig.sink.events[0].kind == IoEventKind::ViaWrite);
            Assert::IsTrue   (rig.sink.events[1].kind == IoEventKind::SpeechWrite);
            Assert::AreEqual (kSpeechFilter, rig.sink.events[1].address);
            Assert::AreEqual ((int) Ssi263::kRegFilterFreq, (int) rig.sink.events[1].reg);
            Assert::AreEqual ((int) 0xE6, (int) rig.sink.events[1].value);
        }


        TEST_METHOD (AWriteOutsideTheInstalledSocketMakesNoSpeechEntry)
        {
            constexpr Word  kEmptySocket = 0xC420;
            constexpr Word  kSecondVia   = 0xC480;
            Rig             rig;



            rig.machine.GetMemoryBus().WriteByte (kEmptySocket, 0x01);
            rig.machine.GetMemoryBus().WriteByte (kSecondVia,   0x01);

            Assert::AreEqual ((size_t) 2, rig.sink.events.size());
            Assert::IsTrue   (rig.sink.events[0].kind == IoEventKind::ViaWrite);
            Assert::IsTrue   (rig.sink.events[1].kind == IoEventKind::ViaWrite);
        }


        //  $C440 is the first 6522's port B as well as the speech chip's phoneme
        //  register, so one write can make all three entries.
        TEST_METHOD (OneWriteCanMakeThe6522TheAyAndTheSpeechEntries)
        {
            constexpr Word  kSpeechPhoneme = 0xC440;
            Rig             rig;
            size_t          before         = 0;



            SetUpPorts (rig.machine);
            rig.machine.GetMemoryBus().WriteByte (kOra, 0x07);
            rig.machine.GetMemoryBus().WriteByte (kOrb, 0x07);
            rig.machine.GetMemoryBus().WriteByte (kOrb, 0x04);
            before = rig.sink.events.size();
            rig.machine.GetMemoryBus().WriteByte (kSpeechPhoneme, 0x06);

            Assert::AreEqual (before + 3, rig.sink.events.size());
            Assert::IsTrue   (rig.sink.events[before].kind     == IoEventKind::ViaWrite);
            Assert::IsTrue   (rig.sink.events[before + 1].kind == IoEventKind::AyWrite);
            Assert::IsTrue   (rig.sink.events[before + 2].kind == IoEventKind::SpeechWrite);
        }
    };
}
