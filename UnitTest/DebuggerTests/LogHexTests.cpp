#include "Pch.h"

#include "DebuggerTests/OperandTipWindow.h"
#include "Debugger/DeviceEventText.h"
#include "Debugger/DiskLogicalMap.h"
#include "Devices/BlockDevice/BlockDeviceEvent.h"
#include "Ui/Debugger/DebuggerLayout.h"
#include "Ui/Debugger/Panes/DeviceLogController.h"
#include "Ui/Debugger/Panes/DeviceLogPane.h"
#include "Ui/Debugger/Panes/DiskLogPane.h"
#include "Ui/Debugger/Panes/EventLogControllers.h"
#include "Ui/Debugger/Panes/LogBlockFields.h"
#include "Ui/Debugger/Panes/LogHexPart.h"

#include "CppUnitTest.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;
using namespace OperandResultTipTests;





namespace LogHexTests
{
    ////////////////////////////////////////////////////////////////////////////////
    //
    //  LogWindow
    //
    //  A debugger window with one of the disk logs open and laid out.
    //
    ////////////////////////////////////////////////////////////////////////////////

    template <typename Controller>
    class LogWindow
    {
    public:
        static constexpr int   kCellWidth  = 8;
        static constexpr int   kCellHeight = 16;
        static constexpr RECT  kWindow     = { 0, 0, 1400, 1000 };

        explicit LogWindow (const wchar_t * id) : theme (CassoTheme::MakeSkeuomorphic()), window (theme, host)
        {
            scaler.SetDpi (96);
            window.OnCreate();
            window.Layout   (kWindow, scaler);
            window.ShowPane (id);

            log  = dynamic_cast<Controller *> (window.FindPaneForTest (id));
            list = log->GetLists().front();

            //  Nothing has been drawn to measure a character.
            GetView().SetCellSizeDip (kCellWidth, kCellHeight);
            window.Layout (kWindow, scaler);
        }

        DxuiHexView  & GetView() const
        {
            for (IDxuiControl * control : log->GetControls())
            {
                if (DxuiHexView * view = dynamic_cast<DxuiHexView *> (control); view != nullptr)
                {
                    return *view;
                }
            }

            Assert::Fail (L"the log has a hex view");
        }

        void  AddIo (DebugLogKind kind, const std::vector<IoLogRow> & rows)
        {
            DebugLogDeltas  deltas;
            IoLogDelta      delta;



            delta.newer = rows;
            deltas.GetIo (kind).push_back (delta);
            log->ApplyLogDeltas (deltas, true);
        }

        void  AddDisk (const std::vector<DiskLogRow> & rows)
        {
            DebugLogDeltas  deltas;
            DiskLogDelta    delta;



            delta.newer = rows;
            deltas.disk.push_back (delta);
            log->ApplyLogDeltas (deltas, true);
        }

        //  The view's bytes.
        std::string  GetHexText() const
        {
            const IDxuiHexSource  * source = GetView().GetSource();
            std::vector<uint8_t>    bytes ((size_t) source->GetByteCount());



            source->ReadBytes (0, bytes);
            return std::string (bytes.begin(), bytes.end());
        }

        void  Select (const std::vector<int> & rows)
        {
            list->SetSelectedRows (rows, rows.empty() ? -1 : rows.front());
            log->ApplyLogDeltas ({}, true);
        }

        CassoTheme               theme;
        NullDebuggerWindowHost   host;
        TipWindow                window;
        DxuiDpiScaler            scaler;
        Controller             * log  = nullptr;
        DxuiListView           * list = nullptr;
    };


    static ILogHexRows::Bytes  MakeBytes (std::string_view text)
    {
        return std::make_shared<const std::vector<Byte>> (text.begin(), text.end());
    }


    static DiskLogRow  MakeBlock (uint64_t cycle, BlockDeviceOp op, uint32_t block, std::string_view text)
    {
        DiskLogRow  row;



        row.cycle               = cycle;
        row.position            = cycle;
        row.event.type          = Disk2EventType::BlockDrive;
        row.event.cycle         = cycle;
        row.event.drive         = -1;
        row.event.payload.block = { block, 1, 0, BlockDeviceKind::Scsi, op, 0 };
        row.data                = text.empty() ? nullptr : MakeBytes (text);
        return row;
    }


    //  A volume directory's block with a file whose data is block 10.
    static std::string  MakeDirectory()
    {
        constexpr size_t  kFileAt = 0x2B;
        std::string       block (LogBlock::kBlockBytes, '\0');



        block[0x04]           = '\xF4';
        block[0x23]           = 39;
        block[0x24]           = 13;
        block[0x27]           = 6;
        block[0x2A]           = 1;
        block[kFileAt]        = '\x13';
        block[kFileAt + 0x10] = 4;
        block[kFileAt + 0x11] = 10;

        block.replace (0x05,        4, "WORK");
        block.replace (kFileAt + 1, 3, "NET");

        return block;
    }


