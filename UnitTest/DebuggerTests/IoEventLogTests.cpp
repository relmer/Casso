#include "Pch.h"

#include "Debugger/IoEventLog.h"
#include "Debugger/Reply.h"
#include "Devices/Acia6551.h"
#include "Devices/Ssi263.h"
#include "Machines/Apple2/Common/VideoTiming.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





////////////////////////////////////////////////////////////////////////////////
//
//  IoEventLogTests
//
//  Which accesses the video and sound logs take, the video mode as bits,
//  and the lines VIDEOLOG and SOUNDLOG list.
//
////////////////////////////////////////////////////////////////////////////////

namespace DebuggerTests
{
    TEST_CLASS (IoEventLogTests)
    {
    public:

        static DebugEventEntry<IoEvent>  MakeVideo (uint64_t frame, uint32_t scanline, uint32_t cycleInLine, Word address, uint16_t turnedOn, uint16_t turnedOff)
        {
            DebugEventEntry<IoEvent>  entry;



            entry.event.kind         = IoEventKind::VideoMode;
            entry.event.cycleInFrame = scanline * VideoTiming::kCyclesPerScanline + cycleInLine;
            entry.event.cycle        = frame + entry.event.cycleInFrame;
            entry.event.scanline     = scanline;
            entry.event.cycleInLine  = cycleInLine;
            entry.event.address      = address;
            entry.event.turnedOn     = turnedOn;
            entry.event.turnedOff    = turnedOff;
            entry.cycle              = entry.event.cycle;
            return entry;
        }


        static DebugEventEntry<IoEvent>  MakeSound (IoEventKind kind, uint64_t cycle, Word address, Byte chip = 0, Byte reg = 0, Byte value = 0)
        {
            DebugEventEntry<IoEvent>  entry;



            entry.event.kind    = kind;
            entry.event.cycle   = cycle;
            entry.event.address = address;
            entry.event.chip    = chip;
            entry.event.reg     = reg;
            entry.event.value   = value;
            entry.cycle         = cycle;
            return entry;
        }



        TEST_METHOD (GetVideoModeBits_TakesTheSwitchesThatAreOn)
        {
            std::vector<SoftSwitch>  switches = { { "TEXT", false }, { "MIXED", true }, { "PAGE2", true }, { "RAMRD", true }, { "80STORE", true } };



            Assert::AreEqual ((int) (IoEventLog::kMixed | IoEventLog::kPage2 | IoEventLog::k80Store), (int) IoEventLog::GetVideoModeBits (switches));
        }



        TEST_METHOD (IsVideoSwitch_DisplaySwitchesAnyAccess_IieSwitchesOnWrite)
        {
            Assert::IsTrue  (IoEventLog::IsVideoSwitch (0xC050, false));
            Assert::IsTrue  (IoEventLog::IsVideoSwitch (0xC05F, false));
            Assert::IsTrue  (IoEventLog::IsVideoSwitch (0xC00D, true));
            Assert::IsFalse (IoEventLog::IsVideoSwitch (0xC000, false), L"a keyboard read");
            Assert::IsFalse (IoEventLog::IsVideoSwitch (0xC030, true));
            Assert::IsFalse (IoEventLog::IsVideoSwitch (0xC060, false));
            Assert::IsTrue  (IoEventLog::IsSpeaker     (0xC030));
            Assert::IsTrue  (IoEventLog::IsSpeaker     (0xC03F));
            Assert::IsFalse (IoEventLog::IsSpeaker     (0xC040));
        }



        TEST_METHOD (FormatEntries_GroupsVideoEntriesByFrame)
        {
            std::vector<DebugEventEntry<IoEvent>>  entries;
            std::vector<std::string>               lines;



            entries.push_back (MakeVideo (17030, 10, 0,  0xC050, 0, IoEventLog::kText));
            entries.push_back (MakeVideo (17030, 192, 0, 0xC057, IoEventLog::kHires, 0));
            entries.push_back (MakeVideo (34060, 0, 5,   0xC051, IoEventLog::kText | IoEventLog::kMixed, IoEventLog::kHires));

            IoEventLog::FormatEntries (entries, lines);

            Assert::AreEqual ((size_t) 5, lines.size());
            Assert::AreEqual (std::string ("Frame from cycle 17030:"),                                               lines[0]);
            Assert::AreEqual (std::string ("  cycle        17680  line  10  h  0  $C050  TEXT off"),                 lines[1]);
            Assert::AreEqual (std::string ("  cycle        29510  line 192  h  0  $C057  HIRES on"),                 lines[2]);
            Assert::AreEqual (std::string ("Frame from cycle 34060:"),                                               lines[3]);
            Assert::AreEqual (std::string ("  cycle        34065  line   0  h  5  $C051  TEXT on, MIXED on, HIRES off"), lines[4]);
        }



        //  An Apple ///'s CPU runs up to two cycles for each of the beam's, so
        //  two entries of one frame can have different starts. The same line
        //  of the next frame is in another frame at either speed.
        TEST_METHOD (FormatEntries_AFastCpusEntriesAreInOneFrame)
        {
            std::vector<DebugEventEntry<IoEvent>>  entries;
            std::vector<std::string>               lines;



            entries.push_back (MakeVideo (17030, 10, 0,  0xC051, IoEventLog::kColor, 0));
            entries.push_back (MakeVideo (17030, 200, 0, 0xC052, 0, IoEventLog::k80Col));
            entries.push_back (MakeVideo (17030, 200, 3, 0xC055, IoEventLog::kPage2, 0));

            entries[1].event.cycle += 190 * VideoTiming::kCyclesPerScanline;
            entries[2].event.cycle  = entries[1].event.cycle + VideoTiming::kCyclesPerFrame;

            IoEventLog::FormatEntries (entries, lines);

            Assert::AreEqual ((size_t) 5, lines.size());
            Assert::AreEqual (std::string ("Frame from cycle 17030:"), lines[0]);
            Assert::IsTrue   (lines[2].ends_with ("80COL off"));
            Assert::IsTrue   (lines[3].starts_with ("Frame from cycle"));
            Assert::IsTrue   (lines[4].ends_with ("PAGE2 on"));
        }



        //  An AY write has no address, so its line has the card's slot there.
        TEST_METHOD (FormatEntries_AnAyWriteHasItsCardsSlot)
        {
            std::vector<DebugEventEntry<IoEvent>>  entries = { MakeSound (IoEventKind::AyWrite, 150, 0, 0, 7, 0x38) };
            std::vector<std::string>               lines;



            entries[0].event.slot = 5;
            IoEventLog::FormatEntries (entries, lines);

            Assert::AreEqual (std::string ("cycle          150            S5     AY 1 R07 = $38"), lines.at (0));
        }



        //  The speaker and the card count their own cycles since the last; a
        //  stretch that can't be rebuilt starts both again.
        TEST_METHOD (FormatEntries_GivesTheCyclesSinceTheLastOfItsKind)
        {
            std::vector<DebugEventEntry<IoEvent>>  entries;
            std::vector<std::string>               lines;
            DebugEventEntry<IoEvent>               lost;



            lost.kind = DebugEventEntryKind::Unavailable;

            entries.push_back (MakeSound (IoEventKind::Speaker,  100, 0xC030));
            entries.push_back (MakeSound (IoEventKind::ViaWrite, 110, 0xC401, 0, 1, 0x07));
            entries.push_back (MakeSound (IoEventKind::Speaker,  123, 0xC030));
            entries.push_back (MakeSound (IoEventKind::AyWrite,  150, 0,      0, 7, 0x38));
            entries.push_back (lost);
            entries.push_back (MakeSound (IoEventKind::Speaker,  200, 0xC030));

            IoEventLog::FormatEntries (entries, lines);

            Assert::AreEqual ((size_t) 6, lines.size());
            Assert::AreEqual (std::string ("cycle          100            $C030  Speaker toggled"), lines[0], L"nothing before it");
            Assert::AreEqual (std::string ("cycle          110            $C401  6522 1 ORA = $07"), lines[1]);
            Assert::AreEqual (std::string ("cycle          123       +23  $C030  Speaker toggled"), lines[2]);
            Assert::AreEqual (std::string ("cycle          150       +40         AY 1 R07 = $38"), lines[3]);
            Assert::AreEqual (std::string ("The entries before here cannot be rebuilt: other disks were in the drives."), lines[4]);
            Assert::AreEqual (std::string ("cycle          200            $C030  Speaker toggled"), lines[5], L"the count starts again");
        }


        TEST_METHOD (FormatSerialLines_ListsTheLinesOnInOrder)
        {
            Assert::AreEqual (std::string ("CTS DSR DCD"), IoEventLog::FormatSerialLines (IoEventLog::kLineDcd | IoEventLog::kLineCts | IoEventLog::kLineDsr));
            Assert::AreEqual (std::string ("DTR RTS"),     IoEventLog::FormatSerialLines (IoEventLog::kLineDtr | IoEventLog::kLineRts));
            Assert::AreEqual (std::string ("none"),        IoEventLog::FormatSerialLines (0));
        }


        TEST_METHOD (FormatReceiveErrors_ListsEachError)
        {
            Assert::AreEqual (std::string (""),                             IoEventLog::FormatReceiveErrors (0));
            Assert::AreEqual (std::string (", framing error"),              IoEventLog::FormatReceiveErrors (0x02));
            Assert::AreEqual (std::string (", parity and framing errors"),  IoEventLog::FormatReceiveErrors (0x03));
            Assert::AreEqual (std::string (", parity, framing and overrun errors"), IoEventLog::FormatReceiveErrors (0x07));
        }


        TEST_METHOD (FormatEvent_ListsReceiveErrorsAndConnections)
        {
            IoEvent  received;
            IoEvent  opened;
            IoEvent  closed;



            received.kind  = IoEventKind::SerialReceived;
            received.value = 0x41;
            received.chip  = Acia6551::kCommPortBuiltIn | 1;
            received.reg   = 0x02;

            opened.kind  = IoEventKind::SerialConnection;
            opened.chip  = Acia6551::kCommPortBuiltIn | 2;
            opened.value = 1;

            closed.kind  = IoEventKind::SerialConnection;
            closed.chip  = Acia6551::kCommPortBuiltIn | 2;

            Assert::AreEqual (std::string ("Port 1 received $41, framing error"), IoEventLog::FormatEvent (received));
            Assert::AreEqual (std::string ("Port 2 connection opened"),           IoEventLog::FormatEvent (opened));
            Assert::AreEqual (std::string ("Port 2 connection closed"),           IoEventLog::FormatEvent (closed));
        }


        TEST_METHOD (GetLog_PutsAConnectionInTheSerialLog)
        {
            Assert::IsTrue (IoEventLog::GetLog (IoEventKind::SerialConnection) == IoLogKind::Serial);
            Assert::IsTrue (IoEventLog::GetLog (IoEventKind::SerialReceived)   == IoLogKind::Serial);
            Assert::IsTrue (IoEventLog::GetLog (IoEventKind::SocketState)      == IoLogKind::Network);
        }


        //  A serial entry's port is a card's slot, or one of the //c's two
        //  built-in ports.
        TEST_METHOD (ASerialPortIsACardsSlotOrABuiltInPort)
        {
            IoEvent  entry;



            Assert::AreEqual (std::string ("Slot 2"), IoEventLog::GetSerialPortName (2));
            Assert::AreEqual (std::string ("Port 1"), IoEventLog::GetSerialPortName (Acia6551::kCommPortBuiltIn | 1));
            Assert::AreEqual (std::string ("Port 2"), IoEventLog::GetSerialPortName (Acia6551::kCommPortBuiltIn | 2));
            Assert::AreEqual (std::string ("Built-in"), IoEventLog::GetSerialPortName (Acia6551::kCommPortBuiltIn));

            entry.kind  = IoEventKind::SerialSent;
            entry.chip  = 2;
            entry.value = 0x41;
            Assert::AreEqual (std::string ("Slot 2 sent $41"), IoEventLog::FormatEvent (entry));
        }


        //  A printed character is listed after its byte; a space or a control
        //  code has the byte alone.
        TEST_METHOD (APrintedSpaceHasNoCommaAfterItsByte)
        {
            IoEvent  entry;



            entry.kind  = IoEventKind::PrinterByte;
            entry.value = 0xC8;
            Assert::AreEqual (std::string ("Wrote $C8, H"), IoEventLog::FormatEvent (entry));

            entry.value = 0xA0;
            Assert::AreEqual (std::string ("Wrote $A0"), IoEventLog::FormatEvent (entry));

            entry.value = 0x8D;
            Assert::AreEqual (std::string ("Wrote $8D"), IoEventLog::FormatEvent (entry));
        }


        static std::string FormatSpeech (Byte reg, Byte value)
        {
            IoEvent  entry;



            entry.kind  = IoEventKind::SpeechWrite;
            entry.reg   = reg;
            entry.value = value;

            return IoEventLog::FormatEvent (entry);
        }


        TEST_METHOD (ASpeechWriteIsDecodedByRegister)
        {
            Assert::AreEqual (std::string ("SSI-263 phoneme $14 IU (you), duration $3"), FormatSpeech (Ssi263::kRegDurationPhoneme, 0xD4));
            Assert::AreEqual (std::string ("SSI-263 inflection = $99"),                  FormatSpeech (Ssi263::kRegInflection,      0x99));
            Assert::AreEqual (std::string ("SSI-263 rate $A, inflection bits $9"),       FormatSpeech (Ssi263::kRegRateInflection,  0xA9));
            Assert::AreEqual (std::string ("SSI-263 power on, articulation $5, amplitude $C"),   FormatSpeech (Ssi263::kRegCtlArtAmp, 0x5C));
            Assert::AreEqual (std::string ("SSI-263 power down, articulation $0, amplitude $0"), FormatSpeech (Ssi263::kRegCtlArtAmp, 0x80));
            Assert::AreEqual (std::string ("SSI-263 filter = $E6"),                      FormatSpeech (Ssi263::kRegFilterFreq,      0xE6));
        }


        TEST_METHOD (FormatEntries_ListsASpeechWriteWithItsAddress)
        {
            std::vector<DebugEventEntry<IoEvent>>  entries;
            std::vector<std::string>               lines;



            entries.push_back (MakeSound (IoEventKind::ViaWrite,    100, 0xC444, 0, 4, 0xE6));
            entries.push_back (MakeSound (IoEventKind::SpeechWrite, 100, 0xC444, 0, Ssi263::kRegFilterFreq, 0xE6));

            IoEventLog::FormatEntries (entries, lines);

            Assert::AreEqual (std::string ("cycle          100        +0  $C444  SSI-263 filter = $E6"), lines[1]);
        }
    };
}
