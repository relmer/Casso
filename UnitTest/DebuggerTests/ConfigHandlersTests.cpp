#include "Pch.h"

#include "Version.h"
#include "Core/TextEncoding.h"
#include "Debugger/Handlers/BreakpointHandlers.h"
#include "Debugger/Handlers/ConfigHandlers.h"
#include "Debugger/Handlers/WatchHandlers.h"
#include "Debugger/ITapeControl.h"
#include "Debugger/MachineDebugTarget.h"
#include "EmuTests/TestMachine.h"
#include "Machines/Apple2/Common/NibbleFormat.h"
#include "HandlerTestRig.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





////////////////////////////////////////////////////////////////////////////////
//
//  ConfigHandlersTests
//
//  Directories, scripts, the LOG setting, the output commands,
//  help and the disk report.
//
////////////////////////////////////////////////////////////////////////////////

namespace DebuggerTests
{
    TEST_CLASS (ConfigHandlersTests)
    {
    public:

        using Rig = HandlerRig<ConfigHandlers>;



        TEST_METHOD (PWD_CD)
        {
            Rig  rig;



            Assert::AreEqual (std::string ("C:\\Work"),        rig.RunOk ("PWD").text.at (0));
            Assert::AreEqual (std::string ("D:\\disks"),       rig.RunOk ("CD D:\\disks").text.at (0));
            Assert::AreEqual (std::string ("D:\\disks\\sub"),  rig.RunOk ("cd sub").text.at (0), L"a relative directory is under the current one");
            Assert::AreEqual (std::wstring (L"D:\\disks\\sub"), rig.session.GetHostFiles().GetCurrentDirectory());
            rig.RunFails ("CD", "invalid arguments");
            rig.RunFails ("CD \"\"", "invalid arguments");
            Assert::AreEqual (std::wstring (L"D:\\disks\\sub"), rig.session.GetHostFiles().GetCurrentDirectory(), L"a quoted empty name leaves the directory alone");
        }


        //  A session no CD has run in opens relative paths from the process's
        //  directory, so PWD prints that one.
        TEST_METHOD (PWD_BeforeAnyCdIsTheProcessDirectory)
        {
            Rig              rig;
            std::error_code  code;



            rig.session.GetHostFiles().SetCurrentDirectory (L"");

            Assert::AreEqual (TextEncoding::WideToNarrow (std::filesystem::current_path (code).wstring()), rig.RunOk ("PWD").text.at (0));
        }




        //  With a tape control set, as in the emulator, TAPE calls the control's
        //  keys and its insert, and the deck is not touched.
        TEST_METHOD (Tape_GoesThroughTheSessionsTapeControl)
        {
            class Keys : public ITapeControl
            {
            public:
                std::vector<std::string>  pressed;

                void  InsertTapeFile (const std::wstring & path) override { pressed.push_back ("insert " + TextEncoding::WideToNarrow (path)); }
                void  PlayTape       () override                          { pressed.push_back ("play");   }
                void  StopTape       () override                          { pressed.push_back ("stop");   }
                void  RewindTape     () override                          { pressed.push_back ("rewind"); }
                void  EjectTape      () override                          { pressed.push_back ("eject");  }
            };

            MachineHandlerRig<ConfigHandlers>  rig;
            Keys                               keys;
            std::vector<std::string>           expected = { "insert C:\\Work\\side1.wav", "play", "stop", "rewind", "eject" };



            rig.session.SetTapeControl (&keys);

            Assert::AreEqual (std::string ("Loading the tape from C:\\Work\\side1.wav."), rig.RunOk ("TAPE INSERT side1.wav").text.at (0));
            Assert::AreEqual (std::string ("Tape: none"),                               rig.RunOk ("TAPE PLAY").text.at (0), L"TAPE PLAY does not touch the deck");

            rig.RunOk ("TAPE STOP");
            rig.RunOk ("TAPE REWIND");
            rig.RunOk ("TAPE EJECT");

            Assert::IsTrue (expected == keys.pressed);
        }




        TEST_METHOD (CD_DotDot_LeavesANormalDirectory)
        {
            Rig  rig;



            rig.RunOk ("CD C:\\Work\\disks");
            Assert::AreEqual (std::string ("C:\\Work"), rig.RunOk ("CD ..").text.at (0));
            Assert::AreEqual (std::string ("C:\\Work"), rig.RunOk ("CD .").text.at (0));
            Assert::AreEqual (std::string ("C:\\"),     rig.RunOk ("CD ..\\..").text.at (0));
            Assert::AreEqual (std::wstring (L"C:\\"),   rig.session.GetHostFiles().GetCurrentDirectory());
        }




        TEST_METHOD (LOG_HELP_TakeTheFirstWord)
        {
            Rig  rig;



            Assert::AreEqual (std::string ("Log: ALL"), rig.RunOk ("LOG ALL x").text.at (0));
            Assert::IsTrue   (rig.RunOk ("HELP BP extra").text.at (0).starts_with ("BP"));
        }



        TEST_METHOD (ECHO_PRINT_PRINTF_CALC)
        {
            Rig    rig;
            Reply  reply;



            rig.target.registers.a = 0x41;

            Assert::AreEqual (std::string ("Hello,  World"), rig.RunOk ("ECHO Hello,  World").text.at (0));
            Assert::AreEqual (std::string ("Hello World"),   rig.RunOk ("ECHO \"Hello World\"").text.at (0));
            Assert::AreEqual (std::string ("A=0041"),        rig.RunOk ("PRINT \"A=\",A").text.at (0));
            Assert::AreEqual (std::string ("0302"),          rig.RunOk ("PRINT PC+2").text.at (0));
            Assert::AreEqual (std::string ("A=0041 d=65 z=01000001 c=A %"), rig.RunOk ("PRINTF \"A=%x d=%d z=%z c=%c %%\",A,A,A,A").text.at (0));

            reply = rig.RunOk ("PRINTF \"one\\ntwo %X\",1234");
            Assert::AreEqual ((size_t) 2, reply.text.size());
            Assert::AreEqual (std::string ("one"),      reply.text[0]);
            Assert::AreEqual (std::string ("two 1234"), reply.text[1]);

            Assert::AreEqual (std::string ("$0041  0z01000001     65  'A'"), rig.RunOk ("CALC 41").text.at (0));
            Assert::AreEqual (std::string ("$0043  0z01000011     67  'C'"), rig.RunOk ("CALC A+2").text.at (0));

            rig.RunFails ("PRINTF",             "invalid arguments");
            rig.RunFails ("PRINTF \"%d %d\",1", "invalid arguments");
            rig.RunFails ("PRINT NOSUCH",       "invalid arguments");
            Assert::AreEqual (std::string ("12345 is outside $0000-$FFFF."), rig.RunFails ("PRINT 12345", "invalid arguments").error.detail);
            rig.RunFails ("PRINT #-1",          "invalid arguments");
            rig.RunFails ("CALC",               "invalid arguments");
        }



        TEST_METHOD (PRINT_PRINTF_ValueOutsideAWord_Fails)
        {
            Rig    rig;
            Reply  reply;



            reply = rig.RunFails ("PRINT 10000", "invalid arguments");
            Assert::AreEqual (std::string ("10000 is outside $0000-$FFFF."), reply.error.detail);

            reply = rig.RunFails ("PRINT 0-1", "invalid arguments");
            Assert::AreEqual (std::string ("0-1 is outside $0000-$FFFF."), reply.error.detail);

            rig.RunFails ("PRINTF \"%x\",10000", "invalid arguments");
            Assert::AreEqual (std::string ("FFFF"), rig.RunOk ("PRINT FFFF").text.at (0));
        }



        TEST_METHOD (PRINTF_UnknownConversion_ReportsTheConversions)
        {
            Rig    rig;
            Reply  reply;



            reply = rig.RunFails ("PRINTF \"%q\"", "invalid arguments");
            Assert::AreEqual (std::string ("PRINTF conversions are %x, %d, %z, %c and %%."), reply.error.detail);

            reply = rig.RunFails ("PRINTF \"a %\"", "invalid arguments");
            Assert::AreEqual (std::string ("PRINTF conversions are %x, %d, %z, %c and %%."), reply.error.detail);
        }



        TEST_METHOD (CD_PWD_RUN_KeepANonAsciiName)
        {
            Rig          rig;
            std::string  directory = "C:\\Caf\x80";



            Assert::AreEqual (directory, rig.RunOk ("CD " + directory).text.at (0));
            Assert::AreEqual (directory, rig.RunOk ("PWD").text.at (0));

            rig.files.WriteAllText (TextEncoding::NarrowToWide (directory + "\\\x80.txt"), "ECHO hi\n");
            Assert::AreEqual (std::string ("hi"), rig.RunOk ("RUN \x80.txt").text.at (0));
        }



        //  Apple text has the high bit set; %c drops it, as CALC does, so the
        //  reply never holds a byte that is not text.
        TEST_METHOD (PRINTF_Char_DropsTheHighBit)
        {
            Rig  rig;



            Assert::AreEqual (std::string ("[A]"), rig.RunOk ("PRINTF \"[%c]\",C1").text.at (0));
            Assert::AreEqual (std::string ("[A]"), rig.RunOk ("PRINTF \"[%c]\",41").text.at (0));
        }



        TEST_METHOD (LOG_Levels)
        {
            Rig  rig;



            Assert::AreEqual (std::string ("Log: INFO"),  rig.RunOk ("LOG").text.at (0));
            Assert::AreEqual (std::string ("Log: ALL"),   rig.RunOk ("LOG ALL").text.at (0));
            Assert::AreEqual ((int) LogLevel::All,        (int) rig.session.GetLogLevel());
            Assert::AreEqual (std::string ("Log: ERROR"), rig.RunOk ("log error").text.at (0));
            Assert::AreEqual (std::string ("Log: ERROR"), rig.RunOk ("LOG OFF").text.at (0));
            Assert::AreEqual (std::string ("Log: INFO"),  rig.RunOk ("LOG ON").text.at (0));
            rig.RunFails ("LOG loud", "invalid arguments");
        }



        TEST_METHOD (RUN_LOAD_STARTUP_ScriptsThroughTheSession)
        {
            Rig                       rig;
            std::vector<std::string>  lines;



            rig.files.WriteAllText (L"C:\\Work\\script.txt", "ECHO one\r\n; a comment\nCALC 2\n");

            lines = rig.RunOk ("RUN script.txt").text;
            Assert::AreEqual ((size_t) 2, lines.size(), L"a comment prints nothing");
            Assert::AreEqual (std::string ("one"),                          lines[0]);
            Assert::AreEqual (std::string ("$0002  0z00000010      2  ' ' (Ctrl)"), lines[1]);

            Assert::AreEqual ((size_t) 2, rig.RunOk ("LOAD \"script.txt\"").text.size());
            rig.RunFails ("RUN missing.txt", "file not found");
            rig.RunFails ("RUN",             "invalid arguments");

            //  LOAD with an address after a quoted name is BLOAD's form, so
            //  the error points to BLOAD rather than reading a path with the
            //  address in it.
            Assert::IsTrue (rig.RunFails ("LOAD \"C:\\Work\\x.bin\" 3A00", "invalid arguments").error.detail.find ("BLOAD") != std::string::npos);
            rig.RunFails ("STARTUP",         "file not found");

            rig.files.WriteAllText (L"C:\\Work\\DebuggerAutoRun.txt", "ECHO started\n");
            Assert::AreEqual (std::string ("started"), rig.RunOk ("STARTUP").text.at (0));
        }



        TEST_METHOD (RUN_FromALineInAnotherMode_RunsTheScriptInThatMode)
        {
            Rig    rig;
            Reply  reply;



            rig.files.WriteAllText (L"C:\\Work\\script.txt", "? 2\n");

            reply = rig.session.ExecuteLine ("!run script.txt", CommandMode::WinDbg);
            rig.session.FormatReply (reply, CommandMode::WinDbg);

            Assert::AreEqual ((int) CommandStatus::Ok, (int) reply.status);
            Assert::AreEqual ((size_t) 1, reply.text.size());
            Assert::AreEqual (std::string ("$0002  0z00000010      2  ' ' (Ctrl)"), reply.text[0], L"? is WinDbg's expression evaluator, not AppleWin's");
            Assert::AreEqual ((int) CommandMode::AppleWin, (int) rig.session.GetMode());
        }



        TEST_METHOD (RUN_ScriptThatRunsItself_StopsAtTheNestingLimit)
        {
            Rig                       rig;
            std::vector<std::string>  lines;



            rig.files.WriteAllText (L"C:\\Work\\self.txt", "RUN self.txt\n");

            lines = rig.RunFails ("RUN self.txt", "scripts nested too deeply").text;
            Assert::IsFalse (lines.empty());
            Assert::IsTrue  (lines.back().find ("nested") != std::string::npos);
        }



        //  A script whose lines fail fails, so a batch run of it exits
        //  nonzero; the first failure is the one reported.
        TEST_METHOD (RUN_ScriptWithAFailingLine_Fails)
        {
            Rig    rig;
            Reply  reply;



            rig.files.WriteAllText (L"C:\\Work\\bad.txt", "ECHO one\nFROB\nCD\n");
            reply = rig.Run ("RUN bad.txt");

            Assert::AreEqual ((int) CommandStatus::Unknown, (int) reply.status);
            Assert::AreEqual (std::string ("unknown command"), reply.error.label);
            Assert::AreEqual (std::string ("one"),             reply.text.at (0), L"the lines before it still ran");

            rig.files.WriteAllText (L"C:\\Work\\good.txt", "ECHO one\n");
            rig.RunOk ("RUN good.txt");
        }



        //  Batch skips blank lines; a script does too, so the Monitor's Return
        //  does not print a row for each.
        TEST_METHOD (RUN_BlankLines_AreSkipped)
        {
            Rig                       rig;
            std::vector<std::string>  lines;



            rig.files.WriteAllText (L"C:\\Work\\blank.txt", "/ECHO one\n\n   \r\n\t\n/ECHO two\n");
            (void) rig.session.ExecuteLine ("MODE MONITOR", CommandMode::AppleWin);
            lines = rig.RunOk ("/RUN blank.txt").text;

            Assert::AreEqual ((size_t) 2, lines.size());
            Assert::AreEqual (std::string ("two"), lines[1]);
        }



        //  SAVE writes AppleWin lines, so LOAD replays them as AppleWin lines
        //  whatever the session's mode.
        TEST_METHOD (LOAD_InAnotherMode_ReplaysAppleWinLines)
        {
            for (const char * mode : { "MONITOR", "WINDBG", "GSSQUARED" })
            {
                Rig                 rig;
                BreakpointHandlers  breakpoints;
                WatchHandlers       watches;
                std::wstring        where (mode, mode + strlen (mode));
                Reply               reply;



                rig.session.AddHandler (&breakpoints);
                rig.session.AddHandler (&watches);
                rig.RunOk ("BP 300");
                rig.RunOk ("BP 302");
                rig.RunOk ("BPD 1");
                rig.RunOk ("SAVE all.txt");
                rig.RunOk ("BPC *");

                (void) rig.session.ExecuteLine (std::string ("MODE ") + mode, CommandMode::AppleWin);
                reply = rig.session.ExecuteLine ("LOAD all.txt", CommandMode::AppleWin);
                Assert::AreEqual ((int) CommandStatus::Ok, (int) reply.status, where.c_str());
                (void) rig.session.ExecuteLine ("MODE APPLEWIN", CommandMode::AppleWin);

                Assert::AreEqual (std::string ("#0 enabled  at $0300, hits 0"), rig.RunOk ("BPL").text.at (0), where.c_str());
                Assert::IsTrue   (rig.RunOk ("BPL").text.at (1).find ("disabled") != std::string::npos, where.c_str());
            }
        }



        //  HELP answers in the dialect the line ran in, which a channel
        //  request chooses for one line.
        TEST_METHOD (HELP_InALineMode_ListsThatModesCommands)
        {
            Rig    rig;
            Reply  reply = rig.session.ExecuteLine (".help", CommandMode::WinDbg);



            rig.session.FormatReply (reply, CommandMode::WinDbg);
            Assert::AreEqual ((int) CommandMode::AppleWin, (int) rig.session.GetMode());
            Assert::AreEqual (std::string ("WinDbg help sections:"),   reply.text.at (0));
            Assert::AreEqual (std::string ("AppleWin help sections:"), rig.RunOk ("HELP").text.at (0), L"the session's own mode after");
        }



        //  A line that fails inside a script fails the script, so a batch run
        //  exits with an error, and the lines after it still run and print.
        TEST_METHOD (RUN_FailingLine_FailsTheScript)
        {
            Rig    rig;
            Reply  reply;



            rig.files.WriteAllText (L"C:\\Work\\script.txt", "ECHO one\nFROB\nECHO two\n");

            reply = rig.Run ("RUN script.txt");
            Assert::AreEqual ((int) CommandStatus::Unknown,           (int) reply.status);
            Assert::AreEqual ((size_t) 4,                             reply.text.size());
            Assert::AreEqual (std::string ("one"),                    reply.text[0]);
            Assert::AreEqual (std::string ("Error: unknown command"), reply.text[1]);
            Assert::AreEqual (std::string ("two"),                    reply.text[3]);
        }



        TEST_METHOD (RUN_ScriptWithByteOrderMark_RunsTheFirstLine)
        {
            Rig  rig;



            rig.files.WriteAllText (L"C:\\Work\\bom.txt", "\xEF\xBB\xBF" "ECHO one\n");
            Assert::AreEqual (std::string ("one"), rig.RunOk ("RUN bom.txt").text.at (0));
        }



        TEST_METHOD (SAVE_WritesAllFourScripts_LoadReplays)
        {
            Rig                 rig;
            BreakpointHandlers  breakpoints;
            WatchHandlers       watches;
            std::string         script;



            rig.session.AddHandler (&breakpoints);
            rig.session.AddHandler (&watches);
            rig.RunOk ("BP 300");
            rig.RunOk ("WA 36");
            rig.RunOk ("ZP 3C");
            rig.RunOk ("BMA 400");

            rig.RunOk ("SAVE all.txt");
            script = rig.files.PeekContent (L"C:\\Work\\all.txt");
            Assert::AreEqual (std::string ("BPC *\nBP 0300\nWC *\nWA 0036\nZPC *\nZP0 003C\nBMC *\nBMA 0400\n"), script);

            rig.RunOk ("BPC *");
            rig.RunOk ("WC *");
            rig.RunOk ("ZPC *");
            rig.RunOk ("BMC *");
            rig.RunOk ("LOAD all.txt");

            Assert::AreEqual (std::string ("#0 enabled  at $0300, hits 0"), rig.RunOk ("BPL").text.at (0));
            Assert::AreEqual (std::string ("#0 $0036 = $0000"),             rig.RunOk ("WL").text.at (0));
            Assert::AreEqual (std::string ("#0 $003C -> $0000"),            rig.RunOk ("ZPL").text.at (0));
            Assert::AreEqual (std::string ("#0 $0400"),                     rig.RunOk ("BML").text.at (0));
            rig.RunFails ("SAVE", "invalid arguments");
        }



        TEST_METHOD (HELP_VERSION_MOTD)
        {
            Rig                       rig;
            std::vector<std::string>  lines = rig.RunOk ("HELP all").text;
            bool                      hasGo = false;



            for (const std::string & line : lines)
            {
                hasGo |= line.starts_with ("    GG ");
            }

            Assert::AreEqual (std::string ("AppleWin commands:"), lines.at (0));
            Assert::IsTrue   (lines.size() > 10, L"one line per command");
            Assert::IsTrue   (hasGo);
            Assert::IsTrue   (rig.RunOk ("HELP bpm").text.at (0).starts_with ("BPM, BPIO "), L"a command's line carries its aliases");
            Assert::IsTrue   (rig.RunOk ("? BPIO").text.at (0).starts_with ("BPM, BPIO "), L"an alias answers with its command's line");
            Assert::AreEqual (std::string ("HGR: not available in Casso"), rig.RunOk ("HELP HGR").text.at (0));
            Assert::AreEqual (std::string ("No command matches FROB."), rig.RunOk ("HELP FROB").text.at (0));

            for (const char * name : { "WIN", "WINDOW", "\\" })
            {
                std::string  line = rig.RunOk (std::string ("HELP ") + name).text.at (0);

                Assert::IsTrue (line.starts_with (std::string (name) + ": ") && !line.ends_with ("not available in Casso"), L"the window's layout names run there");
            }

            Assert::AreEqual (std::string ("Casso " VERSION_STRING), rig.RunOk ("VERSION").text.at (0));
            Assert::IsFalse  (rig.RunOk ("MOTD").text.at (0).empty());
        }


        //  A line run in another mode, as a channel request can, gets that
        //  mode's help, and an unknown name is quoted as typed.
        TEST_METHOD (HELP_UsesTheLinesMode)
        {
            Rig    rig;
            Reply  reply;



            reply = rig.session.ExecuteLine (".help", CommandMode::WinDbg);
            rig.session.FormatReply (reply, CommandMode::WinDbg);
            Assert::AreEqual (std::string ("WinDbg help sections:"), reply.text.at (0));

            reply = rig.session.ExecuteLine (".help ba", CommandMode::WinDbg);
            Assert::AreEqual ((int) CommandStatus::Ok, (int) reply.status);

            Assert::AreEqual (std::string ("No command matches frob."), rig.RunOk ("HELP frob").text.at (0));
        }


        TEST_METHOD (HELP_ListsTheModesOwnCommandsFirst)
        {
            //  The Casso section's commands are written as each mode types them.
            const std::tuple<const char *, const char *, const char *, const char *>  modes[] =
            {
                { "WINDBG",    ".help all", "WinDbg commands:",    "    !DISK" },
                { "MONITOR",   "/HELP all", "Monitor commands:",   "    /DISK" },
                { "GSSQUARED", "help all",  "GSSquared commands:", "    DISK"  },
            };



            for (const auto & [mode, help, heading, engine] : modes)
            {
                Rig                       rig;
                std::vector<std::string>  lines;
                bool                      hasEngine = false;



                (void) rig.session.ExecuteLine (std::string ("MODE ") + mode, CommandMode::AppleWin);
                lines = rig.RunOk (help).text;

                for (const std::string & line : lines)
                {
                    hasEngine |= line.starts_with (engine);
                }

                Assert::AreEqual (std::string (heading), lines.at (0));
                Assert::IsTrue   (std::find (lines.begin(), lines.end(), std::string ("Casso commands:")) != lines.end());
                Assert::IsTrue   (hasEngine, L"the Casso commands follow, written as the mode types them");
            }

            {
                Rig  rig;



                (void) rig.session.ExecuteLine ("MODE WINDBG", CommandMode::AppleWin);
                Assert::AreEqual (std::string ("ba r1|w1|e1 addr: Break on r (read or write), w or e (execute)"), rig.RunOk (".help ba").text.at (0));
                Assert::IsTrue   (rig.RunOk (".help bpm").text.at (0).starts_with ("!BPM"), L"a Casso command answers as WinDbg types it");
            }
        }



        TEST_METHOD (HELP_DescribesEveryWinDbgWordThatRuns)
        {
            Rig  rig;



            (void) rig.session.ExecuteLine ("MODE WINDBG", CommandMode::AppleWin);
            Assert::IsTrue (rig.RunOk (".help dd").text.at (0).starts_with ("dd "));
            Assert::IsTrue (rig.RunOk (".help l-s").text.at (0).starts_with ("l-s"));
            Assert::IsTrue (ListsLine (rig.RunOk (".help all").text, "    dd "), L"dd runs, so the list has it");
        }


        TEST_METHOD (HELP_ForAnotherModesWord_SaysWhereItRuns)
        {
            const std::tuple<const char *, const char *, const char *>  cases[] =
            {
                { "APPLEWIN", "HELP nobp",    "GSSquared" },
                { "WINDBG",   ".help sload",  "GSSquared" },
                { "MONITOR",  "/HELP sload",  "GSSquared" },
                { "APPLEWIN", "HELP lsa",     "WinDbg"    },
            };



            for (const auto & [mode, line, where] : cases)
            {
                Rig          rig;
                std::string  text;



                (void) rig.session.ExecuteLine (std::string ("MODE ") + mode, CommandMode::AppleWin);
                text = rig.RunOk (line).text.at (0);
                Assert::IsTrue (text.find (where) != std::string::npos, Widen (std::string (line) + ": " + text).c_str());
            }
        }


        //  A word written with the mode's marker is the Casso command, so a
        //  Casso row that shares a word with the mode can still be described.
        TEST_METHOD (HELP_MarkedWordDescribesTheCassoCommand)
        {
            {
                Rig  rig;



                (void) rig.session.ExecuteLine ("MODE MONITOR", CommandMode::AppleWin);
                Assert::IsTrue (rig.RunOk ("/HELP W").text.at (0).starts_with ("first.lastW"), L"the bare word is the Monitor's");
                Assert::IsTrue (rig.RunOk ("/HELP /W").text.at (0).starts_with ("/W"),         L"the marked word is Casso's");
                Assert::IsTrue (rig.RunOk ("/HELP /V").text.at (0).starts_with ("/V"));
            }

            {
                Rig  rig;



                (void) rig.session.ExecuteLine ("MODE WINDBG", CommandMode::AppleWin);
                Assert::IsTrue (rig.RunOk (".help db").text.at (0).starts_with ("db addr"), L"the bare word is WinDbg's");
                Assert::IsTrue (rig.RunOk (".help !db").text.at (0).starts_with ("!DB"),    L"the marked word is Casso's");
                Assert::IsTrue (rig.RunOk (".help !x").text.at (0).starts_with ("!X"));
            }
        }


        TEST_METHOD (MOTD_GivesCommandsAsTheModeTypesThem)
        {
            const std::tuple<const char *, const char *, const char *, const char *>  modes[] =
            {
                { "APPLEWIN",  "MOTD",  "HELP",  "MODE MONITOR"   },
                { "MONITOR",   "/MOTD", "/HELP", "/MODE APPLEWIN" },
                { "WINDBG",    "!MOTD", ".help", "!MODE APPLEWIN" },
                { "GSSQUARED", "MOTD",  "help",  "MODE APPLEWIN"  },
            };



            for (const auto & [mode, motd, help, change] : modes)
            {
                Rig          rig;
                std::string  text;



                (void) rig.session.ExecuteLine (std::string ("MODE ") + mode, CommandMode::AppleWin);
                text = rig.RunOk (motd).text.at (0);
                Assert::IsTrue (text.find (std::string ("Use ") + help + " ") != std::string::npos, Widen (text).c_str());
                Assert::IsTrue (text.find (change) != std::string::npos, Widen (text).c_str());
                rig.RunOk (help);
            }
        }


        static bool ListsLine (const std::vector<std::string> & lines, const std::string & start)
        {
            return std::any_of (lines.begin(), lines.end(), [&] (const std::string & line) { return line.starts_with (start); });
        }


        static std::wstring Widen (const std::string & text)
        {
            return TextEncoding::NarrowToWide (text);
        }


        //  The Monitor's control-key rows show the ^ form the console can type.
        TEST_METHOD (HELP_MonitorControlKeysShowTheCaretForm)
        {
            Rig                       rig;
            std::vector<std::string>  lines;



            (void) rig.session.ExecuteLine ("MODE MONITOR", CommandMode::AppleWin);
            lines = rig.RunOk ("/HELP all").text;

            for (const std::string & line : lines)
            {
                Assert::IsTrue (line.find ("Ctrl+") == std::string::npos, L"no row shows a key the console cannot enter");
            }

            Assert::IsTrue (std::any_of (lines.begin(), lines.end(), [] (const std::string & line) { return line.starts_with ("    ^E "); }));
        }



        //  A WinDbg word the parser knows but does not run is described as
        //  typing it describes it, not as no command at all.
        TEST_METHOD (HELP_WinDbgExcludedOrDeferredWord_SaysWhy)
        {
            Rig  rig;



            (void) rig.session.ExecuteLine ("MODE WINDBG", CommandMode::AppleWin);
            Assert::IsTrue (rig.RunOk (".help lm").text.at (0).find ("modules and symbol paths") != std::string::npos);
            Assert::IsTrue (rig.RunOk (".help ??").text.at (0).find ("types and locals")         != std::string::npos);
            Assert::IsTrue (rig.RunOk (".help wt").text.at (0).find ("not available yet")        != std::string::npos);
        }



        //  A pipe request carries its own mode, and HELP lists that mode's
        //  commands, not those of the mode the session is in.
        TEST_METHOD (HELP_ListsTheLinesModeNotTheSessions)
        {
            Rig    rig;
            Reply  reply = rig.session.ExecuteLine ("help", CommandMode::GSSquared);



            Assert::AreEqual ((int) CommandStatus::Ok, (int) reply.status);
            Assert::AreEqual (std::string ("GSSquared help sections:"), std::get<MessageData> (reply.data).lines.at (0));
            Assert::AreEqual ((int) CommandMode::AppleWin, (int) rig.session.GetMode());
        }


        //  A line sent in another mode, as a per-request pipe line is, gets
        //  that mode's help, not the session's.
        TEST_METHOD (HELP_AnswersInTheModeTheLineRanIn)
        {
            Rig    rig;
            Reply  list  = rig.session.ExecuteLine (".help", CommandMode::WinDbg);
            Reply  entry = rig.session.ExecuteLine (".help ba", CommandMode::WinDbg);



            Assert::IsTrue   (rig.session.GetMode() == CommandMode::AppleWin);
            Assert::IsTrue   (list.status == CommandStatus::Ok);
            Assert::AreEqual (std::string ("WinDbg help sections:"), std::get<MessageData> (list.data).lines.at (0));
            Assert::AreEqual (std::string ("ba r1|w1|e1 addr: Break on r (read or write), w or e (execute)"), std::get<MessageData> (entry.data).lines.at (0));
        }



        //  DISASM's settings set AppleWin's console layout, which Casso's
        //  disassembly view does not have; its check boxes set its options.
        TEST_METHOD (DISASM_IsNotAvailable)
        {
            Rig    rig;
            Reply  reply = rig.Run ("DISASM TARGET 0");



            Assert::AreEqual ((int) CommandStatus::NotAvailable, (int) reply.status);
            Assert::IsTrue   (reply.error.detail.find ("check boxes") != std::string::npos, Widen (reply.error.detail).c_str());
        }



        TEST_METHOD (DISK_InfoAndSlot_ChangesNeedTheEmulator)
        {
            Rig                       rig;
            std::vector<std::string>  lines;



            rig.target.machineInfo.disks = { "C:\\a.dsk", "" };

            lines = rig.RunOk ("DISK").text;
            Assert::AreEqual ((size_t) 2, lines.size());
            Assert::AreEqual (std::string ("Slot 6, drive 1: C:\\a.dsk"), lines[0]);
            Assert::AreEqual (std::string ("Slot 6, drive 2: empty"),     lines[1]);
            Assert::AreEqual (std::string ("Disk slot: 6"), rig.RunOk ("DISK SLOT").text.at (0));
            Assert::AreEqual ((int) CommandStatus::NotAvailable, (int) rig.Run ("DISK EJECT 1").status);
            rig.RunFails ("DISK FROB", "invalid arguments");
        }




        //  An Apple ///'s drives are on its disk port, so they have no slot.
        TEST_METHOD (DISK_OnAnApple3_ListsItsDrivesWithoutASlot)
        {
            Rig                       rig;
            std::vector<std::string>  lines;



            rig.target.machineInfo.machineId = "Apple3";
            rig.target.machineInfo.disks     = { "C:\\a.dsk", "", "", "" };

            lines = rig.RunOk ("DISK").text;
            Assert::AreEqual ((size_t) 4, lines.size());
            Assert::AreEqual (std::string ("Drive 1: C:\\a.dsk"), lines[0]);
            Assert::AreEqual (std::string ("Drive 4: empty"),     lines[3]);
            Assert::AreEqual (std::string ("No Disk II card."), rig.RunOk ("DISK SLOT").text.at (0));
        }




        TEST_METHOD (DISK_ASecondCardsDrivesAreListedAfterTheMainCards)
        {
            TestMachine               machine ("Apple2e", TestMachine::Slots::DiskOnly, [] (MachineConfig & config, MachineBuildServices &)
            {
                SlotConfig  second = config.slots.front();

                second.slot = 5;
                config.slots.push_back (second);
            });
            MachineDebugTarget        target (machine);
            Rig                       rig;
            std::vector<Byte>         blank  (NibbleFormat::kImageByteSize, 0);
            std::vector<std::string>  lines;
            HRESULT                   hr     = machine.GetDiskStore().MountFromBytes (5, 1, "second.dsk", DiskFormat::Dsk, blank);



            Assert::AreEqual (S_OK, hr);

            rig.target.machineInfo = target.GetMachineInfo();
            lines                  = rig.RunOk ("DISK").text;

            Assert::AreEqual ((size_t) 4, lines.size());
            Assert::AreEqual (std::string ("Slot 6, drive 1: empty"),      lines[0]);
            Assert::AreEqual (std::string ("Slot 5, drive 1: empty"),      lines[2]);
            Assert::AreEqual (std::string ("Slot 5, drive 2: second.dsk"), lines[3]);
        }




        TEST_METHOD (DISK_MachineWithNoDiskCard_ListsNoDrives)
        {
            MachineHandlerRig<ConfigHandlers>  rig;



            Assert::AreEqual (std::string ("No disk drives."),  rig.RunOk ("DISK").text.at (0));
            Assert::AreEqual (std::string ("No Disk II card."), rig.RunOk ("DISK SLOT").text.at (0));
        }



        //  Device panels open in the window, so batch and the pipe report that
        //  opening or closing one needs it; listing the panels works anywhere.
        TEST_METHOD (PANEL_NeedsTheWindow)
        {
            Rig  rig;



            Assert::AreEqual ((int) CommandStatus::Ok, (int) rig.Run ("PANEL").status);
            Assert::AreEqual ((int) CommandStatus::Ok, (int) rig.Run ("PANEL LIST").status);

            for (const char * line : { "PANEL disk", "PANEL CLOSE disk" })
            {
                Reply  reply = rig.Run (line);

                Assert::AreEqual ((int) CommandStatus::NotAvailable, (int) reply.status, std::wstring (line, line + strlen (line)).c_str());
            }
        }
    };
}
