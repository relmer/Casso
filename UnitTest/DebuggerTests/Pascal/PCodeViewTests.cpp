#include "Pch.h"

#include "DebuggerTests/Pascal/PascalPaneRig.h"
#include "DebuggerTests/Pascal/PascalVariableRig.h"
#include "Dxui/MockDxuiPainter.h"
#include "Dxui/MockDxuiTextRenderer.h"
#include "TestHelpers.h"
#include "Ui/Debugger/ColorLegend.h"
#include "Ui/Debugger/HeatMapReader.h"
#include "Ui/Debugger/PCodeOptions.h"
#include "Ui/Debugger/Panes/PCodeGroup.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





////////////////////////////////////////////////////////////////////////////////
//
//  PCodeViewTests
//
//  The source rows, colors, arrows, heat, and tips of the P-code pane, its arrow
//  dragged to another instruction, and its other views.
//
////////////////////////////////////////////////////////////////////////////////

namespace DebuggerTests
{
    TEST_CLASS (PCodeViewTests)
    {
    public:

        static constexpr int  kStore     = 6;     // the store into DEPTH
        static constexpr int  kStoreLine = 4;
        static constexpr int  kTarget    = 5;     // where MakeJump's jump goes

        static std::unique_ptr<PascalPaneWindow> MakeWindow (DebugSession & session, const std::string & options = "")
        {
            std::unique_ptr<PascalPaneWindow>  window = std::make_unique<PascalPaneWindow>();



            window->host.pcodeOptions = options;
            window->OnCreate();
            Show (*window, session);
            return window;
        }

        //  The snapshot, with the pane in front and its rows measured.
        static void Show (PascalPaneWindow & window, DebugSession & session)
        {
            //  A list measures text with the renderer it was last painted with.
            static MockDxuiPainter        s_painter;
            static MockDxuiTextRenderer   s_text;
            DxuiListView                * list = nullptr;



            window.Show (window.MakeSnapshot (session));
            window.ShowPane (DebuggerLayout::kPCode, true);
            window.Show (window.MakeSnapshot (session));
            list = window.GetPCode()->GetList();
            Assert::IsTrue (list->IsVisible(), L"the pane is in front");
            list->AsControl().Paint (s_painter, s_text, window.theme);
        }

        //  Stopped at a jump over two instructions, with the word it tests.
        struct JumpRig : PascalSessionRig
        {
            explicit JumpRig (Word tested) : PascalSessionRig (MakeSegment())
            {
                builder.Push (tested);
                builder.Run  (seg, 2, 1, kMp);
            }

            static BuiltSegment MakeSegment()
            {
                BuiltSegment  segment = MakeLoops();



                segment.procedures[1].code = { (Byte) PCodeOp::Nop, (Byte) PCodeOp::Fjp, 2, (Byte) PCodeOp::Nop, (Byte) PCodeOp::Nop, (Byte) PCodeOp::Nop, (Byte) PCodeOp::Rnp, 0 };
                return segment;
            }
        };

        static POINT GetRowPoint (const PascalPaneWindow & window, int row, bool isGutter)
        {
            const DxuiListView  * list   = window.GetPCode()->GetList();
            RECT                  bounds = list->GetBounds();
            RECT                  cell   = {};



            Assert::IsTrue (list->GetCellTextRectPx (row, PCodePane::kPCodeColumn, cell));
            return POINT { isGutter ? bounds.left + 12 : bounds.left + cell.left + 12, bounds.top + (cell.top + cell.bottom) / 2 };
        }

        static void Send (PascalPaneWindow & window, DxuiMouseEventKind kind, POINT at)
        {
            DxuiMouseEvent  ev;



            ev.kind        = kind;
            ev.button      = (kind == DxuiMouseEventKind::Move) ? DxuiMouseButton::None : DxuiMouseButton::Left;
            ev.positionDip = at;
            (void) window.OnMouse (ev);
        }

        static std::optional<POINT> FindArrowPoint (const PascalPaneWindow & window, bool isJumpedFrom)
        {
            BranchArrow::Input  input;
            int                 goesTo  = 0;
            bool                isTaken = false;
            RECT                bounds  = window.GetPCode()->GetList()->GetBounds();



            if (!window.GetPCodeGroup().GetArrows().GetArrow (0, isJumpedFrom, input, goesTo, isTaken))
            {
                return std::nullopt;
            }

            for (LONG y = bounds.top; y < bounds.bottom; y++)
            {
                for (LONG x = bounds.left; x < bounds.right; x++)
                {
                    if (BranchArrow::HitTest (input, (float) x, (float) y))
                    {
                        return POINT { x, y };
                    }
                }
            }

            return std::nullopt;
        }

        TEST_METHOD (A_source_line_is_above_its_instructions)
        {
            PascalVariableRig                  rig (kStore);
            std::unique_ptr<PascalPaneWindow>  window = MakeWindow (rig.session);
            PCodePane                        * pane   = window->GetPCode();
            int                                marked = pane->GetMarkedRow();
            int                                source = -1;



            Assert::AreEqual (kStoreLine, pane->GetMarkedLine());
            Assert::IsTrue   (marked > kStoreLine, L"rows were added above");

            for (int row = 0; row < marked; row++)
            {
                source = (window->GetPCodeText (row, PCodePane::kOffsetColumn) == L"22") ? row : source;
            }

            Assert::IsTrue   (source >= 0, L"the line's number");
            Assert::AreEqual (std::wstring (L"    DEPTH := N;"), window->GetPCodeText (source, PCodePane::kPCodeColumn));
            Assert::AreEqual (std::wstring (L"  BEGIN"), window->GetPCodeText (0, PCodePane::kPCodeColumn));
            Assert::IsFalse  (pane->GetList()->GetCellsOfRow (0)[PCodePane::kPCodeColumn].colorRanges.empty(), L"its syntax colors");
            Assert::AreEqual (std::wstring (L"5"), window->GetPCodeText (source + 1, PCodePane::kOffsetColumn), L"the first instruction of the line");

            //  The same instruction is selected with and without them.
            window->GetPCodeGroup().ToggleOption (PCodeOptions::Option::Source);
            Assert::AreEqual (kStoreLine, pane->GetMarkedRow());
            Assert::AreEqual (kStoreLine, pane->GetList()->GetSelectedRow());
            window->GetPCodeGroup().ToggleOption (PCodeOptions::Option::Source);
            Assert::AreEqual (marked, pane->GetList()->GetSelectedRow());

            //  A breakpoint on a source row is on the instruction below it.
            window->host.actions.clear();
            pane->ToggleBreakpoint (source);
            (void) window->RunActions (rig.session);
            Assert::AreEqual ((size_t) 1, rig.session.GetBreakpoints().GetAll().size());
            Assert::AreEqual (5, rig.session.GetBreakpoints().GetAll().front().pascalSpec->position.offset);
        }

        TEST_METHOD (The_instructions_have_syntax_colors)
        {
            PascalVariableRig                        rig (kStore);
            std::unique_ptr<PascalPaneWindow>        window = MakeWindow (rig.session, "-source");
            const std::vector<DxuiListView::Cell>  & cells  = window->GetPCode()->GetList()->GetCellsOfRow (0);



            Assert::AreNotEqual (0u, cells[PCodePane::kOffsetColumn].argb);
            Assert::AreNotEqual (0u, cells[PCodePane::kBytesColumn].argb);
            Assert::AreNotEqual (0u, cells[PCodePane::kPCodeColumn].argb);
            Assert::IsFalse     (cells[PCodePane::kOperandColumn].colorRanges.empty());
        }

        TEST_METHOD (A_jump_has_an_arrow_to_its_target)
        {
            for (Word tested : { (Word) 0, (Word) 1 })
            {
                JumpRig                            rig (tested);
                std::unique_ptr<PascalPaneWindow>  window  = MakeWindow (rig.session);
                PCodePane                        * pane    = window->GetPCode();
                int                                target  = pane->FindRow (kTarget);
                BranchArrow::Input                 input;
                int                                goesTo  = 0;
                bool                               isTaken = false;
                std::optional<POINT>               at;
                DxuiTip                            tip;

                Assert::IsTrue   (window->GetPCodeGroup().GetArrows().GetArrow (0, false, input, goesTo, isTaken), L"the jump's arrow");
                Assert::AreEqual (kTarget, goesTo);
                Assert::AreEqual (tested == 0, isTaken);
                Assert::IsTrue   (input.isTargetBelow && input.sourceY.has_value() && input.targetY.has_value(), L"both ends are in view");
                Assert::IsFalse  (window->GetPCodeGroup().GetArrows().GetArrow (0, true, input, goesTo, isTaken), L"no jump led here");
                Assert::AreEqual (std::wstring (ColorLegend::GetText (ColorLegend::Meaning::JumpTarget)), pane->GetList()->GetCellsOfRow (target)[PCodePane::kPCodeColumn].tip);

                at = FindArrowPoint (*window, false);
                Assert::IsTrue   (at.has_value(), L"a point of the arrow");
                Assert::IsTrue   (window->GetPCodeGroup().GetArrows().TryGetTip (*at, tip), L"its tip");
                Assert::AreEqual (std::wstring ((tested == 0) ? L"This jump will be taken" : L"This jump won't be taken"), tip.text);
                Assert::IsTrue   (window->GetCursorForPoint (POINT { at->x + 6, at->y }) == IDC_ARROW, L"the cursor");

                Send (*window, DxuiMouseEventKind::Down, *at);
                Send (*window, DxuiMouseEventKind::Up,   *at);
                Assert::AreEqual (target, pane->GetList()->GetSelectedRow(), L"a click goes to the target");
                Send (*window, DxuiMouseEventKind::Down, *at);
                Send (*window, DxuiMouseEventKind::Up,   *at);
                Assert::AreEqual (pane->GetMarkedRow(), pane->GetList()->GetSelectedRow(), L"and the next one back");
            }
        }

        //  A jump's operand is an offset, as in the column of offsets, and the table
        //  the backward jumps use isn't listed.
        TEST_METHOD (Jumps_have_offsets_and_their_table_is_not_listed)
        {
            BuiltSegment      segment   = PascalSessionRig::MakeLoops();
            BuiltProcedure  & procedure = segment.procedures[1];



            procedure.code  = { (Byte) PCodeOp::Nop, (Byte) PCodeOp::Nop, (Byte) PCodeOp::Nop, (Byte) PCodeOp::Ujp, 0xF6, (Byte) PCodeOp::Rnp, 0 };
            procedure.jumps = { 1 };

            PascalSessionRig                   rig (segment);
            std::unique_ptr<PascalPaneWindow>  window = MakeWindow (rig.session);
            const std::vector<PCodeLine>     & lines  = window->GetPCode()->GetLines();

            Assert::AreEqual ((size_t) 5, lines.size());
            Assert::AreEqual (std::wstring (L"1"),   window->GetPCodeText (3, PCodePane::kOperandColumn));
            Assert::AreEqual (std::wstring (L"RNP"), window->GetPCodeText (4, PCodePane::kPCodeColumn));
        }

        TEST_METHOD (The_jump_a_step_took_has_a_dotted_arrow)
        {
            JumpRig                            rig (0);
            std::unique_ptr<PascalPaneWindow>  window  = MakeWindow (rig.session);
            BranchArrow::Input                 input;
            int                                goesTo  = 0;
            bool                               isTaken = false;
            DxuiTip                            tip;
            std::optional<POINT>               at;



            rig.target.cycleCount   += 100;
            rig.target.registers.sp  = (Byte) (rig.target.registers.sp + 2);
            rig.builder.Run (rig.seg, 2, kTarget, PascalSessionRig::kMp);
            Show (*window, rig.session);

            Assert::IsTrue   (window->GetPCodeGroup().GetArrows().GetArrow (0, true, input, goesTo, isTaken));
            Assert::AreEqual (1, goesTo, L"the jump");
            Assert::IsFalse  (window->GetPCodeGroup().GetArrows().GetArrow (0, false, input, goesTo, isTaken));

            //  The second snapshot of the same stop has it too.
            Show (*window, rig.session);
            at = FindArrowPoint (*window, true);
            Assert::IsTrue   (at.has_value());
            Assert::IsTrue   (window->GetPCodeGroup().GetArrows().TryGetTip (*at, tip));
            Assert::AreEqual (std::wstring (L"This jump was taken"), tip.text);
        }

        TEST_METHOD (The_arrow_is_dragged_to_set_the_next_instruction)
        {
            JumpRig                            rig (0);
            std::unique_ptr<PascalPaneWindow>  window = MakeWindow (rig.session);
            PCodePane                        * pane   = window->GetPCode();
            int                                from   = pane->GetMarkedRow();
            int                                to     = pane->FindRow (kTarget);
            int                                moved  = -1;



            window->host.actions.clear();
            Send (*window, DxuiMouseEventKind::Down, GetRowPoint (*window, from, true));
            Assert::IsTrue (window->GetPCodeGroup().IsDragging());
            Send (*window, DxuiMouseEventKind::Move, GetRowPoint (*window, to, true));
            Assert::AreNotEqual (0u, pane->GetList()->GetCellsOfRow (to)[PCodePane::kPCodeColumn].background, L"the row color is at the pointer");
            Assert::AreEqual    (0u, pane->GetList()->GetCellsOfRow (from)[PCodePane::kPCodeColumn].background);
            Send (*window, DxuiMouseEventKind::Up, GetRowPoint (*window, to, true));
            Assert::IsFalse (window->GetPCodeGroup().IsDragging());

            (void) window->RunActions (rig.session);
            moved = rig.session.GetPascalView()->frames.front().position.offset;
            Assert::AreEqual (kTarget, moved);
            Assert::IsTrue   (rig.session.GetBreakpoints().GetAll().empty());

            //  Released where it was pressed, it was a click.
            Show (*window, rig.session);
            window->host.actions.clear();
            Send (*window, DxuiMouseEventKind::Down, GetRowPoint (*window, pane->GetMarkedRow(), true));
            Send (*window, DxuiMouseEventKind::Up,   GetRowPoint (*window, pane->GetMarkedRow(), true));
            (void) window->RunActions (rig.session);
            Assert::AreEqual ((size_t) 1, rig.session.GetBreakpoints().GetAll().size());
        }

        TEST_METHOD (The_menu_sets_the_next_instruction)
        {
            JumpRig                            rig (0);
            std::unique_ptr<PascalPaneWindow>  window = MakeWindow (rig.session);
            PCodePane                        * pane   = window->GetPCode();
            PaneMenuItems                      items;
            PaneMenuItems                      atNext;



            Assert::IsTrue (pane->AddMenuItems (pane->GetList(), pane->GetMarkedRow(), atNext));
            Assert::IsTrue (std::ranges::none_of (atNext, [] (const auto & item) { return item.first == L"Set next statement"; }));
            Assert::IsTrue (std::ranges::any_of  (atNext, [] (const auto & item) { return item.first == L"Show next statement"; }));

            Assert::IsTrue (pane->AddMenuItems (pane->GetList(), pane->FindRow (kTarget), items));
            window->host.actions.clear();

            for (const auto & item : items)
            {
                if (item.first == L"Set next statement")
                {
                    item.second();
                }
            }

            (void) window->RunActions (rig.session);
            Assert::AreEqual (kTarget, rig.session.GetPascalView()->frames.front().position.offset);
        }

        TEST_METHOD (The_heat_column_has_the_levels_of_the_codes_bank)
        {
            PascalVariableRig                                        rig (kStore);
            std::unique_ptr<PascalPaneWindow>                        window   = MakeWindow (rig.session, "heat -source");
            std::shared_ptr<DebuggerViewSnapshot>                    snapshot = window->MakeSnapshot (rig.session);
            std::shared_ptr<DebuggerViewSnapshot::HeatColumnLevels>  levels   = std::make_shared<DebuggerViewSnapshot::HeatColumnLevels>();
            Word                                                     first    = rig.builder.GetEnter (rig.seg, 3);
            const DxuiListView                                     * list     = window->GetPCode()->GetList();
            uint32_t                                                 cold     = 0;



            Assert::IsTrue (window->GetPCodeGroup().IsHeatOn() && window->IsAnyHeatColumnOn(), L"the accesses are counted");
            Assert::IsTrue (list->IsColumnVisible (PCodePane::kHeatColumn), L"the column is in view");

            for (std::vector<Byte> * each : { &levels->execute, &levels->read, &levels->write, &levels->statement })
            {
                each->resize (0x10000);
            }

            for (std::vector<uint32_t> * each : { &levels->executeCount, &levels->readCount, &levels->writeCount, &levels->statementCount })
            {
                each->resize (0x10000);
            }

            levels->read[first]      = 255;
            levels->readCount[first] = 40;
            snapshot->heatColumnsPascal[HeatMapOptions::Bank::Cpu] = levels;
            window->Show (snapshot);

            cold = list->GetCellsOfRow (1)[PCodePane::kHeatColumn].background;
            Assert::AreNotEqual (cold, list->GetCellsOfRow (0)[PCodePane::kHeatColumn].background);
            Assert::IsTrue      (list->GetCellsOfRow (0)[PCodePane::kHeatColumn].tip.contains (L"40"), list->GetCellsOfRow (0)[PCodePane::kHeatColumn].tip.c_str());

            window->GetPCodeGroup().ToggleOption (PCodeOptions::Option::Heat);
            Assert::IsFalse (window->GetPCodeGroup().IsHeatOn());
            Assert::IsFalse (list->IsColumnVisible (PCodePane::kHeatColumn));
        }

        TEST_METHOD (Pascal_code_is_in_the_bank_its_system_has_it_in)
        {
            PascalInterpreterInfo  info;



            Assert::IsTrue (HeatMapReader::GetPascalBank (info, DebugAddress ((Word) 0x8000)) == HeatMapOptions::Bank::Cpu);
            Assert::IsTrue (HeatMapReader::GetPascalBank (info, DebugAddress::MakeBank (3, 0x4567)) == HeatMapOptions::MakeNumberedBank (3));
            info.is128K = true;
            Assert::IsTrue (HeatMapReader::GetPascalBank (info, DebugAddress ((Word) 0x8000)) == HeatMapOptions::Bank::Aux);
        }

        TEST_METHOD (Tips_have_the_variable_and_the_target)
        {
            PascalVariableRig                  rig (kStore);
            std::unique_ptr<PascalPaneWindow>  window = MakeWindow (rig.session, "-source -comments");
            JumpRig                            jump (0);
            std::unique_ptr<PascalPaneWindow>  other  = MakeWindow (jump.session);
            DxuiTip                            tip;



            Assert::IsTrue (window->GetPCode()->TryGetTip (GetRowPoint (*window, kStoreLine, false), tip));
            Assert::IsTrue (tip.text.starts_with (L"Pop into DEPTH\n"), tip.text.c_str());
            Assert::IsTrue (tip.isMonospace);

            Assert::IsTrue   (other->GetPCode()->TryGetTip (GetRowPoint (*other, other->GetPCode()->GetMarkedRow(), false), tip));
            Assert::AreEqual (std::wstring (L"Offset 5"), tip.text);
        }

        TEST_METHOD (The_color_key_has_the_jump_colors)
        {
            PascalVariableRig                       rig (kStore);
            std::unique_ptr<PascalPaneWindow>       window  = MakeWindow (rig.session);
            std::optional<PaneColorKeySpec>         key     = window->GetPCode()->GetColorKey();
            const std::vector<ColorLegend::Entry>   entries = ColorLegend::GetEntriesFor (ColorLegend::Pane::PCode);



            Assert::IsTrue (key.has_value() && key->legend == ColorLegend::Pane::PCode);

            for (ColorLegend::Meaning meaning : { ColorLegend::Meaning::PcRow, ColorLegend::Meaning::JumpTarget, ColorLegend::Meaning::JumpTaken, ColorLegend::Meaning::JumpNotTaken })
            {
                Assert::IsTrue (std::ranges::any_of (entries, [meaning] (const ColorLegend::Entry & entry) { return entry.meaning == meaning; }), ColorLegend::GetText (meaning));
            }
        }

        TEST_METHOD (Another_view_has_its_own_procedure)
        {
            PascalVariableRig                  rig (kStore);
            std::unique_ptr<PascalPaneWindow>  window = MakeWindow (rig.session);
            std::wstring                       id     = DebuggerLayout::GetPCodePaneId (1);
            PCodePane                        & second = window->GetPCodeGroup().GetView (1);
            PascalPosition                     outer;



            Assert::AreEqual (std::wstring (L"pcode2"),   id);
            Assert::AreEqual (std::wstring (L"P-code 2"), second.GetTitle());
            Assert::AreEqual (std::wstring (L"P-code"),   window->GetPCode()->GetTabTitle());
            Assert::AreEqual (std::wstring (L"P-code"),   DebuggerLayout::GetViewMenuGroup (id));
            Assert::IsFalse  (window->IsPaneShown (id));

            window->ShowPane (id, true);
            window->Show (window->MakeSnapshot (rig.session));
            Assert::IsTrue   (window->IsPaneShown (id));
            Assert::AreEqual (1, window->GetPCodeGroup().GetActive());
            Assert::AreEqual (3, second.GetPosition().procedure);

            //  Going to a position goes there in the view that was last used, and a
            //  stop or another frame doesn't change it.
            outer           = second.GetPosition();
            outer.procedure = 2;
            outer.offset    = 0;
            Assert::AreEqual (id, window->GetPCodeGroup().ShowPosition (outer));
            Assert::AreEqual (2, second.GetPosition().procedure);
            Assert::AreEqual (3, window->GetPCode()->GetPosition().procedure);

            rig.target.cycleCount += 100;
            window->Show (window->MakeSnapshot (rig.session));
            Assert::AreEqual (2,  second.GetPosition().procedure);
            Assert::AreEqual (-1, second.GetMarkedLine());

            window->ClosePane (id);
            Assert::IsFalse  (window->IsPaneShown (id));
            Assert::AreEqual (0, window->GetPCodeGroup().GetActive());
        }
    };
}
