#include "Pch.h"

#include "Debugger/Handlers/ExecutionHandlers.h"
#include "Debugger/ReplyJson.h"
#include "DebuggerTests/Pascal/PascalListingRig.h"
#include "DebuggerTests/Pascal/PascalPaneRig.h"
#include "Ui/Debugger/Panes/ProfilerPane.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





////////////////////////////////////////////////////////////////////////////////
//
//  PascalProfilerPaneTests
//
//  The profile of a Pascal program: PROFILE and PASCAL PROFILE, and the
//  Profiler's choice between procedures and 6502 routines.
//
////////////////////////////////////////////////////////////////////////////////

namespace DebuggerTests
{
    TEST_CLASS (PascalProfilerPaneTests)
    {
    public:

        static constexpr const char  * kFile  = "loops.lst";
        static constexpr Word          kMain  = 0x7000;
        static constexpr Word          kInner = 0x6F00;

        //  The program calls procedure 2, which takes ten times as many cycles as the rest of it.
        struct Rig : PascalSessionRig
        {
            ExecutionHandlers                  execution;
            std::unique_ptr<PascalPaneWindow>  window    = std::make_unique<PascalPaneWindow>();

            Rig()
            {
                session.AddHandler (&execution);
                AssertSucceeded (files.WriteAllText (session.GetHostFiles().ResolvePath (kFile), PascalListingRig::MakeLoops()), L"the listing is not written");
                RunOk ("PROFILE ON");
                PutFrame (kMain,  kMain);
                PutFrame (kInner, kMain);

                Fetch (1, 0, kMain,  10);
                Fetch (2, 0, kInner, 60);
                Fetch (2, 3, kInner, 40);
                execution.OnRunStopped (session, StopEvent());
            }

            void PutFrame (Word mp, Word caller)
            {
                BuiltFrame  frame;



                frame.mp          = mp;
                frame.dynamicLink = caller;
                frame.seg         = seg;
                frame.jtab        = builder.GetJtab  (seg, 1);
                frame.ipc         = (Word) (builder.GetEnter (seg, 1) + 2);
                builder.PutFrame (frame);
            }

            void Fetch (int procedure, int offset, Word mp, uint64_t cycles)
            {
                builder.Run (seg, procedure, offset, mp);
                target.registers.pc = PascalImageBuilder::GetRow (PascalVersion::Apple2_13).info.fetch;
                execution.OnInstruction (session, target.registers.pc);
                target.cycleCount += cycles;
            }

            void Show()
            {
                std::shared_ptr<DebuggerViewSnapshot>  snapshot = window->MakeSnapshot (session);



                snapshot->profile              = ProfileData();
                snapshot->profileByAddress     = ProfileData();
                snapshot->isProfiling          = true;
                snapshot->isProfileByProcedure = session.GetPascal().IsProfileByProcedure();
                execution.BuildProfile (session, ProfileList::Opcodes,   *snapshot->profile);
                execution.BuildProfile (session, ProfileList::Addresses, *snapshot->profileByAddress);
                window->Show (snapshot);
            }

            std::vector<std::string> GetRoutines()
            {
                std::vector<std::string>  names;



                Assert::IsTrue (window->GetProfilerPane().GetNavigator().GetLists().byOpcode.has_value());

                for (const ProfileRoutineEntry & entry : window->GetProfilerPane().GetNavigator().GetLists().byOpcode->routines)
                {
                    names.push_back (entry.GetName());
                }

                return names;
            }

            //  The drop-down's label, or empty with no drop-down.
            std::wstring GetChoice()
            {
                for (const std::shared_ptr<DxuiCommand> & command : window->GetProfilerPane().GetCommands())
                {
                    if (command->id == ProfilerPane::kByCommand)
                    {
                        return command->labelText();
                    }
                }

                return std::wstring();
            }
        };

        TEST_METHOD (The_routines_of_a_Pascal_program_are_its_procedures)
        {
            Rig                                      rig;
            Reply                                    reply      = rig.RunOk ("PROFILE LIST ROUTINES");
            const std::vector<ProfileRoutineEntry> & procedures = std::get<ProfileData> (reply.data).routines;



            Assert::AreEqual ((size_t) 3, procedures.size());
            Assert::AreEqual (std::string ("segment 1 procedure 1"), procedures[1].GetName());
            Assert::AreEqual ((uint64_t) 10,  procedures[1].self);
            Assert::AreEqual ((uint64_t) 110, procedures[1].total);
            Assert::AreEqual ((uint64_t) 100, procedures[0].self);
            Assert::AreEqual ((uint64_t) 1,   procedures[0].calls);

            rig.RunOk ("PASCAL LISTING loops.lst");
            Assert::IsTrue (rig.GetText (rig.RunOk ("PROFILE LIST TREE")).contains ("    ADD "), TextEncoding::NarrowToWide (rig.GetText (rig.RunOk ("PROFILE LIST TREE"))).c_str());
        }

        TEST_METHOD (A_command_sets_what_the_routines_are)
        {
            Rig          rig;
            std::string  json;



            json = ReplyJson::WriteReply (rig.RunOk ("PROFILE LIST ROUTINES"), std::nullopt);
            Assert::IsTrue (json.contains ("\"by\":\"procedures\"") && json.contains ("\"kind\":\"procedure\""), TextEncoding::NarrowToWide (json).c_str());

            rig.RunOk ("PASCAL PROFILE 6502");
            json = ReplyJson::WriteReply (rig.RunOk ("PROFILE LIST ROUTINES"), std::nullopt);
            Assert::IsTrue (json.contains ("\"by\":\"6502\"") && !json.contains ("\"kind\":\"procedure\""), TextEncoding::NarrowToWide (json).c_str());

            rig.RunOk    ("PASCAL PROFILE PROCEDURES");
            Assert::IsTrue (rig.session.GetPascal().IsProfileByProcedure());
            rig.RunFails ("PASCAL PROFILE LINES", "invalid arguments");
            rig.RunFails ("PASCAL PROFILE",       "invalid arguments");
        }

        TEST_METHOD (Reset_starts_the_procedures_again)
        {
            Rig    rig;
            Reply  reply;



            rig.RunOk ("PROFILE RESET");
            rig.Fetch (2, 5, kInner, 7);
            rig.execution.OnRunStopped (rig.session, StopEvent());
            reply = rig.RunOk ("PROFILE LIST ROUTINES");

            Assert::AreEqual ((size_t) 3,   std::get<ProfileData> (reply.data).routines.size());
            Assert::AreEqual ((uint64_t) 7, std::get<ProfileData> (reply.data).routines[0].self);
            Assert::AreEqual ((uint64_t) 0, std::get<ProfileData> (reply.data).routines[0].calls);
        }

        TEST_METHOD (The_pane_switches_between_procedures_and_6502_routines)
        {
            Rig  rig;



            rig.window->OnCreate();
            rig.window->Show (rig.window->MakeSnapshot (rig.session));
            Assert::AreEqual (std::wstring(), rig.GetChoice(), L"there is no profile");

            rig.Show();
            Assert::AreEqual (std::wstring (L"Pascal procedures"), rig.GetChoice());
            Assert::AreEqual ((size_t) 3, rig.GetRoutines().size());
            Assert::AreEqual (std::string ("segment 1 procedure 2"), rig.GetRoutines()[0]);

            rig.RunOk ("PASCAL LISTING loops.lst");
            rig.Show();
            Assert::AreEqual (std::string ("ADD"), rig.GetRoutines()[0]);

            rig.RunOk ("PASCAL PROFILE 6502");
            rig.Show();
            Assert::AreEqual (std::wstring (L"6502 routines"), rig.GetChoice());
            Assert::IsFalse (std::ranges::contains (rig.GetRoutines(), std::string ("ADD")));

            rig.RunOk ("PASCAL PROFILE PROCEDURES");
            rig.Show();
            Assert::AreEqual (std::string ("ADD"), rig.GetRoutines()[0]);
        }

        //  Enter on a procedure's row, which a double-click does too, with a
        //  listing, with the text Casso made at the stop, and with the text it makes
        //  when the row is opened.
        TEST_METHOD (A_procedures_row_opens_its_source)
        {
            enum class Source { Listing, Disk, LaterDisk };



            for (Source source : { Source::Listing, Source::Disk, Source::LaterDisk })
            {
                Rig             rig;
                DxuiKeyEvent    key  = {};
                DxuiListView  * list = nullptr;
                PaneMenuItems   items;



                rig.window->OnCreate();

                if (source == Source::Listing)
                {
                    rig.RunOk ("PASCAL LISTING loops.lst");
                }
                else if (source == Source::Disk)
                {
                    rig.InsertDisk (PascalSessionRig::MakeLoops());
                }

                rig.Show();
                list = rig.window->GetProfilerPane().GetList();
                Assert::AreEqual (3, list->GetRowCount());

                //  By self, the most first: procedure 2, procedure 1, Top level.
                rig.window->FocusControl (list);
                list->SetSelectedRow (0);
                key.kind = DxuiKeyEventKind::Down;
                key.vk   = VK_RETURN;
                Assert::IsTrue (list->OnKey (key), L"Enter");

                Assert::AreEqual ((size_t) ((source == Source::LaterDisk) ? 1 : 0), rig.window->host.actions.size());

                if (source == Source::LaterDisk)
                {
                    rig.InsertDisk (PascalSessionRig::MakeLoops());
                    (void) rig.window->RunActions (rig.session);
                    rig.Show();
                }

                Assert::IsTrue (rig.window->GetSourceGroup().GetDocument (0).IsShown());
                Assert::IsTrue (rig.window->GetSourceGroup().GetDocument (0).GetModel().GetShownLine() > 0);

                rig.window->GetProfilerPane().AddMenuItems (list, 0, items);
                Assert::IsTrue (std::ranges::any_of  (items, [] (const auto & item) { return item.first == L"Go to Pascal source"; }));
                Assert::IsTrue (std::ranges::none_of (items, [] (const auto & item) { return item.first == L"Add symbol here..."; }));
            }
        }
    };
}
