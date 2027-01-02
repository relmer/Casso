#include "Pch.h"

#include "Devices/Tape/TapeTurboGovernor.h"
#include "Shell/CpuManager.h"
#include "TapeTestEncoder.h"
#include "TestMachine.h"
#include "Ui/UiCommandTypes.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





////////////////////////////////////////////////////////////////////////////////
//
//  TapeTurboGovernorTests
//
//  When a tape load may run at Maximum speed. A 1 MHz clock makes the access
//  window exactly 100,000 cycles.
//
////////////////////////////////////////////////////////////////////////////////

TEST_CLASS (TapeTurboGovernorTests)
{
public:

    static constexpr double    kClock  = 1000000.0;
    static constexpr uint64_t  kWindow = 100000;


    static void Load (TapeDeck & deck, bool isWritable = true)
    {
        TapeImage  image;



        image.isWritable           = isWritable;
        image.signal.sampleRate    = 1000000;
        image.signal.lengthSamples = 10000000;
        image.signal.transitions   = { 10.5, 20.5 };
        deck.SetCpuClock (kClock);
        deck.Insert (std::move (image));
    }


    TEST_METHOD (OnWhilePlayingAndTheGuestReadsTheTape)
    {
        TapeDeck  deck;



        Load (deck);
        deck.Play (0);
        deck.ReadInputLevel (5000);

        Assert::IsTrue (TapeTurboGovernor::ShouldRunAtMaximum (true, deck, 5000,           kClock));
        Assert::IsTrue (TapeTurboGovernor::ShouldRunAtMaximum (true, deck, 5000 + kWindow, kClock));
    }


    TEST_METHOD (OffAfterATenthOfASecondWithoutAccess)
    {
        TapeDeck  deck;



        Load (deck);
        deck.Play (0);
        deck.ReadInputLevel (5000);

        Assert::IsFalse (TapeTurboGovernor::ShouldRunAtMaximum (true, deck, 5000 + kWindow + 1, kClock));
    }


    TEST_METHOD (OffWhenThePreferenceIsOff)
    {
        TapeDeck  deck;



        Load (deck);
        deck.Play (0);
        deck.ReadInputLevel (5000);

        Assert::IsFalse (TapeTurboGovernor::ShouldRunAtMaximum (false, deck, 5000, kClock));
    }


    TEST_METHOD (OffOnStopEjectAndEndOfTape)
    {
        TapeDeck  stopped;
        TapeDeck  ejected;
        TapeDeck  ended;



        Load (stopped);
        stopped.Play (0);
        stopped.ReadInputLevel (5000);
        stopped.Stop (5001);
        Assert::IsFalse (TapeTurboGovernor::ShouldRunAtMaximum (true, stopped, 5002, kClock));

        Load (ejected);
        ejected.Play (0);
        ejected.ReadInputLevel (5000);
        ejected.Eject (5001);
        Assert::IsFalse (TapeTurboGovernor::ShouldRunAtMaximum (true, ejected, 5002, kClock));

        Load (ended);
        ended.Play (0);
        ended.ReadInputLevel (9999990);
        ended.Update (10000001);
        Assert::IsFalse (TapeTurboGovernor::ShouldRunAtMaximum (true, ended, 10000002, kClock));
    }


    //  The Monitor's wait over a leader: read once, then untouched for
    //  seconds while the leader plays. The speed holds over the leader for
    //  up to four seconds after that read, and never once the data is
    //  under the head.
    TEST_METHOD (HoldsOverALeaderAfterARead)
    {
        TapeDeck             deck;
        TapeImage            image;
        TapeEncodeOptions    options;
        std::vector<double>  halves;
        std::vector<Byte>    data (16, 0xA5);
        double               at       = 0.0;
        uint64_t             dataUs   = 0;
        uint64_t             readAt   = 100000;



        options.leaderSeconds = 6.0;
        TapeTestEncoder::AppendRecord (halves, data, options);

        image.signal.sampleRate = 1000000;

        for (double us : halves)
        {
            at += us;
            image.signal.transitions.push_back (at);
        }

        image.signal.lengthSamples = (uint64_t) at + 1000000;
        dataUs                     = (uint64_t) (options.leaderSeconds * 1000000.0);

        deck.SetCpuClock (kClock);
        deck.Insert (std::move (image));
        deck.Play (0);
        deck.ReadInputLevel (readAt);

        Assert::IsTrue  (TapeTurboGovernor::ShouldRunAtMaximum (true, deck, readAt + 2000000, kClock), L"waiting over the leader");
        Assert::IsTrue  (TapeTurboGovernor::ShouldRunAtMaximum (true, deck, readAt + 3900000, kClock));
        Assert::IsFalse (TapeTurboGovernor::ShouldRunAtMaximum (true, deck, readAt + 4100000, kClock), L"four seconds unread");

        deck.ReadInputLevel (dataUs + 50000);
        Assert::IsFalse (TapeTurboGovernor::ShouldRunAtMaximum (true, deck, dataUs + 50000 + kWindow + 1000, kClock),
                         L"the data is not a leader");
    }


    TEST_METHOD (OnWhileRecordingAndTheGuestWrites)
    {
        TapeDeck  deck;



        Load (deck);
        deck.SetRecordArmed (true);
        deck.Play (0);
        deck.OnOutputToggle (3000);

        Assert::IsTrue (TapeTurboGovernor::ShouldRunAtMaximum (true, deck, 3500, kClock));
    }


    TEST_METHOD (PollingAStoppedDeckNeverTurnsItOn)
    {
        TapeDeck  deck;



        Load (deck);
        deck.ReadInputLevel (5000);

        Assert::IsFalse (TapeTurboGovernor::ShouldRunAtMaximum (true, deck, 5000, kClock));
    }


    TEST_METHOD (PlayingWithNoAccessYetStaysOff)
    {
        TapeDeck  deck;



        Load (deck);
        deck.Play (0);

        Assert::IsFalse (TapeTurboGovernor::ShouldRunAtMaximum (true, deck, 10, kClock));
    }


    //  A //e game polling its buttons ($C061-$C063) and the shared $C060 line
    //  with no tape playing runs at normal speed.
    TEST_METHOD (IIeButtonPollingWithNoTapeStaysOff)
    {
        TestMachine  machine ("Apple2e", TestMachine::Slots::Empty);
        uint64_t     now     = 0;



        for (int i = 0; i < 1000; i++)
        {
            machine.GetMemoryBus().ReadByte (0xC060);
            machine.GetMemoryBus().ReadByte (0xC061);
            machine.GetMemoryBus().ReadByte (0xC062);
            machine.GetMemoryBus().ReadByte (0xC063);
        }

        now = *machine.GetCpu()->GetBusCyclePtr();

        Assert::IsFalse (TapeTurboGovernor::ShouldRunAtMaximum (true, machine.GetTape().GetDeck(), now, kClock));
        Assert::IsFalse (machine.GetTape().GetDeck().HasBeenAccessed());
    }


    TEST_METHOD (CpuOverrideShowsMaximumAndLeavesTheUserSpeed)
    {
        CpuManager  cpu;



        cpu.SetSpeedMode (SpeedMode::Double, SpeedChooser::User);
        cpu.SetTurboReason (TurboReason::Tape);

        Assert::IsTrue (cpu.GetEffectiveSpeedMode() == SpeedMode::Maximum);
        Assert::IsTrue (cpu.GetSpeedMode() == SpeedMode::Double, L"the user's choice is never written");

        cpu.SetTurboReason (TurboReason::None);
        Assert::IsTrue (cpu.GetEffectiveSpeedMode() == SpeedMode::Double);
    }


    TEST_METHOD (ALoadIsNoReasonWhenAlreadyAtMaximum)
    {
        Assert::IsTrue (ChooseTurboReason (true,  false, true,  false) == TurboReason::None,    L"a floppy read at the user's Maximum");
        Assert::IsTrue (ChooseTurboReason (true,  true,  false, true)  == TurboReason::None,    L"an install at the user's Maximum");
        Assert::IsTrue (ChooseTurboReason (false, true,  true,  false) == TurboReason::Install, L"a floppy read during an install");
        Assert::IsTrue (ChooseTurboReason (false, false, true,  true)  == TurboReason::Floppy,  L"a floppy read at 1 MHz");
        Assert::IsTrue (ChooseTurboReason (false, false, false, true)  == TurboReason::Tape,    L"a tape load at 1 MHz");
        Assert::IsTrue (ChooseTurboReason (false, false, false, false) == TurboReason::None,    L"no load");
    }
};
