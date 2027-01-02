#include "Pch.h"

#include "Cli/DebugBatchRunner.h"
#include "Devices/Disk/DiskImageStore.h"
#include "Devices/Tape/TapeAudio.h"
#include "Devices/Tape/WavCodec.h"
#include "EmuTests/FakeDiskFileIo.h"
#include "EmuTests/FixtureProvider.h"
#include "EmuTests/FixtureRomSource.h"
#include "Machines/Apple2/Common/Disk2Controller.h"
#include "Machines/Apple2/Common/Nibblizer.h"
#include "Machines/Apple2/Common/WozLoader.h"
#include "Shell/IRomSource.h"
#include "UiTests/InMemoryFileSystem.h"

#include "CppUnitTest.h"
#include "Core/TextEncoding.h"





using namespace Microsoft::VisualStudio::CppUnitTestFramework;





namespace DebugModeTests
{
    ////////////////////////////////////////////////////////////////////////////////
    //
    //  EmptyRomSource
    //
    //  A computer where Casso has never been launched: no machine files and no
    //  ROMs.
    //
    ////////////////////////////////////////////////////////////////////////////////

    class EmptyRomSource : public IRomSource
    {
    public:
        HRESULT                             GetMachineJson (const std::string &, std::string & jsonText) const override { jsonText.clear(); return HRESULT_FROM_WIN32 (ERROR_FILE_NOT_FOUND); }
        std::filesystem::path               ResolveRom     (const std::filesystem::path &) const override               { return {}; }
        std::vector<std::filesystem::path>  GetSearchPaths() const override                                             { return {}; }
    };





    ////////////////////////////////////////////////////////////////////////////////
    //
    //  BatchRig
    //
    //  A batch run over the fixture ROMs and an in-memory file system. The
    //  scripts and the output they are expected to produce are fixtures
    //  under Debugger/Scripts, so a change in any command's text shows up
    //  here as a diff against a file a reader can open.
    //
    ////////////////////////////////////////////////////////////////////////////////

    class BatchRig
    {
    public:
        FixtureRomSource                  roms;
        InMemoryFileSystem                files;
        FakeDiskFileIo                    diskIo;
        CommandLineOptions::DebugOptions  options;
        DebugBatchResult                  result;

        BatchRig()
        {
            options.machine = "Apple2e";
        }

        static std::string Fixture (const std::string & relativePath)
        {
            FixtureProvider       provider;
            std::vector<uint8_t>  bytes;
            HRESULT               hr = provider.OpenFixture (relativePath, bytes);



            Assert::AreEqual (S_OK, hr, Widen ("fixture missing: " + relativePath).c_str());
            return std::string (bytes.begin(), bytes.end());
        }

        static std::string Script   (const char * name) { return Fixture (std::string ("Debugger/Scripts/") + name); }
        static std::string Expected (const char * name) { return Fixture (std::string ("Debugger/Scripts/expected/") + name); }

        //  A silent recording of the given length, as a WAV file's bytes.
        static std::string MakeWav (int seconds)
        {
            constexpr uint32_t  kRate = 44100;
            TapeAudio           audio;
            std::vector<Byte>   bytes;



            audio.sampleRate = kRate;
            audio.samples.assign ((size_t) seconds * kRate, 0.0f);
            WavCodec::Encode (audio, bytes);

            return std::string (bytes.begin(), bytes.end());
        }

        void AssertContains (const std::string & text) const
        {
            std::string  flat = result.output;



            std::replace (flat.begin(), flat.end(), '\n', '|');
            Assert::IsTrue (result.output.find (text) != std::string::npos, Widen (text + " in: " + flat).c_str());
        }

        int Run (const std::string & script)
        {
            DebugBatchRunner  runner (roms, files, diskIo);
            HRESULT           hr = runner.Run (options, script, result);



            IGNORE_RETURN_VALUE (hr, S_OK);
            return result.exitStatus;
        }

