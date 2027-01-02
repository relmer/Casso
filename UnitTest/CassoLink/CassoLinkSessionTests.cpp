#include "Pch.h"

#include "../EhmTestHelper.h"
#include "CaptureTestTracks.h"
#include "FakeApple.h"
#include "InMemoryCassoLinkFolder.h"
#include "../EmuTests/FakeDiskFileIo.h"
#include "../EmuTests/SiderImageBuilder.h"
#include "CassoLink/CassoLinkSession.h"
#include "CassoLink/LinkBootstrap.h"
#include "CassoLink/LinkFault.h"
#include "CassoLink/LinkProgram.h"
#include "CassoLink/Session/LinkImageSource.h"
#include "CassoLink/Session/TrackMeasures.h"
#include "Core/TextEncoding.h"
#include "Machines/Apple2/Common/BlankDiskBuilder.h"
#include "Machines/Apple2/Common/CpmVolume.h"
#include "Machines/Apple2/Common/Dos33Skeleton.h"
#include "Machines/Apple2/Common/Dos33Volume.h"
#include "Machines/Apple2/Common/NibbleFormat.h"
#include "Machines/Apple2/Common/NibbleImageCodec.h"
#include "Machines/Apple2/Common/PascalVolume.h"
#include "Machines/Apple2/Common/ProDosSkeleton.h"
#include "Machines/Apple2/Common/ProDosVolume.h"
#include "Machines/Apple2/Common/SectorDecodeReport.h"
#include "Machines/Apple2/Common/TrackLayoutWriter.h"
#include "Machines/Apple2/Common/VolumeImage.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





////////////////////////////////////////////////////////////////////////////////
//
//  CassoLinkSessionTests
//
//  The session against FakeApple, over in-process lines: opening, loading
//  the program, the operations on a DOS 3.3 disk in drive 1 and a ProDOS
//  disk in drive 2, one at a time, Cancel, a disk changed under its
//  listing, and a line that drops.
//
////////////////////////////////////////////////////////////////////////////////