    static DiskLogRow  MakeSector (uint64_t cycle, int track, int sector, std::string_view text)
    {
        DiskLogRow  row;



        row.cycle                         = cycle;
        row.position                      = cycle;
        row.event.cycle                   = cycle;
        row.event.type                    = Disk2EventType::DataRead;
        row.event.drive                   = 0;
        row.event.payload.dataMark.track  = track;
        row.event.payload.dataMark.sector = sector;
        row.data                          = MakeBytes (text);

        return row;
    }


    //  The label of the box a byte of the hex view is in, or an empty string.
    static std::wstring  GetBox (const DxuiHexView & view, uint64_t offset)
    {
        uint16_t      region = 0;
        uint32_t      argb   = 0;
        std::wstring  label;



        view.GetSource()->ReadRegions (offset, std::span<uint16_t> (&region, 1));

        return (region != 0 && view.GetSource()->TryGetRegionStyle (region, argb, label)) ? label : std::wstring();
    }


    static std::wstring  GetTip (const DxuiHexView & view, uint64_t offset)
    {
        std::wstring  tip;



        (void) view.GetSource()->TryGetByteTip (offset, tip);

        return tip;
    }


    static IoLogRow  MakeDos (uint64_t cycle, IoEventKind kind, Byte command, Word address, std::string_view text, IoEventKind call = IoEventKind::DosData)
    {
        IoLogRow  row;



        row.cycle         = cycle;
        row.position      = cycle;
        row.event.kind    = kind;
        row.event.cycle   = cycle;
        row.event.command = command;
        row.event.address = address;
        row.event.control = static_cast<Byte> (call);
        row.data          = text.empty() ? nullptr : MakeBytes (text);
        return row;
    }





    ////////////////////////////////////////////////////////////////////////////////
    //
    //  LogHexTests
    //
    //  The hex view under the disk and DOS logs' lists.
    //
    ////////////////////////////////////////////////////////////////////////////////

