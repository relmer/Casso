#include "Pch.h"

#include "Debugger/DeviceEventText.h"
#include "Debugger/DiskLogicalMap.h"
#include "Debugger/IoEventLog.h"
#include "Devices/BlockDevice/BlockDeviceEvent.h"
#include "Devices/Floppy35/Floppy35Event.h"
#include "Devices/Ssi263.h"
#include "Ui/Debugger/Panes/CommLogPane.h"
#include "Ui/Debugger/Panes/DeviceLogPane.h"
#include "Ui/Debugger/Panes/DiskLogPane.h"
#include "Ui/Debugger/Panes/InputLogPane.h"
#include "Ui/Debugger/Panes/IoLogPane.h"
#include "Ui/Debugger/Panes/MemoryLogGrouper.h"
#include "Ui/Debugger/Panes/ProDosFileMap.h"
#include "Ui/Debugger/Panes/SectorFileMap.h"
#include "Ui/Debugger/Panes/SoundLanes.h"
#include "Ui/Debugger/Panes/ToggleRuns.h"
#include "Ui/Debugger/Panes/XmodemFrame.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





namespace LogGrouperTests
{
    using Bytes = std::vector<Byte>;


    template <typename T>
    static std::vector<std::wstring>  GetColumn (const EventLogPane<T> & pane, size_t column)
    {
        std::vector<std::wstring>        texts;
        std::vector<DxuiListView::Cell>  cells;



        for (size_t i = 0; i < pane.GetView().size(); i++)
        {
            pane.ProvideRow ((int) i, cells);
            texts.push_back (cells[column].text);
        }

        return texts;
    }


    static IoLogRow  MakeIo (uint64_t position, const IoEvent & event, Bytes data = {})
    {
        IoLogRow  row;



        row.position    = position;
        row.cycle       = event.cycle;
        row.event       = event;
        row.data        = data.empty() ? nullptr : std::make_shared<const Bytes> (std::move (data));

        return row;
    }


    static InputLogRow  MakeKey (uint64_t position, uint64_t cycle, InputEventType type, Byte key)
    {
        InputLogRow  row;



        row.position                   = position;
        row.cycle                      = cycle;
        row.event.category             = InputEventCategory::Host;
        row.event.type                 = type;
        row.event.payload.key.ascii    = key;

        return row;
    }


    static InputLogRow  MakeRead (uint64_t position, uint64_t cycle, InputEventType type)
    {
        InputLogRow  row;



        row.position                 = position;
        row.cycle                    = cycle;
        row.event.category           = InputEventCategory::Guest;
        row.event.type               = type;
        row.event.payload.io.address = 0xC000;
        row.event.payload.io.flags   = InputEvent::kFlagStrobe;

        return row;
    }


    //  The rows in a pane that starts at the machine's start, with a row above
    //  them that reads so.
    template <typename Pane, typename Row>
    static void  Show (Pane & pane, std::vector<Row> rows)
    {
        DebugLogDelta<decltype (Row::event)>  delta;



        pane.Configure();

        delta.isReset   = true;
        delta.isAtStart = true;
        delta.newer     = std::move (rows);

        pane.Apply (delta);
        pane.Refresh();
    }


    //  A volume directory's first block, with one file.
    static Bytes  MakeDirectory (std::string_view volume, std::string_view file, Byte storage, Word key)
    {
        constexpr size_t  kEntryAt = 4 + 39;
        Bytes             block (ProDosFileMap::kBlockBytes, 0);



        block[4]            = (Byte) (0xF0 | volume.size());
        block[0x23]         = 39;
        block[0x24]         = 13;
        block[0x27]         = 6;
        block[kEntryAt]     = (Byte) (((size_t) storage << 4) | file.size());
        block[kEntryAt+0x11] = (Byte) key;
        block[kEntryAt+0x12] = (Byte) (key >> 8);

        std::ranges::copy (volume, block.begin() + 5);
        std::ranges::copy (file,   block.begin() + kEntryAt + 1);

        return block;
    }


    static DiskLogRow  MakeBlock (uint64_t position, BlockDeviceOp op, uint32_t block, Bytes bytes = {})
    {
        DiskLogRow  row;



        row.position            = position;
        row.cycle               = position * 100;
        row.event.type          = Disk2EventType::BlockDrive;
        row.event.cycle         = row.cycle;
        row.event.slot          = 5;
        row.event.drive         = -1;
        row.event.payload.block = { block, 1, 6, BlockDeviceKind::Scsi, op, 0 };
        row.data                = bytes.empty() ? nullptr : std::make_shared<const std::vector<Byte>> (std::move (bytes));

        return row;
    }


    static DiskLogRow  MakeFloppy (uint64_t position, Floppy35Op op, uint8_t track, uint8_t side, uint8_t sector)
    {
        DiskLogRow  row;



        row.position               = position;
        row.cycle                  = position * 1000;
        row.event.type             = Disk2EventType::Floppy35;
        row.event.cycle            = row.cycle;
        row.event.drive            = 0;
        row.event.payload.floppy35 = { op, track, side, sector };

        return row;
    }





