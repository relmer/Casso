#include "Pch.h"

#include "DebuggerTests/OperandTipWindow.h"
#include "Debugger/DeviceEventText.h"
#include "Devices/BlockDevice/BlockDeviceEvent.h"
#include "Ui/Debugger/DebuggerLayout.h"
#include "Ui/Debugger/Panes/DeviceLogController.h"
#include "Ui/Debugger/Panes/DeviceLogPane.h"
#include "Ui/Debugger/Panes/DiskLogPane.h"
#include "Ui/Debugger/Panes/EventLogControllers.h"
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


    static IoLogRow  MakeBlock (uint64_t cycle, BlockDeviceOp op, uint32_t block, std::string_view text)
    {
        IoLogRow  row;



        row.cycle         = cycle;
        row.position      = cycle;
        row.event.kind    = IoEventKind::BlockDrive;
        row.event.cycle   = cycle;
        row.event.control = static_cast<Byte> (BlockDeviceKind::Scsi);
        row.event.reg     = static_cast<Byte> (op);
        row.event.block   = block;
        row.event.length  = 1;
        row.data          = text.empty() ? nullptr : MakeBytes (text);
        return row;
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
    //  The hex view under the Disk II, drive and DOS logs' lists.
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
            LogWindow<DeviceLogController>  drives (DebuggerLayout::kDriveLog);



            drives.AddIo (DebugLogKind::Drive, { MakeBlock (100, BlockDeviceOp::Write,  5, "first"),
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
            drives.AddIo  (DebugLogKind::Drive, { MakeBlock (400, BlockDeviceOp::Read, 7, "third") });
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
            Assert::IsTrue (text.find (L"later") == std::wstring::npos && dos.list->GetRowCount() == 6, text.c_str());
            Assert::AreEqual (std::string ("later"), dos.GetHexText());

            dos.Select ({ 1 });
            Assert::AreEqual (std::string ("file"), dos.GetHexText());

            dos.Select ({ 2 });
            Assert::AreEqual (std::string ("sector"), dos.GetHexText());

            dos.Select ({ 3 });
            Assert::AreEqual (std::string(), dos.GetHexText(), L"the call that failed has none");

            dos.Select ({ 5 });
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


        //  The toggle hides the hex view and its splitter, both Tab stops
        //  while visible, and the choice and height are in the options text.
        TEST_METHOD (TheHexViewIsTurnedOffAndOnAndSaved)
        {
            LogWindow<DeviceLogController>  drives (DebuggerLayout::kDriveLog);
            LogHexPart                    & part   = *drives.log->GetHexPart();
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
            LogWindow<DeviceLogController>  drives (DebuggerLayout::kDriveLog);



            for (const wchar_t * id : { DebuggerLayout::kMemoryLog, DebuggerLayout::kInterruptLog, DebuggerLayout::kDeviceLog })
            {
                Assert::IsNull (dynamic_cast<DeviceLogController *> (drives.window.FindPaneForTest (id))->GetHexPart(), id);
            }
        }
    };
}
