#include "Pch.h"

#include "Ui/Debugger/TraceColumnsDialog.h"

#include "CppUnitTest.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





namespace DebuggerTests
{
    ////////////////////////////////////////////////////////////////////////////////
    //
    //  TraceColumnsHost
    //
    //  The result the dialog ended with.
    //
    ////////////////////////////////////////////////////////////////////////////////

    class TraceColumnsHost : public IDxuiDialogHost
    {
    public:
        void          EndDialog          (int code) override      { result = code; }
        void          Invalidate         () override              {}
        bool          OnDialogTabSwitch  (bool) override          { return false; }
        void          OnDialogKeyHandled (IDxuiControl *) override {}
        std::wstring  GetDialogTitle     () const override        { return {}; }
        void          CopyDialogText     (const std::wstring &) override {}

        int  result = 0;
    };





    ////////////////////////////////////////////////////////////////////////////////
    //
    //  TraceColumnsWindow
    //
    //  The column chooser with its controls built and no HWND, and the keys as
    //  a running dialog routes them.
    //
    ////////////////////////////////////////////////////////////////////////////////

    class TraceColumnsWindow : public TraceColumnsDialog
    {
    public:
        explicit TraceColumnsWindow (ChooseDetailsModel & model)
        {
            DxuiDpiScaler  scaler;



            scaler.SetDpi (96);
            Init (nullptr, model, { L"Choose columns", L"Select the columns to save." });
            OnCreate();
            Layout (RECT { 0, 0, 480, 560 }, scaler);
            m_keys.Begin (nullptr, IDOK, true, FindList (*this));
        }

        //  The list, which has the focus at first.
        static DxuiListView *  FindList (DxuiPanel & panel)
        {
            DxuiListView  * list = nullptr;



            for (size_t i = 0; list == nullptr && i < panel.GetChildCount(); i++)
            {
                DxuiPanel  * child = dynamic_cast<DxuiPanel *> (panel.GetChild (i));

                list = dynamic_cast<DxuiListView *> (panel.GetChild (i));

                if (list == nullptr && child != nullptr)
                {
                    list = FindList (*child);
                }
            }

            return list;
        }

        void  Press (WPARAM vk) { (void) m_keys.HandleKey (vk, false, false); }

        bool  IsListFocused() { return dynamic_cast<DxuiListView *> (GetFocusManager().GetFocusedControl()) != nullptr; }

        //  Tabs to the button with a label; false when Tab never gets to it.
        bool  TabTo (const wchar_t * label)
        {
            static constexpr int  kMostTabs = 20;



            for (int i = 0; i < kMostTabs; i++)
            {
                DxuiButton  * button = dynamic_cast<DxuiButton *> (GetFocusManager().GetFocusedControl());

                if (button != nullptr && button->GetAccessibleName() == label)
                {
                    return true;
                }

                Press (VK_TAB);
            }

            return false;
        }

        TraceColumnsHost      host;

    private:
        DxuiDialogController  m_keys { host, GetFocusManager(), *this };
    };





    ////////////////////////////////////////////////////////////////////////////////
    //
    //  TraceColumnsTests
    //
    //  The columns of the trace: which are visible, their order, the texts they
    //  are written as, and the dialog that chooses them, from the keyboard.
    //
    ////////////////////////////////////////////////////////////////////////////////