    TEST_CLASS (LogGrouperTests)
    {
    public:

        //  A toggle each 1,160 cycles is a 440 Hz tone.
        TEST_METHOD (SpeakerTogglesAreOneRowWithTheirTone)
        {
            DxuiListView           list;
            IoLogPane              pane (&list, [] (const DebugLogRequest &) {}, false);
            std::vector<IoLogRow>  rows;



            for (uint64_t i = 0; i < 100; i++)
            {
                rows.push_back (MakeIo (i + 1, { .cycle = 1000 + i * 1160, .kind = IoEventKind::Speaker, .address = 0xC030, .block = 0x0310 }));
            }

            Show (pane, rows);

            Assert::AreEqual ((size_t) 2, pane.GetView().size());
            Assert::IsTrue   (GetColumn (pane, IoLogPane::kEvent)[1].starts_with (L"440 Hz (A4"), GetColumn (pane, IoLogPane::kEvent)[1].c_str());
            Assert::AreEqual (std::wstring (L"$0310"), GetColumn (pane, IoLogPane::kPc)[1]);

            pane.OpenGroup (1, true);
            pane.Refresh();
            Assert::AreEqual ((size_t) 102, pane.GetView().size(), L"an open row has each of its toggles under it");

            pane.OpenGroup (1, false);
            pane.Refresh();
            Assert::AreEqual ((size_t) 2, pane.GetView().size());

            pane.SetEveryRowShown (true);
            pane.Refresh();
            Assert::AreEqual ((size_t) 101, pane.GetView().size());
        }


        //  A write of both halves of a tone's period and of its volume. The
        //  AY's clock is the machine's, and it divides that by 16.
        TEST_METHOD (ARowBeforeAResetKeepsItsTone)
        {
            DxuiListView           list;
            IoLogPane              pane (&list, [] (const DebugLogRequest &) {}, false);
            std::vector<IoLogRow>  rows;



            for (uint64_t i = 0; i < 100; i++)
            {
                rows.push_back (MakeIo (i + 1, { .cycle = 1000 + i * 1160, .kind = IoEventKind::Speaker, .address = 0xC030 }));
            }

            rows.push_back (MakeIo (101, { .cycle = 200'000 }));
            rows.back().kind = DebugLogRowKind::Reset;

            Show (pane, rows);

            Assert::AreEqual ((size_t) 3, pane.GetView().size());
            Assert::IsTrue   (GetColumn (pane, IoLogPane::kEvent)[1].starts_with (L"440 Hz (A4"), GetColumn (pane, IoLogPane::kEvent)[1].c_str());
        }


        TEST_METHOD (TheSpeakerAndEachChannelHaveALane)
        {
            constexpr size_t               kSpeaker = 0;
            constexpr size_t               kA       = 1;
            constexpr size_t               kB       = 2;
            SoundLogGrouper                sounds;
            SoundLogGrouper                earlier;
            std::vector<CommLane>          lanes;
            std::vector<IoLogRow>          rows;
            uint64_t                       position = 1;
            auto                           write    = [&] (uint64_t cycle, Byte reg, Byte value)
            {
                rows.push_back (MakeIo (position++, { .cycle = cycle, .kind = IoEventKind::AyWrite, .slot = 4, .reg = reg, .value = value }));
            };



            //  A note on channel A, an octave higher at 40000, off at 60000.
            write (1000,   0, 145);
            write (1040,   1, 0);
            write (1080,   7, 0x3E);
            write (1120,   8, 12);
            write (40'000, 0, 72);
            write (60'000, 8, 0);

            for (uint64_t i = 0; i < 20; i++)
            {
                rows.push_back (MakeIo (position++, { .cycle = 100'000 + i * 1160, .kind = IoEventKind::Speaker, .address = 0xC030 }));
            }

            sounds.Build      (rows, UINT64_MAX, true);
            SoundLanes::Build (rows, sounds, UINT64_MAX, 10'000, 200'000, lanes);

            Assert::AreEqual ((size_t) 4, lanes.size());
            Assert::AreEqual (std::wstring (L"AY 1 A"), lanes[kA].name);
            Assert::AreEqual ((size_t) 2, lanes[kA].segments.size());
            Assert::IsTrue   (lanes[kA].segments[0].note.starts_with (L"440 Hz (A4"), lanes[kA].segments[0].note.c_str());
            Assert::IsTrue   (lanes[kA].segments[0].note.ends_with (L", volume 12"), L"from the writes before the span");
            Assert::AreEqual ((uint64_t) 40'000, lanes[kA].segments[1].first);
            Assert::AreEqual ((uint64_t) 60'000, lanes[kA].segments[1].last);
            Assert::AreEqual (12, lanes[kA].segments[1].level - lanes[kA].segments[0].level, L"an octave up");
            Assert::IsTrue   (lanes[kB].segments.empty());

            Assert::AreEqual ((size_t) 1, lanes[kSpeaker].segments.size());
            Assert::AreEqual ((uint64_t) 100'000, lanes[kSpeaker].segments[0].first);
            Assert::IsTrue   (lanes[kSpeaker].segments[0].note.starts_with (L"440 Hz (A4"));

            SoundLanes::Build (rows, sounds, UINT64_MAX, 50'000, 55'000, lanes);
            Assert::AreEqual ((size_t) 1, lanes[kA].segments.size(), L"the note goes on through a span with no writes");

            earlier.Build     (rows, rows[1].position, true);
            SoundLanes::Build (rows, earlier, rows[1].position, 0, 200'000, lanes);
            Assert::AreEqual ((size_t) 4, lanes.size());
            Assert::IsTrue   (lanes[kA].segments.empty(), L"the machine is before the note");

            rows[4].kind = DebugLogRowKind::Reset;
            sounds.Build (rows, UINT64_MAX, true);
            Assert::IsNotNull (sounds.FindRegisters ({ 4, 0 }, 3));
            Assert::IsNull    (sounds.FindRegisters ({ 4, 0 }, 5), L"a reset clears the registers");
        }


        TEST_METHOD (EachCardsSpeechChipHasALane)
        {
            constexpr Byte         kAe      = 0x0C;
            constexpr Byte         kHalf    = 0x07;
            constexpr Byte         kFull    = 0x0F;
            constexpr Byte         kPitch   = 0xB7;       // with bit 11, 218 Hz
            SoundLogGrouper        sounds;
            std::vector<CommLane>  lanes;
            std::vector<IoLogRow>  rows;
            uint64_t               position = 1;
            auto                   write    = [&] (uint64_t cycle, Byte slot, Byte reg, Byte value)
            {
                rows.push_back (MakeIo (position++, { .cycle = cycle, .kind = IoEventKind::SpeechWrite, .slot = slot, .reg = reg, .value = value }));
            };



            rows.push_back (MakeIo (position++, { .cycle = 500, .kind = IoEventKind::AyWrite, .slot = 5, .reg = 8, .value = 12 }));

            //  Slot 4 speaks from before the span to its power down, slot 5
            //  from inside it and up to a pause.
            write (1'000,  4, Ssi263::kRegDurationPhoneme, kAe);
            write (1'050,  4, Ssi263::kRegCtlArtAmp,       kFull);
            write (1'060,  4, Ssi263::kRegInflection,      kPitch);
            write (1'070,  4, Ssi263::kRegRateInflection,  Ssi263::kInflect11);
            write (20'000, 5, Ssi263::kRegCtlArtAmp,       kHalf);
            write (20'050, 5, Ssi263::kRegDurationPhoneme, kAe);
            write (30'000, 5, Ssi263::kRegDurationPhoneme, kAe);
            write (50'000, 4, Ssi263::kRegCtlArtAmp,       Ssi263::kCtl | kFull);
            write (60'000, 5, Ssi263::kRegDurationPhoneme, Ssi263::kPausePhoneme);

            sounds.Build      (rows, UINT64_MAX, true);
            SoundLanes::Build (rows, sounds, UINT64_MAX, 10'000, 100'000, lanes);

            Assert::AreEqual ((size_t) 6, lanes.size());
            Assert::AreEqual (std::wstring (L"Slot 4 SSI-263"), lanes[1].name);
            Assert::AreEqual (std::wstring (L"Slot 5 AY 1 A"),  lanes[2].name);
            Assert::AreEqual (std::wstring (L"Slot 5 SSI-263"), lanes[5].name);

            Assert::AreEqual ((size_t) 1, lanes[1].segments.size());
            Assert::AreEqual ((uint64_t) 50'000, lanes[1].segments[0].last, L"the power turned off");
            Assert::AreEqual (SoundLanes::GetLevel (218.0), lanes[1].segments[0].level);
            Assert::AreEqual (std::wstring (L"phoneme AE (dad), 218 Hz (A3 -12), amplitude 15"), lanes[1].segments[0].note);

            Assert::AreEqual ((size_t) 1, lanes[5].segments.size(), L"the same phoneme again goes on");
            Assert::AreEqual ((uint64_t) 20'000, lanes[5].segments[0].first);
            Assert::AreEqual ((uint64_t) 60'000, lanes[5].segments[0].last);
            Assert::AreEqual (SoundLanes::GetLevel (0.0), lanes[5].segments[0].level, L"no pitch in the log yet");

            rows.back().event.chip = 1;
            sounds.Build      (rows, UINT64_MAX, true);
            SoundLanes::Build (rows, sounds, UINT64_MAX, 10'000, 100'000, lanes);
            Assert::AreEqual (std::wstring (L"Slot 5 SSI-263 #1"), lanes[5].name);
            Assert::AreEqual (std::wstring (L"Slot 5 SSI-263 #2"), lanes[6].name);
        }


        TEST_METHOD (WritesOfOneUpdateAreOneRowWithItsNotes)
        {
            constexpr std::array<std::pair<Byte, Byte>, 3>  kWrites = { { { 0, 145 }, { 1, 0 }, { 8, 12 } } };
            DxuiListView                                    list;
            IoLogPane                                       pane (&list, [] (const DebugLogRequest &) {}, false);
            std::vector<IoLogRow>                           rows;
            uint64_t                                        at   = 1;



            for (const auto & [reg, value] : kWrites)
            {
                rows.push_back (MakeIo (at, { .cycle = at * 50,      .kind = IoEventKind::ViaWrite, .address = 0xC400, .slot = 4, .value = 4 }));
                rows.push_back (MakeIo (at, { .cycle = at * 50 + 10, .kind = IoEventKind::AyWrite,  .slot = 4, .reg = reg, .value = value }));
                at++;
            }

            Show (pane, rows);

            Assert::AreEqual ((size_t) 2, pane.GetView().size());
            Assert::IsTrue   (GetColumn (pane, IoLogPane::kEvent)[1].starts_with (L"Tone A 440 Hz (A4"),  GetColumn (pane, IoLogPane::kEvent)[1].c_str());
            Assert::IsTrue   (GetColumn (pane, IoLogPane::kEvent)[1].contains    (L", volume A 12"), GetColumn (pane, IoLogPane::kEvent)[1].c_str());
            Assert::AreEqual (std::wstring (L"AY 1"), GetColumn (pane, IoLogPane::kSource)[1]);
            Assert::IsTrue   (pane.GetFilterValues (IoLogPane::kSource) == std::vector<std::wstring> { L"6522 1", L"AY 1" });
        }


        //  The AY's two port registers make no sound, and an update of only
        //  those had an empty Event.
        TEST_METHOD (AnUpdateOfTheAysPortsHasAnEvent)
        {
            DxuiListView           list;
            IoLogPane              pane (&list, [] (const DebugLogRequest &) {}, false);
            std::vector<IoLogRow>  rows;



            rows.push_back (MakeIo (1, { .cycle = 50, .kind = IoEventKind::AyWrite, .slot = 4, .reg = 14, .value = 0x00 }));
            rows.push_back (MakeIo (2, { .cycle = 90, .kind = IoEventKind::AyWrite, .slot = 4, .reg = 15, .value = 0xFF }));

            Show (pane, rows);

            Assert::AreEqual ((size_t) 2, pane.GetView().size());
            Assert::AreEqual (std::wstring (L"Port A $00, port B $FF"), GetColumn (pane, IoLogPane::kEvent)[1]);
        }


        TEST_METHOD (AnInterruptIsOneRowFromItsRequestToItsEnd)
        {
            DxuiListView   list;
            DeviceLogPane  pane (&list, [] (const DebugLogRequest &) {}, IoLogKind::Interrupt, [] (Word) { return std::wstring (L"MAINLOOP"); });



            Show (pane, std::vector<IoLogRow> {
                MakeIo (1, { .cycle = 1000,  .kind = IoEventKind::InterruptOn,    .slot = 4, .reg = 1 }),
                MakeIo (2, { .cycle = 1005,  .kind = IoEventKind::InterruptTaken, .address = 0x0C12, .code = { 0xD0, 0xFC, 0x60 } }),
                MakeIo (3, { .cycle = 1417,  .kind = IoEventKind::InterruptOff,   .slot = 4, .reg = 1, .block = 0x0D00 }),
                MakeIo (4, { .cycle = 18008, .kind = IoEventKind::InterruptOn,    .slot = 4, .reg = 1 }) });

            Assert::AreEqual ((size_t) 3, pane.GetView().size());
            Assert::AreEqual (std::wstring (L"Serviced"), GetColumn (pane, DeviceLogPane::kEvent)[1]);
            Assert::AreEqual (std::wstring (L"$0C12 MAINLOOP"), GetColumn (pane, DeviceLogPane::kPc)[1]);
            Assert::AreEqual (std::wstring (L"BNE $0C10"),      GetColumn (pane, DeviceLogPane::kInstruction)[1]);
        }


        TEST_METHOD (AnInterruptShowsItsHandlerAndTheMousesMovement)
        {
            constexpr Byte  kLeftAndUp = (1 << IoEventLog::kMouseLeft) | (1 << IoEventLog::kMouseUp);
            constexpr Byte  kMovement  = (Byte) IrqDevice::MouseMovement;
            DxuiListView    list;
            DeviceLogPane   pane (&list, [] (const DebugLogRequest &) {}, IoLogKind::Interrupt, [] (Word address) { return std::wstring ((address == 0x6000) ? L"TICK" : L""); });



            Show (pane, std::vector<IoLogRow> {
                MakeIo (1, { .cycle = 1000, .kind = IoEventKind::InterruptOn,    .chip = kMovement, .value = kLeftAndUp }),
                MakeIo (2, { .cycle = 1005, .kind = IoEventKind::InterruptTaken, .address = 0x0C12, .turnedOn = 0xC3FA, .turnedOff = 0x6000 }),
                MakeIo (3, { .cycle = 1417, .kind = IoEventKind::InterruptOff,   .chip = kMovement }),
                MakeIo (4, { .cycle = 2000, .kind = IoEventKind::InterruptTaken, .address = 0x0C12, .turnedOn = 0x7000, .value = 1 }) });

            Assert::AreEqual ((size_t) 3, pane.GetView().size());
            Assert::AreEqual (std::wstring (L"Serviced, moved left and up"), GetColumn (pane, DeviceLogPane::kEvent)[1]);
            Assert::AreEqual (std::wstring (L"$6000 TICK"),     GetColumn (pane, DeviceLogPane::kHandler)[1]);
            Assert::AreEqual (std::wstring (L"Mouse movement"), GetColumn (pane, DeviceLogPane::kSource)[1]);
            Assert::AreEqual (std::wstring (L"NMI"),            GetColumn (pane, DeviceLogPane::kEvent)[2]);
            Assert::AreEqual (std::wstring (L"$7000"),          GetColumn (pane, DeviceLogPane::kHandler)[2]);
        }


        //  The memory log has no Source column, where the other logs' reset
        //  rows have their label.
        TEST_METHOD (TheMemoryLogsResetRowHasItsLabel)
        {
            DxuiListView           list;
            DeviceLogPane          pane (&list, [] (const DebugLogRequest &) {}, IoLogKind::Memory);
            std::vector<IoLogRow>  rows;



            rows.push_back (MakeIo (1, { .cycle = 100 }));
            rows.back().kind = DebugLogRowKind::Reset;

            Show (pane, rows);

            Assert::IsTrue   (pane.IsColumnShown (DeviceLogPane::kEvent));
            Assert::AreEqual (std::wstring (L"Reset"), GetColumn (pane, DeviceLogPane::kEvent)[1]);
        }


        TEST_METHOD (ARepeatedMapChangeHasItsCountAndTheMap)
        {
            using L = IoEventLog;

            DxuiListView           list;
            DeviceLogPane          pane (&list, [] (const DebugLogRequest &) {}, IoLogKind::Memory);
            std::vector<IoLogRow>  rows;



            for (uint64_t i = 0; i < 6; i++)
            {
                bool  isOn = (i % 2) == 0;

                rows.push_back (MakeIo (i + 1, { .cycle     = i * 100,
                                                 .kind      = IoEventKind::MemorySwitch,
                                                 .address   = (Word) (isOn ? 0xC080 : 0xC082),
                                                 .turnedOn  = (uint16_t) (isOn ? L::kMapLcRead : 0),
                                                 .turnedOff = (uint16_t) (isOn ? 0 : L::kMapLcRead),
                                                 .length    = (uint16_t) (isOn ? L::kMapLcRead | L::kMapLcBank2 : L::kMapLcBank2),
                                                 .block     = (uint32_t) (isOn ? 0x0800 : 0x0810) }));
            }

            Show (pane, rows);

            Assert::AreEqual ((size_t) 3, pane.GetView().size());
            Assert::IsTrue   (GetColumn (pane, DeviceLogPane::kEvent)[1].ends_with (L" (3 times)"));
            Assert::AreEqual (std::wstring (L"Main RAM, RAM bank 2 at $D000, write protected"), GetColumn (pane, DeviceLogPane::kMemory)[1]);
            Assert::AreEqual (std::wstring (L"Main RAM, ROM at $D000"),                         GetColumn (pane, DeviceLogPane::kMemory)[2]);
            Assert::AreEqual (std::wstring (L"$0800"),                                          GetColumn (pane, DeviceLogPane::kPc)[1]);
        }


        //  Two switches that take turns: the entries of each are between the
        //  other's.
        static std::vector<IoLogRow>  MakeTurns (uint64_t first, uint64_t count)
        {
            std::vector<IoLogRow>  rows;



            for (uint64_t i = first; i < first + count; i++)
            {
                rows.push_back (MakeIo (i + 1, { .cycle    = i * 100,
                                                 .kind     = IoEventKind::MemorySwitch,
                                                 .address  = (Word) ((i % 2) == 0 ? 0xC080 : 0xC082),
                                                 .turnedOn = (uint16_t) ((i % 2) == 0 ? IoEventLog::kMapLcRead : 0),
                                                 .block    = (uint32_t) ((i % 2) == 0 ? 0x0800 : 0x0810) }));
            }

            return rows;
        }


        TEST_METHOD (AnOpenRowsEntriesAreDirectlyBelowIt)
        {
            DxuiListView                list;
            DeviceLogPane               pane (&list, [] (const DebugLogRequest &) {}, IoLogKind::Memory);
            DebugLogDelta<IoEvent>      delta;



            Show (pane, MakeTurns (0, 6));
            Assert::IsTrue (pane.GetView() == std::vector<int> { DeviceLogPane::kTopRow, 0, 1 });

            pane.OpenGroup (1, true);
            pane.Refresh();
            Assert::IsTrue (pane.GetView() == std::vector<int> { DeviceLogPane::kTopRow, 0, 0, 2, 4, 1 }, L"the first entry is under the row too, and the other switch's row is after them");

            //  Newer entries of both, with the first one's row open.
            delta.newer = MakeTurns (6, 3);
            pane.Apply (delta);
            pane.Refresh();
            Assert::IsTrue (pane.GetView() == std::vector<int> { DeviceLogPane::kTopRow, 0, 0, 2, 4, 6, 8, 1 });

            pane.OpenGroup (7, true);
            pane.Refresh();
            Assert::IsTrue (pane.GetView() == std::vector<int> { DeviceLogPane::kTopRow, 0, 0, 2, 4, 6, 8, 1, 1, 3, 5, 7 });

            pane.OpenGroup (1, false);
            pane.Refresh();
            Assert::IsTrue (pane.GetView() == std::vector<int> { DeviceLogPane::kTopRow, 0, 1, 1, 3, 5, 7 });
        }


        TEST_METHOD (AnOpenRowsEntriesStayBelowItInASortedList)
        {
            DxuiListView   list;
            DeviceLogPane  pane (&list, [] (const DebugLogRequest &) {}, IoLogKind::Memory);



            Show (pane, MakeTurns (0, 6));

            pane.SortBy (DeviceLogPane::kCycleColumn);
            pane.SortBy (DeviceLogPane::kCycleColumn);
            pane.Refresh();
            Assert::IsTrue (pane.GetView() == std::vector<int> { 1, 0 }, L"the newest first");

            pane.OpenGroup (0, true);
            pane.Refresh();
            Assert::IsTrue (pane.GetView() == std::vector<int> { 1, 1, 3, 5, 0 });
        }


        //  A selected row stays selected as rows are added above it.
        TEST_METHOD (ANewerEntryOfAnOpenRowKeepsTheSelection)
        {
            DxuiListView            list;
            DeviceLogPane           pane (&list, [] (const DebugLogRequest &) {}, IoLogKind::Memory);
            DebugLogDelta<IoEvent>  delta;



            Show (pane, MakeTurns (0, 6));
            pane.OpenGroup (1, true);
            pane.Refresh();
            list.SetSelectedRow (5);

            delta.newer = MakeTurns (6, 1);
            pane.Apply (delta);
            pane.Refresh();

            Assert::AreEqual (6, list.GetSelectedRow());
            Assert::AreEqual (1, pane.GetView()[6]);
        }


        //  The first of the three blocks has a row too, so the rows' bytes add up
        //  to the group's. The hex view has the group's bytes once, whether or
        //  not the group is open.
        TEST_METHOD (AnOpenRowsBytesAreThoseOfTheRowsUnderIt)
        {
            DxuiListView                     list;
            DiskLogPane                      pane (&list, [] (const DebugLogRequest &) {});
            std::vector<DiskLogRow>          rows;
            DiskLogDelta                     delta;
            std::vector<DxuiListView::Cell>  cells;



            for (uint32_t i = 0; i < 3; i++)
            {
                rows.push_back (MakeBlock (i + 1, BlockDeviceOp::Read, 6 + i, Bytes (ProDosFileMap::kBlockBytes, (Byte) i)));
            }

            Show (pane, rows);
            Assert::AreEqual (std::wstring (L"1,536 bytes"), GetColumn (pane, DiskLogPane::kDetail)[1]);
            Assert::AreEqual ((size_t) 3, pane.GetHexParts (1).size());

            pane.OpenGroup (1, true);
            pane.Refresh();

            Assert::AreEqual ((size_t) 5, pane.GetView().size());
            Assert::AreEqual (std::wstring (L"Blocks 6-8"), GetColumn (pane, DiskLogPane::kLocation)[1]);

            for (int i = 0; i < 3; i++)
            {
                pane.ProvideRow (2 + i, cells);
                Assert::AreEqual (std::format (L"Block {}", 6 + i), cells[DiskLogPane::kLocation].text);
                Assert::IsTrue   (cells[DiskLogPane::kDetail].text.starts_with (L"512 bytes"), cells[DiskLogPane::kDetail].text.c_str());
                Assert::AreEqual (1, cells[DiskLogPane::kDetail].treeDepth);
                Assert::IsTrue   (cells[DiskLogPane::kDetail].twisty == DxuiListView::Cell::Twisty::None);

                Assert::AreEqual ((size_t) 1, pane.GetHexParts (2 + i).size());
                Assert::AreEqual ((Byte) i,   pane.GetHexParts (2 + i).front().bytes->front());
                Assert::IsTrue   (pane.IsUnderRow (2 + i, 1));
            }

            Assert::AreEqual ((size_t) 3, pane.GetHexParts (1).size());
            Assert::IsFalse  (pane.IsUnderRow (1, 2));

            //  The first entry stays selected, and not the group's row.
            list.SetSelectedRow (2);
            delta.newer = { MakeBlock (4, BlockDeviceOp::Read, 9, Bytes (ProDosFileMap::kBlockBytes, 3)) };
            pane.Apply (delta);
            pane.Refresh();
            Assert::IsTrue (list.GetSelectedRows() == std::vector<int> { 2 });

            pane.OpenGroup (2, false);
            pane.Refresh();
            Assert::AreEqual ((size_t) 2, pane.GetView().size(), L"closed from its first entry");
        }


        //  A column's filter is on the first entry's text for its row, and on the
        //  group's for the group's row.
        TEST_METHOD (AFilterHidesTheFirstEntryUnderAnOpenRow)
        {
            DxuiListView             list;
            DiskLogPane              pane (&list, [] (const DebugLogRequest &) {});
            std::vector<DiskLogRow>  rows;



            for (uint32_t i = 0; i < 3; i++)
            {
                rows.push_back (MakeBlock (i + 1, BlockDeviceOp::Read, 6 + i, Bytes (ProDosFileMap::kBlockBytes, (Byte) i)));
            }

            Show (pane, rows);
            pane.OpenGroup    (1, true);
            pane.SetTextMatch (DiskLogPane::kLocation, { L"8", false });
            pane.Refresh();

            Assert::IsTrue (pane.GetView() == std::vector<int> { DiskLogPane::kTopRow, 0, 2 }, L"\"Blocks 6-8\" and \"Block 8\"");
        }


        TEST_METHOD (APrintedLineIsOneRowAndItsBytesAreInTheHexView)
        {
            constexpr std::string_view  kText = "HELLO\r\nBYE\r\n";
            DxuiListView                list;
            DeviceLogPane               pane (&list, [] (const DebugLogRequest &) {}, IoLogKind::Device);
            std::vector<IoLogRow>       rows;



            for (size_t i = 0; i < kText.size(); i++)
            {
                rows.push_back (MakeIo (i + 1, { .cycle = i * 1000, .kind = IoEventKind::PrinterByte, .slot = 1, .value = (Byte) kText[i] }));
            }

            Show (pane, rows);

            Assert::AreEqual ((size_t) 3, pane.GetView().size());
            Assert::AreEqual (std::wstring (L"Printed \"HELLO\""), GetColumn (pane, DeviceLogPane::kEvent)[1]);
            Assert::AreEqual (std::wstring (L"Printed \"BYE\""),   GetColumn (pane, DeviceLogPane::kEvent)[2]);

            Assert::AreEqual ((size_t) 1, pane.GetHexParts (2).size());
            Assert::IsTrue   (*pane.GetHexParts (2).front().bytes == Bytes { 'B', 'Y', 'E', '\r', '\n' });
            Assert::IsTrue   (*pane.GetNewestPart().bytes         == Bytes { 'B', 'Y', 'E', '\r', '\n' });

            //  The newest row a filter lets through.
            pane.SetTextMatch (DeviceLogPane::kEvent, { L"hello", false });
            pane.Refresh();
            Assert::IsTrue   (*pane.GetNewestPart().bytes         == Bytes { 'H', 'E', 'L', 'L', 'O', '\r', '\n' });
        }


        //  A sapling's directory, index block and data, each read before the
        //  next.
        TEST_METHOD (BlocksOneAfterAnotherAreOneRowWithTheirFile)
        {
            DxuiListView   list;
            DiskLogPane    pane (&list, [] (const DebugLogRequest &) {});
            Bytes          index (ProDosFileMap::kBlockBytes, 0);
            Bytes          data  (ProDosFileMap::kBlockBytes, 1);



            index[0] = 63;
            index[1] = 64;
            index[2] = 65;

            Show (pane, std::vector<DiskLogRow> {
                MakeBlock (1, BlockDeviceOp::Read, 2, MakeDirectory ("SCSI", "NET", 2, 62)),
                MakeBlock (2, BlockDeviceOp::Read, 62, index),
                MakeBlock (3, BlockDeviceOp::Read, 63, data),
                MakeBlock (4, BlockDeviceOp::Read, 64, data),
                MakeBlock (5, BlockDeviceOp::Read, 65, data),
                MakeBlock (6, BlockDeviceOp::Read, 90, data) });

            Assert::AreEqual ((size_t) 5, pane.GetView().size());
            Assert::AreEqual (std::wstring (L"/SCSI directory"), GetColumn (pane, DiskLogPane::kFile)[1]);
            Assert::AreEqual (std::wstring (L"/SCSI/NET index"), GetColumn (pane, DiskLogPane::kFile)[2]);
            Assert::AreEqual (std::wstring (L"/SCSI/NET"),       GetColumn (pane, DiskLogPane::kFile)[3]);
            Assert::AreEqual (std::wstring (L"Block read"),      GetColumn (pane, DiskLogPane::kEvent)[3]);
            Assert::AreEqual (std::wstring (L"Blocks 63-65"),    GetColumn (pane, DiskLogPane::kLocation)[3]);
            Assert::AreEqual (std::wstring (L"1,536 bytes"),     GetColumn (pane, DiskLogPane::kDetail)[3]);
            Assert::AreEqual (std::wstring(),                    GetColumn (pane, DiskLogPane::kFile)[4], L"no directory read has the block");
        }


        //  A Disk II's event between two blocks ends their row.
        TEST_METHOD (AnotherDrivesEventEndsARunOfBlocks)
        {
            DxuiListView   list;
            DiskLogPane    pane  (&list, [] (const DebugLogRequest &) {});
            DiskLogRow     motor = MakeBlock (3, BlockDeviceOp::Read, 0);



            motor.event.type    = Disk2EventType::MotorEngaged;
            motor.event.slot    = 6;
            motor.event.drive   = 0;

            Show (pane, std::vector<DiskLogRow> { MakeBlock (1, BlockDeviceOp::Read, 10), MakeBlock (2, BlockDeviceOp::Read, 11), motor, MakeBlock (4, BlockDeviceOp::Read, 12) });

            Assert::AreEqual ((size_t) 4, pane.GetView().size());
            Assert::AreEqual (std::wstring (L"Blocks 10-11"),      GetColumn (pane, DiskLogPane::kLocation)[1]);
            Assert::AreEqual (std::wstring (L"5.25-inch drive 1"), GetColumn (pane, DiskLogPane::kDrive)[2]);
            Assert::AreEqual (std::wstring (L"Block 12"),          GetColumn (pane, DiskLogPane::kLocation)[3]);
        }


        TEST_METHOD (ASecondVolumeOnADriveHasItsBlocksFromWhereItStarts)
        {
            ProDosFileMap  map;



            map.Add (2,     MakeDirectory ("ONE", "A", 1, 100));
            map.Add (65538, MakeDirectory ("TWO", "B", 1, 100));

            Assert::AreEqual (std::string ("/ONE/A"),      map.GetName (100));
            Assert::AreEqual (std::string ("/TWO/B"),      map.GetName (65636));
            Assert::AreEqual (std::string ("/TWO bitmap"), map.GetName (65542));
        }


        //  Block 1599 is the last of an 800K disk, and track 16 is the first
        //  with 11 sectors.
        TEST_METHOD (AFloppySectorsBlockFollowsTheDisksZones)
        {
            Assert::AreEqual (0u,    DeviceEventText::GetFloppyBlock (0,  0, 0));
            Assert::AreEqual (12u,   DeviceEventText::GetFloppyBlock (0,  1, 0));
            Assert::AreEqual (384u,  DeviceEventText::GetFloppyBlock (16, 0, 0));
            Assert::AreEqual (395u,  DeviceEventText::GetFloppyBlock (16, 1, 0));
            Assert::AreEqual (1599u, DeviceEventText::GetFloppyBlock (79, 1, 7));
        }


        TEST_METHOD (AFloppysSeekShowsTheBlocksItPassed)
        {
            DxuiListView  list;
            DiskLogPane   pane (&list, [] (const DebugLogRequest &) {});



            Show (pane, std::vector<DiskLogRow> {
                MakeFloppy (1, Floppy35Op::Step,        18, 1, 0),
                MakeFloppy (2, Floppy35Op::AddressMark, 18, 1, 1),
                MakeFloppy (3, Floppy35Op::AddressMark, 18, 1, 2),
                MakeFloppy (4, Floppy35Op::DataRead,    18, 1, 3) });

            Assert::AreEqual ((size_t) 3, pane.GetView().size());
            Assert::AreEqual (std::wstring (L"Seek"),                  GetColumn (pane, DiskLogPane::kEvent)[1]);
            Assert::AreEqual (std::wstring (L"Track 18, side 1"),      GetColumn (pane, DiskLogPane::kLocation)[1]);
            Assert::AreEqual (std::wstring (L"passed blocks 440-441"), GetColumn (pane, DiskLogPane::kDetail)[1]);
            Assert::AreEqual (std::wstring (L"Block 442"),             GetColumn (pane, DiskLogPane::kLocation)[2]);
        }


        //  Interleaved sectors, so the blocks aren't one after another.
        TEST_METHOD (AFloppysSeekOverBlocksOutOfOrderShowsTheLastOne)
        {
            DxuiListView  list;
            DiskLogPane   pane (&list, [] (const DebugLogRequest &) {});



            Show (pane, std::vector<DiskLogRow> {
                MakeFloppy (1, Floppy35Op::Step,        18, 1, 0),
                MakeFloppy (2, Floppy35Op::AddressMark, 18, 1, 1),
                MakeFloppy (3, Floppy35Op::AddressMark, 18, 1, 7),
                MakeFloppy (4, Floppy35Op::AddressMark, 18, 1, 2),
                MakeFloppy (5, Floppy35Op::DataRead,    18, 1, 8) });

            Assert::AreEqual (std::wstring (L"passed 3 blocks, the last was block 441"), GetColumn (pane, DiskLogPane::kDetail)[1]);
        }


        TEST_METHOD (ADosCallHasItsFileItsResultAndItsTime)
        {
            DxuiListView   list;
            DeviceLogPane  pane (&list, [] (const DebugLogRequest &) {}, IoLogKind::Dos);
            Bytes          path  = { '/', 'W', '/', 'A' };



            Show (pane, std::vector<IoLogRow> {
                MakeIo (1, { .cycle = 1000, .kind = IoEventKind::ProDosCall,  .address = 0x2000, .command = 0xC8 }, path),
                MakeIo (2, { .cycle = 2000, .kind = IoEventKind::DosReturn,   .address = 0x2000, .reg = 3, .control = (Byte) IoEventKind::ProDosCall, .command = 0xC8 }),
                MakeIo (3, { .cycle = 3000, .kind = IoEventKind::ProDosCall,  .address = 0x2010, .reg = 3, .command = 0xCA, .length = 512 }),
                MakeIo (4, { .cycle = 4000, .kind = IoEventKind::ProDosError, .address = 0x2010, .value = 0x4C, .command = 0xCA }) });

            Assert::AreEqual ((size_t) 3, pane.GetView().size());
            Assert::AreEqual (std::wstring (L"/W/A"), GetColumn (pane, DeviceLogPane::kFile)[2]);
            Assert::IsTrue   (GetColumn (pane, DeviceLogPane::kEvent)[1].contains (L", done after "),   GetColumn (pane, DeviceLogPane::kEvent)[1].c_str());
            Assert::IsTrue   (GetColumn (pane, DeviceLogPane::kEvent)[2].contains (L", failed after "), GetColumn (pane, DeviceLogPane::kEvent)[2].c_str());
        }


        TEST_METHOD (ACallFromBasicSystemHasTheProgramsAddress)
        {
            DxuiListView   list;
            DeviceLogPane  pane (&list, [] (const DebugLogRequest &) {}, IoLogKind::Dos);



            Show (pane, std::vector<IoLogRow> { MakeIo (1, { .cycle = 1000, .kind = IoEventKind::ProDosCall, .address = 0xBE70, .turnedOn = 0x0C00, .command = 0xC8 }) });

            Assert::AreEqual (std::wstring (L"$0C00"), GetColumn (pane, DeviceLogPane::kAddress)[1]);
        }


        TEST_METHOD (TypedKeysAreOneRowWithTheProgramsReads)
        {
            DxuiListView              list;
            InputLogPane              pane (&list, [] (const DebugLogRequest &) {});
            std::vector<InputLogRow>  rows;
            uint64_t                  at   = 1;



            for (Byte key : { 'R', 'U', 'N', '\r' })
            {
                rows.push_back (MakeKey  (at, at * 1000,       InputEventType::HostKeyDown, key));
                rows.push_back (MakeRead (at, at * 1000 + 500, InputEventType::KbdDataRead));
                at++;
            }

            Show (pane, rows);

            Assert::AreEqual ((size_t) 2, pane.GetView().size());
            Assert::AreEqual (std::wstring (L"Typed \"RUN\" and Return"), GetColumn (pane, InputLogPane::kMeaning)[1]);
        }


        TEST_METHOD (AKeyReplacedBeforeTheProgramReadItIsCountedAsLost)
        {
            DxuiListView  list;
            InputLogPane  pane (&list, [] (const DebugLogRequest &) {});



            Show (pane, std::vector<InputLogRow> {
                MakeKey  (1, 1000, InputEventType::HostKeyDown, 'A'),
                MakeKey  (2, 2000, InputEventType::HostKeyDown, 'B'),
                MakeRead (3, 2500, InputEventType::KbdDataRead) });

            Assert::AreEqual (std::wstring (L"Typed \"AB\", 1 key lost before the program read it"), GetColumn (pane, InputLogPane::kMeaning)[1]);
        }


        TEST_METHOD (ATypedKeyHasTheInstructionThatReadIt)
        {
            DxuiListView  list;
            InputLogPane  pane (&list, [] (const DebugLogRequest &) {});
            InputLogRow   read = MakeRead (2, 2500, InputEventType::KbdDataRead);



            read.event.instruction = 0x0812;
            read.event.code        = { 0xAD, 0x00, 0xC0 };

            pane.SetSymbolFn ([] (Word) { return std::wstring (L"GETKEY"); });
            Show (pane, std::vector<InputLogRow> {
                MakeKey (1, 1000, InputEventType::HostKeyDown, 'A'),
                read,
                MakeKey (3, 9'000'000, InputEventType::HostKeyDown, 'B') });

            Assert::AreEqual (std::wstring (L"$0812 GETKEY"), GetColumn (pane, InputLogPane::kPc)[1]);
            Assert::AreEqual (std::wstring (L"LDA $C000"),    GetColumn (pane, InputLogPane::kInstruction)[1]);
            Assert::AreEqual (std::wstring(),                 GetColumn (pane, InputLogPane::kPc)[2], L"not read yet");
        }


        TEST_METHOD (ASeekIsOneRowFromItsFirstTrackToItsLast)
        {
            DxuiListView             list;
            DiskLogPane              pane (&list, [] (const DebugLogRequest &) {});
            std::vector<DiskLogRow>  rows;



            for (int i = 0; i < 4; i++)
            {
                DiskLogRow  row;

                row.position           = (uint64_t) i + 1;
                row.cycle              = (uint64_t) i * 5000;
                row.event.cycle        = row.cycle;
                row.event.type         = Disk2EventType::HeadStep;
                row.event.slot         = 6;
                row.event.drive        = 0;
                row.event.payload.step = { i * 2, i * 2 + 2 };
                rows.push_back (row);
            }

            Show (pane, rows);

            Assert::AreEqual ((size_t) 2, pane.GetView().size());
            Assert::AreEqual (std::wstring (L"Seek"),         GetColumn (pane, DiskLogPane::kEvent)[1]);
            Assert::AreEqual (std::wstring (L"from track 0"), GetColumn (pane, DiskLogPane::kDetail)[1]);
            Assert::AreEqual (std::wstring (L"Track 2"),      GetColumn (pane, DiskLogPane::kLocation)[1]);
        }


        TEST_METHOD (ADosSectorHasTheFileOfTheCatalogAndItsList)
        {
            SectorFileMap  map;
            Bytes          vtoc    (SectorFileMap::kSectorBytes, 0);
            Bytes          catalog (SectorFileMap::kSectorBytes, 0);
            Bytes          list    (SectorFileMap::kSectorBytes, 0);
            auto           at      = [] (int sector) { return DiskLogicalMap::GetDosPhysical (sector); };



            vtoc[1]    = 17;
            vtoc[2]    = 15;
            vtoc[0x27] = 122;
            vtoc[0x35] = 16;
            vtoc[0x37] = 1;

            catalog[0x0B] = 18;
            catalog[0x0C] = 14;
            std::fill (catalog.begin() + 0x0E, catalog.begin() + 0x0E + 30, (Byte) 0xA0);
            catalog[0x0E] = 'H' | 0x80;
            catalog[0x0F] = 'I' | 0x80;

            list[0x0C] = 18;
            list[0x0D] = 13;

            map.Add (17, at (0),  vtoc);
            map.Add (17, at (15), catalog);
            map.Add (18, at (14), list);

            Assert::AreEqual (std::string ("Volume table of contents"), map.GetName (17, at (0)));
            Assert::AreEqual (std::string ("Catalog"),                  map.GetName (17, at (15)));
            Assert::AreEqual (std::string ("HI track and sector list"), map.GetName (18, at (14)));
            Assert::AreEqual (std::string ("HI"),                       map.GetName (18, at (13)));
            Assert::AreEqual (std::string (""), map.GetName (18, at (12)));
        }


        TEST_METHOD (AProDosSectorHasTheFileOfItsBlock)
        {
            SectorFileMap  map;
            Bytes          block  = MakeDirectory ("WORK", "NET", 1, 10);
            int            track  = 0;
            int            first  = 0;
            int            second = 0;



            DiskLogicalMap::GetBlockPhysical (2, track, first, second);

            map.Add (track, first,  std::span<const Byte> (block).first (SectorFileMap::kSectorBytes));
            map.Add (track, second, std::span<const Byte> (block).subspan (SectorFileMap::kSectorBytes));

            Assert::AreEqual (std::string ("/WORK directory"), map.GetName (track, first));

            DiskLogicalMap::GetBlockPhysical (10, track, first, second);
            Assert::AreEqual (std::string ("/WORK/NET"), map.GetName (track, second));
        }


        TEST_METHOD (ASocketsRegisterWritesAreOneRowWithTheirCommand)
        {
            constexpr std::array<Byte, 4>  kAddress     = { 127, 0, 0, 1 };
            constexpr uint32_t             kDestination = 0x040C;
            DxuiListView                   list;
            CommLogPane                    pane (&list, [] (const DebugLogRequest &) {}, true);
            std::vector<IoLogRow>          rows;



            for (size_t i = 0; i < kAddress.size(); i++)
            {
                rows.push_back (MakeIo (i + 1, { .cycle = i * 20, .kind = IoEventKind::NetworkRegister, .slot = 1, .value = kAddress[i], .block = kDestination + (uint32_t) i }));
            }

            Show (pane, rows);

            Assert::AreEqual ((size_t) 2, pane.GetView().size());
            Assert::IsTrue   (GetColumn (pane, CommLogPane::kText)[1].ends_with (L" = 127.0.0.1"), GetColumn (pane, CommLogPane::kText)[1].c_str());
        }


        TEST_METHOD (ASecondWriteToARegisterIsItsNewValue)
        {
            DxuiListView  list;
            CommLogPane   pane (&list, [] (const DebugLogRequest &) {}, true);



            Show (pane, std::vector<IoLogRow> {
                MakeIo (1, { .cycle = 20, .kind = IoEventKind::NetworkRegister, .chip = 4, .value = 0x80 }),
                MakeIo (2, { .cycle = 40, .kind = IoEventKind::NetworkRegister, .chip = 4, .value = 0x03 }) });

            Assert::AreEqual (std::wstring (L"MR = $80, MR = $03"), GetColumn (pane, CommLogPane::kText)[1]);
        }


        TEST_METHOD (AVeryShortTimeIsInCycles)
        {
            Assert::AreEqual (std::string ("12 cycles"), ToggleRuns::FormatLength (12));
            Assert::AreEqual (std::string ("0.5 ms"),    ToggleRuns::FormatLength (511));
        }


        //  A block has a CR and an LF among its bytes, which end a run of
        //  text.
        TEST_METHOD (AnXmodemBlockIsOneRow)
        {
            DxuiListView           list;
            CommLogPane            pane (&list, [] (const DebugLogRequest &) {}, false);
            std::vector<IoLogRow>  rows;
            Bytes                  block    = { XmodemFrame::kSoh, 3, 0xFC };
            Byte                   checksum = 0;
            uint64_t               at       = 1;



            for (int i = 0; i < 128; i++)
            {
                block.push_back ((Byte) i);
                checksum = (Byte) (checksum + i);
            }

            block.push_back (checksum);

            for (Byte value : block)
            {
                rows.push_back (MakeIo (at, { .cycle = at * 1000, .kind = IoEventKind::SerialReceived, .value = value }));
                at++;
            }

            rows.push_back (MakeIo (at, { .cycle = at * 1000, .kind = IoEventKind::SerialSent, .value = 0x06 }));

            Show (pane, rows);

            Assert::AreEqual ((size_t) 3, pane.GetView().size());
            Assert::AreEqual (std::wstring (L"XMODEM block 3, checksum good"), GetColumn (pane, CommLogPane::kText)[1]);
            Assert::AreEqual (std::wstring (L"ACK"),                           GetColumn (pane, CommLogPane::kText)[2]);
        }


        //  A tone the machine goes on with changes the row it has already.
        TEST_METHOD (NewerRowsJoinTheGroupInTheList)
        {
            DxuiListView                 list;
            IoLogPane                    pane (&list, [] (const DebugLogRequest &) {}, false);
            DebugLogDelta<IoEvent>       delta;



            Show (pane, std::vector<IoLogRow> { MakeIo (1, { .cycle = 1000, .kind = IoEventKind::Speaker }), MakeIo (2, { .cycle = 2000, .kind = IoEventKind::Speaker }) });

            Assert::AreEqual ((size_t) 2, pane.GetView().size());
            (void) pane.TakeGroupChange();

            delta.newer = { MakeIo (3, { .cycle = 3000, .kind = IoEventKind::Speaker }) };
            pane.Apply (delta);
            pane.Refresh();

            Assert::AreEqual ((size_t) 2, pane.GetView().size());
            Assert::IsTrue   (pane.TakeGroupChange(), L"the row's text is new");
        }
    };
}
