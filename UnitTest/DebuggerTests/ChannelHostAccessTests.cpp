#include "Pch.h"

#include "Cli/DebugAttachRunner.h"
#include "Core/JsonParser.h"
#include "Debugger/Channel/ChannelProtocol.h"
#include "Debugger/Channel/HostAccessGuard.h"
#include "Debugger/DebuggerController.h"
#include "Devices/Disk/DiskImageStore.h"
#include "EmuTests/TestMachine.h"
#include "FakeHostPathResolver.h"
#include "Machines/Apple2/Common/NibbleFormat.h"
#include "InMemoryPipeTransport.h"
#include "Shell/CpuManager.h"
#include "Ui/Debugger/ConsoleLinks.h"
#include "UiTests/InMemoryFileSystem.h"
#include "Core/JsonValue.h"
#include "Core/TextEncoding.h"





using namespace Microsoft::VisualStudio::CppUnitTestFramework;





namespace DebuggerControllerTests
{
    ////////////////////////////////////////////////////////////////////////////////
    //
    //  ChannelHostAccessTests
    //
    //  A debug channel client's host file access, end to end: a hello with
    //  the client's folders and scripts setting, its commands through the
    //  controller over a real machine, the reply, the files, and the console
    //  lines. C:\Work is the folder a client can be given, C:\Elsewhere is
    //  never allowed, and Documents\Casso always is.
    //
    ////////////////////////////////////////////////////////////////////////////////

