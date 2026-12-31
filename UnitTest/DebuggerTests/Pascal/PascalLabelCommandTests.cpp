#include "Pch.h"

#include "Debugger/AppleWinFormatter.h"
#include "Debugger/Handlers/WatchHandlers.h"
#include "Debugger/Pascal/PascalDebugger.h"
#include "Debugger/Project/DebugProject.h"
#include "DebuggerTests/Pascal/PCodeText.h"
#include "DebuggerTests/Pascal/PascalListingRig.h"
#include "DebuggerTests/Pascal/PascalPaneRig.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





////////////////////////////////////////////////////////////////////////////////
//
//  PascalLabelCommandTests
//
////////////////////////////////////////////////////////////////////////////////

namespace DebuggerTests
{
    TEST_CLASS (PascalLabelCommandTests)
    {
    public:

        struct LabelRig : PascalSessionRig
        {
            WatchHandlers  watches;

            LabelRig() : PascalSessionRig (MakeProgram())
            {
                session.AddHandler (&watches);
                InsertDisk (MakeProgram());
            }

            //  G3 to G5 are words, and PROC2 has a parameter and a local.
            static BuiltSegment MakeProgram()
            {
                BuiltSegment  segment;



                segment.name       = "LOOPS";
                segment.procedures = { PCodeText::Make ("SLDC 5; SRO 3; SLDO 3; SRO 4; SLDO 4; SRO 5; SLDO 5; CLP 2; RBP 0", 0, 2, 3),
                                       PCodeText::Make ("SLDL 1; STL 2; SLDL 2; SRO 5; RNP 0", 1, 1, 1) };
                return segment;
            }

            void CheckReply (const std::string & command, const std::string & expected)
            {
                Assert::AreEqual (expected + "\n", GetText (RunOk (command)));
            }

            void CheckError (const std::string & command, const std::string & expected)
            {
                Reply  reply = Run (command);



                AppleWinFormatter::Format (reply);
                Assert::IsTrue (reply.status != CommandStatus::Ok, TextEncoding::NarrowToWide (command).c_str());
                Assert::IsTrue (GetText (reply).contains (expected), TextEncoding::NarrowToWide (GetText (reply)).c_str());
            }
        };

        TEST_METHOD (A_label_is_added_changed_listed_and_removed)
        {
            LabelRig  rig;



            rig.CheckReply ("PASCAL LABEL proc2 setscore",        "PROC2 is now SETSCORE.");
            rig.CheckReply ("PASCAL LABEL p1 score : integer",    "PROC2.P1 is now SCORE : INTEGER.");
            rig.CheckReply ("PASCAL LABEL g3 : boolean",          "G3 is now BOOLEAN.");
            rig.CheckReply ("PASCAL LABEL g3 isdone",             "G3 is now ISDONE : BOOLEAN.");
            rig.CheckReply ("PASCAL LABEL loops.2 setit",         "PROC2 is now SETIT.");
            rig.CheckReply ("PASCAL LABEL",                       "WORK:LOOPS.CODE\n  PROC2 = SETIT\n  PROC2.P1 = SCORE : INTEGER\n  G3 = ISDONE : BOOLEAN");
            rig.CheckReply ("PASCAL UNLABEL isdone",              "Removed the label ISDONE : BOOLEAN from G3.");
            rig.CheckReply ("PASCAL UNLABEL 1.2",                 "Removed the label SETIT from PROC2.");
            rig.CheckError ("PASCAL UNLABEL proc2",               "PROC2 has no label.");
            rig.CheckError ("PASCAL LABEL g9 x",                  "The program has no G9.");
            rig.CheckError ("PASCAL LABEL g3 begin",              "Pascal has BEGIN already.");
            rig.CheckError ("PASCAL LABEL nothere.2 x",           "No segment NOTHERE is in memory or on a mounted disk.");
            rig.CheckError ("PASCAL LABEL g3",                    "PASCAL LABEL takes");
            rig.CheckError ("PASCAL LABEL g3 a b",                "PASCAL LABEL takes");
            rig.CheckError ("PASCAL UNLABEL",                     "PASCAL UNLABEL takes");
        }

        TEST_METHOD (Every_place_with_the_program_has_the_labels)
        {
            LabelRig                                 rig;
            std::unique_ptr<PascalPaneWindow>        window   = std::make_unique<PascalPaneWindow>();
            std::shared_ptr<DebuggerViewSnapshot>    snapshot = window->MakeSnapshot (rig.session);
            int                                      id       = snapshot->source->fileId;
            int                                      line     = snapshot->source->line;
            const std::string                      * text     = nullptr;
            std::shared_ptr<const PascalView>        view;



            rig.RunOk ("WA EXPR P1");
            rig.RunOk ("PASCAL LABEL proc2 setscore");
            rig.RunOk ("PASCAL LABEL p1 score");
            snapshot = window->MakeSnapshot (rig.session);

            Assert::AreEqual (id,   snapshot->source->fileId);
            Assert::AreEqual (line, snapshot->source->line);
            text = snapshot->source->FindText (id);
            Assert::IsNotNull (text);
            Assert::IsTrue    (text->contains ("PROCEDURE SETSCORE (SCORE : INTEGER);"), TextEncoding::NarrowToWide (*text).c_str());

            view = rig.session.GetPascalView();
            Assert::AreEqual (std::string ("SETSCORE"), view->frames.front().procedureName);
            Assert::AreEqual (std::string ("SETSCORE"), rig.session.GetPascal().GetProcedureName (view->frames.front().position));
            Assert::IsTrue   (rig.GetText (rig.RunOk ("PASCAL VARIABLES")).contains ("SCORE"));
            Assert::IsTrue   (rig.GetText (rig.RunOk ("PASCAL DECOMPILE")).contains ("L2 := SCORE"));

            //  The watch on the decompiler's identifier has a value.
            Assert::AreEqual ((size_t) 1, snapshot->watches.size());
            Assert::IsFalse  (snapshot->watches.front().value.empty() || snapshot->watches.front().value == "--");
        }

        TEST_METHOD (A_listing_has_its_identifiers_in_place_of_the_labels)
        {
            PascalSessionRig  rig;



            rig.InsertDisk (PascalListingRig::MakeSegment());
            rig.RunOk ("PASCAL LABEL proc2 setscore");
            Assert::AreEqual (std::string ("SETSCORE"), rig.session.GetPascalView()->frames.front().procedureName);

            AssertSucceeded (rig.files.WriteAllText (rig.session.GetHostFiles().ResolvePath ("loops.lst"), PascalListingRig::MakeLoops()), L"the listing is not written");
            rig.RunOk ("PASCAL LISTING loops.lst");
            Assert::AreNotEqual (std::string ("SETSCORE"), rig.session.GetPascalView()->frames.front().procedureName);
            Assert::AreNotEqual (std::string ("PROC2"),    rig.session.GetPascalView()->frames.front().procedureName);
        }

        TEST_METHOD (A_disks_debug_project_has_the_labels)
        {
            LabelRig                  rig;
            LabelRig                  other;
            DebugProject              project;
            DebugProject              machine;
            DebugProject              read;
            std::vector<std::string>  failures;
            std::string               error;



            rig.RunOk ("PASCAL LABEL proc2 setscore");
            rig.RunOk ("PASCAL LABEL p1 score : boolean");
            project.scope.kind = ProjectScopeKind::Disk;
            machine.scope.kind = ProjectScopeKind::Machine;
            project.CaptureItems (rig.session);
            machine.CaptureItems (rig.session);
            Assert::AreEqual ((size_t) 1, project.pascalLabels.size());
            Assert::IsTrue   (machine.pascalLabels.empty());
            Assert::AreEqual ((size_t) 2, DebugProject::CountItems (rig.session, ProjectLevel::Disk));

            Assert::IsTrue (DebugProject::TryParse (project.ToJson (L"C:\\Work"), L"C:\\Work", read, error), TextEncoding::NarrowToWide (error).c_str());
            Assert::IsTrue (read.pascalLabels == project.pascalLabels);

            read.ApplyItems (other.session, failures);
            Assert::IsTrue   (failures.empty(), failures.empty() ? L"" : TextEncoding::NarrowToWide (failures.front()).c_str());
            Assert::AreEqual (std::string ("SETSCORE"), other.session.GetPascalView()->frames.front().procedureName);

            //  They aren't in another disk's project.
            DebugProject::RemoveItems (other.session, ProjectLevel::Disk, failures);
            Assert::AreEqual (std::string ("PROC2"), other.session.GetPascalView()->frames.front().procedureName);
        }
    };
}