        //  The run's output against a golden file, reported by the first line
        //  that differs so the diff is readable in a test log.
        //  With no CD, a relative host file is opened from the process's own
        //  directory, which replies give in full.
        static std::wstring Host (const wchar_t * name)
        {
            std::wstring  directory = std::filesystem::current_path().wstring();



            return directory + (directory.ends_with (L'\\') ? L"" : L"\\") + name;
        }

        //  The output with the process's directory written <cwd>, as the
        //  golden files hold it, in JSON's escaped form too.
        std::string GetPortableOutput() const
        {
            std::string  output    = result.output;
            std::string  directory = Narrow (std::filesystem::current_path().wstring());
            std::string  escaped;



            for (char ch : directory)
            {
                escaped += (ch == '\\') ? std::string ("\\\\") : std::string (1, ch);
            }

            for (const std::string & from : { escaped, directory })
            {
                for (size_t at = output.find (from); at != std::string::npos; at = output.find (from, at))
                {
                    output.replace (at, from.size(), "<cwd>");
                }
            }

            return output;
        }

        static std::string Narrow (const std::wstring & text)
        {
            std::string  narrow;



            for (wchar_t ch : text)
            {
                narrow += (char) ch;
            }

            return narrow;
        }

        void AssertOutputIs (const char * expectedName)
        {
            std::string  expected = Expected (expectedName);
            std::string  output   = GetPortableOutput();



            if (expected != output)
            {
                std::istringstream  wanted (expected);
                std::istringstream  got    (output);
                std::string         wantedLine;
                std::string         gotLine;
                int                 line = 0;

                while (true)
                {
                    bool  hasWanted = (bool) std::getline (wanted, wantedLine);
                    bool  hasGot    = (bool) std::getline (got, gotLine);

                    line++;

                    if (!hasWanted && !hasGot)
                    {
                        break;
                    }

                    if (!hasWanted || !hasGot || wantedLine != gotLine)
                    {
                        Assert::Fail (Widen (std::string (expectedName) + " line " + std::to_string (line)
                                             + "\n  expected: " + (hasWanted ? wantedLine : "<end>")
                                             + "\n  actual:   " + (hasGot ? gotLine : "<end>")
                                             + "\n--- whole output ---\n" + result.output).c_str());
                    }
                }

                Assert::Fail (Widen (std::string (expectedName) + ": the outputs differ only in bytes no line shows").c_str());
            }
        }

        static std::wstring Widen (const std::string & text)
        {
            return TextEncoding::NarrowToWide (text);
        }
    };





    ////////////////////////////////////////////////////////////////////////////////
    //
    //  DebugModeTests
    //
    ////////////////////////////////////////////////////////////////////////////////