    TEST_CLASS (TraceColumnsTests)
    {
    public:

        TEST_METHOD (TheDefaultIsTheSevenColumnsInOrder)
        {
            TraceColumns  columns;



            Assert::AreEqual (std::string ("CYCLES,PC,BYTES,LABEL,INSTR,REGS,ACCESS"), columns.FormatShown());
            Assert::AreEqual (std::string ("CYCLES,PC,BYTES,LABEL,INSTR,REGS,ACCESS,-A,-X,-Y,-SP,-FLAGS"), columns.FormatAll());
            Assert::AreEqual (std::wstring (L"Cycles, PC, Bytes, Label, Instruction, Registers, Access"), columns.GetTitles());
        }



        TEST_METHOD (AHiddenColumnIsShownAgainInItsPlace)
        {
            TraceColumns  columns;



            Assert::IsTrue   (columns.SetShown (TraceColumn::Label, false));
            Assert::IsFalse  (columns.SetShown (TraceColumn::Label, false), L"already hidden");
            Assert::AreEqual (std::string ("CYCLES,PC,BYTES,INSTR,REGS,ACCESS"), columns.FormatShown());

            Assert::IsTrue   (columns.SetShown (TraceColumn::Label, true));
            Assert::IsTrue   (columns == TraceColumns());
        }



        TEST_METHOD (TheOnlyColumnCannotBeHidden)
        {
            TraceColumns  columns;



            Assert::IsTrue  (TraceColumns::TryParseShown ("pc", columns));
            Assert::IsFalse (columns.SetShown (TraceColumn::Pc, false));
            Assert::IsTrue  (columns.IsShown  (TraceColumn::Pc));
        }



        TEST_METHOD (AnOrderHasEveryColumnOnce)
        {
            TraceColumns  columns;



            Assert::IsTrue   (columns.SetOrder ({ 4, 1, 0, 2, 3, 5, 6, 7, 8, 9, 10, 11 }));
            Assert::AreEqual (std::string ("INSTR,PC,CYCLES,BYTES,LABEL,REGS,ACCESS"), columns.FormatShown());

            Assert::IsFalse  (columns.SetOrder ({}));
            Assert::IsFalse  (columns.SetOrder ({ 4, 1, 0 }));
            Assert::IsFalse  (columns.SetOrder ({ 1, 1, 0, 2, 3, 5, 6, 7, 8, 9, 10, 11 }));
            Assert::AreEqual (std::string ("INSTR,PC,CYCLES,BYTES,LABEL,REGS,ACCESS"), columns.FormatShown());
        }



        TEST_METHOD (TheTextsAreReadBack)
        {
            TraceColumns  columns;
            TraceColumns  read;



            Assert::IsTrue   (TraceColumns::TryParseShown ("sp,Flags,cycles", columns));
            Assert::AreEqual (std::string ("SP,FLAGS,CYCLES"), columns.FormatShown());

            Assert::IsTrue   (TraceColumns::TryParseAll (columns.FormatAll(), read));
            Assert::IsTrue   (read == columns);

            Assert::IsTrue   (TraceColumns::TryParseAll ("PC,-CYCLES", read), L"a text from before a column was added");
            Assert::AreEqual (std::string ("PC"), read.FormatShown());

            for (const char * bad : { "", "PC,", ",PC", "PC,PC", "PC,Q", "PC A", "-PC" })
            {
                read = columns;
                Assert::IsFalse (TraceColumns::TryParseShown (bad, read));
                Assert::IsFalse (TraceColumns::TryParseAll   (bad, read));
                Assert::IsTrue  (read == columns, L"a text that can't be read changes nothing");
            }
        }



        TEST_METHOD (TheDialogsListIsTheColumns)
        {
            TraceColumns        columns;
            ChooseDetailsModel  model;



            Assert::IsTrue   (TraceColumns::TryParseShown ("INSTR,PC,A", columns));
            model = TraceColumnsDialog::MakeModel (columns);

            Assert::AreEqual (TraceColumns::kCount, model.GetEntries().size());
            Assert::AreEqual (std::wstring (L"Instruction"), model.GetEntries()[0].title);
            Assert::IsTrue   (model.GetEntries()[2].checked);
            Assert::IsFalse  (model.GetEntries()[3].checked);
            Assert::IsTrue   (TraceColumnsDialog::GetColumns (model) == columns);

            model.Toggle (0);
            model.Toggle (1);
            model.Toggle (2);
            Assert::AreEqual (std::string ("A"), TraceColumnsDialog::GetColumns (model).FormatShown(), L"the only one checked can't be cleared");
        }



        TEST_METHOD (TheDialogWorksFromTheKeyboard)
        {
            ChooseDetailsModel  model  = TraceColumnsDialog::MakeModel (TraceColumns());
            TraceColumnsWindow  dialog (model);



            //  Down to PC, and Space clears it.
            Assert::IsTrue   (dialog.IsListFocused(), L"the list has the focus at first");
            dialog.Press (VK_DOWN);
            dialog.Press (VK_SPACE);
            Assert::AreEqual (std::string ("CYCLES,BYTES,LABEL,INSTR,REGS,ACCESS"), TraceColumnsDialog::GetColumns (model).FormatShown());

            Assert::IsTrue   (dialog.TabTo (L"Show"), L"Tab gets to Show");
            dialog.Press (VK_SPACE);
            Assert::IsTrue   (TraceColumnsDialog::GetColumns (model) == TraceColumns());

            Assert::IsTrue   (dialog.TabTo (L"Move down"), L"and to Move down");
            dialog.Press (VK_SPACE);
            Assert::AreEqual (std::string ("CYCLES,BYTES,PC,LABEL,INSTR,REGS,ACCESS"), TraceColumnsDialog::GetColumns (model).FormatShown());

            Assert::IsTrue   (dialog.TabTo (L"Cancel"), L"and to Cancel");
            Assert::IsTrue   (dialog.TabTo (L"OK"),     L"and to OK");
            Assert::AreEqual (0, dialog.host.result);
            dialog.Press (VK_SPACE);
            Assert::AreEqual (IDOK, dialog.host.result);
        }
    };
}
