#include "Pch.h"

#include "DebuggerTests/Pascal/PCodeText.h"
#include "DebuggerTests/Pascal/PascalListingRig.h"
#include "DebuggerTests/Pascal/PascalPaneRig.h"
#include "Ui/Debugger/PascalLabelDialog.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





namespace DebuggerTests
{
    using Action = DebuggerKeySchemes::Action;





    ////////////////////////////////////////////////////////////////////////////////
    //
    //  PascalLabelPaneTests
    //
    //  The label dialog, and the panes that open it, in a stopped program that has no
    //  listing.
    //
    ////////////////////////////////////////////////////////////////////////////////

    TEST_CLASS (PascalLabelPaneTests)
    {
    public:

        struct LabelDialog : PascalLabelDialog
        {
            explicit LabelDialog (const PascalLabelChoices & choices)
            {
                DxuiDpiScaler  scaler;



                scaler.SetDpi (96);
                SetChoices (choices);
                OnCreate   ();
                Layout     (RECT { 0, 0, 520, 270 }, scaler);
            }

            using PascalLabelDialog::GetResult;

            std::vector<IDxuiControl *> GetStops()
            {
                DxuiFocusManager             focus;
                std::vector<IDxuiControl *>  stops;



                focus.Attach (this);

                for (size_t i = 0; i < focus.GetTabOrderCount(); i++)
                {
                    stops.push_back (focus.GetTabOrderAt (i));
                }

                return stops;
            }

            std::vector<DxuiTextInput *> GetFields()
            {
                std::vector<DxuiTextInput *>  fields;



                for (IDxuiControl * stop : GetStops())
                {
                    if (DxuiTextInput * field = dynamic_cast<DxuiTextInput *> (stop); field != nullptr)
                    {
                        fields.push_back (field);
                    }
                }

                return fields;
            }

            DxuiButton * GetButton (const std::wstring & label)
            {
                for (IDxuiControl * stop : GetStops())
                {
                    if (DxuiButton * button = dynamic_cast<DxuiButton *> (stop); button != nullptr && button->GetAccessibleName() == label)
                    {
                        return button;
                    }
                }

                return nullptr;
            }
        };

        struct PaneRig : PascalSessionRig
        {
            std::unique_ptr<PascalPaneWindow>  window = std::make_unique<PascalPaneWindow>();

            PaneRig() : PascalSessionRig (MakeProgram())
            {
                InsertDisk (MakeProgram());
                window->OnCreate();
                Show();
            }

            static BuiltSegment MakeProgram()
            {
                BuiltSegment  segment;



                segment.name       = "LOOPS";
                segment.procedures = { PCodeText::Make ("SLDC 5; SRO 3; SLDO 3; SRO 4; SLDO 4; SRO 5; SLDO 5; CLP 2; RBP 0", 0, 2, 3),
                                       PCodeText::Make ("SLDL 1; STL 2; SLDL 2; SRO 5; RNP 0", 1, 1, 1) };
                return segment;
            }

            void Show()
            {
                window->Show (window->MakeSnapshot (session));
            }

            void Choose (const std::wstring & text, const std::string & identifier, const std::string & type = "")
            {
                window->pickLabel = [=] (const PascalLabelChoices & choices)
                {
                    size_t  at = 0;



                    while (at < choices.GetAll().size() && PascalLabelChoices::GetText (choices.GetAll()[at]) != text)
                    {
                        at++;
                    }

                    Assert::IsTrue (at < choices.GetAll().size(), text.c_str());
                    return identifier.empty() ? choices.GetRemoval (at) : choices.GetCommands (at, identifier, type);
                };
            }

            //  The key in a pane, and what the user picked run.
            void Press (const std::wstring & id)
            {
                window->FocusPaneForTest (id);
                Assert::IsTrue (window->OnMappedCommand ((int) Action::LabelPascal), id.c_str());
                window->RunActions (session);
                Show();
            }

            static bool HasRow (IDebuggerPane & pane, const std::wstring & text)
            {
                PaneMenuItems  items;



                Assert::IsTrue (pane.AddMenuItems (pane.GetLists().front(), 0, items));
                return std::ranges::any_of (items, [&text] (const auto & item) { return item.first == text; });
            }

            //  The 1-based line of the decompiled Pascal with some text, and where in
            //  the line it is.
            std::pair<int, int> FindText (const std::string & wanted)
            {
                std::shared_ptr<DebuggerViewSnapshot>  snapshot = window->MakeSnapshot (session);
                const std::string                    * text     = snapshot->source->FindText (snapshot->source->fileId);
                size_t                                 at       = (text != nullptr) ? text->find (wanted) : std::string::npos;



                Assert::IsTrue (at != std::string::npos, TextEncoding::NarrowToWide (wanted).c_str());
                return { 1 + (int) std::count (text->begin(), text->begin() + (ptrdiff_t) at, '\n'), (int) (at - (text->rfind ('\n', at) + 1)) };
            }

            std::string GetText()
            {
                std::shared_ptr<DebuggerViewSnapshot>  snapshot = window->MakeSnapshot (session);



                return *snapshot->source->FindText (snapshot->source->fileId);
            }
        };

        TEST_METHOD (A_line_has_its_identifiers_and_its_procedure)
        {
            PaneRig                                rig;
            std::shared_ptr<DebuggerViewSnapshot>  snapshot = rig.window->MakeSnapshot (rig.session);
            auto                                   place    = rig.FindText ("L2 := P1");
            PascalLabelChoices                     choices  = PascalLabelChoices::FindInLine (*snapshot, snapshot->source->fileId, place.first, place.second + 6);
            PascalLabelChoices                     heading;



            Assert::AreEqual ((size_t) 3, choices.GetAll().size());
            Assert::AreEqual (std::wstring (L"Variable L2"),     PascalLabelChoices::GetText (choices.GetAll()[0]));
            Assert::AreEqual (std::wstring (L"Variable P1"),     PascalLabelChoices::GetText (choices.GetAll()[1]));
            Assert::AreEqual (std::wstring (L"Procedure PROC2"), PascalLabelChoices::GetText (choices.GetAll()[2]));
            Assert::AreEqual ((size_t) 1, choices.GetSelected());
            Assert::AreEqual (std::string ("WORK:LOOPS.CODE/PROC2.P1"), choices.GetAll()[1].target);
            Assert::IsFalse  (choices.GetAll()[1].hasLabel);

            place   = rig.FindText ("PROCEDURE PROC2");
            heading = PascalLabelChoices::FindInLine (*snapshot, snapshot->source->fileId, place.first, -1);
            Assert::AreEqual (std::wstring (L"Procedure PROC2"), PascalLabelChoices::GetText (heading.GetAll()[0]));
            Assert::AreEqual ((size_t) 2, heading.GetAll().size(), L"the procedure and its parameter");
        }

        TEST_METHOD (Only_what_the_user_changed_is_in_the_command)
        {
            PaneRig                                rig;
            std::shared_ptr<DebuggerViewSnapshot>  snapshot = rig.window->MakeSnapshot (rig.session);
            auto                                   place    = rig.FindText ("L2 := P1");
            PascalLabelChoices                     choices  = PascalLabelChoices::FindInLine (*snapshot, snapshot->source->fileId, place.first, place.second);
            std::vector<std::string>               none;
            std::string                            error;



            Assert::IsTrue (choices.GetCommands (0, "L2", "INTEGER")   == none);
            Assert::IsTrue (choices.GetCommands (0, "", "")            == none);
            Assert::IsTrue (choices.GetCommands (0, " count ", "")     == std::vector<std::string> { "LABEL WORK:LOOPS.CODE/PROC2.L2 COUNT" });
            Assert::IsTrue (choices.GetCommands (0, "l2", "boolean")   == std::vector<std::string> { "LABEL WORK:LOOPS.CODE/PROC2.L2 : BOOLEAN" });
            Assert::IsTrue (choices.GetCommands (0, "done", "boolean") == std::vector<std::string> { "LABEL WORK:LOOPS.CODE/PROC2.L2 DONE : BOOLEAN" });

            Assert::IsTrue  (choices.TryCheck (0, "count", "integer", error));
            Assert::IsFalse (choices.TryCheck (0, "begin", "integer", error));
            Assert::IsFalse (error.empty());

            //  With a label, the type alone can go away.
            rig.RunOk ("PASCAL LABEL l2 done : boolean");
            snapshot = rig.window->MakeSnapshot (rig.session);
            place    = rig.FindText ("DONE := ");
            choices  = PascalLabelChoices::FindInLine (*snapshot, snapshot->source->fileId, place.first, place.second);
            Assert::IsTrue   (choices.GetAll()[0].hasLabel);
            Assert::AreEqual (std::string ("BOOLEAN"), choices.GetAll()[0].type);
            Assert::IsTrue   (choices.GetCommands (0, "done", "boolean") == none);
            Assert::IsTrue   (choices.GetCommands (0, "done", "") == std::vector<std::string> { "UNLABEL WORK:LOOPS.CODE/PROC2.DONE", "LABEL WORK:LOOPS.CODE/PROC2.L2 DONE" });
            Assert::IsTrue   (choices.GetCommands (0, "", "")     == std::vector<std::string> { "UNLABEL WORK:LOOPS.CODE/PROC2.DONE" });

            for (const std::string & command : choices.GetCommands (0, "done", ""))
            {
                rig.RunOk ("PASCAL " + command);
            }

            Assert::IsTrue (rig.GetText().contains ("DONE : INTEGER;"), TextEncoding::NarrowToWide (rig.GetText()).c_str());
        }

        TEST_METHOD (The_source_and_its_p_code_can_have_labels)
        {
            PaneRig       rig;
            SourcePane  * source = nullptr;
            auto          place  = rig.FindText ("L2 := P1");

            //  The source document, on the caret's line.
            source = &rig.window->GetSourceGroup().GetDocument (0).GetModel();
            rig.window->GetSourceGroup().Open (source->GetFileId(), place.first, true);
            source->GetView()->SetFocusRow (place.first - 1);
            rig.Choose (L"Variable L2", "TOTAL");
            rig.Press (rig.window->GetSourceGroup().GetDocument (0).GetId());
            Assert::IsTrue (rig.GetText().contains ("TOTAL := P1"), TextEncoding::NarrowToWide (rig.GetText()).c_str());

            //  The p-code's procedure.
            rig.Choose (L"Procedure PROC2", "ADDUP");
            Assert::IsTrue (PaneRig::HasRow (*rig.window->GetPCode(), L"Label PROC2..."));
            rig.Press (DebuggerLayout::kPCode);
            Assert::IsTrue (rig.GetText().contains ("PROCEDURE ADDUP"));
        }

        TEST_METHOD (Locals_and_the_call_stack_can_have_labels)
        {
            PaneRig          rig;
            LocalsPane     * locals = nullptr;
            IDebuggerPane  * calls  = nullptr;



            locals = rig.window->GetLocals();
            Assert::IsTrue (locals->GetLists().front()->GetRowCount() > 0, L"no locals");
            locals->GetLists().front()->SetSelectedRow (0);
            Assert::IsTrue (PaneRig::HasRow (*locals, L"Label P1..."));
            rig.Choose (L"Variable P1", "AMOUNT", "INTEGER");
            rig.Press (DebuggerLayout::kLocals);
            Assert::IsTrue (rig.GetText().contains ("L2 := AMOUNT"));

            //  The caller, and then its label removed.
            calls = rig.window->FindPaneForTest (DebuggerLayout::kCallStack);
            calls->GetLists().front()->SetSelectedRow (0);
            Assert::IsTrue (PaneRig::HasRow (*calls, L"Label PROC2..."));
            rig.Choose (L"Procedure PROC2", "ADDUP");
            rig.Press (DebuggerLayout::kCallStack);
            Assert::IsTrue (rig.GetText().contains ("PROCEDURE ADDUP"));
            rig.Choose (L"Procedure ADDUP", "");
            rig.Press (DebuggerLayout::kCallStack);
            Assert::IsTrue (rig.GetText().contains ("PROCEDURE PROC2"));
        }

        TEST_METHOD (A_program_with_a_listing_has_nothing_to_label)
        {
            PascalSessionRig                       rig;
            std::unique_ptr<PascalPaneWindow>      window   = std::make_unique<PascalPaneWindow>();
            std::shared_ptr<DebuggerViewSnapshot>  snapshot;
            PascalPosition                         position;



            rig.InsertDisk (PascalListingRig::MakeSegment());
            AssertSucceeded (rig.files.WriteAllText (rig.session.GetHostFiles().ResolvePath ("loops.lst"), PascalListingRig::MakeLoops()), L"the listing is not written");
            rig.RunOk ("PASCAL LISTING loops.lst");
            snapshot = window->MakeSnapshot (rig.session);
            position = snapshot->pascalView->frames.front().position;

            Assert::IsTrue (PascalLabelChoices::FindProcedure (*snapshot, position).IsEmpty());
            Assert::IsTrue (PascalLabelChoices::FindInLine (*snapshot, snapshot->source->fileId, snapshot->source->line, -1).IsEmpty());
        }

        TEST_METHOD (The_dialog_checks_the_label_and_has_no_type_for_a_procedure)
        {
            PaneRig                                rig;
            std::shared_ptr<DebuggerViewSnapshot>  snapshot  = rig.window->MakeSnapshot (rig.session);
            auto                                   place     = rig.FindText ("L2 := P1");
            std::unique_ptr<LabelDialog>           variable  = std::make_unique<LabelDialog> (PascalLabelChoices::FindInLine (*snapshot, snapshot->source->fileId, place.first, place.second));
            std::unique_ptr<LabelDialog>           procedure = std::make_unique<LabelDialog> (PascalLabelChoices::FindProcedure (*snapshot, snapshot->pascalView->frames.front().position));
            std::vector<DxuiTextInput *>           fields    = variable->GetFields();



            //  The choice, the identifier, the type, OK and Cancel, with nothing to
            //  remove.
            Assert::AreEqual  ((size_t) 5, variable->GetStops().size());
            Assert::IsNotNull (dynamic_cast<DxuiComboBox *> (variable->GetStops()[0]));
            Assert::AreEqual  ((size_t) 2, fields.size());
            Assert::AreEqual  (std::wstring (L"L2"),      fields[0]->GetText());
            Assert::AreEqual  (std::wstring (L"INTEGER"), fields[1]->GetText());
            Assert::IsNull    (variable->GetButton (L"Remove label"));

            Assert::AreEqual  ((size_t) 4, procedure->GetStops().size());
            Assert::AreEqual  ((size_t) 1, procedure->GetFields().size());

            fields[0]->SetText (L"BEGIN");
            variable->GetButton (L"OK")->Click();
            Assert::IsTrue (variable->GetResult().empty());

            fields[0]->SetText (L"Count");
            variable->GetButton (L"OK")->Click();
            Assert::IsTrue (variable->GetResult() == std::vector<std::string> { "LABEL WORK:LOOPS.CODE/PROC2.L2 COUNT" });

            rig.RunOk ("PASCAL LABEL proc2 addup");
            snapshot = rig.window->MakeSnapshot (rig.session);
            std::unique_ptr<LabelDialog>  labeled = std::make_unique<LabelDialog> (PascalLabelChoices::FindProcedure (*snapshot, snapshot->pascalView->frames.front().position));
            Assert::IsNotNull (labeled->GetButton (L"Remove label"));
            labeled->GetButton (L"Remove label")->Click();
            Assert::IsTrue (labeled->GetResult() == std::vector<std::string> { "UNLABEL WORK:LOOPS.CODE/1.2" });
        }
    };
}