    TEST_CLASS (DebugModeTests)
    {
    public:
        //  The quickstart's first scenario: a loop at $0300 reading a soft
        //  switch, a read watchpoint on it, the stop, the registers, three
        //  steps.
        TEST_METHOD (StopScript_ProducesTheExpectedText_AndExitsZero)
        {
            BatchRig  rig;



            Assert::AreEqual (0, rig.Run (rig.Script ("stop.txt")));
            Assert::IsTrue   (rig.result.diagnostics.empty(), rig.Widen (rig.result.diagnostics).c_str());
            rig.AssertOutputIs ("stop.txt");
        }

        TEST_METHOD (StopScript_ProducesTheExpectedJsonLines)
        {
            BatchRig  rig;



            rig.options.json = true;

            Assert::AreEqual (0, rig.Run (rig.Script ("stop.txt")));
            rig.AssertOutputIs ("stop.jsonl");
        }

        //  Two runs of one script are the same bytes, in both forms.
        TEST_METHOD (TwoRuns_ProduceTheSameBytes)
        {
            BatchRig     text;
            BatchRig     json;
            std::string  script = BatchRig::Script ("stop.txt");
            std::string  first;



            text.Run (script);
            first = text.result.output;
            text.Run (script);
            Assert::IsTrue (first == text.result.output, L"text");

            json.options.json = true;
            json.Run (script);
            first = json.result.output;
            json.Run (script);
            Assert::IsTrue (first == json.result.output, L"JSON");
        }

        //  A dump of never-written DRAM is the power-on pattern, which is what
        //  the seed pins: the same seed twice is the same bytes, and another
        //  seed is not.
        TEST_METHOD (DramPattern_FollowsTheSeed)
        {
            BatchRig     same;
            BatchRig     other;
            std::string  first;



            same.options.commands = { "D 2000" };
            same.Run ("");
            first = same.result.output;
            same.Run ("");
            Assert::IsTrue (first == same.result.output, L"the same seed twice");

            other.options.commands = { "D 2000" };
            other.options.seed     = 0x1234;
            other.Run ("");
            Assert::IsFalse (first == other.result.output, L"another seed");
        }

        //  A logging breakpoint's messages print after the line whose run made
        //  them, as text, and as JSON objects of type log.
        TEST_METHOD (ALoggingBreakpointsMessagesPrint)
        {
            const std::string  script = "MEB 300 A9 42 4C 00 03\nR PC 300\nBP 302\nBPLOG 0 GO \"A={A}\"\nBP 300 IF A == 0x7F\nG\n";
            BatchRig           text;
            BatchRig           json;



            text.options.maxCycles = 1000;
            text.Run (script);
            text.AssertContains ("Breakpoint #0: A=$42");

            json.options.json      = true;
            json.options.maxCycles = 1000;
            json.Run (script);
            json.AssertContains ("\"type\":\"log\"");
            json.AssertContains ("Breakpoint #0: A=$42");
        }

        //  A run that never reaches its breakpoint ends on the budget every
        //  run carries, and the status says so.
        TEST_METHOD (BudgetStop_ExitsThree)
        {
            BatchRig  rig;



            rig.options.maxCycles = 20000;

            Assert::AreEqual (3, rig.Run (rig.Script ("budget.txt")));
            rig.AssertOutputIs ("budget.txt");
        }

        //  Before Casso's first launch, no machine has its files yet.
        TEST_METHOD (AMachineWithNoFilesYet_IsNotReportedAsUnknown)
        {
            BatchRig          rig;
            EmptyRomSource    empty;
            DebugBatchRunner  runner (empty, rig.files, rig.diskIo);
            HRESULT           hr     = S_OK;



            rig.options.machine = "apple2e";
            hr = runner.Run (rig.options, "R\n", rig.result);
            Assert::IsTrue (FAILED (hr));
            Assert::IsTrue (rig.result.diagnostics.find ("Apple2e isn't set up on this computer yet. Start Casso once, then try again.") != std::string::npos, BatchRig::Widen (rig.result.diagnostics).c_str());

            rig.options.machine = "Apple9";
            rig.result          = DebugBatchResult();
            hr = runner.Run (rig.options, "R\n", rig.result);
            Assert::IsTrue (FAILED (hr));
            Assert::IsTrue (rig.result.diagnostics.find ("Apple9 is not a machine Casso ships.") != std::string::npos, BatchRig::Widen (rig.result.diagnostics).c_str());
        }



        //  An unknown command and a command that fails both set the status,
        //  and neither stops the script.
        TEST_METHOD (ErrorAndUnknown_ExitOne_AndTheScriptGoesOn)
        {
            BatchRig  rig;



            Assert::AreEqual (1, rig.Run (rig.Script ("errors.txt")));
            rig.AssertOutputIs ("errors.txt");
        }

        TEST_METHOD (ErrorBeatsBudget)
        {
            BatchRig  rig;



            rig.options.maxCycles = 20000;
            rig.options.commands  = { "FROB", "G" };

            Assert::AreEqual (1, rig.Run (""));
            Assert::IsTrue (rig.result.output.find ("Budget at") != std::string::npos, L"the budget stop still printed");
        }

        //  A batch run has the video log from its first instruction:
        //  $0300 STA $C050 / BRK, run to the BRK, and the change is listed.
        TEST_METHOD (TheVideoLogIsKeptInABatchRun)
        {
            BatchRig  rig;



            rig.options.commands = { "300:8D 50 C0 00", "R PC 300", "BP 303", "G", "VIDEOLOG" };

            Assert::AreEqual (0, rig.Run (""), rig.Widen (rig.result.output).c_str());
            Assert::IsTrue   (rig.result.output.find ("1 entry:") != std::string::npos, rig.Widen (rig.result.output).c_str());
            Assert::IsTrue   (rig.result.output.find ("$C050  TEXT off") != std::string::npos, rig.Widen (rig.result.output).c_str());
        }

        //  A command that is not available in this session is not a failure.
        TEST_METHOD (NotAvailable_ExitsZero)
        {
            BatchRig  rig;



            rig.options.commands = { "DISK EJECT" };

            Assert::AreEqual (0, rig.Run (""));
        }

        //  MODE switches the parser mid-script and the prompt follows it; `/`
        //  reaches AppleWin mode from Monitor mode.
        TEST_METHOD (ModeSwitch_MidScript)
        {
            BatchRig  rig;



            Assert::AreEqual (0, rig.Run (rig.Script ("modes.txt")));
            rig.AssertOutputIs ("modes.txt");
        }

        //  WinDbg mode's commands in its own layouts, the
        //  excluded families, `!` reaching the engine, and the three ways of
        //  writing one address.
        TEST_METHOD (WinDbgScript_ProducesTheExpectedText)
        {
            BatchRig  rig;



            rig.Run (rig.Script ("windbg.txt"));
            rig.AssertOutputIs ("windbg.txt");
        }

        //  --mode windbg starts the script in WinDbg mode, at its prompt.
        TEST_METHOD (ModeOption_StartsInWinDbgMode)
        {
            BatchRig  rig;



            rig.options.mode     = "windbg";
            rig.options.commands = { "r", "!mode" };

            Assert::AreEqual (0, rig.Run (""));
            Assert::IsTrue   (rig.result.output.starts_with ("0:000> r\na="), rig.Widen (rig.result.output).c_str());
            Assert::IsTrue   (rig.result.output.find ("Mode: WINDBG") != std::string::npos, rig.Widen (rig.result.output).c_str());
        }

        //  As JSON the mode change is a record of its own, since a tool
        //  reading the stream keys its parser on it.
        TEST_METHOD (ModeSwitch_MidScript_AsJsonLines)
        {
            BatchRig  rig;



            rig.options.json = true;

            Assert::AreEqual (0, rig.Run (rig.Script ("modes.txt")));
            rig.AssertOutputIs ("modes.jsonl");
        }

        //  Quickstart phase 1 steps 5 and 6, driven from a script: deposit
        //  and examine, search, step, the registers and the colon that sets
        //  them, a host file written and read back, and an AppleWin command
        //  reached with the slash prefix.
        TEST_METHOD (MonitorScript_ProducesTheExpectedText)
        {
            BatchRig  rig;



            Assert::AreEqual (0, rig.Run (rig.Script ("monitor.txt")));
            Assert::IsTrue   (rig.result.diagnostics.empty(), rig.Widen (rig.result.diagnostics).c_str());
            rig.AssertOutputIs ("monitor.txt");

            //  The file the script wrote went through the injected file
            //  system and nowhere near a real disk.
            Assert::IsTrue (rig.files.Exists (BatchRig::Host (L"out.bin")), L"the script's host file");
        }



        TEST_METHOD (MonitorScript_ProducesTheExpectedJsonLines)
        {
            BatchRig  rig;



            rig.options.json = true;

            Assert::AreEqual (0, rig.Run (rig.Script ("monitor.txt")));
            rig.AssertOutputIs ("monitor.jsonl");
        }



        //  GSSquared's commands in its own
        //  layouts, the steps, a breakpoint set here listed by the Monitor's
        //  /bpl, the output format changed alone and reset by MODE, BPR with
        //  its operator unspaced, the bank rules, a IIgs command, and an
        //  engine command by its bare name.
        TEST_METHOD (GSSquaredScript_ProducesTheExpectedText)
        {
            BatchRig  rig;



            Assert::AreEqual (0, rig.Run (rig.Script ("gssquared.txt")));
            Assert::IsTrue   (rig.result.diagnostics.empty(), rig.Widen (rig.result.diagnostics).c_str());
            rig.AssertOutputIs ("gssquared.txt");
        }



        TEST_METHOD (GSSquaredScript_ProducesTheExpectedJsonLines)
        {
            BatchRig  rig;



            rig.options.json = true;

            Assert::AreEqual (0, rig.Run (rig.Script ("gssquared.txt")));
            rig.AssertOutputIs ("gssquared.jsonl");
        }



        //  --mode and --output from the command line: the mode's format by
        //  default, and the output format apart from it when given.
        TEST_METHOD (ModeAndOutputOptions_SetTheStartingModeAndFormat)
        {
            BatchRig  gssquared;
            BatchRig  appleWin;



            gssquared.options.mode     = "gssquared";
            gssquared.options.commands = { "300: A9 41", "300.301" };
            Assert::AreEqual (0, gssquared.Run (""));
            Assert::IsTrue   (gssquared.result.output.find (">300.301\n00/0300: A9 41") != std::string::npos,
                              gssquared.Widen (gssquared.result.output).c_str());

            appleWin.options.output   = "gssquared";
            appleWin.options.commands = { "MEB 300 A9 41", "D 300:301" };
            Assert::AreEqual (0, appleWin.Run (""));
            Assert::IsTrue   (appleWin.result.output.find (">D 300:301\n00/0300: A9 41") != std::string::npos,
                              appleWin.Widen (appleWin.result.output).c_str());
        }



        //  An IF breakpoint on a loop that counts A up
        //  stops once, with A at $41; a value breakpoint stops after the
        //  write that makes $06 hold 7; an IF expression that reads an I/O
        //  address is an error, which sets the exit status, and creates
        //  nothing.
        TEST_METHOD (ConditionsScript_ProducesTheExpectedText)
        {
            BatchRig  rig;



            Assert::AreEqual (1, rig.Run (rig.Script ("conditions.txt")));
            rig.AssertOutputIs ("conditions.txt");
        }



        TEST_METHOD (ConditionsScript_ProducesTheExpectedJsonLines)
        {
            BatchRig  rig;



            rig.options.json = true;

            Assert::AreEqual (1, rig.Run (rig.Script ("conditions.txt")));
            rig.AssertOutputIs ("conditions.jsonl");
        }



        TEST_METHOD (MonitorOption_StartsInMonitorMode)
        {
            BatchRig  rig;



            rig.options.mode     = "monitor";
            rig.options.commands = { "/R" };

            Assert::AreEqual (0, rig.Run (""));
            Assert::IsTrue (rig.result.output.starts_with ("*/R\n"), rig.Widen (rig.result.output).c_str());
        }

        TEST_METHOD (Comments_BlankLines_AndWhitespace_AreSkipped)
        {
            BatchRig  rig;



            Assert::AreEqual (0, rig.Run (rig.Script ("comments.txt")));
            rig.AssertOutputIs ("comments.txt");
        }

        //  The one blank line that reaches the session: the end of a line
        //  assembly.
        TEST_METHOD (BlankLine_EndsAnAssembly)
        {
            BatchRig  rig;



            Assert::AreEqual (0, rig.Run (rig.Script ("assemble.txt")));
            rig.AssertOutputIs ("assemble.txt");
        }

        //  A loop of LDA $10FF,X with X crossing the page
        //  three times in four, profiled. The crossing cycles and the taken
        //  branches are billed apart from the base cycles, the hottest address
        //  carries its symbol, and SAVE writes the same rows to a file.
        TEST_METHOD (ProfileScript_SeparatesPenalties)
        {
            BatchRig     rig;
            std::string  saved;



            Assert::AreEqual (0, rig.Run (rig.Script ("profile.txt")));
            Assert::IsTrue   (rig.result.diagnostics.empty(), rig.Widen (rig.result.diagnostics).c_str());
            rig.AssertOutputIs ("profile.txt");

            Assert::AreEqual (S_OK, rig.files.ReadAllText (BatchRig::Host (L"profile.txt"), saved));
            Assert::IsTrue   (rig.result.output.find (saved.substr (0, saved.find ('\n'))) != std::string::npos, L"the saved file starts with the listed summary");
            Assert::IsTrue   (saved.find ("$0302   LOOP") != std::string::npos, L"and holds the per-address rows");
        }



        TEST_METHOD (ProfileScript_AsJsonLines)
        {
            BatchRig  rig;



            rig.options.json = true;

            Assert::AreEqual (0, rig.Run (rig.Script ("profile.txt")));
            rig.AssertOutputIs ("profile.jsonl");
        }

        //  BSAVE, BLOAD and TF reach the injected file system and nothing else.
        TEST_METHOD (HostFiles_GoThroughTheFileSystemSeam)
        {
            BatchRig     rig;
            std::string  saved;



            Assert::AreEqual (0, rig.Run (rig.Script ("files.txt")));
            rig.AssertOutputIs ("files.txt");

            Assert::AreEqual (S_OK, rig.files.ReadAllText (BatchRig::Host (L"out.bin"), saved));
            Assert::IsTrue (saved == std::string ("\x01\x02\x03\x04", 4), L"the four bytes BSAVE wrote");
            Assert::IsTrue (rig.files.Exists (BatchRig::Host (L"trace.txt")), L"the trace file");
        }

        //  Command lines run after the script's lines.
        TEST_METHOD (CommandLines_FollowTheScript)
        {
            BatchRig  rig;



            rig.options.commands = { "R" };

            Assert::AreEqual (0, rig.Run ("MEB 300 EA\n"));
            Assert::IsTrue (rig.result.output.starts_with (">MEB 300 EA\n"), rig.Widen (rig.result.output).c_str());
            Assert::IsTrue (rig.result.output.find ("\n>R\n") != std::string::npos, rig.Widen (rig.result.output).c_str());
        }

        //  A disk image is read through the seam and mounted in drive 1.
        TEST_METHOD (Disk_IsMountedFromTheFileSystem)
        {
            BatchRig  rig;



            rig.files.WriteAllText (L"C:\\Work\\merlin.dsk", rig.Fixture ("Disks/Merlin-proDos2.23.dsk"));
            rig.options.disk1    = "C:\\Work\\merlin.dsk";
            rig.options.commands = { "DISK" };

            Assert::AreEqual (0, rig.Run (""));
            Assert::IsTrue (rig.result.output.find ("Slot 6, drive 1: C:\\Work\\merlin.dsk") != std::string::npos, rig.Widen (rig.result.output).c_str());
            Assert::IsTrue (rig.result.output.find ("Slot 6, drive 2: empty") != std::string::npos, rig.Widen (rig.result.output).c_str());
        }

        //  The drive reads the disk the store mounted, so the boot ROM loads
        //  its first sector and leaves $C600 for the code it read.
        TEST_METHOD (Disk_Boots)
        {
            BatchRig          rig;
            DebugBatchRunner  runner (rig.roms, rig.files, rig.diskIo);
            Word              pc = 0;



            rig.files.WriteAllText (L"C:\\Work\\merlin.dsk", rig.Fixture ("Disks/Merlin-proDos2.23.dsk"));
            rig.options.disk1     = "C:\\Work\\merlin.dsk";
            rig.options.maxCycles = 3'000'000;
            rig.options.commands  = { "G" };

            Assert::AreEqual (S_OK, runner.Prepare (rig.options, rig.result));
            Assert::IsTrue (runner.GetHost()->GetRefs().diskController->GetDrive (0).HasExternalDisk(), L"drive 1 reads the store's image");

            runner.Execute (rig.options, "", rig.result);

            pc = runner.GetHost()->GetCpu()->GetCpu6502()->GetRegisters().pc;
            Assert::IsTrue (pc < 0xC600 || pc > 0xC6FF, rig.Widen (rig.result.output).c_str());
        }

        //  What the guest writes stays in the overlay unless --write-disks.
        //
        //  A WOZ, because its flush writes the bit stream as it is, so one
        //  flipped bit is one changed byte in the file. A .dsk is rebuilt
        //  from its decoded sectors, and a bit flipped in a gap decodes to
        //  the same sectors and the same file.
        //
        //  The disk is read through the file system seam and written through
        //  the disk seam, so a written disk is in the rig's FakeDiskFileIo.
        TEST_METHOD (DiskWrites_StayInTheOverlay_UnlessWriteDisks)
        {
            std::string        dsk = BatchRig::Fixture ("Disks/Merlin-proDos2.23.dsk");
            std::vector<Byte>  sectors (dsk.begin(), dsk.end());
            std::vector<Byte>  woz;
            DiskImage          nibblized;



            Assert::AreEqual (S_OK, Nibblizer::NibblizeDsk (sectors, nibblized));
            Assert::AreEqual (S_OK, WozLoader::Serialize (nibblized, woz));

            for (bool writeDisks : { false, true })
            {
                BatchRig          rig;
                DebugBatchRunner  runner (rig.roms, rig.files, rig.diskIo);
                std::string       original (woz.begin(), woz.end());
                std::string       after;
                DiskImage       * image = nullptr;



                rig.files.WriteAllText (L"C:\\Work\\merlin.woz", original);
                rig.options.disk1      = "C:\\Work\\merlin.woz";
                rig.options.writeDisks = writeDisks;
                rig.options.commands   = { "DISK" };

                Assert::AreEqual (S_OK, runner.Prepare (rig.options, rig.result));

                image = runner.GetHost()->GetDiskStore().GetImage (6, 0);
                Assert::IsNotNull (image);
                image->WriteBit (0, 0, image->ReadBit (0, 0) ^ 1);

                runner.Execute (rig.options, "", rig.result);

                Assert::AreEqual (0, rig.result.exitStatus);
                Assert::AreEqual (S_OK, rig.files.ReadAllText (L"C:\\Work\\merlin.woz", after));
                Assert::IsTrue (after == original, L"nothing is written through the file system seam");
                Assert::AreEqual (writeDisks, rig.diskIo.files.contains ("C:\\Work\\merlin.woz"),
                                  writeDisks ? L"--write-disks wrote the file" : L"the overlay left the file alone");
            }
        }

        //  --write-disks commits a disk durably: the temporary is written,
        //  given the image's attributes and permissions, and flushed to
        //  storage before it replaces the image.
        TEST_METHOD (WriteDisks_CommitsThroughTheDiskSeam)
        {
            std::string        dsk = BatchRig::Fixture ("Disks/Merlin-proDos2.23.dsk");
            std::vector<Byte>  sectors (dsk.begin(), dsk.end());
            std::vector<Byte>  woz;
            DiskImage          nibblized;
            BatchRig           rig;
            DebugBatchRunner   runner (rig.roms, rig.files, rig.diskIo);
            DiskImage        * image = nullptr;



            Assert::AreEqual (S_OK, Nibblizer::NibblizeDsk (sectors, nibblized));
            Assert::AreEqual (S_OK, WozLoader::Serialize (nibblized, woz));

            rig.files.WriteAllText (L"C:\\Work\\merlin.woz", std::string (woz.begin(), woz.end()));
            rig.diskIo.SeedDurable ("C:\\Work\\merlin.woz", woz);
            rig.options.disk1      = "C:\\Work\\merlin.woz";
            rig.options.writeDisks = true;

            Assert::AreEqual (S_OK, runner.Prepare (rig.options, rig.result));

            image = runner.GetHost()->GetDiskStore().GetImage (6, 0);
            Assert::IsNotNull (image);
            image->WriteBit (0, 0, image->ReadBit (0, 0) ^ 1);

            runner.Execute (rig.options, "", rig.result);

            Assert::AreEqual (0, rig.result.exitStatus);
            Assert::IsTrue (rig.diskIo.operations == std::vector<std::string> { "Write", "CopyMetadata", "Flush", "Replace" },
                            L"Write, CopyMetadata, Flush, Replace");
        }

        //  --tape puts the recording in stopped at its start; TAPE reports the
        //  deck, and PLAY, STOP and EJECT work the transport.
        TEST_METHOD (Tape_IsInsertedFromTheFileSystem_AndTheTransportFollowsTape)
        {
            BatchRig  rig;



            rig.files.WriteAllText (L"C:\\Work\\side1.wav", BatchRig::MakeWav (10));
            rig.options.tape     = "C:\\Work\\side1.wav";
            rig.options.commands = { "TAPE", "TAPE PLAY", "TAPE STOP", "TAPE EJECT", "TAPE BOGUS" };

            Assert::AreEqual (1, rig.Run (""));
            rig.AssertContains ("Tape: Stopped, 0:00.0 of 0:10.0");
            rig.AssertContains ("Tape: Playing, 0:00.0 of 0:10.0");
            rig.AssertContains ("Tape: none");
            rig.AssertContains ("TAPE takes INFO, INSERT file, PLAY, STOP, REWIND, or EJECT.");
        }

        //  TAPE INSERT reads the file through the session; a run with the
        //  tape playing moves it along by the bus cycles that ran.
        TEST_METHOD (TapeInsert_ReadsTheFile_AndARunMovesThePlayingTape)
        {
            BatchRig  rig;



            rig.files.WriteAllText (L"C:\\Work\\side2.wav", BatchRig::MakeWav (10));
            rig.options.maxCycles = 2'046'000;
            rig.options.commands  = { "TAPE INSERT C:\\Work\\side2.wav", "TAPE PLAY", "G", "TAPE" };

            Assert::AreEqual (3, rig.Run (""));
            rig.AssertContains ("Inserted the tape.");
            rig.AssertContains ("Tape: Playing, 0:02.0 of 0:10.0");
        }

        //  The //c has no cassette jacks: --tape is a usage error, and TAPE
        //  is not available.
        TEST_METHOD (Tape_OnTheIIc_IsRefused)
        {
            BatchRig  withTape;
            BatchRig  command;



            withTape.files.WriteAllText (L"C:\\Work\\side1.wav", BatchRig::MakeWav (1));
            withTape.options.machine  = "Apple2c";
            withTape.options.tape     = "C:\\Work\\side1.wav";
            withTape.options.commands = { "R" };

            Assert::AreEqual (2, withTape.Run (""));
            Assert::IsTrue (withTape.result.diagnostics.find ("no cassette jacks") != std::string::npos, withTape.Widen (withTape.result.diagnostics).c_str());

            command.options.machine  = "Apple2c";
            command.options.commands = { "TAPE" };

            Assert::AreEqual (0, command.Run (""));
            command.AssertContains ("This machine has no cassette jacks.");
        }

        TEST_METHOD (MissingTape_ExitsTwo_AndRunsNothing)
        {
            BatchRig  rig;



            rig.options.tape     = "C:\\Work\\none.wav";
            rig.options.commands = { "R" };

            Assert::AreEqual (2, rig.Run (""));
            Assert::IsTrue (rig.result.output.empty());
            Assert::IsTrue (rig.result.diagnostics.find ("none.wav could not be read.") != std::string::npos, rig.Widen (rig.result.diagnostics).c_str());
        }

        TEST_METHOD (MissingDisk_ExitsTwo_AndRunsNothing)
        {
            BatchRig  rig;



            rig.options.disk1    = "C:\\Work\\none.dsk";
            rig.options.commands = { "R" };

            Assert::AreEqual (2, rig.Run (""));
            Assert::IsTrue (rig.result.output.empty());
            Assert::IsTrue (rig.result.diagnostics.find ("none.dsk") != std::string::npos, rig.Widen (rig.result.diagnostics).c_str());
        }

        TEST_METHOD (UnknownMachine_ExitsTwo)
        {
            BatchRig  rig;



            rig.options.machine  = "Apple9";
            rig.options.commands = { "R" };

            Assert::AreEqual (2, rig.Run (""));
            Assert::IsTrue (rig.result.output.empty());
            Assert::IsFalse (rig.result.diagnostics.empty());
        }
    };
}