    TEST_CLASS (ChannelHostAccessTests)
    {
    public:
        class Rig
        {
        public:
            TestMachine               machine;
            CpuManager                cpuManager;
            InMemoryPipeTransport     transport;
            InMemoryFileSystem        files;
            FakeHostPathResolver      resolver   { &files };
            DebuggerController        controller;
            std::vector<std::string>  console;
            std::vector<std::string>  linked;
            ChannelConnectionId       connection = 0;
            int64_t                   nextId     = 1;



            Rig() :
                machine    (std::string ("Apple2e"), TestMachine::Slots::DiskOnly),
                controller (machine, InitCpu (cpuManager), transport, files, nullptr, 4242)
            {
                HRESULT  hr = S_OK;



                resolver.AddFolder (L"C:\\Work");
                resolver.AddFolder (L"C:\\Elsewhere");
                resolver.AddFolder (L"C:\\Users\\Tester\\Documents\\Casso");

                controller.SetHostPathResolver (resolver);
                controller.SetConsoleSink ([this] (const std::vector<std::string> & lines)
                {
                    for (const std::string & line : lines)
                    {
                        linked.push_back (line);
                        console.push_back (ConsoleLinks::GetShownText (line));
                    }
                });

                hr = controller.Open();
                Assert::IsTrue (SUCCEEDED (hr), L"the channel opened");

                connection = transport.Connect();
            }



            static CpuManager & InitCpu (CpuManager & cpu)
            {
                cpu.SetPaused (true);
                return cpu;
            }



            void Hello (const std::string & name, std::vector<std::wstring> allowPaths)
            {
                transport.Send (connection, ChannelProtocol::WriteHelloRequest (nextId++, ChannelClient { name, std::move (allowPaths) }));
                controller.Pump();
            }



            //  The reply to one command line.
            JsonValue Send (const std::string & line, bool overwrite = false)
            {
                JsonValue       reply;
                JsonParseError  error;
                HRESULT         hr = S_OK;



                transport.Send (connection, DebugAttachRunner::BuildCommand (nextId++, line, "applewin", 1000, overwrite));
                controller.Pump();

                hr = JsonParser::Parse (transport.Written (connection).back(), reply, error);
                Assert::AreEqual (S_OK, hr);
                return reply;
            }



            static std::string StatusOf (const JsonValue & reply)
            {
                std::string  status;



                (void) reply.HasString ("status", status);
                return status;
            }



            static std::string DetailOf (const JsonValue & reply)
            {
                const JsonValue  * error  = nullptr;
                std::string        detail;



                if (reply.HasObject ("error", error))
                {
                    (void) error->HasString ("detail", detail);
                }

                return detail;
            }
        };



        static std::wstring Widen (const std::string & text)
        {
            return TextEncoding::NarrowToWide (text);
        }



        static std::wstring Joined (const std::vector<std::string> & lines)
        {
            std::string  text;



            for (const std::string & line : lines)
            {
                text += line + "\n";
            }

            return Widen (text);
        }





        //  The rule, the reply's reason and both console lines.
        TEST_METHOD (AWriteOutsideTheAllowedFolders_FailsWithTheReason)
        {
            std::unique_ptr<Rig>    rigOwner = std::make_unique<Rig>();   // heap: more than a function's stack allows (C6262)
            Rig                   & rig      = *rigOwner;
            JsonValue               reply;



            rig.Hello ("MCP client", {});
            reply = rig.Send ("BSAVE C:\\Elsewhere\\x.bin 300,10");

            Assert::AreEqual (std::string ("error"), Rig::StatusOf (reply));
            Assert::AreEqual (std::string ("C:\\Elsewhere\\x.bin is outside the allowed folders."), Rig::DetailOf (reply));
            Assert::IsFalse  (rig.files.Exists (L"C:\\Elsewhere\\x.bin"), L"nothing was written");

            Assert::AreEqual ((size_t) 2, rig.console.size(), Joined (rig.console).c_str());
            Assert::AreEqual (std::string ("MCP client write x.bin"), rig.console[0]);
            Assert::AreEqual (std::string ("Failed: x.bin is outside the allowed folders."), rig.console[1]);
        }





        //  A cc65 library's sources are listed by the paths of the machine
        //  that built it, so a debug file can list a source outside the
        //  allowed folders. That source is skipped, and the load succeeds.
        TEST_METHOD (ADebugFileListingASourceOutsideTheAllowedFolders_Loads)
        {
            std::unique_ptr<Rig>    rigOwner = std::make_unique<Rig>();   // heap: more than a function's stack allows (C6262)
            Rig                   & rig      = *rigOwner;
            JsonValue               reply;



            rig.files.WriteAllText (L"C:\\Elsewhere\\lib.s", "    rts\n");
            rig.files.WriteAllText (L"C:\\Work\\prog.dbg",
                "version\tmajor=2,minor=0\n"
                "file\tid=0,name=\"prog.c\",size=10,mtime=0,mod=0\n"
                "file\tid=1,name=\"C:\\Elsewhere\\lib.s\",size=8,mtime=0,mod=0\n"
                "seg\tid=0,name=\"CODE\",start=0x0300,size=3,addrsize=absolute,type=rw\n"
                "span\tid=0,seg=0,start=0,size=3\n"
                "line\tid=0,file=0,line=4,span=0\n"
                "sym\tid=0,name=\"start\",addrsize=absolute,scope=0,val=0x0300,seg=0,type=lab\n"
                "scope\tid=0,name=\"\",mod=0\n");

            rig.Hello ("MCP client", { L"C:\\Work" });
            reply = rig.Send ("SYMSRC LOAD C:\\Work\\prog.dbg");

            Assert::AreEqual (std::string ("ok"), Rig::StatusOf (reply), Widen (Rig::DetailOf (reply)).c_str());
        }





        TEST_METHOD (AnAccessLine_ShowsTheFileNameAndLinksTheFullPath)
        {
            std::unique_ptr<Rig>               rigOwner = std::make_unique<Rig>();   // heap: more than a function's stack allows (C6262)
            Rig                              & rig      = *rigOwner;
            std::vector<ConsoleLinks::Link>    links;
            std::wstring                       shown;



            rig.Hello ("MCP client", {});
            (void) rig.Send ("BSAVE C:\\Elsewhere\\x.bin 300,10");

            Assert::AreEqual ((size_t) 2, rig.linked.size(), Joined (rig.linked).c_str());

            shown = ConsoleLinks::Parse (rig.linked[0], links);
            Assert::AreEqual (std::wstring (L"MCP client write x.bin"), shown);
            Assert::AreEqual ((size_t) 1, links.size());
            Assert::AreEqual (std::wstring (L"C:\\Elsewhere\\x.bin"), links[0].path);

            links.clear();
            shown = ConsoleLinks::Parse (rig.linked[1], links);
            Assert::AreEqual (std::wstring (L"Failed: x.bin is outside the allowed folders."), shown);
            Assert::AreEqual ((size_t) 1, links.size());
            Assert::AreEqual (std::wstring (L"C:\\Elsewhere\\x.bin"), links[0].path);
        }





        TEST_METHOD (AWriteInAnAllowPathFolder_IsWrittenAndListed)
        {
            std::unique_ptr<Rig>    rigOwner = std::make_unique<Rig>();   // heap: more than a function's stack allows (C6262)
            Rig                   & rig      = *rigOwner;
            JsonValue               reply;



            rig.Hello ("MCP client", { L"C:\\Work" });
            reply = rig.Send ("BSAVE C:\\Work\\x.bin 300,10");

            Assert::AreEqual (std::string ("ok"), Rig::StatusOf (reply), Widen (Rig::DetailOf (reply)).c_str());
            Assert::IsTrue   (rig.files.Exists (L"C:\\Work\\x.bin"));
            Assert::AreEqual ((size_t) 1, rig.console.size(), Joined (rig.console).c_str());
            Assert::AreEqual (std::string ("MCP client write x.bin"), rig.console[0]);
        }





        TEST_METHOD (AReadOutsideTheAllowedFolders_Fails)
        {
            std::unique_ptr<Rig>    rigOwner = std::make_unique<Rig>();   // heap: more than a function's stack allows (C6262)
            Rig                   & rig      = *rigOwner;
            JsonValue               reply;
            HRESULT                 hr = rig.files.WriteAllText (L"C:\\Elsewhere\\x.bin", std::string (16, 'A'));



            Assert::AreEqual (S_OK, hr);

            reply = rig.Send ("BLOAD C:\\Elsewhere\\x.bin 300");

            Assert::AreEqual (std::string ("error"), Rig::StatusOf (reply));
            Assert::AreEqual (std::string ("C:\\Elsewhere\\x.bin is outside the allowed folders."), Rig::DetailOf (reply));
            Assert::AreNotEqual ((Byte) 'A', rig.machine.GetMemoryBus().ReadByte (0x300), L"nothing was loaded");
        }





        //  A client that ejects the only disk can use its folder afterward, as
        //  to insert the disk again.
        TEST_METHOD (AnEjectedDisksFolder_RemainsAllowed)
        {
            std::unique_ptr<Rig>    rigOwner = std::make_unique<Rig>();   // heap: more than a function's stack allows (C6262)
            Rig                   & rig      = *rigOwner;
            DiskImageStore        & store    = rig.machine.GetDiskStore();
            JsonValue               reply;
            HRESULT                 hr       = rig.files.WriteAllText (L"C:\\Elsewhere\\x.bin", std::string (16, 'A'));



            Assert::AreEqual (S_OK, hr);
            rig.Hello ("MCP client", {});

            store.SetFlushSink ([] (const std::string &, const std::vector<Byte> &) { return S_OK; });
            hr = store.MountFromBytes (6, 0, "C:\\Elsewhere\\game.dsk", DiskFormat::Dsk, std::vector<Byte> (NibbleFormat::kImageByteSize, 0));
            Assert::AreEqual (S_OK, hr);

            //  The line that ejects the disk runs while it is mounted.
            reply = rig.Send ("DISK INFO");
            store.Eject (6, 0);

            reply = rig.Send ("BLOAD C:\\Elsewhere\\x.bin 300");
            Assert::AreEqual (std::string ("ok"), Rig::StatusOf (reply), Widen (Rig::DetailOf (reply)).c_str());
            Assert::AreEqual ((Byte) 'A', rig.machine.GetMemoryBus().ReadByte (0x300));
        }





        TEST_METHOD (AWriteOverAnExistingFile_FailsWithoutTheOverwriteOption)
        {
            std::unique_ptr<Rig>    rigOwner = std::make_unique<Rig>();   // heap: more than a function's stack allows (C6262)
            Rig                   & rig      = *rigOwner;
            JsonValue               reply;
            std::string             content;
            HRESULT      hr = rig.files.WriteAllText (L"C:\\Work\\x.bin", "old");



            Assert::AreEqual (S_OK, hr);
            rig.Hello ("MCP client", { L"C:\\Work" });

            reply = rig.Send ("BSAVE C:\\Work\\x.bin 300,10");

            Assert::AreEqual (std::string ("error"), Rig::StatusOf (reply));
            Assert::AreEqual (std::string ("C:\\Work\\x.bin already exists. Set the overwrite option to replace it."), Rig::DetailOf (reply));

            hr = rig.files.ReadAllText (L"C:\\Work\\x.bin", content);
            Assert::AreEqual (std::string ("old"), content, L"the file is as it was");

            reply = rig.Send ("BSAVE C:\\Work\\x.bin 300,10", true);

            Assert::AreEqual (std::string ("ok"), Rig::StatusOf (reply), Widen (Rig::DetailOf (reply)).c_str());
            hr = rig.files.ReadAllText (L"C:\\Work\\x.bin", content);
            Assert::AreEqual ((size_t) 0x10, content.size(), L"with the option it was replaced");
        }





        //  A script runs with no setting. Reading it is a read access, and a
        //  line in it is limited as a channel line is.
        TEST_METHOD (AScriptRuns_AndItsLinesAreLimitedAsAChannelLineIs)
        {
            std::unique_ptr<Rig>    rigOwner = std::make_unique<Rig>();   // heap: more than a function's stack allows (C6262)
            Rig                   & rig      = *rigOwner;
            JsonValue               reply;
            HRESULT                 hr = rig.files.WriteAllText (L"C:\\Work\\ok.txt", "R\n");



            Assert::AreEqual (S_OK, hr);
            hr = rig.files.WriteAllText (L"C:\\Elsewhere\\x.bin", std::string (16, 'A'));
            Assert::AreEqual (S_OK, hr);
            hr = rig.files.WriteAllText (L"C:\\Work\\bad.txt", "BLOAD C:\\Elsewhere\\x.bin 300\n");
            Assert::AreEqual (S_OK, hr);

            rig.Hello ("MCP client", { L"C:\\Work" });

            reply = rig.Send ("RUN C:\\Work\\ok.txt");

            Assert::AreEqual (std::string ("ok"), Rig::StatusOf (reply), Widen (Rig::DetailOf (reply)).c_str());
            Assert::AreEqual (std::string ("MCP client run ok.txt"), rig.console.at (0));
            Assert::AreEqual (std::string ("MCP client read ok.txt"), rig.console.at (1));

            rig.console.clear();
            reply = rig.Send ("RUN C:\\Work\\bad.txt");

            Assert::IsTrue   (Rig::StatusOf (reply) != "ok", L"the line outside the allowed folders failed");
            Assert::AreNotEqual ((Byte) 'A', rig.machine.GetMemoryBus().ReadByte (0x300), L"nothing was loaded");
            Assert::IsTrue   (Joined (rig.console).find (L"x.bin is outside the allowed folders.") != std::wstring::npos, Joined (rig.console).c_str());
        }




        //  A script line that starts a run sets the rest of the script aside.
        //  Once the machine has stopped, the rest runs under the same
        //  client's policy.
        TEST_METHOD (TheRestOfAScriptAfterARun_IsLimitedToo)
        {
            std::unique_ptr<Rig>    rigOwner = std::make_unique<Rig>();   // heap: more than a function's stack allows (C6262)
            Rig                   & rig      = *rigOwner;
            JsonValue               reply;
            StopEvent               stop;
            HRESULT                 hr = rig.files.WriteAllText (L"C:\\Work\\run.txt", "G\nBSAVE C:\\Elsewhere\\x.bin 300,10\n");



            Assert::AreEqual (S_OK, hr);

            rig.Hello ("MCP client", { L"C:\\Work" });
            reply = rig.Send ("RUN C:\\Work\\run.txt");

            Assert::IsTrue (rig.controller.GetSession().HasPendingScript(), L"the BSAVE line waits for the run to stop");

            stop.reason = StopReason::Step;
            stop.pc     = rig.machine.GetCpu()->GetPC();
            rig.controller.GetSession().OnStopped (stop);
            rig.console.clear();

            Assert::IsTrue  (rig.controller.TryRunPendingClientScript(), L"the script is the client's");
            Assert::IsFalse (rig.files.Exists (L"C:\\Elsewhere\\x.bin"), L"nothing was written");
            Assert::IsTrue  (Joined (rig.console).find (L"x.bin is outside the allowed folders.") != std::wstring::npos, Joined (rig.console).c_str());
            Assert::IsFalse (rig.controller.TryRunPendingClientScript(), L"no script is waiting");
        }




        //  The console's commands, and a script it runs, access any folder,
        //  write over a file without the option, and add no lines.
        TEST_METHOD (ConsoleCommands_AreUnaffected)
        {
            std::unique_ptr<Rig>    rigOwner = std::make_unique<Rig>();   // heap: more than a function's stack allows (C6262)
            Rig                   & rig      = *rigOwner;
            Reply                   reply;
            HRESULT  hr = rig.files.WriteAllText (L"C:\\Elsewhere\\s.txt", "BSAVE C:\\Elsewhere\\y.bin 300,10\n");



            Assert::AreEqual (S_OK, hr);
            hr = rig.files.WriteAllText (L"C:\\Elsewhere\\x.bin", "old");
            Assert::AreEqual (S_OK, hr);

            //  A channel line first, so the console's lines run after one.
            (void) rig.Send ("R");
            rig.console.clear();

            reply = rig.controller.GetSession().ExecuteLine ("BSAVE C:\\Elsewhere\\x.bin 300,10");
            Assert::IsTrue (reply.status == CommandStatus::Ok, Widen (reply.error.detail).c_str());

            reply = rig.controller.GetSession().ExecuteLine ("RUN C:\\Elsewhere\\s.txt");
            Assert::IsTrue (reply.status == CommandStatus::Ok, Widen (reply.error.detail).c_str());
            Assert::IsTrue (rig.files.Exists (L"C:\\Elsewhere\\y.bin"), L"the script's write was made");

            Assert::IsTrue (rig.console.empty(), Joined (rig.console).c_str());
            Assert::IsTrue (rig.controller.GetSession().GetHostFiles().GetHostAccessGuard() == nullptr);
        }





        //  A client without a hello, as an older one is: no extra
        //  folders and the default name.
        TEST_METHOD (AClientWithoutAHello_HasTheDefaults)
        {
            std::unique_ptr<Rig>    rigOwner = std::make_unique<Rig>();   // heap: more than a function's stack allows (C6262)
            Rig                   & rig      = *rigOwner;
            JsonValue               reply;



            reply = rig.Send ("BSAVE C:\\Work\\x.bin 300,10");

            Assert::AreEqual (std::string ("C:\\Work\\x.bin is outside the allowed folders."), Rig::DetailOf (reply));
            Assert::AreEqual (std::string (HostAccessGuard::kDefaultClientName) + " write x.bin", rig.console.at (0));

            reply = rig.Send ("BSAVE C:\\Users\\Tester\\Documents\\Casso\\x.bin 300,10");
            Assert::AreEqual (std::string ("ok"), Rig::StatusOf (reply), Widen (Rig::DetailOf (reply)).c_str());
        }





        //  A loaded symbol file's folder is allowed.
        TEST_METHOD (ALoadedSymbolFilesFolder_IsAllowed)
        {
            std::unique_ptr<Rig>    rigOwner = std::make_unique<Rig>();   // heap: more than a function's stack allows (C6262)
            Rig                   & rig      = *rigOwner;
            JsonValue               reply;



            rig.resolver.AddFolder (L"C:\\Syms");
            rig.controller.GetSession().GetFiles().NoteSymbolLoad (SymbolTableId::User, L"C:\\Syms\\prog.sym", 0);

            reply = rig.Send ("BSAVE C:\\Syms\\out.bin 300,10");

            Assert::AreEqual (std::string ("ok"), Rig::StatusOf (reply), Widen (Rig::DetailOf (reply)).c_str());
        }





        //  CD takes a path without a file system call, so it checks it itself,
        //  and the directory is left as it was.
        TEST_METHOD (CdOutsideTheAllowedFolders_Fails)
        {
            std::unique_ptr<Rig>    rigOwner = std::make_unique<Rig>();   // heap: more than a function's stack allows (C6262)
            Rig                   & rig      = *rigOwner;
            JsonValue               reply;
            std::wstring            before   = rig.controller.GetSession().GetHostFiles().GetCurrentDirectory();



            reply = rig.Send ("CD C:\\Elsewhere");

            Assert::AreEqual (std::string ("C:\\Elsewhere is outside the allowed folders."), Rig::DetailOf (reply));
            Assert::AreEqual (before, rig.controller.GetSession().GetHostFiles().GetCurrentDirectory());
        }





        //  The session has its file system back after the line, and a
        //  command's failure text is replaced by the reason only when the
        //  policy failed it.
        TEST_METHOD (AnAllowedFileThatIsMissing_FailsWithTheCommandsError)
        {
            std::unique_ptr<Rig>    rigOwner = std::make_unique<Rig>();   // heap: more than a function's stack allows (C6262)
            Rig                   & rig      = *rigOwner;
            JsonValue               reply;



            rig.Hello ("MCP client", { L"C:\\Work" });
            reply = rig.Send ("BLOAD C:\\Work\\missing.bin 300");

            Assert::AreEqual (std::string ("error"), Rig::StatusOf (reply));
            Assert::IsTrue   (Rig::DetailOf (reply).find ("allowed folders") == std::string::npos, Widen (Rig::DetailOf (reply)).c_str());
            Assert::IsTrue   (rig.controller.GetSession().GetHostFiles().GetFileSystem() == &rig.files);
        }
    };
}