    TEST_CLASS (LogHexTests)
    {
    public:

        //  With no row selected the hex view has the bytes of the newest row
        //  that has any, and with rows selected, theirs: two writes of one
        //  block have what each wrote.
        TEST_METHOD (TheDriveLogsHexViewHasTheSelectedRowsBytes)
        {
            LogWindow<DiskLogController>  drives (DebuggerLayout::kDiskLog);



            drives.AddDisk ({ MakeBlock (100, BlockDeviceOp::Write,  5, "first"),
                             MakeBlock (200, BlockDeviceOp::Write,  5, "second"),
                             MakeBlock (300, BlockDeviceOp::Status, 0, "") });
            Assert::AreEqual (std::string ("second"), drives.GetHexText());

            drives.Select ({ 1 });
            Assert::AreEqual (std::string ("first"), drives.GetHexText());

            drives.Select ({ 1, 2 });
            Assert::AreEqual (std::string ("firstsecond"), drives.GetHexText());

            drives.Select ({ 3 });
            Assert::AreEqual (std::string(), drives.GetHexText(), L"a status has no bytes");

            //  A newer row doesn't replace the selected one's bytes.
            drives.Select ({ 1 });
            drives.AddDisk ({ MakeBlock (400, BlockDeviceOp::Read, 7, "third") });
            Assert::AreEqual (std::string ("first"), drives.GetHexText());
        }


        //  A DOS call's bytes are in a separate row, not in the list, and
        //  the hex view has them for the call: not the calls' made during it,
        //  nor a later call's when this one had none.
        TEST_METHOD (TheDosLogsHexViewHasTheCallsBytes)
        {
            LogWindow<DeviceLogController>  dos (DebuggerLayout::kDosLog);
            std::wstring                    text;



            dos.AddIo (DebugLogKind::Dos, { MakeDos (100, IoEventKind::DosFileCall,   3, 0x0800, "HELLO"),
                                            MakeDos (200, IoEventKind::DosSectorCall, 1, 0xB000, ""),
                                            MakeDos (300, IoEventKind::DosData,       1, 0xB000, "sector", IoEventKind::DosSectorCall),
                                            MakeDos (400, IoEventKind::DosData,       3, 0x0800, "file",   IoEventKind::DosFileCall),
                                            MakeDos (500, IoEventKind::ProDosCall,    0xCA, 0x2000, ""),
                                            MakeDos (600, IoEventKind::ProDosError,   0xCA, 0x2000, ""),
                                            MakeDos (700, IoEventKind::ProDosCall,    0xCA, 0x2000, ""),
                                            MakeDos (800, IoEventKind::DosData,       0xCA, 0x2000, "later", IoEventKind::ProDosCall) });

            text = dos.log->GetModel().GetText (false);
            Assert::IsTrue (text.find (L"later") == std::wstring::npos && dos.list->GetRowCount() == 5, text.c_str());
            Assert::AreEqual (std::string ("later"), dos.GetHexText());

            dos.Select ({ 1 });
            Assert::AreEqual (std::string ("file"), dos.GetHexText());

            dos.Select ({ 2 });
            Assert::AreEqual (std::string ("sector"), dos.GetHexText());

            dos.Select ({ 3 });
            Assert::AreEqual (std::string(), dos.GetHexText(), L"the call that failed has none");

            dos.Select ({ 4 });
            Assert::AreEqual (std::string ("later"), dos.GetHexText());
        }


        TEST_METHOD (TheDiskLogsHexViewHasASectorsBytes)
        {
            LogWindow<DiskLogController>  disk (DebuggerLayout::kDiskLog);
            DebugLogDeltas                deltas;
            DiskLogDelta                  delta;
            DiskLogRow                    row;



            row.cycle      = 100;
            row.position   = 100;
            row.event.type = Disk2EventType::DataWrite;
            row.data       = MakeBytes ("written");
            delta.newer.push_back (row);

            row.cycle      = 200;
            row.position   = 200;
            row.event.type = Disk2EventType::MotorDisengaged;
            row.data       = nullptr;
            delta.newer.push_back (row);

            deltas.disk.push_back (delta);
            disk.log->ApplyLogDeltas (deltas, true);

            Assert::AreEqual (std::string ("written"), disk.GetHexText());
        }


        TEST_METHOD (ABlocksFieldsAreInLabeledBoxes)
        {
            LogWindow<DiskLogController>  drives (DebuggerLayout::kDiskLog);
            const DxuiHexView             & view = drives.GetView();



            drives.AddDisk ({ MakeBlock (100, BlockDeviceOp::Read, 2,  MakeDirectory()),
                             MakeBlock (200, BlockDeviceOp::Read, 10, std::string (LogBlock::kBlockBytes, 'A')) });

            Assert::AreEqual (std::wstring (L"/WORK/NET"),            GetBox (view, 0));
            Assert::AreEqual (std::wstring (L"Block 10\n/WORK/NET"), GetTip (view, 0));

            drives.Select ({ 1 });

            Assert::AreEqual (std::wstring (L"Prev"),          GetBox (view, 0));
            Assert::AreEqual (std::wstring (L"Next"),          GetBox (view, 2));
            Assert::AreEqual (std::wstring (L"Volume header"), GetBox (view, 4));
            Assert::AreEqual (std::wstring (L"Entry 2: NET"),  GetBox (view, 0x2B));
            Assert::AreEqual (std::wstring(),                  GetBox (view, 0x52), L"an entry not in use");
            Assert::IsTrue   (GetTip (view, 0x3B).starts_with (L"Block 2\nEntry 2 NET: file type: $04"), GetTip (view, 0x3B).c_str());
        }


        //  The half of a directory's block read first has labels once the other
        //  half is in the log.
        TEST_METHOD (ASectorHasTheFieldsOfItsHalfOfABlock)
        {
            LogWindow<DiskLogController>  disk (DebuggerLayout::kDiskLog);
            const DxuiHexView           & view   = disk.GetView();
            std::string                   block  = MakeDirectory();
            DebugLogDeltas                deltas;
            DiskLogDelta                  delta;
            int                           track  = 0;
            int                           first  = 0;
            int                           second = 0;



            DiskLogicalMap::GetBlockPhysical (2, track, first, second);

            block[0xEE] = '\x12';
            block.replace (0xEF, 2, "GO");

            delta.newer = { MakeSector (100, track, first,  block.substr (0, LogBlock::kSectorBytes)),
                            MakeSector (200, track, second, block.substr (LogBlock::kSectorBytes)) };
            deltas.disk.push_back (delta);
            disk.log->ApplyLogDeltas (deltas, true);

            Assert::AreEqual (std::wstring (L"Entry 7: GO"), GetBox (view, 0), L"the end of an entry that begins in the other half");
            Assert::AreEqual (std::wstring(),               GetBox (view, 0x40));

            disk.Select ({ 1 });

            Assert::AreEqual (std::wstring (L"Volume header"), GetBox (view, 4));
            Assert::AreEqual (std::wstring (L"Entry 7: GO"),   GetBox (view, 0xEE));
            Assert::IsTrue   (GetTip (view, 4).starts_with (std::format (L"Track {}, sector {}\nVolume header: ", track, first)), GetTip (view, 4).c_str());
        }


        TEST_METHOD (TheDosLogsFileDataHasItsFilesName)
        {
            LogWindow<DeviceLogController>  dos (DebuggerLayout::kDosLog);
            IoLogRow                        opened = MakeDos (200, IoEventKind::DosReturn, 0xC8, 0x2000, "", IoEventKind::ProDosCall);
            IoLogRow                        read   = MakeDos (300, IoEventKind::ProDosCall, 0xCA, 0x2000, "");



            opened.event.reg = 1;
            read.event.reg   = 1;

            dos.AddIo (DebugLogKind::Dos, { MakeDos (100, IoEventKind::ProDosCall, 0xC8, 0x2000, "/WORK/NET"), opened, read,
                                            MakeDos (400, IoEventKind::DosData, 0xCA, 0x2000, "data", IoEventKind::ProDosCall) });

            Assert::AreEqual (std::wstring (L"/WORK/NET"), GetBox (dos.GetView(), 0));
            Assert::AreEqual (std::wstring (L"/WORK/NET"), GetTip (dos.GetView(), 3));

            dos.Select ({ 2 });

            Assert::AreEqual (std::wstring (L"/WORK/NET"), GetBox (dos.GetView(), 3));
        }


        TEST_METHOD (ADos33SectorsFieldsAreInLabeledBoxes)
        {
            std::string        catalog (LogBlock::kSectorBytes, '\0');
            std::string        list    (LogBlock::kSectorBytes, '\0');
            auto               get     = [] (BlockStructure structure, const std::string & bytes, uint32_t at)
            {
                LogBlock        block  = { structure };
                LogBlockFields  fields (block, std::span<const Byte> ((const Byte *) bytes.data(), bytes.size()));
                size_t          box    = fields.FindBox (at);

                return (box != LogBlockFields::kNoBox) ? fields.GetBoxes()[box].label : std::wstring();
            };



            catalog[0x01] = 17;
            catalog[0x02] = 14;
            catalog[0x0B] = 18;
            catalog[0x0C] = 14;
            catalog.replace (0x0E, 30, "\xC8\xC9" + std::string (28, '\xA0'));

            list[0x0C] = 18;
            list[0x0D] = 13;
            list[0x10] = 18;
            list[0x11] = 12;

            Assert::AreEqual (std::wstring (L"Next"),               get (BlockStructure::Dos33Catalog, catalog, 1));
            Assert::AreEqual (std::wstring (L"Entry 1: HI"),        get (BlockStructure::Dos33Catalog, catalog, 0x0B));
            Assert::AreEqual (std::wstring (L"Entry 1: HI"),        get (BlockStructure::Dos33Catalog, catalog, 0x2D));
            Assert::AreEqual (std::wstring(),                       get (BlockStructure::Dos33Catalog, catalog, 0x2E));
            Assert::AreEqual (std::wstring (L"Offset"),             get (BlockStructure::Dos33TsList,  list,    5));
            Assert::AreEqual (std::wstring (L"Tracks and sectors"), get (BlockStructure::Dos33TsList,  list,    0x0E), L"a sector never written between two");
            Assert::AreEqual (std::wstring(),                       get (BlockStructure::Dos33TsList,  list,    0x12));
        }


        //  The toggle hides the hex view and its splitter, both Tab stops
        //  while visible, and the choice and height are in the options text.
        TEST_METHOD (TheHexViewIsTurnedOffAndOnAndSaved)
        {
            LogWindow<DiskLogController>  drives (DebuggerLayout::kDiskLog);
            LogHexPart                    & part   = drives.log->GetHexPart();
            std::string                     text;



            Assert::IsTrue (part.GetView()->IsVisible());
            Assert::IsTrue (part.GetSplitter()->IsVisible());
            Assert::IsTrue (drives.list->GetBounds().bottom <= part.GetView()->GetBounds().top, L"the hex view is under the list");

            part.Show (false);
            Assert::IsFalse (part.GetView()->IsVisible());
            Assert::IsFalse (part.GetSplitter()->IsVisible());

            text = part.GetOptionsText();
            Assert::AreEqual (std::string (";hex=0;hexHeight=130"), text);

            part.SetOptionsText ("columnLayout=1;hex=1;hexHeight=200");
            Assert::IsTrue   (part.IsShown());
            Assert::AreEqual (std::string (";hex=1;hexHeight=200"), part.GetOptionsText());

            part.SetOptionsText (text);
            Assert::IsFalse (part.IsShown());

            part.SetOptionsText ("columnLayout=1");
            Assert::IsTrue (part.IsShown(), L"options from before the hex view");
        }


        //  The other logs of devices have no hex view.
        TEST_METHOD (TheOtherLogsHaveNoHexView)
        {
            LogWindow<DiskLogController>  drives (DebuggerLayout::kDiskLog);



            for (const wchar_t * id : { DebuggerLayout::kMemoryLog, DebuggerLayout::kInterruptLog })
            {
                Assert::IsNull (dynamic_cast<DeviceLogController *> (drives.window.FindPaneForTest (id))->GetHexPart(), id);
            }
        }
    };
}
