#include "Pch.h"
#include "Debugger/Handlers/SymbolHandlers.h"
#include "Debugger/Project/DebugProject.h"
#include "DebuggerTests/Pascal/PascalListingRig.h"
#include "DebuggerTests/Pascal/PascalPaneRig.h"
#include "Ui/Debugger/DroppedFiles.h"
#include "Ui/Debugger/Panes/SourceDocumentPanes.h"
#include "Ui/Debugger/PascalNoticeInfobar.h"
#include "Ui/Debugger/PascalSourcePlaces.h"
#include "Ui/Debugger/SourceRows.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





////////////////////////////////////////////////////////////////////////////////
//
//  PascalLineTests
//
//  A listing in a session: loaded, its lines as breakpoints and positions, in the
//  source view, and in a debug project.
//
////////////////////////////////////////////////////////////////////////////////

namespace DebuggerTests
{
    TEST_CLASS (PascalLineTests)
    {
    public:

        using Rig = PascalListingRig;

        static constexpr const char  * kFile = "loops.lst";

        struct LineRig : PascalSessionRig
        {
            SymbolHandlers  symbols;

            explicit LineRig (const std::string & text = Rig::MakeLoops())
            {
                session.AddHandler (&symbols);
                AssertSucceeded (files.WriteAllText (session.GetHostFiles().ResolvePath (kFile), text), L"the listing is not written");
            }
        };

        TEST_METHOD (A_listing_is_loaded_by_either_command)
        {
            for (const char * command : { "PASCAL LISTING loops.lst", "PASCAL LISTING \"loops.lst\"", "SYM LOAD \"loops.lst\"" })
            {
                LineRig      rig;
                std::string  text = rig.GetText (rig.RunOk (command));

                Assert::IsTrue   (text.contains ("Loaded the Pascal listing loops.lst"), TextEncoding::NarrowToWide (text).c_str());
                Assert::AreEqual ((size_t) 1, rig.session.GetPascalSources()->size());
                Assert::IsTrue   (rig.GetText (rig.RunOk ("PASCAL LISTING")).contains ("in use"));
            }
        }

        TEST_METHOD (A_file_that_is_no_listing_or_absent_is_an_error)
        {
            LineRig  rig ("text\r");



            Assert::IsTrue (rig.Run ("PASCAL LISTING loops.lst").status  == CommandStatus::Error);
            Assert::IsTrue (rig.Run ("PASCAL LISTING absent.lst").status == CommandStatus::Error);
            Assert::IsTrue (rig.session.GetPascalSources()->empty());
        }

        TEST_METHOD (The_program_has_a_line_and_its_identifiers)
        {
            LineRig                            rig;
            std::shared_ptr<const PascalView>  view;



            rig.RunOk ("PASCAL LISTING loops.lst");
            view = rig.session.GetPascalView();

            Assert::AreEqual (5,                     view->frames.front().line);
            Assert::AreEqual (std::string (kFile),   view->frames.front().file);
            Assert::AreEqual (std::string ("ADD"),   view->frames.front().procedureName);
            Assert::IsTrue   (rig.GetText (rig.RunOk ("PASCAL")).contains ("loops.lst line 5"));
        }

        TEST_METHOD (A_line_breakpoint_is_on_the_first_code_from_the_line)
        {
            for (const char * command : { "BP PASCAL loops.lst:3", "BP loops.lst:3", "BP PASCAL LOOPS.LST:5" })
            {
                LineRig     rig;
                Breakpoint  entry;

                rig.RunOk ("PASCAL LISTING loops.lst");
                rig.RunOk (command);

                Assert::AreEqual ((size_t) 1, rig.session.GetBreakpoints().GetAll().size());
                entry = rig.session.GetBreakpoints().GetAll().front();

                Assert::IsTrue   (entry.kind == BreakpointKind::PascalLine);
                Assert::AreEqual (5, entry.pascalSpec->line);
                Assert::IsTrue   (entry.pascalSpec->hasPosition);
                Assert::AreEqual (2, entry.pascalSpec->position.procedure);
                Assert::AreEqual (0, entry.pascalSpec->position.offset);
            }
        }

        TEST_METHOD (A_line_that_has_no_code_after_it_or_no_listing_is_an_error)
        {
            LineRig  rig;



            Assert::IsTrue (rig.Run ("BP PASCAL loops.lst:5").status == CommandStatus::Error, L"no listing is loaded");
            rig.RunOk ("PASCAL LISTING loops.lst");
            Assert::IsTrue (rig.Run ("BP PASCAL loops.lst:99").status == CommandStatus::Error);
            Assert::IsTrue (rig.session.GetBreakpoints().GetAll().empty());
        }

        //  The program is not in memory when its listing is loaded and the
        //  breakpoint set, and is found once it is.
        TEST_METHOD (A_line_breakpoint_waits_for_its_program)
        {
            static constexpr int  kStoreOffset = 3;
            LineRig               rig;
            Word                  store        = (Word) (rig.builder.GetEnter (rig.seg, 2) + kStoreOffset);



            //  Other code is where the program will be.
            rig.builder.PokeCode (store, (Byte) PCodeOp::Ldci);
            rig.RunOk ("PASCAL LISTING loops.lst");
            Assert::IsTrue  (rig.session.GetPascal().GetSources().HasUnmatched());
            rig.RunOk ("BP PASCAL loops.lst:3");
            Assert::IsFalse (rig.session.GetBreakpoints().GetAll().front().pascalSpec->hasPosition);

            rig.builder.PokeCode (store, (Byte) PCodeOp::Stl);
            Assert::IsTrue   (rig.session.GetPascalView() != nullptr);
            Assert::IsFalse  (rig.session.GetPascal().GetSources().HasUnmatched());
            Assert::IsTrue   (rig.session.GetBreakpoints().GetAll().front().pascalSpec->hasPosition);
            Assert::AreEqual (5, rig.session.GetBreakpoints().GetAll().front().pascalSpec->line);
        }

        TEST_METHOD (A_listing_of_another_version_has_a_notice_and_decompiled_Pascal_in_its_place)
        {
            LineRig                                  rig (Rig::MakeLoops (20));
            std::unique_ptr<PascalPaneWindow>        window  = std::make_unique<PascalPaneWindow>();
            std::string                              text;
            std::shared_ptr<const PascalView>        view;
            std::shared_ptr<const PascalSourceList>  sources;



            rig.InsertDisk (Rig::MakeSegment());
            text = rig.GetText (rig.RunOk ("PASCAL LISTING loops.lst"));
            Assert::IsTrue   (text.contains ("different version of LOOPS"), TextEncoding::NarrowToWide (text).c_str());
            view    = rig.session.GetPascalView();
            sources = rig.session.GetPascalSources();
            Assert::AreEqual ((size_t) 1, sources->size());
            Assert::IsTrue   (sources->front()->IsDecompiled());
            Assert::AreEqual (sources->front()->file, view->frames.front().file);
            Assert::IsTrue   (view->frames.front().line > 0);

            window->OnCreate();
            window->Show (window->MakeSnapshot (rig.session));
            Assert::IsTrue (window->GetPascalNoticeForTest()->IsShown());

            //  Closed, it stays down until the text changes.
            window->GetPascalNoticeForTest()->GetCloseButton()->Click();
            Assert::IsFalse (window->GetPascalNoticeForTest()->IsShown());
            window->Show (window->MakeSnapshot (rig.session));
            Assert::IsFalse (window->GetPascalNoticeForTest()->IsShown());
        }

        TEST_METHOD (The_source_state_has_the_listing_its_line_and_its_breakpoints)
        {
            LineRig                                rig;
            std::unique_ptr<PascalPaneWindow>      window   = std::make_unique<PascalPaneWindow>();
            std::shared_ptr<DebuggerViewSnapshot>  snapshot;
            int                                    file     = -1;



            rig.RunOk ("PASCAL LISTING loops.lst");
            rig.RunOk ("BP PASCAL loops.lst:9");
            snapshot = window->MakeSnapshot (rig.session);

            Assert::IsTrue   (snapshot->source.has_value());
            Assert::AreEqual ((size_t) 1, snapshot->source->files.size());
            file = snapshot->source->files.front().id;

            Assert::AreEqual (std::string (kFile), snapshot->source->files.front().name);
            Assert::AreEqual (file, snapshot->source->fileId);
            Assert::AreEqual (5,    snapshot->source->line);
            Assert::IsTrue   (snapshot->source->IsPascalFile (file));
            Assert::IsTrue   (snapshot->source->FindText (file)->contains ("PROCEDURE ADD;"));
            Assert::IsTrue   (snapshot->source->pascalLines->contains ({ file, 5 }));
            Assert::IsFalse  (snapshot->source->pascalLines->contains ({ file, 3 }));
            Assert::AreEqual ((size_t) 1, snapshot->source->breakpointLines.size());
            Assert::AreEqual (9, std::get<1> (snapshot->source->breakpointLines.front()));
        }

        TEST_METHOD (A_loaded_listing_opens_and_a_new_one_takes_its_place)
        {
            LineRig                              rig;
            std::unique_ptr<PascalPaneWindow>    window = std::make_unique<PascalPaneWindow>();
            SourcePane                         * pane   = nullptr;
            int                                  first  = 0;



            window->OnCreate();
            window->Show (window->MakeSnapshot (rig.session));
            rig.RunOk ("PASCAL LISTING loops.lst");
            window->Show (window->MakeSnapshot (rig.session));

            pane = &window->GetSourceGroup().GetDocument (0).GetModel();
            Assert::IsTrue   (window->GetSourceGroup().GetDocument (0).IsShown(), L"the line at PC opens the listing");
            Assert::AreEqual (5, pane->GetShownLine());
            first = pane->GetShownFileId();

            rig.RunOk ("PASCAL LISTING loops.lst");
            window->Show (window->MakeSnapshot (rig.session));
            pane = &window->GetSourceGroup().GetDocument (0).GetModel();
            Assert::IsTrue      (window->GetSourceGroup().GetDocument (0).IsShown());
            Assert::AreNotEqual (first, pane->GetShownFileId());
            Assert::AreEqual    (5, pane->GetShownLine());
        }

        TEST_METHOD (A_key_goes_from_a_line_to_its_p_code_and_back)
        {
            LineRig                              rig;
            std::unique_ptr<PascalPaneWindow>    window = std::make_unique<PascalPaneWindow>();
            PCodePane                          * pcode  = nullptr;
            SourcePane                         * pane   = nullptr;



            rig.RunOk ("PASCAL LISTING loops.lst");
            window->OnCreate();
            window->Show (window->MakeSnapshot (rig.session));
            pcode = window->GetPCode();
            pane  = &window->GetSourceGroup().GetDocument (0).GetModel();
            Assert::AreEqual (2, pcode->GetPosition().procedure);

            //  Line 9 is the program's statement.
            window->GetSourceGroup().Open (pane->GetFileId(), 9, true);
            pane->GetView()->SetFocusRow (8);
            window->FocusPaneForTest (window->GetSourceGroup().GetDocument (0).GetId());
            Assert::AreEqual (9, pane->GetFocusLine());
            Assert::IsTrue (window->OnMappedCommand ((int) DebuggerKeySchemes::Action::SwitchPascalView));

            Assert::AreEqual (1,  pcode->GetPosition().procedure);
            Assert::AreEqual (pcode->FindRow (0), pcode->GetList()->GetSelectedRow());
            Assert::AreEqual (-1, pcode->GetMarkedRow(), L"the program is in the other procedure");
            Assert::IsTrue   (window->GetFocused() == pcode->GetList());

            Assert::IsTrue (window->OnMappedCommand ((int) DebuggerKeySchemes::Action::SwitchPascalView));
            Assert::IsTrue (window->GetFocused() == pane->GetView());

            //  The next stop is in the running procedure again.
            rig.RunOk ("PASCAL STEP PCODE");
            window->Show (window->MakeSnapshot (rig.session));
            Assert::AreEqual (1, pcode->GetPosition().procedure, L"no stop since");
            rig.target.cycleCount++;
            window->Show (window->MakeSnapshot (rig.session));
            Assert::AreEqual (2, pcode->GetPosition().procedure);
        }

        TEST_METHOD (A_listing_and_the_decompiled_Pascal_are_views_of_each_other)
        {
            LineRig                                  rig;
            std::unique_ptr<PascalPaneWindow>        window   = std::make_unique<PascalPaneWindow>();
            std::shared_ptr<DebuggerViewSnapshot>    snapshot;
            std::optional<PascalSourcePlaces::Line>  other;
            std::optional<PascalSourcePlaces::Line>  back;



            rig.InsertDisk (Rig::MakeSegment());
            rig.RunOk ("PASCAL LISTING loops.lst");
            snapshot = window->MakeSnapshot (rig.session);
            Assert::AreEqual ((size_t) 2, snapshot->source->files.size());
            Assert::AreEqual (std::string (kFile), snapshot->source->files.front().name, L"the listing is the source");
            Assert::AreEqual (snapshot->source->files.front().id, snapshot->source->fileId);

            other = PascalSourcePlaces::FindOtherView (*snapshot, snapshot->source->fileId, snapshot->source->line);
            Assert::IsTrue   (other.has_value());
            Assert::IsTrue   (other->isDecompiled);
            Assert::AreEqual (snapshot->source->files.back().id, other->file);

            back = PascalSourcePlaces::FindOtherView (*snapshot, other->file, other->line);
            Assert::IsTrue   (back.has_value());
            Assert::IsFalse  (back->isDecompiled);
            Assert::AreEqual (snapshot->source->fileId, back->file);
            Assert::AreEqual (snapshot->source->line,   back->line);

            //  A line past the last with code has no other view.
            Assert::IsFalse (PascalSourcePlaces::FindOtherView (*snapshot, snapshot->source->fileId, 1000).has_value());
            Assert::IsFalse (PascalSourcePlaces::FindCode      (*snapshot, -1, 5).has_value());
        }

        TEST_METHOD (A_line_of_Pascal_is_colored_and_a_comment_goes_on_over_lines)
        {
            SourceRowStyle                    style;
            std::vector<DxuiTextLayout::Row>  rows;



            style.syntax = { 0xFF000001, 0xFF000002, 0xFF000003, 0xFF000004, 0xFF000005, 0xFF000006 };
            rows         = SourceRows::BuildRows ({ L"BEGIN (* one", L"  two *)", L"  WRITELN ('A');" }, 0, {}, {}, style, {}, SourceSyntax::Assembler::Any, SourceSyntax::Listing::None, SourceLanguage::Pascal);

            Assert::AreEqual ((size_t) 3, rows.size());
            Assert::AreEqual ((size_t) 1, rows[1].spans.size(), L"the second line is all comment");
            Assert::IsTrue   (rows[0].spans.size() >= 2);
            Assert::IsTrue   (rows[2].spans.size() >= 1);
        }

        TEST_METHOD (A_dropped_listing_loads_as_symbols_do)
        {
            Assert::IsTrue (DroppedFiles::GetOpening (Rig::MakeLoops()) == DroppedFiles::Opening::Symbols);
        }

        TEST_METHOD (A_debug_project_has_the_listing_and_its_breakpoint)
        {
            LineRig                   rig;
            LineRig                   other;
            DebugProject              project;
            DebugProject              read;
            std::vector<std::string>  failures;
            std::string               error;
            std::string               text;



            rig.RunOk ("PASCAL LISTING loops.lst");
            rig.RunOk ("BP PASCAL loops.lst:5");
            project.CaptureItems (rig.session);
            Assert::AreEqual ((size_t) 1, project.pascalListings.size());

            text = project.ToJson (L"C:\\Work");
            Assert::IsTrue (DebugProject::TryParse (text, L"C:\\Work", read, error), TextEncoding::NarrowToWide (error).c_str());
            Assert::AreEqual ((size_t) 1, read.pascalListings.size());
            Assert::IsTrue (read.pascalListings.front().path == project.pascalListings.front().path);

            read.ApplyItems (other.session, failures);
            Assert::IsTrue   (failures.empty(), failures.empty() ? L"" : TextEncoding::NarrowToWide (failures.front()).c_str());
            Assert::AreEqual ((size_t) 1, other.session.GetPascalSources()->size());
            Assert::AreEqual ((size_t) 1, other.session.GetBreakpoints().GetAll().size());
            Assert::AreEqual (5, other.session.GetBreakpoints().GetAll().front().pascalSpec->line);
        }
    };
}
