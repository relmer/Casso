#include "Pch.h"

#include "Core/TextEncoding.h"
#include "Debugger/CassoCommandReference.h"
#include "Debugger/DebugHandlerSet.h"
#include "Debugger/Handlers/MachineHandlers.h"
#include "Debugger/IMachineControl.h"
#include "Debugger/ReplyJson.h"
#include "Debugger/Channel/HostAccessGuard.h"
#include "Debugger/Channel/HostAccessPolicy.h"
#include "FakeHostPathResolver.h"
#include "HandlerTestRig.h"

#include "CppUnitTest.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





////////////////////////////////////////////////////////////////////////////////
//
//  MachineCommandTests
//
//  RESET, PASTE, DISK INSERT and EJECT, SCREEN, SCREENSHOT and EXIT, in every
//  dialect, through a machine control that stores each call.
//
////////////////////////////////////////////////////////////////////////////////

namespace DebuggerTests
{
    ////////////////////////////////////////////////////////////////////////////////
    //
    //  RecordingMachineControl
    //
    ////////////////////////////////////////////////////////////////////////////////

    class RecordingMachineControl : public IMachineControl
    {
    public:
        bool     IsBehindLive   () const override                                    { return isBehindLive; }
        HRESULT  DiscardHistory() override                                           { return discardResult; }
        void     Reset          (bool isPowerCycle) override                         { resets.push_back (isPowerCycle); }
        void     InsertDisk     (int drive, const std::wstring & path) override      { inserts.emplace_back (drive, path); }
        void     EjectDisk      (int drive) override                                 { ejects.push_back (drive); }
        void     PasteText      (const std::wstring & text) override                 { pasted += text; }
        ExitOutcome  Exit       (const ExitRequest & request) override                { ++exits; exitRequest = request; return exitOutcome; }

        size_t   GetPasteRemaining() override { return remaining; }

        bool     GetScreenText  (int & columns, std::vector<std::string> & rows) override
        {
            columns = screenColumns;
            rows    = screenRows;
            return hasScreen;
        }

        HRESULT  SaveScreenshot (const std::wstring & path, int & width, int & height) override
        {
            shotPath = path;
            width    = 560;
            height   = 384;
            return shotResult;
        }

        bool                                       isBehindLive  = false;
        HRESULT                                    discardResult = S_OK;
        std::vector<bool>                          resets;
        std::vector<std::pair<int, std::wstring>>  inserts;
        std::vector<int>                           ejects;
        std::wstring                               pasted;
        int                                        exits         = 0;
        ExitRequest                                exitRequest;
        ExitOutcome                                exitOutcome;
        bool                                       hasScreen     = true;
        int                                        screenColumns = 40;
        std::vector<std::string>                   screenRows    = { "]10 GR", "]RUN" };
        std::wstring                               shotPath;
        HRESULT                                    shotResult    = S_OK;
        size_t                                     remaining     = 0;
    };





