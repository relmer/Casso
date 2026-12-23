#include "Pch.h"

#include "../TestHelpers.h"
#include "HResultAssert.h"
#include "Assembler.h"
#include "Core/ComponentRegistry.h"
#include "Core/MachineConfig.h"
#include "Core/MemoryBus.h"
#include "Core/StateReader.h"
#include "Core/StateWriter.h"
#include "Debugger/Reverse/InputJournal.h"
#include "Machines/Apple2/Common/HostClock.h"
#include "Machines/Apple2/Common/ThunderClockCard.h"
#include "Machines/Apple2/Common/ThunderClockFirmware.h"
#include "Shell/HostInputGate.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





////////////////////////////////////////////////////////////////////////////////
//
//  ThunderClockCardTests
//
//  The ThunderClock card's I/O locations, driven by a fake time source, and
//  its firmware, run on a bare CPU with the card's text in memory.
//
////////////////////////////////////////////////////////////////////////////////

TEST_CLASS (ThunderClockCardTests)
{
public:

    static constexpr Word  kReadEntry   = 0x08;
    static constexpr Word  kWriteEntry  = 0x0B;
    static constexpr Word  kInputBuffer = 0x0200;
    static constexpr Word  kReturnTo    = 0x8000;
    static constexpr int   kStepLimit   = 1000;


    //  Wednesday 2026-12-09 14:07.
    static HostTime MakeTime()
    {
        HostTime  time;



        time.year      = 2026;
        time.month     = 12;
        time.day       = 9;
        time.dayOfWeek = 4;
        time.hour      = 14;
        time.minute    = 7;

        return time;
    }


    static std::string ReadText (ThunderClockCard & card)
    {
        std::string  text;



        for (size_t i = 0; i < ThunderClockCard::kTextLength; i++)
        {
            Byte  value = card.Read (static_cast<Word> (card.GetStart() + i));

            Assert::IsTrue ((value & 0x80) != 0, L"the high bit is set");
            text += static_cast<char> (value & 0x7F);
        }

        return text;
    }


    //  Calls the firmware at $Cn00 + entry in `slot`, with the card's text
    //  in the slot's I/O locations, and runs it to its RTS.
    static void CallFirmware (TestCpu & cpu, int slot, Word entry)
    {
        std::vector<Byte>  firmware = ThunderClockCard::GetFirmware();
        std::string        text     = ThunderClockCard::FormatTime (MakeTime());
        Word               rom      = static_cast<Word> (0xC000 + slot * 0x100);
        Word               io       = static_cast<Word> (0xC080 + slot * 0x10);
        int                steps    = 0;



        cpu.InitForTest();

        for (size_t i = 0; i < firmware.size(); i++)
        {
            cpu.Poke (static_cast<Word> (rom + i), firmware[i]);
        }

        for (size_t i = 0; i < text.size(); i++)
        {
            cpu.Poke (static_cast<Word> (io + i), static_cast<Byte> (text[i] | 0x80));
        }

        cpu.RegSP() = 0xFF;
        cpu.DoPushWord (static_cast<Word> (kReturnTo - 1));
        cpu.RegA()  = 0xA3;
        cpu.RegX()  = 0x5A;
        cpu.RegY()  = 0xA5;
        cpu.RegPC() = static_cast<Word> (rom + entry);

        while (cpu.RegPC() != kReturnTo && steps < kStepLimit)
        {
            cpu.Step();
            steps++;
        }

        Assert::AreEqual (kReturnTo, cpu.RegPC(), L"the firmware returns");
        Assert::AreEqual ((Byte) 0xFF, cpu.RegSP(), L"the stack is balanced");
    }


    TEST_METHOD (Firmware_SourceAssemblesToTheEmbeddedBytes)
    {
        TestCpu            cpu;
        std::vector<Byte>  embedded = ThunderClockCard::GetFirmware();
        AssemblyResult     result;



        cpu.InitForTest();

        Assembler  assembler (cpu.GetInstructionSet());

        result = assembler.Assemble (ThunderClockCard::GetFirmwareSource());

        Assert::IsTrue   (result.success, L"the source assembles");
        Assert::AreEqual (s_kThunderClockFirmwareOrigin, result.startAddress);
        Assert::IsFalse  (embedded.empty());
        Assert::IsTrue   (embedded == result.bytes, L"the bytes in the header are the source's");
    }


    //  The four bytes the ProDOS 8 Technical Reference Manual lists for a
    //  clock card, and none of a disk controller's.
    TEST_METHOD (Firmware_HasProDosClockIdBytes)
    {
        std::vector<Byte>  firmware = ThunderClockCard::GetFirmware();



        Assert::AreEqual ((Byte) 0x08, firmware[0]);
        Assert::AreEqual ((Byte) 0x28, firmware[2]);
        Assert::AreEqual ((Byte) 0x58, firmware[4]);
        Assert::AreEqual ((Byte) 0x70, firmware[6]);
        Assert::AreNotEqual ((Byte) 0x20, firmware[1], L"not a disk controller's $Cn01");
    }


    //  READ finds its slot and copies the text to $0200. The memory at the
    //  card's first location takes the firmware's write, slot * 16, which is
    //  the character READ then copies.
    TEST_METHOD (Firmware_ReadCopiesTheTextInAnySlot)
    {
        std::string  expected = ThunderClockCard::FormatTime (MakeTime());



        for (int slot = 1; slot <= 7; slot++)
        {
            TestCpu  cpu;



            CallFirmware (cpu, slot, kReadEntry);

            Assert::AreEqual (static_cast<Byte> (slot * 0x10), cpu.Peek (kInputBuffer), L"the write went to this slot");

            for (size_t i = 1; i < expected.size(); i++)
            {
                Assert::AreEqual (static_cast<Byte> (expected[i] | 0x80), cpu.Peek (static_cast<Word> (kInputBuffer + i)));
            }

            Assert::AreEqual ((Byte) 0x5A, cpu.RegX(), L"X is preserved");
            Assert::AreEqual ((Byte) 0xA5, cpu.RegY(), L"Y is preserved");
        }
    }


    TEST_METHOD (Firmware_WriteAcceptsACommand)
    {
        TestCpu  cpu;



        CallFirmware (cpu, 4, kWriteEntry);
        Assert::AreEqual ((Byte) 0x00, cpu.Peek (kInputBuffer), L"WRITE has no effect on the input buffer");
    }


    //  Output to the card after PR#n goes to the monitor's screen output with
    //  the character in A, whichever way the overflow flag is set.
    TEST_METHOD (Firmware_OutputGoesToTheScreen)
    {
        std::vector<Byte>  firmware = ThunderClockCard::GetFirmware();



        for (Byte overflow : { 0, 1 })
        {
            TestCpu  cpu;
            int      steps = 0;



            cpu.InitForTest();

            for (size_t i = 0; i < firmware.size(); i++)
            {
                cpu.Poke (static_cast<Word> (0xC400 + i), firmware[i]);
            }

            cpu.RegSP()                 = 0xFF;
            cpu.RegA()                  = 0xC1;
            cpu.RegPC()                 = 0xC400;
            cpu.Status().flags.overflow = overflow;

            while (cpu.RegPC() != 0xFDF0 && steps < kStepLimit)
            {
                cpu.Step();
                steps++;
            }

            Assert::AreEqual ((Word) 0xFDF0, cpu.RegPC());
            Assert::AreEqual ((Byte) 0xC1,   cpu.RegA());
        }
    }


    TEST_METHOD (FormatTime_CountsWeekdaysFromSundayAsZero)
    {
        HostTime  time = MakeTime();



        Assert::AreEqual (std::string ("12,03,09,14,07\r"), ThunderClockCard::FormatTime (time));

        time.dayOfWeek = 1;
        time.month     = 1;
        Assert::AreEqual (std::string ("01,00,09,14,07\r"), ThunderClockCard::FormatTime (time));
    }


    //  The text changes on a write, not as the time does.
    TEST_METHOD (Card_CopiesTheTimeOnAWrite)
    {
        HostTime          time = MakeTime();
        ThunderClockCard  card (4, [&time] () { return time; });



        Assert::AreEqual ((Word) 0xC0C0, card.GetStart());
        Assert::AreEqual ((Word) 0xC0CF, card.GetEnd());

        card.Write (0xC0C0, 0);
        Assert::AreEqual (std::string ("12,03,09,14,07\r"), ReadText (card));

        time.minute = 8;
        Assert::AreEqual (std::string ("12,03,09,14,07\r"), ReadText (card), L"the same text until the next write");

        card.Write (0xC0C0, 0);
        Assert::AreEqual (std::string ("12,03,09,14,08\r"), ReadText (card));
    }


    //  Behind live, a card reads the times it journaled live, and another
    //  slot's times are not applied to it.
    TEST_METHOD (Replay_ReadsTheJournaledTimeOfItsSlot)
    {
        HostTime          time   = MakeTime();
        InputJournal      journal;
        HostInputGate     gate;
        InputRecord       other;
        ThunderClockCard  card   (4, [&time] () { return time; });



        journal.SetOn (true);
        card.SetInputJournal  (&journal);
        card.SetHostInputGate (&gate);

        card.Write (0xC0C0, 0);

        Assert::AreEqual ((size_t) 1, journal.GetEndIndex() - journal.GetBeginIndex(), L"one time read");

        const InputRecord  & record = journal.GetRecord (journal.GetBeginIndex());

        Assert::IsTrue   (record.kind == InputKind::ClockRead);
        Assert::IsTrue   (record.isObserved, L"made during the instruction that read it");
        Assert::AreEqual ((uint16_t) 4, record.detail, L"the card's slot");

        other        = record;
        other.detail = 2;
        time.hour    = 3;
        time.minute  = 59;

        gate.Hold();

        Assert::IsFalse (card.ApplyInput (other), L"another slot's time");
        Assert::IsTrue  (card.ApplyInput (record));

        card.Write (0xC0C0, 0);
        gate.Release();

        Assert::AreEqual (std::string ("12,03,09,14,07\r"), ReadText (card), L"the live run's time");
        Assert::AreEqual ((size_t) 1, journal.GetEndIndex() - journal.GetBeginIndex(), L"a replay journals nothing");
    }


    //  Every I/O location reads the same after a load, and a journaled time
    //  not yet read is dropped.
    TEST_METHOD (State_RoundTripsTheText)
    {
        HostTime           time    = MakeTime();
        HostTime           other   = MakeTime();
        HostInputGate      gate;
        InputRecord        stale;
        StateWriter        writer;
        StateWriter        resaved;
        ThunderClockCard   saved   (4, [&time]  () { return time; });
        ThunderClockCard   loaded  (4, [&other] () { return other; });
        Word               address = 0;
        HRESULT            hr      = S_OK;



        saved.Write (0xC0C0, 0);

        hr = saved.SaveState (writer);
        AssertSucceeded (hr, L"SaveState");

        other.hour   = 3;
        stale.kind   = InputKind::ClockRead;
        stale.detail = 4;

        loaded.SetHostInputGate (&gate);
        gate.Hold();
        loaded.Write (0xC0C0, 0);
        Assert::IsTrue (loaded.ApplyInput (stale));

        StateReader  reader (writer.GetBytes());

        hr = loaded.LoadState (reader);
        AssertSucceeded (hr, L"LoadState");
        Assert::IsTrue (reader.IsAtEnd());

        for (address = saved.GetStart(); address <= saved.GetEnd(); address++)
        {
            Assert::AreEqual (saved.Read (address), loaded.Read (address), std::format (L"${:04X}", address).c_str());
        }

        hr = loaded.SaveState (resaved);
        AssertSucceeded (hr, L"SaveState after the load");
        Assert::IsTrue (writer.GetBytes() == resaved.GetBytes(), L"the same state");

        loaded.Write (0xC0C0, 0);
        gate.Release();

        Assert::AreEqual (std::string ("12,03,09,03,07\r"), ReadText (loaded), L"the queued time was dropped");
    }


    TEST_METHOD (Registry_CreatesTheCardInItsSlot)
    {
        ComponentRegistry              registry;
        MemoryBus                      bus;
        DeviceConfig                   config;
        std::unique_ptr<MemoryDevice>  card;



        ComponentRegistry::RegisterBuiltinDevices (registry);

        config.type    = kpszThunderClockDevice;
        config.slot    = 5;
        config.hasSlot = true;

        card = registry.Create (config.type, config, bus);

        Assert::IsNotNull (card.get());
        Assert::AreEqual  ((Word) 0xC0D0, card->GetStart());
    }
};