TEST_CLASS (CassoLinkSessionTests)
{
public:

    //  The assembler's cache has the program and the block device modules, so
    //  no test's time has their assembly in it.
    TEST_CLASS_INITIALIZE (AssembleTheProgramAndModules)
    {
        std::vector<Byte>  bytes;
        std::string        errors;



        AssertSucceeded (LinkProgram::AssembleProgram (bytes, errors));
        AssertSucceeded (LinkProgram::BuildBlockModule (bytes));
        AssertSucceeded (LinkProgram::BuildSiderModule (bytes));
    }


    struct Sink : ICassoLinkSessionSink
    {
        std::mutex                                    lock;
        std::condition_variable                       changed;
        std::vector<LinkState>                        states;
        std::vector<std::shared_ptr<LinkOperation>>   done;
        std::vector<std::string>                      activities;
        std::vector<std::shared_ptr<LinkOperation>>   queued;
        std::string                                   fullSendFolder;

        //  With a boot result, each image written is booted: the result is
        //  given to the session from another thread a moment later.
        std::string                                   bootResult;
        CassoLinkSession                            * session = nullptr;
        std::vector<std::string>                      images;
        std::vector<std::thread>                      boots;

        //  Called on the session's thread, set before the operation is queued.
        std::function<void (const LinkOperation &)>   onProgress;

        ~Sink()
        {
            JoinBoots();
        }

        //  Called with the session stopped, as its thread adds to the boots.
        void  JoinBoots()
        {
            for (std::thread & boot : boots)
            {
                boot.join();
            }

            boots.clear();
        }

        bool  OnImageWritten (const std::string & path, const std::string &) override
        {
            std::lock_guard<std::mutex>  guard (lock);
            std::string                  file = path.substr (path.find_last_of ('\\') + 1);

            images.push_back (path);

            if (bootResult.empty())
            {
                return false;
            }

            boots.emplace_back ([this, file] ()
            {
                session->NoteBoot (file, bootResult, file + " was booted.");
            });

            return true;
        }

        bool  TryGetFullSendTarget (std::string & outFolder, std::string & outExtension) override
        {
            outFolder    = fullSendFolder;
            outExtension = ".do";

            return !fullSendFolder.empty();
        }

        void  OnOperationQueued (const std::shared_ptr<LinkOperation> & operation) override
        {
            std::lock_guard<std::mutex>  guard (lock);

            queued.push_back (operation);
        }

        void  OnActivity (const std::string & text) override
        {
            std::lock_guard<std::mutex>  guard (lock);

            activities.push_back (text);
        }

        void  OnStateChanged (LinkState state) override
        {
            std::lock_guard<std::mutex>  guard (lock);

            states.push_back (state);
            changed.notify_all();
        }

        void  OnProgress (const std::shared_ptr<LinkOperation> & operation) override
        {
            if (onProgress)
            {
                onProgress (*operation);
            }
        }

        void  OnDone (const std::shared_ptr<LinkOperation> & operation) override
        {
            std::lock_guard<std::mutex>  guard (lock);

            done.push_back (operation);
            changed.notify_all();
        }

        //  The number of states so far, for a wait on a state the
        //  session may pass through before the waiting thread runs again, as on
        //  virtual time.
        size_t  Mark()
        {
            std::lock_guard<std::mutex>  guard (lock);

            return states.size();
        }

        //  The state is the current one, or the session passes through it
        //  after `from`, a Mark, or after the wait starts.
        bool  WaitForState (LinkState state, DWORD timeoutMs = 10000, size_t from = SIZE_MAX)
        {
            std::unique_lock<std::mutex>  guard (lock);

            from = (from != SIZE_MAX) ? from : states.empty() ? 0 : states.size() - 1;

            return changed.wait_for (guard, std::chrono::milliseconds (timeoutMs), [&] () { return std::find (states.begin() + (ptrdiff_t) (std::min) (from, states.size()), states.end(), state) != states.end(); });
        }

        bool  WaitForDone (const std::shared_ptr<LinkOperation> & operation, DWORD timeoutMs = 20000)
        {
            std::unique_lock<std::mutex>  guard (lock);

            return changed.wait_for (guard, std::chrono::milliseconds (timeoutMs), [&] () { return std::find (done.begin(), done.end(), operation) != done.end(); });
        }
    };

    struct Rig
    {
        FakeApple                          apple;
        FakeAppleFactory                   factory { apple };
        InMemoryCassoLinkFolder            folder;
        FakeDiskFileIo                     fileIo;
        Sink                               sink;
        std::unique_ptr<CassoLinkSession>  session;

        Rig()
        {
            apple.drives[0] = BuildDos33();
            apple.drives[1] = BuildProDos();
            session         = std::make_unique<CassoLinkSession> (factory, folder, fileIo, sink);
        }

        //  A boot's thread calls the session, and can be in that call after the
        //  Full Send has its result, so it ends before the session is freed.
        ~Rig()
        {
            session->Stop();
            sink.JoinBoots();
            session.reset();
        }

        //  The current program, with the stream rules.
        void  UseStreamRules()
        {
            apple.streamRules = true;
            session->SetStreamRulesVersion (LinkProgram::kProgramVersion);
        }

        void  Start (DWORD connectTimeoutMs = 10000)
        {
            CassoLinkSettings  settings;

            settings.name      = "Test";
            settings.transport = LinkTransport::Emulated;
            settings.address   = "127.0.0.1:6502";

            session->SetConnectTimeout (connectTimeoutMs);
            AssertSucceeded (session->Start (settings));
        }

        std::shared_ptr<LinkOperation>  Finish (std::shared_ptr<LinkOperation> operation)
        {
            Assert::IsTrue (sink.WaitForDone (operation), L"the operation finishes");
            return operation;
        }

        //  Cancels the next operation once, on the session's thread between two
        //  requests, at its first progress report past `percent`.
        void  CancelPast (int percent)
        {
            sink.onProgress = [this, percent, isCanceled = false] (const LinkOperation & operation) mutable
            {
                if (!isCanceled && operation.progress > percent)
                {
                    isCanceled = true;
                    session->Cancel();
                }
            };
        }

        std::vector<Byte>  Drive (int drive)
        {
            std::lock_guard<std::mutex>  guard (apple.lock);

            return apple.drives[(size_t) drive - 1];
        }
    };

    //  Faults on for a test, and off with none left armed after it, so the
    //  other tests' programs have no Fault command.
    struct FaultsEnabled
    {
        FaultsEnabled()  { LinkFaults::Enable(); }
        ~FaultsEnabled() { LinkFaults::Disable(); }
    };

    static FilePayload  Binary (Byte type, size_t length, Byte seed)
    {
        FilePayload  payload;

        payload.type           = type;
        payload.loadAddress    = 0x2000;
        payload.hasLoadAddress = true;
        payload.bytes.resize (length);

        for (size_t i = 0; i < length; i++)
        {
            payload.bytes[i] = (Byte) (seed + i * 5 + (i >> 8));
        }

        return payload;
    }

    static std::vector<Byte>  BuildDos33()
    {
        std::vector<Byte>  buffer (NibbleFormat::kImageByteSize, 0);
        std::vector<Byte>  next;

        AssertSucceeded (Dos33Skeleton::Write (buffer, 254));
        AssertSucceeded (Dos33Volume (buffer).Write (FilePath::Parse ("HELLO"), Binary (Dos33Volume::kTypeBinary, 2000, 1), next));

        return next;
    }

    static std::vector<Byte>  BuildProDos()
    {
        std::vector<Byte>  buffer (NibbleFormat::kImageByteSize, 0);
        std::vector<Byte>  next;

        AssertSucceeded (ProDosSkeleton::Write (buffer, "LINKED"));
        AssertSucceeded (ProDosVolume (buffer).Write (FilePath::Parse ("HELLO"), Binary (ProDosVolume::kTypeBinary, 2000, 2), next));

        return next;
    }

    static std::vector<std::string>  Names (const VolumeListing & listing)
    {
        std::vector<std::string>  names;

        for (const auto & entry : listing.entries)
        {
            names.push_back (entry.name);
        }

        return names;
    }




    TEST_METHOD (Start_LoadsTheProgramIntoTheShim_ThenIsReady)
    {
        Rig                rig;
        std::vector<Byte>  program;
        std::string        errors;

        rig.apple.startAsShim  = true;
        rig.apple.nakFirstPage = true;
        rig.Start();

        Assert::IsTrue (rig.sink.WaitForState (LinkState::Ready));
        Assert::AreEqual<int> (0x03, rig.session->GetDriveMap());

        AssertSucceeded (LinkProgram::AssembleProgram (program, errors));

        std::lock_guard<std::mutex>  guard (rig.apple.lock);

        Assert::IsTrue (std::equal (program.begin(), program.end(), rig.apple.loadedProgram.begin()), L"the program, page by page");
    }




    TEST_METHOD (AnAppleWhoseReadyCameEarly_IsPromptedForAnother)
    {
        Rig  rig;

        rig.apple.startAsShim    = true;
        rig.apple.readySentEarly = true;
        rig.Start();

        Assert::IsTrue (rig.sink.WaitForState (LinkState::Ready), L"Idle drew the shim's Ready");
    }




    //  A boot disk still starting when the host first prompts it, as a
    //  universal disk asking for an address is, misses that prompt and sends
    //  no Ready of its own. The line is kept open between attempts, and each
    //  attempt prompts it again; once was all it got.
    TEST_METHOD (AnAppleThatMissedThePrompt_IsPromptedAgainOnTheNextAttempt)
    {
        Rig  rig;

        rig.apple.startAsShim    = true;
        rig.apple.readySentEarly = true;
        rig.apple.promptsMissed  = 1;
        rig.apple.readyEveryMs   = 60000;
        rig.session->SetRetryInterval (100);

        //  The first attempt times out after the missed prompt. Three seconds
        //  is enough for the next attempt to load the program on a loaded
        //  machine.
        rig.Start (3000);

        Assert::IsTrue (rig.sink.WaitForState (LinkState::Ready, 20000), L"the next attempt's prompt drew the Ready");
    }




    //  An Apple that boots its disk well after the attempt starts, past the
    //  first several prompts, is prompted each second until the attempt
    //  times out, so it links within the same attempt.
    TEST_METHOD (AnAppleThatBootsLate_IsPromptedUntilTheAttemptEnds)
    {
        Rig     rig;
        size_t  waits = 0;

        rig.apple.startAsShim    = true;
        rig.apple.readySentEarly = true;
        rig.apple.promptsMissed  = 8;
        rig.apple.readyEveryMs   = 60000;
        rig.session->SetRetryInterval (100);

        rig.Start (20000);

        Assert::IsTrue (rig.sink.WaitForState (LinkState::Ready, 20000), L"a later prompt drew the Ready");

        {
            std::lock_guard<std::mutex>  guard (rig.sink.lock);

            waits = (size_t) std::count (rig.sink.states.begin(), rig.sink.states.end(), LinkState::WaitingForReady);
        }

        Assert::AreEqual ((size_t) 1, waits, L"one attempt, with no second one");
    }




    //  An Apple at Applesoft's prompt doesn't send Ready. A link started with
    //  no Bootstrap chosen probes the prompt, the Apple sends the ready
    //  byte, and it is bootstrapped and linked.
    TEST_METHOD (AnAppleAtThePrompt_IsProbed_ThenBootstrappedAndLinked)
    {
        Rig                rig;
        CassoLinkSettings  settings;

        rig.apple.startAsShim = true;
        rig.apple.atPrompt    = true;

        settings.name      = "Test";
        settings.transport = LinkTransport::Emulated;
        settings.address   = "127.0.0.1:6502";

        rig.session->SetBootstrapPause (0, 0);
        rig.session->SetConnectTimeout (1000);
        AssertSucceeded (rig.session->Start (settings));

        Assert::IsTrue   (rig.sink.WaitForState (LinkState::Ready), L"the probe found the prompt and the bootstrap linked");
        Assert::AreEqual (0, rig.apple.loaderXorFails.load());
    }




    //  A session stopped on purpose is disconnected, not an Apple that
    //  stopped answering.
    TEST_METHOD (Stop_IsReportedAsDisconnected)
    {
        Rig  rig;

        rig.Start();
        Assert::IsTrue (rig.sink.WaitForState (LinkState::Ready));

        rig.session->Stop();

        std::lock_guard<std::mutex>  guard (rig.sink.lock);

        Assert::IsFalse (rig.sink.activities.empty());
        Assert::AreEqual (std::string ("Disconnected"), rig.sink.activities.back());
    }


    //  A session stopped on purpose puts its leaving in the Apple's history.
    TEST_METHOD (Stop_AddsTheDisconnectToTheApplesHistory)
    {
        Rig   rig;
        bool  logged = false;



        rig.Start();
        Assert::IsTrue (rig.sink.WaitForState (LinkState::Ready));

        rig.session->Stop();

        {
            std::lock_guard<std::mutex>  guard (rig.apple.lock);

            //  The line is in capitals for an Apple that may have no lowercase.
            logged = std::any_of (rig.apple.logs.begin(), rig.apple.logs.end(), [] (const std::string & text) { return _stricmp (text.c_str(), "Disconnected by the PC") == 0; });
        }

        Assert::IsTrue (logged);
    }




    TEST_METHOD (Enumerate_ListsBothDrives)
    {
        Rig            rig;
        VolumeListing  dos;
        VolumeListing  prodos;

        AssertSucceeded (Dos33Volume (rig.apple.drives[0]).Enumerate (dos));
        AssertSucceeded (ProDosVolume (rig.apple.drives[1]).Enumerate (prodos));

        rig.Start();

        auto  first  = rig.Finish (rig.session->Enumerate (1, FilePath()));
        auto  second = rig.Finish (rig.session->Enumerate (2, FilePath()));

        AssertSucceeded (first->result);
        AssertSucceeded (second->result);
        Assert::IsTrue (Names (first->listing) == Names (dos));
        Assert::IsTrue (Names (second->listing) == Names (prodos));
        Assert::AreEqual (prodos.volumeName, second->listing.volumeName);
    }




    //  After a request lost on the line, the Apple is idle and sends Ready:
    //  the host sends the request again rather than waiting on those for good.
    TEST_METHOD (ALostRequest_IsSentAgain)
    {
        Rig  rig;

        rig.apple.readyEveryMs = 200;
        rig.Start();

        AssertSucceeded (rig.Finish (rig.session->Enumerate (1, FilePath()))->result);

        rig.apple.dropRequests = 1;

        auto  list = rig.Finish (rig.session->Enumerate (2, FilePath()));

        AssertSucceeded (list->result);
        Assert::AreEqual (1, rig.apple.dropped.load(), L"one request was dropped and sent again");
    }




    //  A PC that connects to an Apple left on a Full Send's screen, as after
    //  CE closes during one, sends the standard screen again until the
    //  Apple's Ready reports it drawn, so a cleared screen lost on the line
    //  doesn't leave the Apple in the Full Send.
    TEST_METHOD (AConnectToAnAppleOnAFullSendScreen_ClearsItEvenWhenTheClearIsLost)
    {
        Rig  rig;



        rig.apple.readyEveryMs   = 200;
        rig.apple.fullSendScreen = true;
        rig.apple.dropScreens    = 1;
        rig.Start();

        AssertSucceeded (rig.Finish (rig.session->Enumerate (1, FilePath()))->result);

        Assert::AreEqual (1, rig.apple.dropped.load(), L"the first cleared screen was lost");
        Assert::IsFalse (rig.apple.fullSendScreen.load(), L"the Apple left its Full Send screen");
    }




    //  With the stream rules, the cleared screen's Ready is its reply, and one
    //  lost on the line is sent again after a resync.
    TEST_METHOD (AConnectWithTheStreamRules_SendsALostClearedScreenAgain)
    {
        Rig  rig;



        rig.UseStreamRules();
        rig.apple.fullSendScreen = true;
        rig.apple.dropScreens    = 1;
        rig.Start();

        AssertSucceeded (rig.Finish (rig.session->Enumerate (1, FilePath()))->result);

        std::lock_guard<std::mutex>  guard (rig.apple.lock);

        Assert::AreEqual (1, rig.apple.dropped.load(), L"the first cleared screen was lost");
        Assert::AreEqual ((size_t) 1, rig.apple.screens.size(), L"and sent once more");
        Assert::IsTrue   (rig.apple.resyncs >= 1);
        Assert::IsFalse  (rig.apple.fullSendScreen.load());
    }




    //  With the stream rules, the end of the user's operation is one Idle
    //  without a payload, and no Ready gets an Idle.
    //  An idle link gets a resync after a while of its virtual time, which goes
    //  by at once. So both operations are queued before the session starts, and
    //  the resyncs are counted on its thread as the second one ends.
    TEST_METHOD (AnOperationWithTheStreamRules_EndsWithOneIdle)
    {
        struct CountingSink : Sink
        {
            const FakeApple  * apple   = nullptr;
            std::atomic<int>   resyncs = -1;

            void  OnStateChanged (LinkState state) override
            {
                size_t  finished = 0;



                {
                    std::lock_guard<std::mutex>  guard (lock);

                    finished = done.size();
                }

                if (state == LinkState::Ready && finished == 2 && resyncs == -1)
                {
                    resyncs = apple->resyncs.load();
                }

                Sink::OnStateChanged (state);
            }
        };

        CountingSink  sink;
        Rig           rig;



        sink.apple  = &rig.apple;
        rig.session = std::make_unique<CassoLinkSession> (rig.factory, rig.folder, rig.fileIo, sink);

        rig.UseStreamRules();
        rig.apple.startAsShim = true;

        auto  first  = rig.session->Enumerate (1, FilePath());
        auto  second = rig.session->Enumerate (2, FilePath());

        rig.Start();
        Assert::IsTrue (sink.WaitForDone (first) && sink.WaitForDone (second), L"both operations finish");
        AssertSucceeded (first->result);
        AssertSucceeded (second->result);
        Assert::IsTrue (sink.WaitForState (LinkState::Ready));
        rig.session->Stop();

        std::lock_guard<std::mutex>  guard (rig.apple.lock);

        Assert::AreEqual ((size_t) 2, (size_t) std::count_if (rig.apple.idles.begin(), rig.apple.idles.end(), [] (const std::vector<Byte> & payload) { return payload.empty(); }));
        Assert::AreEqual (0, sink.resyncs.load(), L"no reply was late");
    }




    TEST_METHOD (ALostRequestWithTheStreamRules_IsSentAgainAfterAResync)
    {
        Rig  rig;



        rig.UseStreamRules();
        rig.Start();
        AssertSucceeded (rig.Finish (rig.session->Enumerate (1, FilePath()))->result);

        rig.apple.dropRequests = 1;

        AssertSucceeded (rig.Finish (rig.session->Enumerate (2, FilePath()))->result);
        Assert::AreEqual (1, rig.apple.dropped.load());
        Assert::IsTrue   (rig.apple.resyncs >= 1);
        Assert::AreEqual (1u, rig.session->GetConnectionCount(), L"a request sent again isn't a new connection");
    }



    //  An idle program with the stream rules sends nothing, so the session
    //  sends a resync after kReplyMs of that, and the link goes on after its Ready.
    TEST_METHOD (AnIdleLinkWithTheStreamRules_StaysConnected)
    {
        static constexpr int   kResyncs = 10;
        static constexpr auto  kLimit   = std::chrono::seconds (20);

        Rig   rig;
        auto  until = std::chrono::steady_clock::now() + kLimit;



        rig.UseStreamRules();
        rig.Start();
        Assert::IsTrue (rig.sink.WaitForState (LinkState::Ready));

        while (rig.apple.resyncs < kResyncs && std::chrono::steady_clock::now() < until)
        {
            std::this_thread::yield();
        }

        Assert::IsTrue  (rig.apple.resyncs >= kResyncs);
        Assert::IsFalse (rig.sink.WaitForState (LinkState::Disconnected, 0, 0));
        Assert::AreEqual (1u, rig.session->GetConnectionCount(), L"a resync isn't a new connection");
    }




    TEST_METHOD (AnIdleLinkWithNoReadyAfterThreeResyncs_IsDisconnected)
    {
        Rig  rig;



        rig.UseStreamRules();
        rig.apple.resyncsMissed = 1000;
        rig.Start();
        Assert::IsTrue (rig.sink.WaitForState (LinkState::Ready));
        Assert::IsTrue (rig.sink.WaitForState (LinkState::Disconnected));

        Assert::IsTrue (rig.apple.resyncs   >= CassoLinkHost::kMostResyncs);
        Assert::IsTrue (rig.apple.heartbeats > 0, L"heartbeats sent don't count as the Apple's packets");
    }



    //  The Apple misses the resyncs that end its first connection, and replies
    //  to the ones after it, so the second connection lasts.
    TEST_METHOD (AnIdleLinkLostAndConnectedAgain_CountsOneMoreConnection)
    {
        static constexpr int   kResyncs = 2 * CassoLinkHost::kMostResyncs;
        static constexpr auto  kLimit   = std::chrono::seconds (20);

        Rig   rig;
        auto  until = std::chrono::steady_clock::now() + kLimit;



        rig.UseStreamRules();
        rig.apple.resyncsMissed = CassoLinkHost::kMostResyncs;
        rig.Start();
        Assert::IsTrue (rig.sink.WaitForState (LinkState::Disconnected));

        while ((rig.session->GetConnectionCount() < 2 || rig.apple.resyncs < kResyncs) && std::chrono::steady_clock::now() < until)
        {
            std::this_thread::yield();
        }

        Assert::IsTrue   (rig.apple.resyncs >= kResyncs, L"the second connection has had resyncs too");
        Assert::AreEqual (2u, rig.session->GetConnectionCount());
        Assert::AreEqual (2, rig.factory.connections.load());
    }



    static constexpr size_t  kBlockDeviceBlocks = 64;

    //  A 32K ProDOS volume with a file, as a block device's disk.
    static std::vector<Byte>  BuildBlockVolume()
    {
        std::vector<Byte>  buffer (kBlockDeviceBlocks * 512, 0);
        std::vector<Byte>  next;

        AssertSucceeded (ProDosSkeleton::Write (buffer, "BIGDISK"));
        AssertSucceeded (ProDosVolume (buffer).Write (FilePath::Parse ("HELLO"), Binary (ProDosVolume::kTypeBinary, 3000, 3), next));

        return next;
    }




    //  A block device is listed as a drive from kFirstDrive, its catalog
    //  read, a file written to it and read back, and the whole device read
    //  to an image, with the device and the block on the Apple's label.
    TEST_METHOD (ABlockDevice_IsListedBrowsedWritten_AndReadToAnImage)
    {
        static constexpr const char *  kImage = "C:\\Images\\BigDisk.po";

        Rig          rig;
        FilePayload  payload = Binary (ProDosVolume::kTypeBinary, 2500, 9);
        int          drive   = CassoLinkBlockDevices::kFirstDrive;

        rig.apple.blockDisk = BuildBlockVolume();
        rig.Start();

        AssertSucceeded (rig.Finish (rig.session->ListBlockDevices())->result);

        std::vector<CassoLinkBlockDevice>  devices = rig.session->GetBlockDevices();

        Assert::AreEqual ((size_t) 1, devices.size());
        Assert::AreEqual ((Byte) 7, devices[0].slot);
        Assert::AreEqual ((uint32_t) kBlockDeviceBlocks, devices[0].blocks);
        Assert::AreEqual (std::string ("BIGDISK"), devices[0].volume);

        auto  listing = rig.Finish (rig.session->Enumerate (drive, FilePath()));

        AssertSucceeded (listing->result);
        Assert::IsTrue  (Names (listing->listing) == std::vector<std::string> { "HELLO" });

        AssertSucceeded (rig.Finish (rig.session->WriteFile (drive, FilePath::Parse ("NEWFILE"), payload))->result);

        auto  read = rig.Finish (rig.session->ReadFile (drive, FilePath::Parse ("NEWFILE")));

        AssertSucceeded (read->result);
        Assert::IsTrue  (read->file.bytes == payload.bytes, L"the file written is read back");

        AssertSucceeded (rig.Finish (rig.session->ReadBlockDevice (drive, kImage, false))->result);

        Assert::IsTrue (rig.apple.WaitForLabel ("READ S7,D1 BLOCK 64 OF 64"), L"the label has the device and the block");
        Assert::IsTrue (rig.apple.WaitForLabel ("CATALOG S7,D1 (/BIGDISK)"), L"and the catalog's label, its volume");

        //  Writing the image back ends the job's drive: every block written,
        //  and sent, so its clock stops.
        {
            auto              write    = rig.Finish (rig.session->WriteDisk (drive, kImage, std::string(), false));
            FullSendSnapshot  snapshot = write->status->GetSnapshot();

            AssertSucceeded  (write->result);
            Assert::IsTrue   (snapshot.drives[(size_t) drive - 1].state == FullSendDiskState::Sent, L"the drive is sent");
            Assert::IsTrue   (snapshot.drives[(size_t) drive - 1].writing, L"as a write");
            Assert::AreEqual ((int) kBlockDeviceBlocks, snapshot.drives[(size_t) drive - 1].blocksRead, L"every block");
        }

        std::lock_guard<std::mutex>  guard (rig.apple.lock);

        Assert::IsTrue (rig.fileIo.files[kImage] == rig.apple.blockDisk, L"the image is the device");
    }




    //  A Sider of 20 cylinders and 4 heads with a volume of each kind: DOS 3.3
    //  volume 1, a CP/M volume of 1K blocks at track 76, ProDOS drive 1 of
    //  200 blocks at track 50 and Pascal unit 1 of 200 blocks at track 63,
    //  with no alternate tracks, so the volumes reach the end of the drive.
    static SiderDriveDescription  SmallSider()
    {
        SiderDriveDescription  drive;

        drive.cylinders           = 20;
        drive.alternateTracks     = 0;
        drive.smallDosVolumes     = 1;
        drive.prodosFirstTrack    = { 50, 0 };
        drive.prodosBlocks        = { 200, 0 };
        drive.pascalFirstTrack[0] = 63;
        drive.pascalBlocks[0]     = 200;

        drive.cpm[0].isPresent = true;
        drive.cpm[0].spt       = 64;
        drive.cpm[0].bsh       = 3;
        drive.cpm[0].blm       = 7;
        drive.cpm[0].exm       = 0;
        drive.cpm[0].dsm       = 31;
        drive.cpm[0].drm       = 63;
        drive.cpm[0].al0       = 0xC0;
        drive.cpm[0].off       = 76;

        return drive;
    }

    //  SmallSider, with the bytes outside its volumes' structures varied, so
    //  a read of the wrong block is seen.
    static std::vector<Byte>  BuildSiderDrive()
    {
        std::vector<Byte>  bytes;

        AssertSucceeded (SiderImageBuilder::Build (SmallSider(), bytes));

        for (size_t at = 2 * 512; at < bytes.size(); at++)
        {
            if (bytes[at] == SiderImageBuilder::kFillByte)
            {
                bytes[at] = (Byte) (at * 7 + (at >> 9));
            }
        }

        return bytes;
    }

    //  The session's drive for a Sider's partition, from its number.
    static int  FindPartitionDrive (const std::vector<CassoLinkBlockDevice> & devices, int partition)
    {
        for (size_t each = 0; each < devices.size(); each++)
        {
            if (devices[each].partition == partition)
            {
                return CassoLinkBlockDevices::kFirstDrive + (int) each;
            }
        }

        Assert::Fail (std::format (L"partition {} is listed", partition).c_str());

        return 0;
    }




    //  A Sider is listed once, as its whole drive with the drive's blocks
    //  and then each partition, and the slot's other unit is not listed.
    TEST_METHOD (ALinkedSider_IsListedOnceWithItsPartitions)
    {
        Rig  rig;

        rig.apple.blockDisk = BuildBlockVolume();
        rig.apple.siderDisk = BuildSiderDrive();
        rig.Start();

        AssertSucceeded (rig.Finish (rig.session->ListBlockDevices())->result);

        std::vector<CassoLinkBlockDevice>  devices = rig.session->GetBlockDevices();

        Assert::AreEqual  ((size_t) 5, devices.size(), L"the whole drive and four partitions");
        Assert::IsTrue    (devices[0].isWholeDrive);
        Assert::AreEqual  ((Byte) 0, devices[0].partition);
        Assert::AreEqual  ((Byte) 7, devices[0].slot);
        Assert::AreEqual  ((Byte) 0, devices[0].unit);
        Assert::AreEqual  (CassoLinkBlockDevice::kWholeDriveKind, devices[0].kind);
        Assert::AreEqual  ((uint32_t) (20 * 4 * 16), devices[0].blocks);
        Assert::AreEqual  ((uint32_t) (rig.apple.siderDisk.size() / 512), devices[0].blocks, L"the image's blocks");
        Assert::AreEqual  (std::string ("S7,SIDER"), CassoLinkBlockDevices::DescribeDevice (devices[0]));

        for (size_t each = 1; each < devices.size(); each++)
        {
            Assert::IsTrue   (devices[each].isWholeDrive, L"a partition is on the whole drive");
            Assert::AreEqual ((Byte) each, devices[each].partition);
        }

        Assert::AreEqual ((uint32_t) 512, devices[1].firstBlock, L"DOS 3.3 volume 1 at sector 1024");
        Assert::AreEqual ((uint32_t) 280, devices[1].blocks);
        Assert::IsTrue   (devices[1].dosSectors);
        Assert::AreEqual ((uint32_t) 76 * 16, devices[2].firstBlock, L"the CP/M volume at track 76");
        Assert::AreEqual ((uint32_t) 50 * 16, devices[3].firstBlock, L"ProDOS drive 1 at track 50");
        Assert::AreEqual ((uint32_t) 200, devices[3].blocks);
        Assert::AreEqual (std::string ("HARD1"), devices[3].volume);
        Assert::AreEqual (std::string ("S7,P3 (HARD1)"), CassoLinkBlockDevices::DescribeDevice (devices[3]));
        Assert::AreEqual ((uint32_t) 63 * 16, devices[4].firstBlock, L"Pascal unit 1 at track 63");
    }




    //  A whole drive whose sector 1 is not a Sider table is not listed, and
    //  the slot's ProDOS drive is, as before the Sider.
    TEST_METHOD (AWholeDrive_WithoutASiderTable_IsNotListed_AndTheSlotsDriveIs)
    {
        static constexpr size_t  kVtocAt = (1024 + 17 * 16) * 256;

        Rig  rig;

        rig.apple.blockDisk = BuildBlockVolume();
        rig.apple.siderDisk = BuildSiderDrive();

        std::fill_n (rig.apple.siderDisk.begin() + (ptrdiff_t) kVtocAt, 256, (Byte) 0);
        rig.Start();

        AssertSucceeded (rig.Finish (rig.session->ListBlockDevices())->result);

        std::vector<CassoLinkBlockDevice>  devices = rig.session->GetBlockDevices();

        Assert::AreEqual ((size_t) 1, devices.size());
        Assert::IsFalse  (devices[0].isWholeDrive);
        Assert::AreEqual ((Byte) 1, devices[0].unit);
        Assert::AreEqual (std::string ("BIGDISK"), devices[0].volume);
    }




    //  A file put, renamed and deleted on a partition of each kind changes
    //  only blocks of that partition, and fewer than the partition has; the
    //  file read back is the one put.
    TEST_METHOD (FilesOnEachKindOfPartition_ChangeOnlyTheBlocksTouched)
    {
        struct Case
        {
            int          partition;
            Byte         type;
            const char * name;
            const char * newName;
        };

        static constexpr Case  kCases[] =
        {
            { 1, Dos33Volume::kTypeBinary,   "LINKED",   "RENAMED"   },
            { 2, 0,                          "DATA.BIN", "OTHER.BIN" },
            { 3, ProDosVolume::kTypeBinary,  "LINKED",   "RENAMED"   },
            { 4, PascalVolume::kKindData,    "NEW.DATA", "OLD.DATA"  },
        };

        Rig  rig;

        rig.apple.siderDisk = BuildSiderDrive();
        rig.Start();

        AssertSucceeded (rig.Finish (rig.session->ListBlockDevices())->result);

        std::vector<CassoLinkBlockDevice>  devices = rig.session->GetBlockDevices();

        for (const Case & each : kCases)
        {
            int                     drive   = FindPartitionDrive (devices, each.partition);
            CassoLinkBlockDevice    device  = devices[(size_t) (drive - CassoLinkBlockDevices::kFirstDrive)];
            FilePayload             payload = Binary (each.type, 1500, (Byte) each.partition);
            std::wstring            what    = std::format (L"partition {} ({} at {}, {})", each.partition, device.blocks, device.firstBlock, TextEncoding::NarrowToWide (device.device));

            auto  check = [&] (const std::vector<Byte> & before, int written, const wchar_t * step)
            {
                std::lock_guard<std::mutex>  guard (rig.apple.lock);
                size_t                       changed = 0;

                for (size_t block = 0; block < before.size() / 512; block++)
                {
                    bool  same = std::equal (before.begin() + (ptrdiff_t) (block * 512), before.begin() + (ptrdiff_t) ((block + 1) * 512),
                                             rig.apple.siderDisk.begin() + (ptrdiff_t) (block * 512));

                    if (!same)
                    {
                        Assert::IsTrue (block >= device.firstBlock && block < device.firstBlock + device.blocks, std::format (L"{}, {}: block {} is the partition's", what, step, block).c_str());
                        changed++;
                    }
                }

                Assert::IsTrue (changed > 0, std::format (L"{}, {}: a block changed", what, step).c_str());
                Assert::IsTrue (written - (int) changed >= 0 && written < (int) device.blocks / 4, std::format (L"{}, {}: {} blocks written", what, step, written).c_str());
            };

            auto  run = [&] (std::shared_ptr<LinkOperation> operation, const wchar_t * step)
            {
                rig.Finish (operation);
                Assert::IsTrue (SUCCEEDED (operation->result), std::format (L"{}, {}: {:08x} {}", what, step, (uint32_t) operation->result, TextEncoding::NarrowToWide (operation->message)).c_str());
            };

            std::vector<Byte>  before  = rig.apple.siderDisk;
            int                mark    = rig.apple.blocksWritten;

            run (rig.session->Enumerate (drive, FilePath()), L"catalog");
            run (rig.session->WriteFile (drive, FilePath::Parse (each.name), payload), L"put");
            check (before, rig.apple.blocksWritten - mark, L"put");

            auto  read = rig.Finish (rig.session->ReadFile (drive, FilePath::Parse (each.name)));

            AssertSucceeded (read->result);
            Assert::IsTrue  (std::equal (payload.bytes.begin(), payload.bytes.end(), read->file.bytes.begin()), std::format (L"{}: the file read back", what).c_str());

            before = rig.apple.siderDisk;
            mark   = rig.apple.blocksWritten;
            run (rig.session->Rename (drive, FilePath::Parse (each.name), each.newName), L"rename");
            check (before, rig.apple.blocksWritten - mark, L"rename");

            before = rig.apple.siderDisk;
            mark   = rig.apple.blocksWritten;
            run (rig.session->Delete (drive, FilePath::Parse (each.newName)), L"delete");
            check (before, rig.apple.blocksWritten - mark, L"delete");
        }
    }




    //  A put on a drive whose request is lost on the line: its result, and
    //  whether the drive's bytes changed.
    static void  PutWithALostRequest (bool onSider, HRESULT & outResult, bool & outChanged)
    {
        Rig                rig;
        FilePayload        payload = Binary (ProDosVolume::kTypeBinary, 2500, 4);
        int                drive   = CassoLinkBlockDevices::kFirstDrive;
        std::vector<Byte>  before;

        rig.apple.readyEveryMs = 200;
        rig.apple.blockDisk    = onSider ? std::vector<Byte>() : BuildBlockVolume();
        rig.apple.siderDisk    = onSider ? BuildSiderDrive() : std::vector<Byte>();
        rig.Start();

        AssertSucceeded (rig.Finish (rig.session->ListBlockDevices())->result);

        drive = onSider ? FindPartitionDrive (rig.session->GetBlockDevices(), 3) : drive;

        AssertSucceeded (rig.Finish (rig.session->Enumerate (drive, FilePath()))->result);

        before                 = onSider ? rig.apple.siderDisk : rig.apple.blockDisk;
        rig.apple.dropRequests = 1;
        outResult              = rig.Finish (rig.session->WriteFile (drive, FilePath::Parse ("LINKED"), payload))->result;
        outChanged             = before != (onSider ? rig.apple.siderDisk : rig.apple.blockDisk);

        Assert::AreEqual (1, rig.apple.dropped.load(), L"a request was lost");

        //  The link is usable after it, and the put made again succeeds.
        AssertSucceeded (rig.Finish (rig.session->ListBlockDevices())->result);
        AssertSucceeded (rig.Finish (rig.session->Enumerate (drive, FilePath()))->result);
        AssertSucceeded (rig.Finish (rig.session->WriteFile (drive, FilePath::Parse ("LINKED"), payload))->result);

        auto  read = rig.Finish (rig.session->ReadFile (drive, FilePath::Parse ("LINKED")));

        AssertSucceeded (read->result);
        Assert::IsTrue  (read->file.bytes == payload.bytes, L"the file put again");
    }




    //  A request lost on the line during a put on a Sider's partition has
    //  the result it has on any other linked block device, and a failed put
    //  leaves the drive as it was.
    TEST_METHOD (ALostRequest_DuringAPutOnAPartition_IsHandledAsOnOtherDrives)
    {
        HRESULT  device         = S_OK;
        HRESULT  partition      = S_OK;
        bool     deviceChanged  = false;
        bool     sider          = false;

        PutWithALostRequest (false, device,    deviceChanged);
        PutWithALostRequest (true,  partition, sider);

        Assert::AreEqual ((long) device, (long) partition, L"the result a block device has");
        Assert::IsTrue   (SUCCEEDED (partition) || !sider, L"a failed put changes nothing");
    }



    //  A drive with no Sider table has no blocks, and with a ProDOS drive in
    //  its slot it isn't listed.
    TEST_METHOD (ASidersWholeDrive_WithNoBlocks_IsNotListed)
    {
        Rig  rig;

        rig.apple.blockDisk = BuildBlockVolume();
        rig.apple.siderDisk.assign (BuildSiderDrive().size(), 0);
        rig.Start();

        AssertSucceeded (rig.Finish (rig.session->ListBlockDevices())->result);

        std::vector<CassoLinkBlockDevice>  devices = rig.session->GetBlockDevices();

        Assert::AreEqual ((size_t) 1, devices.size());
        Assert::IsFalse  (devices[0].isWholeDrive);
    }




    //  The whole drive read to an image has the drive's bytes: its first
    //  block, a block in the middle and its last.
    TEST_METHOD (ASidersWholeDrive_ReadsToTheDrivesBytes)
    {
        static constexpr const char *  kImage = "C:\\Images\\Sider.raw";

        Rig     rig;
        int     drive  = CassoLinkBlockDevices::kFirstDrive;
        size_t  blocks = 0;

        rig.apple.blockDisk = BuildBlockVolume();
        rig.apple.siderDisk = BuildSiderDrive();
        blocks              = rig.apple.siderDisk.size() / 512;
        rig.Start();

        AssertSucceeded (rig.Finish (rig.session->ListBlockDevices())->result);
        AssertSucceeded (rig.Finish (rig.session->ReadBlockDevice (drive, kImage, false))->result);

        Assert::IsTrue (rig.apple.WaitForLabel (std::format ("READ S7,SIDER BLOCK {} OF {}", blocks, blocks)), L"the label has the drive");

        std::lock_guard<std::mutex>  guard (rig.apple.lock);
        const std::vector<Byte>    & image = rig.fileIo.files[kImage];

        Assert::AreEqual (rig.apple.siderDisk.size(), image.size());

        for (size_t block : { (size_t) 0, blocks / 2, blocks - 1 })
        {
            Assert::IsTrue (std::equal (image.begin() + (ptrdiff_t) (block * 512), image.begin() + (ptrdiff_t) ((block + 1) * 512), rig.apple.siderDisk.begin() + (ptrdiff_t) (block * 512)),
                            std::format (L"block {}", block).c_str());
        }

        Assert::IsTrue (image == rig.apple.siderDisk, L"the image is the drive");
    }




    //  A whole-drive pull cut short by a request lost on the line continues
    //  from its record, and the image is the drive.
    TEST_METHOD (AWholeDrivePull_CutShortByTheLine_ContinuesToTheDrive)
    {
        static constexpr const char *  kImage = "C:\\Images\\Sider.raw";

        Rig      rig;
        int      drive = CassoLinkBlockDevices::kFirstDrive;
        HRESULT  first = S_OK;

        rig.apple.siderDisk = BuildSiderDrive();
        rig.Start();

        AssertSucceeded (rig.Finish (rig.session->ListBlockDevices())->result);

        rig.apple.dropRequests = 1;
        first                  = rig.Finish (rig.session->ReadBlockDevice (drive, kImage, false))->result;

        Assert::AreEqual (1, rig.apple.dropped.load(), L"a request was lost");

        if (FAILED (first))
        {
            AssertSucceeded (rig.Finish (rig.session->ListBlockDevices())->result);
            AssertSucceeded (rig.Finish (rig.session->ReadBlockDevice (drive, kImage, true))->result);
        }

        std::lock_guard<std::mutex>  guard (rig.apple.lock);

        Assert::IsTrue (rig.fileIo.files[kImage] == rig.apple.siderDisk, L"the image is the drive");
    }




    //  A DOS 3.3 partition is pulled as a DOS-order disk image, and a ProDOS
    //  partition as a ProDOS-order image, each the partition's bytes.
    TEST_METHOD (APartitionPull_IsAnImageOfItsFileSystem)
    {
        Rig  rig;

        rig.apple.siderDisk = BuildSiderDrive();
        rig.Start();

        AssertSucceeded (rig.Finish (rig.session->ListBlockDevices())->result);

        std::vector<CassoLinkBlockDevice>  devices = rig.session->GetBlockDevices();

        for (int partition : { 1, 3 })
        {
            int                          drive  = FindPartitionDrive (devices, partition);
            const CassoLinkBlockDevice & device = devices[(size_t) (drive - CassoLinkBlockDevices::kFirstDrive)];
            std::string                  image  = std::format ("C:\\Images\\P{}.img", partition);
            VolumeListing                listing;

            AssertSucceeded (rig.Finish (rig.session->ReadBlockDevice (drive, image, false))->result);

            std::lock_guard<std::mutex>  guard (rig.apple.lock);
            const std::vector<Byte>    & bytes = rig.fileIo.files[image];
            auto                         from  = rig.apple.siderDisk.begin() + (ptrdiff_t) ((size_t) device.firstBlock * 512);

            Assert::AreEqual ((size_t) device.blocks * 512, bytes.size());
            Assert::IsTrue   (std::equal (bytes.begin(), bytes.end(), from), std::format (L"partition {} is the drive's bytes", partition).c_str());

            if (partition == 1)
            {
                Assert::IsTrue (device.dosSectors);
                AssertSucceeded (Dos33Volume (bytes).Enumerate (listing));
            }
            else
            {
                Assert::IsFalse (device.dosSectors);
                AssertSucceeded (ProDosVolume (bytes).Enumerate (listing));
            }
        }
    }




    //  A push to a partition of an image of another size is declined with
    //  both sizes, and the drive isn't written.
    TEST_METHOD (APartitionPush_OfAnotherSize_IsDeclinedWithBothSizes)
    {
        static constexpr const char *  kImage = "C:\\Images\\small.po";

        Rig                rig;
        std::vector<Byte>  before;
        std::vector<Byte>  image (ProDosSkeleton::kTotalBlocks * 512, 0);
        int                drive = 0;

        rig.apple.siderDisk = BuildSiderDrive();
        before              = rig.apple.siderDisk;
        rig.Start();

        AssertSucceeded (rig.Finish (rig.session->ListBlockDevices())->result);

        drive = FindPartitionDrive (rig.session->GetBlockDevices(), 3);

        AssertSucceeded (ProDosSkeleton::Write (image, "SMALL"));

        rig.fileIo.files[kImage]  = image;
        rig.fileIo.stamps[kImage] = FileStamp { image.size(), 1 };

        auto  push = rig.Finish (rig.session->WriteBlockDevice (drive, kImage, false));

        Assert::IsTrue (FAILED (push->result));
        Assert::IsTrue (push->message.find ("small.po is 140 KB") != std::string::npos && push->message.find ("100 KB") != std::string::npos, TextEncoding::NarrowToWide (push->message).c_str());

        std::lock_guard<std::mutex>  guard (rig.apple.lock);

        Assert::IsTrue (rig.apple.siderDisk == before, L"the drive isn't written");
    }




    //  A whole-drive push is declined when the image's size differs from the
    //  drive's, or its cylinders and heads in sector 1 differ.
    TEST_METHOD (AWholeDrivePush_IsDeclined_WhenItsSizeOrDriveParametersDiffer)
    {
        static constexpr const char *  kImage = "C:\\Images\\Sider.raw";

        Rig                rig;
        std::vector<Byte>  before;
        std::vector<Byte>  other;
        int                drive = CassoLinkBlockDevices::kFirstDrive;

        rig.apple.siderDisk = BuildSiderDrive();
        before              = rig.apple.siderDisk;
        rig.Start();

        AssertSucceeded (rig.Finish (rig.session->ListBlockDevices())->result);

        other = before;
        other.resize (other.size() - 512);
        rig.fileIo.files[kImage]  = other;
        rig.fileIo.stamps[kImage] = FileStamp { other.size(), 1 };

        auto  bySize = rig.Finish (rig.session->WriteBlockDevice (drive, kImage, false));

        Assert::IsTrue (FAILED (bySize->result));
        Assert::IsTrue (bySize->message.find ("The disk image size must match the drive size.") != std::string::npos, TextEncoding::NarrowToWide (bySize->message).c_str());

        other         = before;
        other[0x11B] ^= 0x01;
        rig.fileIo.files[kImage]  = other;
        rig.fileIo.stamps[kImage] = FileStamp { other.size(), 2 };

        auto  byTable = rig.Finish (rig.session->WriteBlockDevice (drive, kImage, false));

        Assert::IsTrue (FAILED (byTable->result));
        Assert::IsTrue (byTable->message.find ("The drive parameters must match.") != std::string::npos, TextEncoding::NarrowToWide (byTable->message).c_str());

        std::lock_guard<std::mutex>  guard (rig.apple.lock);

        Assert::IsTrue (rig.apple.siderDisk == before, L"the drive isn't written");
    }




    //  A whole-drive push of an image of the drive's size and parameters
    //  writes the drive.
    TEST_METHOD (AWholeDrivePush_OfAMatchingImage_WritesTheDrive)
    {
        static constexpr const char *  kImage = "C:\\Images\\Sider.raw";

        Rig                rig;
        std::vector<Byte>  image;
        int                drive = CassoLinkBlockDevices::kFirstDrive;

        rig.apple.siderDisk = BuildSiderDrive();
        image               = rig.apple.siderDisk;
        rig.Start();

        AssertSucceeded (rig.Finish (rig.session->ListBlockDevices())->result);

        std::fill (image.end() - 4096, image.end(), (Byte) 0x5A);
        rig.fileIo.files[kImage]  = image;
        rig.fileIo.stamps[kImage] = FileStamp { image.size(), 1 };

        AssertSucceeded (rig.Finish (rig.session->WriteBlockDevice (drive, kImage, false))->result);

        std::lock_guard<std::mutex>  guard (rig.apple.lock);

        Assert::IsTrue (rig.apple.siderDisk == image, L"the drive is the image");
    }




    //  A blank drive, with no Sider table and no ProDOS drive in its slot,
    //  is listed as the whole drive with no partitions, at the size its
    //  controller reads. A whole-drive image of that size is pushed onto it,
    //  and one of another size is declined.
    TEST_METHOD (ABlankSider_IsListedWithNoPartitions_AndTakesAWholeDrivePush)
    {
        static constexpr const char *  kImage = "C:\\Images\\Sider.raw";

        Rig                rig;
        std::vector<Byte>  image  = BuildSiderDrive();
        std::vector<Byte>  other  = image;
        int                drive  = CassoLinkBlockDevices::kFirstDrive;

        rig.apple.siderDisk.assign (image.size(), 0);
        rig.Start();

        AssertSucceeded (rig.Finish (rig.session->ListBlockDevices())->result);

        std::vector<CassoLinkBlockDevice>  devices = rig.session->GetBlockDevices();

        Assert::AreEqual ((size_t) 1, devices.size(), L"the whole drive alone");
        Assert::IsTrue   (devices[0].isWholeDrive);
        Assert::AreEqual ((Byte) 0, devices[0].partition);
        Assert::AreEqual ((uint32_t) (image.size() / 512), devices[0].blocks, L"the blocks the controller reads");

        other.resize (other.size() - 512);
        rig.fileIo.files[kImage]  = other;
        rig.fileIo.stamps[kImage] = FileStamp { other.size(), 1 };

        auto  bySize = rig.Finish (rig.session->WriteBlockDevice (drive, kImage, false));

        Assert::IsTrue (FAILED (bySize->result));
        Assert::IsTrue (bySize->message.find ("The disk image size must match the drive size.") != std::string::npos, TextEncoding::NarrowToWide (bySize->message).c_str());

        rig.fileIo.files[kImage]  = image;
        rig.fileIo.stamps[kImage] = FileStamp { image.size(), 2 };

        AssertSucceeded (rig.Finish (rig.session->WriteBlockDevice (drive, kImage, false))->result);

        std::lock_guard<std::mutex>  guard (rig.apple.lock);

        Assert::IsTrue (rig.apple.siderDisk == image, L"the drive is the image");
    }




    //  A whole-drive pull goes on past blocks the controller fails. The image
    //  has zeros in them and the drive's bytes elsewhere, and the message
    //  lists the unread sectors, two a block.
    TEST_METHOD (AWholeDrivePull_GoesOnPastFailedSectors_AndListsThem)
    {
        static constexpr const char *  kImage = "C:\\Images\\Sider.raw";

        Rig                rig;
        int                drive    = CassoLinkBlockDevices::kFirstDrive;
        std::vector<Byte>  expected;

        rig.apple.siderDisk      = BuildSiderDrive();
        rig.apple.siderBadBlocks = { 40, 41, 300 };
        expected                 = rig.apple.siderDisk;

        for (uint32_t block : rig.apple.siderBadBlocks)
        {
            std::fill_n (expected.begin() + (ptrdiff_t) (block * 512), 512, (Byte) 0);
        }

        rig.Start();

        AssertSucceeded (rig.Finish (rig.session->ListBlockDevices())->result);

        auto  pull = rig.Finish (rig.session->ReadBlockDevice (drive, kImage, false));

        AssertSucceeded (pull->result);
        Assert::AreEqual (std::string ("Sider.raw was created, but these sectors couldn't be read and are zeros in the image: 80-83, 600-601."), pull->message);

        std::lock_guard<std::mutex>  guard (rig.apple.lock);

        Assert::IsTrue (rig.fileIo.files[kImage] == expected, L"zeros in the failed blocks, the drive's bytes elsewhere");
    }




    //  A partition's unread sectors are the drive's, from the partition's
    //  first block, and past the most runs listed the rest are counted.
    TEST_METHOD (UnreadSectors_AreTheDrivesSectors_AndPastTheMostRunsCounted)
    {
        CassoLinkBlockDevice   device;
        std::vector<uint32_t>  blocks;
        std::string            text;

        device.isWholeDrive = true;
        device.partition    = 3;
        device.firstBlock   = 800;

        Assert::AreEqual (std::string ("P3.po was created, but these sectors couldn't be read and are zeros in the image: 1600-1601, 1610-1611."),
                          CassoLinkBlockDevices::DescribeUnreadSectors (device, "P3.po", { 0, 5 }));

        for (uint32_t block = 0; block < 25; block++)
        {
            blocks.push_back (block * 10);
        }

        text = CassoLinkBlockDevices::DescribeUnreadSectors (device, "P3.po", blocks);

        Assert::IsTrue (text.ends_with ("1980-1981, and 10 more."), TextEncoding::NarrowToWide (text).c_str());
    }




    //  A 140K ProDOS volume with a file, in the device's block order, as an
    //  Apple ///'s drive has it.
    static std::vector<Byte>  BuildAppleIIIVolume()
    {
        std::vector<Byte>  dos (ProDosSkeleton::kTotalBlocks * 512, 0);
        std::vector<Byte>  next;
        std::vector<Byte>  blocks (dos.size(), 0);

        AssertSucceeded (ProDosSkeleton::Write (dos, "BIGDISK"));
        AssertSucceeded (ProDosVolume (dos).Write (FilePath::Parse ("HELLO"), Binary (ProDosVolume::kTypeBinary, 3000, 3), next));

        for (int block = 0; block < ProDosSkeleton::kTotalBlocks; block++)
        {
            for (size_t at = 0; at < 512; at++)
            {
                blocks[(size_t) block * 512 + at] = next[ProDosSkeleton::GetBlockByteOffset (block, at)];
            }
        }

        return blocks;
    }




    //  An Apple /// running the SOS program: the model is the Apple ///, its
    //  140K drive is listed by its SOS name with no block module sent, and it
    //  is browsed, written and read to an image as an Apple II's is.
    TEST_METHOD (AnAppleIII_ListsItsDevicesBySosName_AndWorksAsAnAppleIIs)
    {
        static constexpr const char *  kImage = "C:\\Images\\D1.po";

        Rig                rig;
        CassoLinkSettings  settings;
        FilePayload        payload = Binary (ProDosVolume::kTypeBinary, 2500, 9);
        int                drive   = CassoLinkBlockDevices::kFirstDrive;

        settings.name      = "Test";
        settings.transport = LinkTransport::Emulated;
        settings.address   = "127.0.0.1:6502";
        settings.baud      = 9600;

        rig.apple.appleIII  = true;
        rig.apple.blockDisk = BuildAppleIIIVolume();
        rig.session->SetConnectTimeout (10000);
        AssertSucceeded (rig.session->Start (settings));

        AssertSucceeded (rig.Finish (rig.session->ListBlockDevices())->result);

        std::vector<CassoLinkBlockDevice>  devices = rig.session->GetBlockDevices();

        Assert::AreEqual (std::wstring (L"Apple ///"), rig.session->GetModelName());
        Assert::AreEqual ((size_t) 1, devices.size());
        Assert::AreEqual (std::string (".D1"), devices[0].device);
        Assert::AreEqual (std::string ("BIGDISK"), devices[0].volume);
        Assert::AreEqual ((Byte) 1, devices[0].slot, L"the SOS device's number");

        auto  listing = rig.Finish (rig.session->Enumerate (drive, FilePath()));

        AssertSucceeded (listing->result);
        Assert::IsTrue  (Names (listing->listing) == std::vector<std::string> { "HELLO" });

        AssertSucceeded (rig.Finish (rig.session->WriteFile (drive, FilePath::Parse ("NEWFILE"), payload))->result);

        auto  read = rig.Finish (rig.session->ReadFile (drive, FilePath::Parse ("NEWFILE")));

        AssertSucceeded (read->result);
        Assert::IsTrue  (read->file.bytes == payload.bytes, L"the file written is read back");

        AssertSucceeded (rig.Finish (rig.session->ReadBlockDevice (drive, kImage, false))->result);

        std::lock_guard<std::mutex>  guard (rig.apple.lock);

        Assert::IsTrue (rig.fileIo.files[kImage] == rig.apple.blockDisk, L"the image is the device");
        Assert::AreEqual (0, rig.apple.moduleChunks.load(), L"the block requests are the SOS program's, so no module is sent");
        Assert::IsTrue (std::find (rig.apple.labels.begin(), rig.apple.labels.end(), "CATALOG .D1 (/BIGDISK)") != rig.apple.labels.end(), L"the label has the device's SOS name");
    }




    TEST_METHOD (WriteFile_ThenReadFile_OnBothDrives)
    {
        Rig          rig;
        FilePayload  dosFile    = Binary (Dos33Volume::kTypeBinary, 1500, 7);
        FilePayload  prodosFile = Binary (ProDosVolume::kTypeBinary, 1500, 8);

        rig.Start();

        for (int drive : { 1, 2 })
        {
            std::vector<Byte>  before   = rig.Drive (drive);
            std::vector<Byte>  expected;
            FilePayload      & payload  = drive == 1 ? dosFile : prodosFile;

            if (drive == 1)
            {
                AssertSucceeded (Dos33Volume (before).Write (FilePath::Parse ("NEWFILE"), payload, expected));
            }
            else
            {
                AssertSucceeded (ProDosVolume (before).Write (FilePath::Parse ("NEWFILE"), payload, expected));
            }

            AssertSucceeded (rig.Finish (rig.session->Enumerate (drive, FilePath()))->result);
            AssertSucceeded (rig.Finish (rig.session->WriteFile (drive, FilePath::Parse ("NEWFILE"), payload))->result);
            Assert::IsTrue (rig.Drive (drive) == expected, L"the drive has the volume the write makes");

            auto  read = rig.Finish (rig.session->ReadFile (drive, FilePath::Parse ("NEWFILE")));

            AssertSucceeded (read->result);
            Assert::IsTrue (read->file.bytes == payload.bytes);
        }
    }



    //  A catalog read is a check the PC reports itself, so its requests are
    //  marked and no error is drawn on the Apple for them. A file's read is the
    //  user's, and its requests are not marked.
    TEST_METHOD (Enumerate_MarksItsReadsQuiet_AndReadFileDoesNot)
    {
        Rig          rig;
        FilePayload  payload = Binary (Dos33Volume::kTypeBinary, 1500, 7);

        rig.Start();

        rig.apple.quietReads = 0;
        rig.apple.plainReads = 0;

        AssertSucceeded (rig.Finish (rig.session->Enumerate (1, FilePath()))->result);
        Assert::IsTrue   (rig.apple.quietReads > 0, L"the catalog is read");
        Assert::AreEqual (0, (int) rig.apple.plainReads, L"and only by marked requests");

        AssertSucceeded (rig.Finish (rig.session->WriteFile (1, FilePath::Parse ("NEWFILE"), payload))->result);

        rig.apple.quietReads = 0;
        rig.apple.plainReads = 0;

        AssertSucceeded (rig.Finish (rig.session->ReadFile (1, FilePath::Parse ("NEWFILE")))->result);
        Assert::IsTrue   (rig.apple.plainReads > 0, L"a file's read is the user's");
        Assert::AreEqual (0, (int) rig.apple.quietReads, L"and none of its requests are marked");
    }




    TEST_METHOD (DeleteRenameAndMakeDirectory_OnProDos)
    {
        Rig                rig;
        std::vector<Byte>  expected = rig.apple.drives[1];
        std::vector<Byte>  next;

        AssertSucceeded (ProDosVolume (expected).CreateDirectory (FilePath::Parse ("STUFF"), next));
        expected = next;
        AssertSucceeded (ProDosVolume (expected).Rename (FilePath::Parse ("HELLO"), "GREETING", next));
        expected = next;
        AssertSucceeded (ProDosVolume (expected).Delete (FilePath::Parse ("GREETING"), next));
        expected = next;

        rig.Start();

        AssertSucceeded (rig.Finish (rig.session->MakeDirectory (2, FilePath::Parse ("STUFF")))->result);
        AssertSucceeded (rig.Finish (rig.session->Rename (2, FilePath::Parse ("HELLO"), "GREETING"))->result);
        AssertSucceeded (rig.Finish (rig.session->Delete (2, FilePath::Parse ("GREETING")))->result);

        Assert::IsTrue (rig.Drive (2) == expected);
    }




    //  The link writes the same sectors a local change would.
    TEST_METHOD (SetAttributes_OnProDos)
    {
        Rig                rig;
        std::vector<Byte>  expected = rig.apple.drives[1];
        std::vector<Byte>  next;
        FileAttributes     attributes;

        attributes.type       = ProDosVolume::kTypeBinary;
        attributes.auxType    = 0x0803;
        attributes.access     = FilePayload::kAccessLocked;
        attributes.hasType    = true;
        attributes.hasAuxType = true;
        attributes.hasAccess  = true;

        AssertSucceeded (ProDosVolume (expected).SetAttributes (FilePath::Parse ("HELLO"), attributes, next));
        expected = next;

        rig.Start();

        AssertSucceeded (rig.Finish (rig.session->SetAttributes (2, FilePath::Parse ("HELLO"), attributes))->result);

        Assert::IsTrue (rig.Drive (2) == expected);
    }




    TEST_METHOD (AWrite_ToADiskChangedSinceItsListing_Fails)
    {
        Rig                rig;
        std::vector<Byte>  changed;

        rig.Start();

        AssertSucceeded (rig.Finish (rig.session->Enumerate (1, FilePath()))->result);

        AssertSucceeded (Dos33Volume (rig.apple.drives[0]).Write (FilePath::Parse ("ELSEWHERE"), Binary (Dos33Volume::kTypeBinary, 300, 4), changed));

        {
            std::lock_guard<std::mutex>  guard (rig.apple.lock);

            rig.apple.drives[0] = changed;
        }

        auto  write = rig.Finish (rig.session->WriteFile (1, FilePath::Parse ("NEWFILE"), Binary (Dos33Volume::kTypeBinary, 300, 5)));

        Assert::AreEqual (HRESULT_FROM_WIN32 (ERROR_MEDIA_CHANGED), write->result);
        Assert::IsFalse (write->message.empty());
        Assert::IsTrue (rig.Drive (1) == changed, L"nothing written");
    }




    TEST_METHOD (APascalDisk_ListsReadsAndWrites)
    {
        Rig                rig;
        std::vector<Byte>  disk (NibbleFormat::kImageByteSize, 0);
        std::vector<Byte>  expected;
        FilePayload        payload = Binary (PascalVolume::kKindData, 1500, 7);
        const char         name[]  = "LINKED";

        disk[ProDosSkeleton::GetBlockByteOffset (2, 2)]  = 6;
        disk[ProDosSkeleton::GetBlockByteOffset (2, 6)]  = (Byte) strlen (name);
        disk[ProDosSkeleton::GetBlockByteOffset (2, 14)] = 24;
        disk[ProDosSkeleton::GetBlockByteOffset (2, 15)] = 1;

        for (size_t i = 0; i < strlen (name); i++)
        {
            disk[ProDosSkeleton::GetBlockByteOffset (2, 7 + i)] = (Byte) name[i];
        }

        rig.apple.drives[0] = disk;
        rig.Start();

        auto  list = rig.Finish (rig.session->Enumerate (1, FilePath()));

        AssertSucceeded (list->result);
        Assert::IsTrue (list->volumeKind == VolumeKind::Pascal);
        Assert::AreEqual (std::string ("LINKED"), list->listing.volumeName);

        AssertSucceeded (PascalVolume (disk).Write (FilePath::Parse ("NEW.DATA"), payload, expected));
        AssertSucceeded (rig.Finish (rig.session->WriteFile (1, FilePath::Parse ("NEW.DATA"), payload))->result);
        Assert::IsTrue (rig.Drive (1) == expected);

        auto  read = rig.Finish (rig.session->ReadFile (1, FilePath::Parse ("NEW.DATA")));

        AssertSucceeded (read->result);
        Assert::IsTrue (read->file.bytes == payload.bytes);

        AssertSucceeded (rig.Finish (rig.session->Rename (1, FilePath::Parse ("NEW.DATA"), "OLD.DATA"))->result);
        AssertSucceeded (rig.Finish (rig.session->Delete (1, FilePath::Parse ("OLD.DATA")))->result);
        Assert::AreEqual ((size_t) 0, rig.Finish (rig.session->Enumerate (1, FilePath()))->listing.entries.size());
    }




    TEST_METHOD (ADamagedCpmDisk_NeedsAChoice_UntilAnotherDiskIsInTheDrive)
    {
        Rig                rig;
        std::vector<Byte>  disk (NibbleFormat::kImageByteSize, CpmVolume::kFree);
        std::vector<Byte>  expected;
        FilePayload        payload = Binary (0, 2000, 3);

        //  One slot that isn't an entry, so detection doesn't find it empty.
        disk[CpmVolume::GetSectorOffset (1, 3) + 224] = 0x7F;

        rig.apple.drives[1] = disk;
        rig.Start();

        Assert::AreEqual (HRESULT_FROM_WIN32 (ERROR_UNRECOGNIZED_VOLUME), rig.Finish (rig.session->Enumerate (2, FilePath()))->result);

        rig.session->SetChosenKind (2, VolumeKind::Cpm);

        auto  list = rig.Finish (rig.session->Enumerate (2, FilePath()));

        AssertSucceeded (list->result);
        Assert::IsTrue (list->volumeKind == VolumeKind::Cpm);
        Assert::AreEqual ((uint32_t) 126, list->listing.freeUnits);

        AssertSucceeded (CpmVolume (disk).Write (FilePath::Parse ("A.COM"), payload, expected));
        AssertSucceeded (rig.Finish (rig.session->WriteFile (2, FilePath::Parse ("A.COM"), payload))->result);
        Assert::IsTrue (rig.Drive (2) == expected);

        auto  read = rig.Finish (rig.session->ReadFile (2, FilePath::Parse ("A.COM")));

        AssertSucceeded (read->result);
        Assert::IsTrue (std::equal (payload.bytes.begin(), payload.bytes.end(), read->file.bytes.begin()));

        {
            std::lock_guard<std::mutex>  guard (rig.apple.lock);

            rig.apple.drives[1] = BuildProDos();
        }

        auto  changed = rig.Finish (rig.session->Enumerate (2, FilePath()));

        AssertSucceeded (changed->result);
        Assert::IsTrue (changed->volumeKind == VolumeKind::ProDos);
        Assert::IsTrue (rig.session->GetChosenKind (2) == VolumeKind::Unknown, L"the choice was for the other disk");
    }




    //  A disk with no recognized file system, as the CassoLink disk is, then
    //  a ProDOS disk put in its place: the next listing is the ProDOS disk's,
    //  not the first disk's error again.
    TEST_METHOD (AnUnrecognizedDisk_ThenAnotherInItsPlace_ListsTheOther)
    {
        Rig  rig;

        rig.apple.drives[1] = std::vector<Byte> (NibbleFormat::kImageByteSize, 0x5A);
        rig.Start();

        Assert::AreEqual (HRESULT_FROM_WIN32 (ERROR_UNRECOGNIZED_VOLUME), rig.Finish (rig.session->Enumerate (2, FilePath()))->result);

        {
            std::lock_guard<std::mutex>  guard (rig.apple.lock);

            rig.apple.drives[1] = BuildProDos();
        }

        auto  changed = rig.Finish (rig.session->Enumerate (2, FilePath()));

        AssertSucceeded (changed->result);
        Assert::IsTrue (changed->volumeKind == VolumeKind::ProDos);
    }




    TEST_METHOD (AWriteProtectedDisk_FailsTheWrite)
    {
        Rig  rig;

        rig.apple.writeProtected[0] = true;
        rig.Start();

        auto  write = rig.Finish (rig.session->WriteFile (1, FilePath::Parse ("NEWFILE"), Binary (Dos33Volume::kTypeBinary, 300, 5)));

        Assert::AreEqual (HRESULT_FROM_WIN32 (ERROR_WRITE_PROTECT), write->result);
        Assert::IsTrue (write->state == LinkOperationState::Failed);
    }




    TEST_METHOD (Operations_RunOneAtATime_InOrder)
    {
        Rig  rig;

        rig.Start();

        auto  a = rig.session->Enumerate (1, FilePath());
        auto  b = rig.session->ReadFile (1, FilePath::Parse ("HELLO"));
        auto  c = rig.session->Enumerate (2, FilePath());

        rig.Finish (c);

        std::lock_guard<std::mutex>  guard (rig.sink.lock);

        Assert::AreEqual (size_t (3), rig.sink.done.size());
        Assert::IsTrue (rig.sink.done[0] == a && rig.sink.done[1] == b && rig.sink.done[2] == c);
    }




    TEST_METHOD (Cancel_StopsTheRunningOperation_AndTheQueuedOneRuns)
    {
        Rig  rig;

        rig.Start();
        Assert::IsTrue (rig.sink.WaitForState (LinkState::Ready));

        rig.apple.holdAt = 3;

        auto  read = rig.session->ReadFile (1, FilePath::Parse ("HELLO"));
        auto  list = rig.session->Enumerate (2, FilePath());

        rig.apple.WaitHeld();
        rig.session->Cancel();
        rig.apple.Release();

        rig.Finish (read);
        rig.Finish (list);

        Assert::IsTrue (read->state == LinkOperationState::Canceled);
        Assert::IsTrue (list->state == LinkOperationState::Done);
        Assert::AreEqual (1, rig.apple.cancels.load());
    }




    TEST_METHOD (ALostLine_Disconnects_AndTheNextRequestReconnects)
    {
        Rig  rig;

        rig.Start();
        Assert::IsTrue (rig.sink.WaitForState (LinkState::Ready));

        size_t  mark = rig.sink.Mark();

        rig.apple.Detach();
        Assert::IsTrue (rig.sink.WaitForState (LinkState::Disconnected, 10000, mark));

        auto  list = rig.Finish (rig.session->Enumerate (1, FilePath()));

        AssertSucceeded (list->result);
        Assert::AreEqual (2, rig.factory.connections.load());
    }




    TEST_METHOD (DsrDropping_Disconnects_WhileTheLineIsOpen)
    {
        Rig  rig;

        rig.factory.peerReady = 1;
        rig.Start();
        Assert::IsTrue (rig.sink.WaitForState (LinkState::Ready));

        //  DSR is read on before it goes off.
        for (int reads = rig.factory.peerReads + 2; rig.factory.peerReads < reads; )
        {
            std::this_thread::yield();
        }

        //  An Apple reset turns its DTR off at once.
        size_t  mark = rig.sink.Mark();

        rig.factory.peerReady = 0;
        Assert::IsTrue (rig.sink.WaitForState (LinkState::Disconnected, 2000, mark), L"well before the silence counts");
    }




    TEST_METHOD (DsrOffForAMillisecondAtATime_KeepsTheLink)
    {
        Rig  rig;

        //  DSR glitches, as a USB serial adapter on a //c cable reports them:
        //  off for one read in every few.
        rig.factory.peerReady       = 1;
        rig.factory.peerGlitchEvery = 3;
        rig.Start();
        Assert::IsTrue (rig.sink.WaitForState (LinkState::Ready));

        size_t  mark  = rig.sink.Mark();
        int     reads = rig.factory.peerReads + 200;

        while (rig.factory.peerReads < reads)
        {
            std::this_thread::yield();
        }

        Assert::IsFalse (rig.sink.WaitForState (LinkState::Disconnected, 0, mark), L"a DSR glitch is not the Apple gone");
    }



    //  A read to a WOZ measures every track and writes an image of the
    //  disk. The other formats are tested in BlankDiskBuilderTests.
    TEST_METHOD (ReadDisk_ToAWoz_MeasuresEachTrack_AndWritesTheDisk)
    {
        Rig                 rig;
        std::vector<Byte>   sectors;
        SectorDecodeReport  report;

        rig.Start();

        AssertSucceeded  (rig.Finish (rig.session->ReadDisk (2, "out.woz", false))->result);
        Assert::AreEqual (NibbleFormat::kTrackCount, rig.apple.measuredTracks.load());

        AssertSucceeded (VolumeImage::Load (rig.fileIo.files["out.woz"], "out.woz", sectors, report));
        Assert::IsTrue  (sectors == rig.Drive (2));
    }




    TEST_METHOD (ReadDisk_WithUnreadableSectors_FailsOrWritesThemBlank)
    {
        Rig                rig;
        std::vector<Byte>  expected;

        rig.apple.badSectors = { { 3, 5 }, { 20, 0 } };
        rig.Start();

        auto  strict = rig.Finish (rig.session->ReadDisk (1, "strict.dsk", false));

        Assert::AreEqual (HRESULT_FROM_WIN32 (ERROR_CRC), strict->result);
        Assert::AreEqual (size_t (2), strict->unreadable.size());
        Assert::IsFalse (strict->message.empty());
        Assert::IsTrue (rig.fileIo.files.find ("strict.dsk") == rig.fileIo.files.end(), L"no file from a failed read");
        Assert::IsTrue (rig.fileIo.files.find ("strict.dsk.unreadable.txt") == rig.fileIo.files.end(), L"and no list");

        auto  blank = rig.Finish (rig.session->ReadDisk (1, "blank.dsk", true));

        AssertSucceeded (blank->result);

        expected = rig.Drive (1);

        for (const auto & [track, physical] : rig.apple.badSectors)
        {
            auto  at = expected.begin() + (track * 16 + CassoLinkSession::GetLogicalSector (physical)) * 256;

            std::fill (at, at + 256, (Byte) 0);
            Assert::IsTrue (std::find (blank->unreadable.begin(), blank->unreadable.end(), std::pair<int, int> { track, CassoLinkSession::GetLogicalSector (physical) }) != blank->unreadable.end());
        }

        Assert::IsTrue (rig.fileIo.files["blank.dsk"] == expected, L"the unreadable sectors as zeros, the rest as read");

        const std::vector<Byte> &  list = rig.fileIo.files["blank.dsk.unreadable.txt"];

        Assert::AreEqual (CassoLinkDiskTransfer::FormatUnreadableList (blank->unreadable), std::string (list.begin(), list.end()),
                          L"the sectors written as zeros, listed beside the image");
    }




    //  Read again writes a sector image with the unreadable sectors as zeros,
    //  which is what its button is for, so Automatic doesn't capture the disk
    //  raw for them.
    TEST_METHOD (ReadDisk_AutomaticWithBlankSectors_IsASectorImage_NotARawCapture)
    {
        Rig                        rig;
        FullSendProtectionChoices  choices;

        choices.volumeWoz    = false;
        rig.apple.badSectors = { { 3, 5 } };
        rig.Start();

        auto  read = rig.Finish (rig.session->ReadDisk (1, "blank", true, false, choices));

        AssertSucceeded (read->result);
        Assert::AreEqual (size_t (1), read->unreadable.size());
        Assert::AreEqual (std::string ("blank.dsk"), read->imagePath, L"not a .woz");
        Assert::IsTrue   (rig.fileIo.files.find ("blank.dsk") != rig.fileIo.files.end());
        Assert::IsTrue   (rig.fileIo.files.find ("blank.dsk.unreadable.txt") != rig.fileIo.files.end(), L"with the list of its unreadable sectors");
    }




    //  Each Read sectors request for `track`, in the order received.
    static std::vector<std::vector<Byte>>  GetTrackRequests (FakeApple & apple, int track)
    {
        std::lock_guard<std::mutex>     guard (apple.lock);
        std::vector<std::vector<Byte>>  requests;

        for (const auto & [read, sectors] : apple.readRequests)
        {
            if (read == track)
            {
                requests.push_back (sectors);
            }
        }

        return requests;
    }

    //  A track of drive 1 with every byte set, so a sector left as zeros differs.
    static void  FillTrack (Rig & rig, int track)
    {
        std::lock_guard<std::mutex>  guard (rig.apple.lock);
        auto                         at = rig.apple.drives[0].begin() + track * 16 * 256;

        for (int i = 0; i < 16 * 256; i++)
        {
            at[i] = (Byte) (i * 7 + 1);
        }
    }




    TEST_METHOD (ReadDisk_WithAPartialTrack_RequestsOnlyTheMissingSectorsAgain_InOneRequest)
    {
        Rig  rig;

        rig.apple.flakySectors = { { { 3, 5 }, 1 }, { { 3, 9 }, 1 } };
        FillTrack (rig, 3);
        rig.Start();
        rig.session->SetVerifySettings (false, false, false);

        auto  read     = rig.Finish (rig.session->ReadDisk (1, "partial.dsk", false));
        auto  requests = GetTrackRequests (rig.apple, 3);

        AssertSucceeded (read->result);
        Assert::IsTrue   (read->unreadable.empty());
        Assert::IsTrue   (rig.fileIo.files["partial.dsk"] == rig.Drive (1), L"the sectors of the partial read, and the two read again");
        Assert::AreEqual (size_t (2), requests.size());
        Assert::AreEqual (size_t (16), requests[0].size());
        Assert::IsTrue   (requests[1] == std::vector<Byte> { 5, 9 }, L"the retry is for only the sectors missing");
    }




    TEST_METHOD (ReadDisk_StopsRetrying_AfterARequestWithNoSectorRead)
    {
        Rig                rig;
        std::vector<Byte>  expected;
        int                logical = CassoLinkSession::GetLogicalSector (5);

        rig.apple.badSectors   = { { 3, 5 } };
        rig.apple.flakySectors = { { { 3, 9 }, 1 } };
        FillTrack (rig, 3);
        rig.Start();
        rig.session->SetVerifySettings (false, false, false);

        auto  read     = rig.Finish (rig.session->ReadDisk (1, "bad.dsk", true));
        auto  requests = GetTrackRequests (rig.apple, 3);

        AssertSucceeded (read->result);
        Assert::IsTrue (read->unreadable == std::vector<std::pair<int, int>> { { 3, logical } });
        Assert::IsTrue (requests == std::vector<std::vector<Byte>> { requests[0], { 5, 9 }, { 5 } }, L"9 read on the first retry; none on the second ends the retries");

        expected = rig.Drive (1);
        std::fill_n (expected.begin() + (3 * 16 + logical) * 256, 256, (Byte) 0);
        Assert::IsTrue (rig.fileIo.files["bad.dsk"] == expected);
    }




    TEST_METHOD (ReadDisk_RetriesAtMostKRetryPasses_WhileEachReadsASector)
    {
        Rig  rig;

        rig.apple.flakySectors = { { { 3, 1 }, 1 }, { { 3, 2 }, 2 }, { { 3, 3 }, 3 }, { { 3, 4 }, 4 } };
        FillTrack (rig, 3);
        rig.Start();
        rig.session->SetVerifySettings (false, false, false);

        auto  read     = rig.Finish (rig.session->ReadDisk (1, "slow.dsk", true));
        auto  requests = GetTrackRequests (rig.apple, 3);

        AssertSucceeded (read->result);
        Assert::AreEqual (size_t (1 + CassoLinkDiskTransfer::kRetryPasses), requests.size());
        Assert::IsTrue   (requests[1] == std::vector<Byte> { 1, 2, 3, 4 });
        Assert::IsTrue   (requests[3] == std::vector<Byte> { 3, 4 });
        Assert::IsTrue   (read->unreadable == std::vector<std::pair<int, int>> { { 3, CassoLinkSession::GetLogicalSector (4) } });
    }




    TEST_METHOD (VerifiedReadDisk_WithAPartialTrack_RequestsOnlyTheMissingSectorsAgain)
    {
        Rig  rig;

        rig.apple.flakySectors = { { { 3, 5 }, 1 }, { { 3, 9 }, 1 } };
        FillTrack (rig, 3);
        rig.Start();

        auto  read     = rig.Finish (rig.session->ReadDisk (1, "verified.dsk", false, true));
        auto  requests = GetTrackRequests (rig.apple, 3);

        AssertSucceeded (read->result);
        Assert::IsTrue (rig.fileIo.files["verified.dsk"] == rig.Drive (1));
        Assert::IsTrue (requests.size() >= 2);
        Assert::IsTrue (requests[1] == std::vector<Byte> { 5, 9 }, L"the verifier's data read retries the missing sectors together");
        Assert::IsTrue (std::none_of (requests.begin() + 1, requests.end(), [] (const std::vector<Byte> & r) { return r == std::vector<Byte> { 5 } || r == std::vector<Byte> { 9 }; }),
                        L"and never one sector at a time");
    }




    TEST_METHOD (VerifiedReadDisk_WithASectorReadOnce_ListsItAsUnreliable)
    {
        Rig  rig;

        rig.apple.onceSectors = { { 4, 2 } };
        rig.Start();

        auto  read = rig.Finish (rig.session->ReadDisk (1, "once.dsk", true, true));

        AssertSucceeded (read->result);
        Assert::IsTrue (read->unreadable.empty());
        Assert::IsTrue (rig.fileIo.files["once.dsk"] == rig.Drive (1), L"the image has the one good read");

        const std::vector<Byte> &  list = rig.fileIo.files["once.dsk.unreadable.txt"];

        Assert::AreEqual (CassoLinkDiskTransfer::FormatUnreadableList ({}, { SectorMark { 4, CassoLinkSession::GetLogicalSector (2), 'U' } }),
                          std::string (list.begin(), list.end()), L"the unreliable sector, listed beside the image");
    }




    TEST_METHOD (UnreadableList_IsATrackAndDos33SectorALine_AfterComments)
    {
        std::string  text = CassoLinkDiskTransfer::FormatUnreadableList ({ { 3, 7 }, { 20, 0 } });

        Assert::AreEqual (std::string ("blank.dsk.unreadable.txt"), CassoLinkDiskTransfer::GetUnreadableListPath ("blank.dsk"));
        Assert::AreEqual (std::string ("# Sectors that could not be read when this image was made, written as zeros.\r\n"
                                       "# Each line is a sector's track and DOS 3.3 sector, in decimal.\r\n"
                                       "3 7\r\n"
                                       "20 0\r\n"), text);
    }




    TEST_METHOD (ReadDisk_WithEverySectorRead_RemovesAnEarlierUnreadableList)
    {
        Rig  rig;

        rig.fileIo.files["again.dsk.unreadable.txt"] = { '1', ' ', '2' };
        rig.Start();

        auto  read = rig.Finish (rig.session->ReadDisk (1, "again.dsk", true));

        AssertSucceeded (read->result);
        Assert::IsTrue (read->unreadable.empty());
        Assert::IsTrue (rig.fileIo.files.find ("again.dsk.unreadable.txt") == rig.fileIo.files.end(), L"a list from an earlier read of the image is out of date");
    }




    TEST_METHOD (WriteDisk_PutsTheImageOnTheDisk)
    {
        Rig                rig;
        std::vector<Byte>  image  = BuildProDos();
        std::vector<Byte>  file;
        std::vector<Byte>  next;

        AssertSucceeded (ProDosVolume (image).Write (FilePath::Parse ("EXTRA"), Binary (ProDosVolume::kTypeBinary, 900, 6), next));
        image = next;
        VolumeImage::DosLogicalToProDosFile (image, file);
        rig.fileIo.files["in.po"] = file;

        rig.Start();

        AssertSucceeded (rig.Finish (rig.session->Enumerate (1, FilePath()))->result);
        AssertSucceeded (rig.Finish (rig.session->WriteDisk (1, "in.po"))->result);

        Assert::IsTrue (rig.Drive (1) == image);

        auto  list = rig.Finish (rig.session->Enumerate (1, FilePath()));

        AssertSucceeded (list->result);
        Assert::AreEqual (std::string ("LINKED"), list->listing.volumeName, L"the drive is listed afresh");
    }



    //  An image made in memory is written as a file's is, its format by the
    //  extension of its name, with no file read or written.
    TEST_METHOD (WriteDisk_FromMemory_PutsTheImageOnTheDisk)
    {
        Rig                rig;
        std::vector<Byte>  image  = BuildProDos();
        std::vector<Byte>  file;



        VolumeImage::DosLogicalToProDosFile (image, file);

        rig.Start();

        AssertSucceeded (rig.Finish (rig.session->WriteDisk (1, std::make_shared<MemoryImageSource> ("made.po", file)))->result);

        Assert::IsTrue (rig.Drive (1) == image);
        Assert::IsTrue (rig.fileIo.files.empty(), L"no file");
    }




    //  A sector of zeros is sent as its numbers alone, and written as zeros.
    TEST_METHOD (WriteDisk_SendsSectorsOfZerosAsBlanks)
    {
        Rig                rig;
        std::vector<Byte>  image  = BuildProDos();
        std::vector<Byte>  file;
        int                blanks = 0;

        VolumeImage::DosLogicalToProDosFile (image, file);
        rig.fileIo.files["in.po"] = file;

        for (size_t at = 0; at < image.size(); at += 256)
        {
            blanks += std::all_of (image.begin() + (ptrdiff_t) at, image.begin() + (ptrdiff_t) at + 256, [] (Byte b) { return b == 0; }) ? 1 : 0;
        }

        rig.Start();

        AssertSucceeded (rig.Finish (rig.session->Enumerate (1, FilePath()))->result);
        AssertSucceeded (rig.Finish (rig.session->WriteDisk (1, "in.po"))->result);

        Assert::IsTrue   (rig.Drive (1) == image);
        Assert::IsTrue   (blanks > 0, L"the image has sectors of zeros");
        Assert::AreEqual (blanks, (int) rig.apple.blanksReceived);
    }




    //  A raw write of a WOZ with different sectors at each of these
    //  quarter-track positions.
    static std::shared_ptr<LinkOperation>  WriteWoz (Rig & rig, const std::vector<int> & positions)
    {
        static constexpr int     kSectors = 16;
        static constexpr int     kSyncs   = 20;
        static constexpr size_t  kBytes   = 340;

        std::vector<WozSyntheticTrack>  tracks;
        std::vector<Byte>               file;
        uint32_t                        seed = 1;



        for (int position : positions)
        {
            std::vector<uint8_t>  bits;

            for (int sector = 0; sector < kSectors; sector++)
            {
                for (int sync = 0; sync < kSyncs; sync++)
                {
                    CaptureTestTracks::PutByte (bits, 0xFF, 2);
                }

                CaptureTestTracks::PutBytes (bits, kBytes, seed);
            }

            tracks.push_back (CaptureTestTracks::MakeTrack (bits, { position }));
        }

        AssertSucceeded (WozLoader::BuildSyntheticV21 (tracks, file));
        rig.Start();

        return rig.Finish (rig.session->WriteDisk (1, std::make_shared<MemoryImageSource> ("made.woz", file)));
    }




    //  The warning is in the write's result and in the activity log, and the
    //  tracks are written.
    TEST_METHOD (WriteDisk_OfTracksAHalfTrackApart_HasTheWarning)
    {
        const std::string  kWarning = "Tracks 3 and 3.5 have data closer together than a normal drive can write. This copy may not work.";

        Rig   rig;
        auto  write = WriteWoz (rig, { 0, 12, 14, 20 });



        AssertSucceeded (write->result);
        Assert::AreEqual (kWarning, write->message);

        std::lock_guard<std::mutex>  sinkGuard  (rig.sink.lock);
        std::lock_guard<std::mutex>  appleGuard (rig.apple.lock);

        Assert::AreEqual ((ptrdiff_t) 1, std::ranges::count (rig.sink.activities, kWarning), L"one line in the activity log");
        Assert::IsTrue   (rig.apple.rawWrites == std::vector<int> ({ 0, 12, 14, 20 }), L"every track is written");
    }




    TEST_METHOD (WriteDisk_OfTracksAWholeTrackApart_HasNoWarning)
    {
        Rig   rig;
        auto  write = WriteWoz (rig, { 0, 12, 16, 20 });



        AssertSucceeded (write->result);
        Assert::AreEqual (std::string(), write->message);

        std::lock_guard<std::mutex>  guard (rig.sink.lock);

        Assert::IsTrue (std::ranges::none_of (rig.sink.activities, [] (const std::string & line) { return line.contains ("closer together"); }));
    }




    //  A Full Send through the link, ended by Q at its pause: drive 1 and
    //  then drive 2, the screens on the Apple, and the screen cleared at the end.
    TEST_METHOD (VerifiedWrite_RewritesATrackUpToTwice)
    {
        Rig                rig;
        std::vector<Byte>  file;

        VolumeImage::DosLogicalToProDosFile (rig.Drive (1), file);
        rig.fileIo.files["in.po"] = file;
        rig.Start();
        rig.session->SetVerifySettings (false, true, true);

        rig.apple.writeFailures = 2;

        auto  recovered = rig.Finish (rig.session->WriteDisk (1, "in.po"));

        AssertSucceeded (recovered->result);
        Assert::AreEqual (37, rig.apple.trackWrites.load());
        Assert::IsTrue (recovered->message.find ("written again") != std::string::npos);

        rig.apple.writeFailures = 3;

        auto  failed = rig.Finish (rig.session->WriteDisk (1, "in.po"));

        Assert::IsTrue (FAILED (failed->result));
    }

    TEST_METHOD (Write_WithoutVerification_DoesNotRewrite)
    {
        Rig                rig;
        std::vector<Byte>  file;

        VolumeImage::DosLogicalToProDosFile (rig.Drive (1), file);
        rig.fileIo.files["in.po"] = file;
        rig.Start();

        rig.apple.writeFailures = 1;

        auto  failed = rig.Finish (rig.session->WriteDisk (1, "in.po"));

        Assert::IsTrue (FAILED (failed->result));
        Assert::AreEqual (1, rig.apple.trackWrites.load());
    }

    TEST_METHOD (VerifiedWrite_ComparesTheWholeDisk)
    {
        Rig                rig;
        std::vector<Byte>  image = rig.Drive (1);
        std::vector<Byte>  file;

        VolumeImage::DosLogicalToProDosFile (image, file);
        rig.fileIo.files["in.po"] = file;
        rig.Start();

        rig.session->SetVerifySettings (false, true, true);

        AssertSucceeded (rig.Finish (rig.session->WriteDisk (1, "in.po"))->result);

        //  A sector that no longer reads fails the comparison, with its track.
        rig.apple.badSectors.insert ({ 12, 3 });

        auto  write = rig.Finish (rig.session->WriteDisk (1, "in.po"));

        Assert::IsTrue (FAILED (write->result));
    }

    TEST_METHOD (FullSend_SendsBothDrives_AndEndsOnQAtThePause)
    {
        Rig  rig;

        rig.apple.keys.push_back (CassoLinkCodec::kKeySpace);
        rig.apple.keys.push_back (CassoLinkCodec::kKeyQuit);
        rig.Start();

        auto  send = rig.Finish (rig.session->FullSend ("C:\\Box", "", ""));

        Assert::IsTrue (send->state == LinkOperationState::Canceled);
        Assert::IsTrue (rig.fileIo.files["C:\\Box\\0001.dsk"] == rig.Drive (1));
        Assert::IsTrue (rig.fileIo.files.contains ("C:\\Box\\0002 LINKED.po"));
        Assert::IsTrue (rig.fileIo.files.contains ("C:\\Box\\manifest.fullsend"));
        Assert::AreEqual (2, rig.apple.keyWaits.load(), L"the entry screen and the pause");
        Assert::IsTrue (send->message.find ("2 sent") != std::string::npos, L"the counts are in the result");

        AssertSucceeded (rig.Finish (rig.session->Enumerate (1, FilePath()))->result);

        std::lock_guard<std::mutex>  guard (rig.apple.lock);

        Assert::IsFalse (rig.apple.screens.empty());
        Assert::AreEqual<int> (0, rig.apple.screens.back()[0], L"the last screen clears the session");
        Assert::AreEqual<int> (0, rig.apple.screens.back()[1]);
    }




    //  An image that is booted is awaited with VALIDATING on the Apple, and
    //  its result is in the session's status when the Full Send goes on.
    TEST_METHOD (FullSend_AwaitsEachImagesBoot_WithValidatingOnTheApple)
    {
        Rig          rig;
        std::string  validating = "VALIDATING IMAGE ON PC, PLEASE WAIT";      // in capitals: the rig's Ready has no ROM bytes
        bool         shown      = false;

        rig.sink.session    = rig.session.get();
        rig.sink.bootResult = "booted";
        rig.apple.keys.push_back (CassoLinkCodec::kKeySpace);
        rig.apple.keys.push_back (CassoLinkCodec::kKeyQuit);
        rig.Start();

        rig.Finish (rig.session->FullSend ("C:\\Box", "", ""));

        FullSendSnapshot  snapshot = rig.session->GetFullSendStatus().GetSnapshot();

        Assert::AreEqual ((size_t) 2, rig.sink.images.size(), L"Each image is reported for its boot");
        Assert::AreEqual ((size_t) 2, snapshot.disks.size());
        Assert::AreEqual (std::string ("booted"), snapshot.disks[0].row.boot);
        Assert::AreEqual (std::string ("booted"), snapshot.disks[1].row.boot, L"The result arrived before the next disk was read");

        {
            std::lock_guard<std::mutex>  guard (rig.apple.lock);

            for (const std::vector<Byte> & screen : rig.apple.screens)
            {
                shown = shown || std::search (screen.begin(), screen.end(), validating.begin(), validating.end()) != screen.end();
            }
        }

        Assert::IsTrue (shown, L"The Apple had the wait on its screen");
    }

    TEST_METHOD (FullSend_FromTheAppleKeyboard_UsesTheSinksTarget)
    {
        Rig  rig;

        rig.sink.fullSendFolder = "C:\\Box";
        rig.apple.keys.push_back (CassoLinkCodec::kKeySpace);
        rig.apple.keys.push_back (CassoLinkCodec::kKeyQuit);
        rig.Start();

        Assert::IsTrue (rig.sink.WaitForState (LinkState::Ready));
        rig.apple.fullSendPending = true;

        for (int tries = 0; tries < 2000 && rig.apple.keyWaits == 0; tries++)
        {
            std::this_thread::sleep_for (std::chrono::milliseconds (5));
        }

        std::shared_ptr<LinkOperation>  send;

        {
            std::lock_guard<std::mutex>  guard (rig.sink.lock);

            Assert::AreEqual ((size_t) 1, rig.sink.queued.size());
            send = rig.sink.queued[0];
        }

        rig.Finish (send);

        Assert::IsTrue (rig.fileIo.files.contains ("C:\\Box\\0001.do"));
    }




    TEST_METHOD (FullSend_FromTheAppleKeyboard_WithNoFolder_StartsNothing)
    {
        Rig  rig;

        rig.Start();

        Assert::IsTrue (rig.sink.WaitForState (LinkState::Ready));
        rig.apple.fullSendPending = true;

        AssertSucceeded (rig.Finish (rig.session->Enumerate (1, FilePath()))->result);
        std::this_thread::sleep_for (std::chrono::milliseconds (50));

        std::lock_guard<std::mutex>  guard (rig.sink.lock);

        Assert::IsTrue (rig.sink.queued.empty());
        Assert::AreEqual (0, rig.apple.keyWaits.load());
    }




    TEST_METHOD (FullSend_CancelDuringThePause_EndsTheSession)
    {
        Rig                       rig;
        std::vector<std::string>  logs;

        rig.apple.drives[1].clear();
        rig.Start();

        auto  send = rig.session->FullSend ("C:\\Box", "", "");

        for (int tries = 0; tries < 2000 && rig.apple.keyWaits == 0; tries++)
        {
            std::this_thread::sleep_for (std::chrono::milliseconds (5));
        }

        Assert::AreEqual (1, rig.apple.keyWaits.load(), L"an empty drive 2 and a sent drive 1 make a pause");

        rig.session->Cancel();
        rig.Finish (send);

        Assert::IsTrue (send->state == LinkOperationState::Canceled);
        Assert::AreEqual (1, rig.apple.cancels.load());
        Assert::IsTrue (rig.sink.WaitForState (LinkState::Ready), L"the link goes on");

        for (int polls = 0; polls < 400 && logs.empty(); polls++)
        {
            std::this_thread::sleep_for (std::chrono::milliseconds (5));

            std::lock_guard<std::mutex>  guard (rig.apple.lock);

            logs = rig.apple.logs;
        }

        Assert::IsFalse (logs.empty(), L"the Apple's history has the session");
        Assert::IsTrue (logs.back().starts_with ("ENDED ON PC: "), L"how it ended, in capitals: the rig's Ready has no ROM bytes");
    }




    //  A Full Send has the drives until it ends: a listing queued during
    //  its pause fails at once, and the Full Send goes on.
    TEST_METHOD (FullSend_AnOperationQueuedDuringIt_FailsAtOnce)
    {
        Rig  rig;

        rig.apple.drives[1].clear();
        rig.Start();

        auto  send = rig.session->FullSend ("C:\\Box", "", "");

        for (int tries = 0; tries < 2000 && rig.apple.keyWaits == 0; tries++)
        {
            std::this_thread::sleep_for (std::chrono::milliseconds (5));
        }

        Assert::IsTrue (rig.session->IsFullSendRunning());

        auto  list = rig.session->Enumerate (1, FilePath());

        Assert::IsTrue (list->state == LinkOperationState::Failed, L"failed at once, not queued");
        Assert::IsTrue (list->isBlocked);
        Assert::AreEqual (HRESULT_FROM_WIN32 (ERROR_BUSY), list->result);
        Assert::AreEqual (std::string (CassoLinkSession::kFullSendBusy), list->message);
        Assert::IsTrue (send->state == LinkOperationState::Running, L"the Full Send goes on");

        rig.session->Cancel();
        rig.Finish (send);

        Assert::IsFalse (rig.session->IsFullSendRunning());
        AssertSucceeded (rig.Finish (rig.session->Enumerate (1, FilePath()))->result);
    }




    TEST_METHOD (FullSend_QDuringARead_WritesNoImage)
    {
        //  Space begins the session.
        Rig  rig;

        rig.apple.holdAt = 100;
        rig.Start();

        rig.apple.keys.push_back (CassoLinkCodec::kKeySpace);

        auto  send = rig.session->FullSend ("C:\\Box", "", "");

        rig.apple.WaitHeld();
        rig.apple.quitPending = true;
        rig.apple.Release();
        rig.Finish (send);

        Assert::IsTrue (send->state == LinkOperationState::Canceled);
        Assert::IsTrue (rig.fileIo.files.empty(), L"no image, no manifest");
        Assert::IsTrue (send->message.find ("Full Send exited on the") != std::string::npos);
    }




    TEST_METHOD (ReadDisk_Canceled_WritesNoFile)
    {
        Rig  rig;

        rig.Start();
        Assert::IsTrue (rig.sink.WaitForState (LinkState::Ready));

        rig.apple.holdAt = 40;

        auto  read = rig.session->ReadDisk (1, "canceled.dsk", false);

        rig.apple.WaitHeld();
        rig.session->Cancel();
        rig.apple.Release();
        rig.Finish (read);

        Assert::IsTrue (read->state == LinkOperationState::Canceled);
        Assert::IsTrue (rig.fileIo.files.find ("canceled.dsk") == rig.fileIo.files.end());
    }




    //  No request is in progress at the Cancel, so no reply from the Apple ends
    //  the read.
    TEST_METHOD (ReadDisk_CanceledBetweenTracks_WritesNoFile_AndTheNextReadRuns)
    {
        for (bool hasStreamRules : { false, true })
        {
            Rig  rig;

            if (hasStreamRules)
            {
                rig.UseStreamRules();
            }

            rig.Start();
            Assert::IsTrue (rig.sink.WaitForState (LinkState::Ready));
            rig.CancelPast (0);

            auto  read = rig.Finish (rig.session->ReadDisk (1, "canceled.dsk", false));
            auto  next = rig.Finish (rig.session->ReadDisk (1, "whole.dsk", false));

            Assert::IsTrue (read->state == LinkOperationState::Canceled, L"the read is canceled");
            Assert::IsTrue (rig.fileIo.files.find ("canceled.dsk") == rig.fileIo.files.end());
            Assert::IsTrue (next->state == LinkOperationState::Done, L"the next read is not");
        }
    }




    TEST_METHOD (WriteDisk_CanceledBetweenTracks_WritesNoMoreTracks)
    {
        for (bool hasStreamRules : { false, true })
        {
            Rig                rig;
            std::vector<Byte>  image = BuildProDos();
            std::vector<Byte>  drive;

            if (hasStreamRules)
            {
                rig.UseStreamRules();
            }

            std::fill (image.begin(), image.end(), (Byte) 0x5A);
            rig.fileIo.files["new.dsk"] = image;
            rig.Start();
            Assert::IsTrue (rig.sink.WaitForState (LinkState::Ready));
            rig.CancelPast (0);

            auto  write = rig.Finish (rig.session->WriteDisk (1, "new.dsk"));

            drive = rig.Drive (1);
            Assert::IsTrue (write->state == LinkOperationState::Canceled, L"the write is canceled");
            Assert::IsTrue (drive.front() == 0x5A, L"the first track is written");
            Assert::IsTrue (drive.back() != 0x5A, L"the last track is not");
        }
    }




    //  Canceled as it starts, before its first request.
    TEST_METHOD (AFileOperation_CanceledBeforeItsFirstRequest_EndsCanceled)
    {
        Rig                rig;
        std::vector<Byte>  before;

        rig.Start();
        Assert::IsTrue (rig.sink.WaitForState (LinkState::Ready));
        before = rig.Drive (1);

        rig.CancelPast (-1);
        Assert::IsTrue (rig.Finish (rig.session->ReadFile (1, FilePath::Parse ("HELLO")))->state == LinkOperationState::Canceled, L"the read");

        rig.CancelPast (-1);
        Assert::IsTrue (rig.Finish (rig.session->WriteFile (1, FilePath::Parse ("NEW"), Binary (Dos33Volume::kTypeBinary, 600, 9)))->state == LinkOperationState::Canceled, L"the write");
        Assert::IsTrue (rig.Drive (1) == before, L"nothing is written");
    }




    TEST_METHOD (FullSend_CanceledBeforeItsFirstRequest_EndsTheSession)
    {
        Rig  rig;

        rig.Start();
        Assert::IsTrue (rig.sink.WaitForState (LinkState::Ready));
        rig.CancelPast (-1);

        auto  send = rig.Finish (rig.session->FullSend ("C:\\Box", "", ""));

        Assert::IsTrue (send->state == LinkOperationState::Canceled);
    }




    TEST_METHOD (Cancel_WithNoOperation_LeavesTheNextOneAlone)
    {
        Rig  rig;

        rig.Start();
        Assert::IsTrue (rig.sink.WaitForState (LinkState::Ready));
        rig.session->Cancel();

        Assert::IsTrue (rig.Finish (rig.session->ReadFile (1, FilePath::Parse ("HELLO")))->state == LinkOperationState::Done);
    }




    TEST_METHOD (NoAppleOnTheLine_FailsWhatIsQueued)
    {
        Rig  rig;

        rig.factory.answer = false;
        rig.Start (500);

        auto  list = rig.Finish (rig.session->Enumerate (1, FilePath()));

        Assert::IsTrue (list->state == LinkOperationState::Failed);
        Assert::IsFalse (list->message.empty());
    }



    TEST_METHOD (EachOperation_SendsItsLabelFirst)
    {
        Rig                       rig;
        std::vector<std::string>  labels;

        rig.Start();
        rig.Finish (rig.session->Enumerate (1, FilePath()));
        rig.Finish (rig.session->WriteFile (1, FilePath::Parse ("NOTES"), Binary (Dos33Volume::kTypeBinary, 300, 7)));

        {
            std::lock_guard<std::mutex>  guard (rig.apple.lock);

            labels = rig.apple.labels;
        }

        Assert::AreEqual ((size_t) 2, labels.size());
        Assert::AreEqual (std::string ("READING THE CATALOG OF D1"), labels[0], L"In capitals: the rig's Ready has no ROM bytes");
        Assert::AreEqual (std::string ("COPYING NOTES TO D1 (VOL 254)"), labels[1]);
    }




    TEST_METHOD (DescribeOperation_GivesTheProgramsLabel)
    {
        LinkOperation  operation;
        VolumeListing  listing;

        operation.kind    = LinkOperationKind::Rename;
        operation.drive   = 2;
        operation.path    = FilePath::Parse ("GAMES/OLD");
        operation.newName = "NEW";
        Assert::AreEqual (std::string ("Renaming GAMES/OLD to NEW"), CassoLinkSession::DescribeOperation (operation));

        operation.kind = LinkOperationKind::ReadDisk;
        Assert::AreEqual (std::string ("Sending D2 to PC"), CassoLinkSession::DescribeOperation (operation));

        listing.hasVolumeName = true;
        listing.volumeName    = "GAMES";
        Assert::AreEqual (std::string ("Sending D2 (/GAMES) to PC"), CassoLinkSession::DescribeOperation (operation, listing));

        listing.hasVolumeName   = false;
        listing.hasVolumeNumber = true;
        listing.volumeNumber    = 254;
        operation.kind          = LinkOperationKind::WriteDisk;
        operation.imagePath     = "C:\\Disks\\GAMES.DSK";
        Assert::AreEqual (std::string ("Writing image GAMES.DSK to D2"), CassoLinkSession::DescribeOperation (operation, listing), L"not the volume the write replaces");
    }



    //  A drive's speed in rpm and how far it is from 300, with a note past the
    //  usual 1.5%.
    TEST_METHOD (DescribeDriveSpeed_GivesRpmAndTheDeviation)
    {
        Assert::AreEqual (std::string ("D1 turns at 293.1 rpm, 2.3% slow; drives are usually set within 1.5% of 300 rpm"),
                          CassoLinkDiskTransfer::DescribeDriveSpeed (1, 204.68));
        Assert::AreEqual (std::string ("D2 turns at 301.5 rpm, 0.5% fast"), CassoLinkDiskTransfer::DescribeDriveSpeed (2, 199.0));
        Assert::AreEqual (std::string ("D1 turns at 300.0 rpm"), CassoLinkDiskTransfer::DescribeDriveSpeed (1, 200.0));
    }



    //  The history line of an operation that succeeded is in the past tense,
    //  and a Write disk made for a format has the new volume in place of the
    //  image's name.
    TEST_METHOD (DescribeOperation_Finished_IsInThePastTense)
    {
        LinkOperation  operation;

        operation.kind      = LinkOperationKind::WriteDisk;
        operation.drive     = 1;
        operation.imagePath = "C:\\Temp\\casso-format-1.dsk";
        operation.formatted = "VOL 254";
        Assert::AreEqual (std::string ("Formatting VOL 254 in D1"), CassoLinkSession::DescribeOperation (operation));
        Assert::AreEqual (std::string ("Formatted VOL 254 in D1"), CassoLinkSession::DescribeOperation (operation, std::nullopt, true));

        operation.formatted.clear();
        operation.imagePath = "C:\\Disks\\GAMES.DSK";
        Assert::AreEqual (std::string ("Wrote image GAMES.DSK to D1"), CassoLinkSession::DescribeOperation (operation, std::nullopt, true));

        operation.kind = LinkOperationKind::ReadDisk;
        Assert::AreEqual (std::string ("Sent D1 to PC"), CassoLinkSession::DescribeOperation (operation, std::nullopt, true));

        operation.kind = LinkOperationKind::Krunch;
        Assert::AreEqual (std::string ("Krunching D1"), CassoLinkSession::DescribeOperation (operation));
        Assert::AreEqual (std::string ("Krunched D1"),  CassoLinkSession::DescribeOperation (operation, std::nullopt, true));
    }



    //  The history line of a list of block devices has what it found, as a
    //  //c with no SmartPort device finds none.
    TEST_METHOD (DescribeOperation_ListBlockDevices_HasTheDevicesFound)
    {
        LinkOperation  operation;

        operation.kind = LinkOperationKind::ListBlockDevices;
        Assert::AreEqual (std::string ("Listing the block devices"), CassoLinkSession::DescribeOperation (operation));
        Assert::AreEqual (std::string ("Found no block devices"),    CassoLinkSession::DescribeOperation (operation, std::nullopt, true));

        operation.devicesFound = 1;
        Assert::AreEqual (std::string ("Found 1 block device"),      CassoLinkSession::DescribeOperation (operation, std::nullopt, true));

        operation.devicesFound = 3;
        Assert::AreEqual (std::string ("Found 3 block devices"),     CassoLinkSession::DescribeOperation (operation, std::nullopt, true));
    }



    //  A history line longer than the Apple's line has the image's name cut
    //  short, so the drive is drawn; a line with no name in it is cut at
    //  the end; a line that fits is as it is.
    TEST_METHOD (FitToApple_CutsTheNameShort_SoTheDriveIsDrawn)
    {
        LinkOperation  operation;
        std::string    line;

        operation.kind      = LinkOperationKind::WriteDisk;
        operation.drive     = 2;
        operation.imagePath = "C:\\Disks\\DOS 3.3 System Master.dsk";

        line = CassoLinkSession::FitToApple (operation, "OK " + CassoLinkSession::DescribeOperation (operation, std::nullopt, true), CassoLinkCodec::kLogLength);
        Assert::AreEqual (std::string ("OK Wrote image DOS 3.3 Sy... to D2"), line);
        Assert::AreEqual (CassoLinkCodec::kLogLength, line.size());

        line = CassoLinkSession::FitToApple (operation, "OK Wrote image GAMES.DSK to D2", CassoLinkCodec::kLogLength);
        Assert::AreEqual (std::string ("OK Wrote image GAMES.DSK to D2"), line, L"a line that fits");

        operation.imagePath.clear();
        line = CassoLinkSession::FitToApple (operation, "ERR The Apple stopped answering in the middle", CassoLinkCodec::kLogLength);
        Assert::AreEqual (std::string ("ERR The Apple stopped answering..."), line);
    }



    //  A whole disk read or written puts the image's name on the drive's row
    //  on the Apple; a disk changed another way, or a failed write, clears
    //  it; after a catalog read or a failed read it stays.
    TEST_METHOD (GetDriveNote_NamesTheImageReadOrWritten)
    {
        LinkOperation  operation;

        operation.drive     = 1;
        operation.imagePath = "C:\\Disks\\Prince of Persia side A.woz";

        operation.kind = LinkOperationKind::WriteDisk;
        Assert::AreEqual (std::string ("Wrote: Prince of Persia side A"), CassoLinkSession::GetDriveNote (operation, true).value_or ("none"));
        Assert::AreEqual (std::string(), CassoLinkSession::GetDriveNote (operation, false).value_or ("none"), L"a failed write clears it");

        operation.kind = LinkOperationKind::CaptureDisk;
        Assert::AreEqual (std::string ("Read: Prince of Persia side A"), CassoLinkSession::GetDriveNote (operation, true).value_or ("none"));
        Assert::IsFalse (CassoLinkSession::GetDriveNote (operation, false).has_value(), L"a failed read leaves it");

        operation.kind = LinkOperationKind::Enumerate;
        Assert::IsFalse (CassoLinkSession::GetDriveNote (operation, true).has_value(), L"a catalog read leaves it");

        operation.kind = LinkOperationKind::WriteFile;
        Assert::AreEqual (std::string(), CassoLinkSession::GetDriveNote (operation, true).value_or ("none"), L"a file written clears it");

        operation.kind      = LinkOperationKind::ReadDisk;
        operation.imagePath = "C:\\Disks\\The Ultimate Collection of Every Game Ever.dsk";
        Assert::AreEqual (CassoLinkCodec::kNoteLength, CassoLinkSession::GetDriveNote (operation, true).value_or ("").size(), L"a long name is cut to the row");

        operation.drive = 3;
        Assert::IsFalse (CassoLinkSession::GetDriveNote (operation, true).has_value(), L"a block device has no row");
    }



    //  A krunch that the program stops because the directory isn't the one
    //  the host checked is ERROR_MEDIA_CHANGED.
    TEST_METHOD (FromStatusError_ADirectoryChanged_IsTheMediaChanged)
    {
        Assert::AreEqual (HRESULT_FROM_WIN32 (ERROR_MEDIA_CHANGED), CassoLinkSession::FromStatusError (CassoLinkHost::kErrorChanged));
    }



    //  The Apple comes up on the line that is open already: the line stays
    //  open between attempts, so its Ready is read there.
    TEST_METHOD (ALinkStartedBeforeItsApple_ConnectsOnItsOwn_WhenTheAppleAnswers)
    {
        Rig  rig;

        rig.factory.answer = false;
        rig.session->SetRetryInterval (100);
        rig.Start (300);

        Assert::IsTrue (rig.sink.WaitForState (LinkState::Disconnected), L"no Apple yet");

        rig.apple.Attach (rig.factory.GetUnansweredEnd());
        Assert::IsTrue (rig.sink.WaitForState (LinkState::Ready), L"connected with no request made");
        Assert::AreEqual (1, rig.factory.connections.load(), L"on the line opened first");
    }



    //  An Apple that connects with the drive test module loaded ran a test
    //  while the link was down: its results area is read before anything
    //  else.
    TEST_METHOD (Connect_WithTheDriveTestModuleLoaded_ReadsItsResults)
    {
        Rig                rig;
        std::vector<Byte>  results;
        bool               isRead = false;



        for (size_t i = 0; i < rig.apple.driveTestResults.size(); i++)
        {
            rig.apple.driveTestResults[i] = (Byte) (i * 7);
        }

        rig.apple.SetLoadedModule (LinkProgram::kDriveTestModuleId, LinkProgram::kDriveTestModuleVersion);
        rig.Start();

        Assert::IsTrue (rig.sink.WaitForState (LinkState::Ready));

        rig.Finish (rig.session->CheckLinkDisk (1));

        isRead = rig.session->TryGetDriveTestResults (results);
        Assert::IsTrue (isRead, L"the results were read on connect");
        Assert::IsTrue (results == rig.apple.driveTestResults, L"as the Apple has them");
        Assert::AreEqual (1, rig.apple.resultsRequests.load(), L"once");
    }



    //  With another module, or none, nothing is asked for.
    TEST_METHOD (Connect_WithNoDriveTestModule_DoesNotAskForResults)
    {
        Rig                rig;
        std::vector<Byte>  results;
        bool               isRead = false;



        rig.Start();

        Assert::IsTrue (rig.sink.WaitForState (LinkState::Ready));

        rig.Finish (rig.session->CheckLinkDisk (1));

        isRead = rig.session->TryGetDriveTestResults (results);
        Assert::IsFalse (isRead, L"no results");
        Assert::AreEqual (0, rig.apple.resultsRequests.load(), L"no Send results request");
    }
};