    TEST_CLASS (MachineCommandTests)
    {
    public:

        struct Rig
        {
            MockDebugTarget            target;
            RecordingNotificationSink  sink;
            DebugSession               session { target, sink, RunState::Paused };
            DebugHandlerSet            handlers;
            RecordingMachineControl    control;

            Rig()
            {
                handlers.Attach (session);
                session.SetMachineControl (&control);
            }
        };



        TEST_METHOD (EveryDialectReachesTheMachineCommands)
        {
            static constexpr const char * kCases[][2] =
            {
                { "APPLEWIN",  "RESET"        },
                { "CASSO",     "RESET POWER"  },
                { "MONITOR",   "/RESET"       },
                { "WINDBG",    "!reset power" },
                { "GSSQUARED", "reset"        },
            };



            for (const auto & each : kCases)
            {
                Rig     rig;
                Reply   reply;



                rig.session.ExecuteLine (std::string ("MODE ") + each[0], CommandMode::AppleWin);
                reply = rig.session.ExecuteLine (each[1]);

                Assert::AreEqual ((int) CommandStatus::Ok, (int) reply.status, TextEncoding::NarrowToWide (std::string (each[1]) + ": " + reply.error.detail).c_str());
                Assert::AreEqual ((size_t) 1, rig.control.resets.size());
                Assert::AreEqual (std::string (each[1]).find_first_of ("Pp") != std::string::npos, (bool) rig.control.resets[0]);
            }
        }



        TEST_METHOD (ResetTakesSoftOrPowerOnly)
        {
            Rig     rig;
            Reply   reply = rig.session.ExecuteLine ("RESET HARD", CommandMode::AppleWin);



            Assert::AreEqual ((int) CommandStatus::Error, (int) reply.status);
            Assert::IsTrue   (rig.control.resets.empty());
        }



        //  The quotes come off, \n is a return, and the case is as typed.
        TEST_METHOD (PasteTypesItsTextWithItsEscapes)
        {
            Rig     rig;
            Reply   reply = rig.session.ExecuteLine ("PASTE \"10 GR\\n20 PRINT \\\"Hi\\\"\\n\"", CommandMode::AppleWin);



            Assert::AreEqual ((int) CommandStatus::Ok, (int) reply.status, TextEncoding::NarrowToWide (reply.error.detail).c_str());
            Assert::AreEqual (std::wstring (L"10 GR\r20 PRINT \"Hi\"\r"), rig.control.pasted);

            reply = rig.session.ExecuteLine ("PASTE abc", CommandMode::AppleWin);
            Assert::AreEqual (std::wstring (L"10 GR\r20 PRINT \"Hi\"\rabc"), rig.control.pasted, L"unquoted text is typed in its case");

            reply = rig.session.ExecuteLine ("PASTE \"bad \\q\"", CommandMode::AppleWin);
            Assert::AreEqual ((int) CommandStatus::Error, (int) reply.status, L"an escape it doesn't take");

            reply = rig.session.ExecuteLine ("PASTE \"\"", CommandMode::AppleWin);
            Assert::AreEqual ((int) CommandStatus::Error, (int) reply.status, L"empty text");
        }



        //  PASTE with no text reports the characters the guest hasn't read.
        TEST_METHOD (PasteWithNoTextReportsWhatIsLeftToType)
        {
            Rig     rig;
            Reply   reply;



            rig.control.remaining = 12;
            reply = rig.session.ExecuteLine ("PASTE", CommandMode::AppleWin);
            Assert::AreEqual ((int) CommandStatus::Ok, (int) reply.status, TextEncoding::NarrowToWide (reply.error.detail).c_str());
            Assert::AreEqual (std::string ("12 characters left to type."), std::get<MessageData> (reply.data).lines.at (0));
            Assert::IsTrue   (rig.control.pasted.empty(), L"nothing typed");

            rig.control.remaining = 0;
            reply = rig.session.ExecuteLine ("PASTE", CommandMode::AppleWin);
            Assert::AreEqual (std::string ("0 characters left to type."), std::get<MessageData> (reply.data).lines.at (0));
        }



        TEST_METHOD (DiskInsertAndEjectGoToTheirDrives)
        {
            Rig            rig;
            Reply          reply;
            wchar_t        temp[MAX_PATH] = {};
            std::wstring   file;



            GetTempPathW (MAX_PATH, temp);
            file = std::wstring (temp) + L"machine-command-test.dsk";
            CloseHandle (CreateFileW (file.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr));

            reply = rig.session.ExecuteLine ("DISK INSERT D2 \"" + TextEncoding::WideToNarrow (file) + "\"", CommandMode::AppleWin);
            Assert::AreEqual ((int) CommandStatus::Ok, (int) reply.status, TextEncoding::NarrowToWide (reply.error.detail).c_str());
            Assert::AreEqual ((size_t) 1, rig.control.inserts.size());
            Assert::AreEqual (1, rig.control.inserts[0].first);
            Assert::AreEqual (file, rig.control.inserts[0].second);

            reply = rig.session.ExecuteLine ("DISK INSERT " + TextEncoding::WideToNarrow (file), CommandMode::AppleWin);
            Assert::AreEqual (0, rig.control.inserts[1].first, L"drive 1 by default");

            reply = rig.session.ExecuteLine ("DISK EJECT D2", CommandMode::AppleWin);
            Assert::AreEqual ((int) CommandStatus::Ok, (int) reply.status);
            Assert::AreEqual (1, rig.control.ejects.at (0));

            reply = rig.session.ExecuteLine ("DISK INSERT D1 nowhere\\missing.dsk", CommandMode::AppleWin);
            Assert::AreEqual ((int) CommandStatus::Error, (int) reply.status, L"a missing file");
            Assert::AreEqual ((size_t) 2, rig.control.inserts.size());

            DeleteFileW (file.c_str());
        }



        //  Drives 3 and 4 are on an Apple /// only.
        TEST_METHOD (DiskEjectChecksTheMachinesDrives)
        {
            Rig    rig;
            Reply  reply;



            reply = rig.session.ExecuteLine ("DISK EJECT D4", CommandMode::AppleWin);
            Assert::AreEqual ((int) CommandStatus::Error, (int) reply.status);
            Assert::AreEqual (std::string ("This machine has no drive 4."), reply.error.detail);
            Assert::IsTrue   (rig.control.ejects.empty());

            rig.target.diskState = DebugDiskState { .driveCount = 4 };
            reply = rig.session.ExecuteLine ("DISK EJECT D4", CommandMode::AppleWin);
            Assert::AreEqual ((int) CommandStatus::Ok, (int) reply.status);
            Assert::AreEqual (3, rig.control.ejects.at (0));
        }



        //  Behind live, the reply has one more line, in every dialect, and a
        //  field for a client that reads the data.
        TEST_METHOD (AChangeBehindLiveRepliesThatHistoryIsDiscarded)
        {
            static constexpr const char * kLine      = "The Wayback Machine discarded its history after this point.";
            static constexpr const char * kCases[][2] =
            {
                { "APPLEWIN",  "RESET"         },
                { "APPLEWIN",  "RESET POWER"   },
                { "APPLEWIN",  "DISK EJECT D2" },
                { "CASSO",     "RESET"         },
                { "MONITOR",   "/RESET"        },
                { "WINDBG",    "!reset"        },
                { "GSSQUARED", "reset"         },
            };



            for (const auto & each : kCases)
            {
                for (bool isBehindLive : { true, false })
                {
                    Rig           rig;
                    Reply         reply;
                    std::string   json;
                    std::wstring  about = TextEncoding::NarrowToWide (std::string (each[0]) + " " + each[1]);



                    rig.control.isBehindLive = isBehindLive;
                    rig.session.ExecuteLine (std::string ("MODE ") + each[0], CommandMode::AppleWin);
                    reply = rig.session.ExecuteLine (each[1]);
                    rig.session.FormatReply (reply);
                    json  = ReplyJson::WriteReply (reply, 1);

                    Assert::AreEqual ((int) CommandStatus::Ok, (int) reply.status, about.c_str());
                    Assert::AreEqual<ptrdiff_t> (isBehindLive ? 1 : 0, std::ranges::count (reply.text, std::string (kLine)), about.c_str());
                    Assert::AreEqual (isBehindLive, json.find ("\"historyDiscarded\":true") != std::string::npos, about.c_str());
                }
            }
        }



        //  The change isn't made, and the reply has no history discarded.
        TEST_METHOD (AChangeWhoseHistoryCannotBeDiscardedIsAnError)
        {
            static constexpr const char * kCases[][2] =
            {
                { "RESET",       "the reset wasn't made"   },
                { "RESET POWER", "the change wasn't made"  },
                { "DISK EJECT",  "the disk wasn't ejected" },
            };



            for (const auto & each : kCases)
            {
                Rig           rig;
                Reply         reply;
                std::string   json;
                std::string   sentence = std::format ("The Wayback Machine couldn't discard its history, so {}. Choose Debug > Go live, then try again.", each[1]);
                std::wstring  about    = TextEncoding::NarrowToWide (each[0]);



                rig.control.isBehindLive  = true;
                rig.control.discardResult = E_FAIL;

                reply = rig.session.ExecuteLine (each[0], CommandMode::AppleWin);
                rig.session.FormatReply (reply);
                json  = ReplyJson::WriteReply (reply, 1);

                Assert::AreEqual ((int) CommandStatus::Error, (int) reply.status, about.c_str());
                Assert::AreEqual (sentence, reply.error.detail, about.c_str());
                Assert::AreEqual<ptrdiff_t> (0, std::ranges::count (reply.text, std::string (MachineHandlers::kpszHistoryDiscarded)), about.c_str());
                Assert::IsTrue   (json.find ("historyDiscarded") == std::string::npos, about.c_str());
                Assert::IsTrue   (rig.control.resets.empty() && rig.control.ejects.empty(), about.c_str());
            }
        }



        TEST_METHOD (AnInsertBehindLiveRepliesThatHistoryIsDiscarded)
        {
            Rig            rig;
            Reply          reply;
            wchar_t        temp[MAX_PATH] = {};
            std::wstring   file;



            GetTempPathW (MAX_PATH, temp);
            file = std::wstring (temp) + L"machine-command-behind-live-test.dsk";
            CloseHandle (CreateFileW (file.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr));

            rig.control.isBehindLive = true;

            reply = rig.session.ExecuteLine ("DISK INSERT " + TextEncoding::WideToNarrow (file), CommandMode::AppleWin);
            rig.session.FormatReply (reply);
            Assert::AreEqual<ptrdiff_t> (1, std::ranges::count (reply.text, std::string (MachineHandlers::kpszHistoryDiscarded)));

            //  Nothing is inserted, so nothing is discarded.
            reply = rig.session.ExecuteLine ("DISK INSERT nowhere\\missing.dsk", CommandMode::AppleWin);
            rig.session.FormatReply (reply);
            Assert::AreEqual ((int) CommandStatus::Error, (int) reply.status);
            Assert::AreEqual<ptrdiff_t> (0, std::ranges::count (reply.text, std::string (MachineHandlers::kpszHistoryDiscarded)));

            DeleteFileW (file.c_str());
        }



        TEST_METHOD (ScreenRepliesWithTheRows)
        {
            Rig        rig;
            Reply      reply = rig.session.ExecuteLine ("SCREEN", CommandMode::AppleWin);
            auto     * data  = std::get_if<TextScreenData> (&reply.data);



            Assert::IsNotNull (data);
            Assert::AreEqual  (40, data->columns);
            Assert::AreEqual  (std::string ("]RUN"), data->rows.at (1));
            Assert::IsTrue    (ReplyJson::WriteReply (reply, 1).find ("\"kind\":\"textScreen\"") != std::string::npos);
        }



        TEST_METHOD (ScreenshotSavesToTheFileOrADefaultName)
        {
            Rig        rig;
            Reply      reply = rig.session.ExecuteLine ("SCREENSHOT \"My Shot.png\"", CommandMode::AppleWin);
            auto     * data  = std::get_if<ScreenshotData> (&reply.data);
            SYSTEMTIME when  = { 2026, 11, 3, 4, 13, 5, 9, 42 };



            Assert::IsNotNull (data);
            Assert::IsTrue    (rig.control.shotPath.ends_with (L"My Shot.png"), rig.control.shotPath.c_str());
            Assert::AreEqual  (560, data->width);
            Assert::AreEqual  (384, data->height);

            Assert::AreEqual (std::string ("casso-screenshot-20261104-130509-042.png"), MachineHandlers::GetDefaultScreenshotName (when));

            rig.control.shotResult = E_ACCESSDENIED;
            reply = rig.session.ExecuteLine ("SCREENSHOT", CommandMode::AppleWin);
            Assert::AreEqual ((int) CommandStatus::Error, (int) reply.status);
            Assert::IsTrue   (rig.control.shotPath.find (L"casso-screenshot-") != std::wstring::npos);
        }



        TEST_METHOD (ExitClosesCasso)
        {
            Rig     rig;
            Reply   reply = rig.session.ExecuteLine ("EXIT", CommandMode::AppleWin);



            Assert::AreEqual ((int) CommandStatus::Ok, (int) reply.status);
            Assert::AreEqual (1, rig.control.exits);
            Assert::IsFalse  (rig.control.exitRequest.savedState.has_value(), L"the launch's choice");
            Assert::IsFalse  (rig.control.exitRequest.unsavedDisks.has_value(), L"typed in the console, so the user is asked");
        }



        TEST_METHOD (ExitTakesKeepOrReplace)
        {
            Rig     rig;
            Reply   reply;



            reply = rig.session.ExecuteLine ("EXIT keep", CommandMode::AppleWin);
            Assert::AreEqual ((int) CommandStatus::Ok, (int) reply.status);
            Assert::IsTrue   (rig.control.exitRequest.savedState == SavedStateChoice::Keep);

            reply = rig.session.ExecuteLine ("EXIT REPLACE", CommandMode::AppleWin);
            Assert::AreEqual ((int) CommandStatus::Ok, (int) reply.status);
            Assert::IsTrue   (rig.control.exitRequest.savedState == SavedStateChoice::Replace);

            reply = rig.session.ExecuteLine ("EXIT ask", CommandMode::AppleWin);
            Assert::AreEqual ((int) CommandStatus::Ok, (int) reply.status);
            Assert::IsTrue   (rig.control.exitRequest.savedState == SavedStateChoice::Ask);

            reply = rig.session.ExecuteLine ("EXIT MAYBE", CommandMode::AppleWin);
            Assert::AreEqual ((int) CommandStatus::Error, (int) reply.status);
            Assert::AreEqual (3, rig.control.exits, L"no exit on a bad argument");
        }



        TEST_METHOD (ExitTakesAChoiceForUnsavedDisks)
        {
            Rig     rig;
            Reply   reply;



            reply = rig.session.ExecuteLine ("EXIT KEEP copy", CommandMode::AppleWin);
            Assert::AreEqual ((int) CommandStatus::Ok, (int) reply.status);
            Assert::IsTrue   (rig.control.exitRequest.savedState   == SavedStateChoice::Keep);
            Assert::IsTrue   (rig.control.exitRequest.unsavedDisks == UnsavedDisksChoice::Copy);

            reply = rig.session.ExecuteLine ("EXIT DISCARD", CommandMode::AppleWin);
            Assert::AreEqual ((int) CommandStatus::Ok, (int) reply.status);
            Assert::IsFalse  (rig.control.exitRequest.savedState.has_value());
            Assert::IsTrue   (rig.control.exitRequest.unsavedDisks == UnsavedDisksChoice::Discard);

            reply = rig.session.ExecuteLine ("EXIT FAIL ASK", CommandMode::AppleWin);
            Assert::AreEqual ((int) CommandStatus::Ok, (int) reply.status);
            Assert::IsTrue   (rig.control.exitRequest.savedState   == SavedStateChoice::Ask);
            Assert::IsTrue   (rig.control.exitRequest.unsavedDisks == UnsavedDisksChoice::Fail);

            for (const char * line : { "EXIT KEEP REPLACE", "EXIT COPY FAIL", "EXIT KEEP COPY COPY" })
            {
                reply = rig.session.ExecuteLine (line, CommandMode::AppleWin);
                Assert::AreEqual ((int) CommandStatus::Error, (int) reply.status, TextEncoding::NarrowToWide (line).c_str());
            }

            Assert::AreEqual (3, rig.control.exits);
        }



        //  A client of the debug channel, with no choice in its line.
        TEST_METHOD (ExitFromAChannelClientOpensNoDialogAboutADisk)
        {
            Rig                   rig;
            Reply                 reply;
            FakeHostPathResolver  resolver;
            HostAccessPolicy      policy (resolver, {});
            HostAccessGuard       guard  (policy, "client", false);



            rig.session.GetHostFiles().SetHostAccessGuard (&guard);

            reply = rig.session.ExecuteLine ("EXIT KEEP", CommandMode::AppleWin);
            Assert::AreEqual ((int) CommandStatus::Ok, (int) reply.status);
            Assert::IsTrue   (rig.control.exitRequest.unsavedDisks == UnsavedDisksChoice::Copy);

            rig.session.GetHostFiles().SetHostAccessGuard (nullptr);
        }



        TEST_METHOD (ExitRepliesWithTheDisksOrTheReasonCassoIsOpen)
        {
            Rig     rig;
            Reply   reply;



            rig.control.exitOutcome.lines = { "a line about a disk" };
            reply = rig.session.ExecuteLine ("EXIT KEEP COPY", CommandMode::AppleWin);
            Assert::AreEqual ((int) CommandStatus::Ok, (int) reply.status);
            Assert::IsTrue   (std::get<MessageData> (reply.data).lines == std::vector<std::string> { "Closing Casso.", "a line about a disk" });

            rig.control.exitOutcome = { "the reason", {} };
            reply = rig.session.ExecuteLine ("EXIT KEEP FAIL", CommandMode::AppleWin);
            Assert::AreEqual ((int) CommandStatus::Error, (int) reply.status);
        }



        TEST_METHOD (WithoutTheEmulatorTheCommandsAreNotAvailable)
        {
            MockDebugTarget            target;
            RecordingNotificationSink  sink;
            DebugSession               session (target, sink, RunState::Paused);
            DebugHandlerSet            handlers;



            handlers.Attach (session);

            for (const char * line : { "RESET", "PASTE hi", "SCREEN", "SCREENSHOT", "EXIT", "DISK EJECT" })
            {
                Reply  reply = session.ExecuteLine (line, CommandMode::AppleWin);



                Assert::AreEqual ((int) CommandStatus::NotAvailable, (int) reply.status, TextEncoding::NarrowToWide (line).c_str());
            }
        }



        TEST_METHOD (EachCommandHasAHelpRow)
        {
            for (const char * name : { "RESET", "PASTE", "SCREEN", "SCREENSHOT", "EXIT" })
            {
                Assert::IsNotNull (CassoCommandReference::Find (name), TextEncoding::NarrowToWide (name).c_str());
            }
        }
    };
}
