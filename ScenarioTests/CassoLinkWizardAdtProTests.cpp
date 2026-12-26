#include "Pch.h"

#include "EhmTestHelper.h"
#include "FakeDiskFileIo.h"
#include "MachineLoan.h"
#include "MachineTime.h"
#include "TestMachine.h"
#include "CassoExplorer/LinkWizard/LinkWizardAdtProPage.h"
#include "CassoExplorer/Model/CassoLinkConnections.h"
#include "CassoExplorer/Model/CassoLinkShimBuilder.h"
#include "CassoExplorer/Model/LinkWizardRoutes.h"
#include "CassoLink/AdtProClient.h"
#include "CassoLink/EmulatedCassetteAudio.h"
#include "CassoLink/InMemoryCassoLinkFolder.h"
#include "CassoLink/Audio/DualCassetteByteStream.h"
#include "Core/TextEncoding.h"
#include "Devices/Disk/DiskImageStore.h"
#include "Machines/Apple2/Common/Denibblizer.h"
#include "Machines/Apple2/Common/NibbleFormat.h"
#include "Seams/IByteStreamFactory.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





////////////////////////////////////////////////////////////////////////////////
//
//  CassoLinkWizardAdtProTests
//
//  The CassoLink wizard's ADTPro route over an audio cable, against ADTPro
//  2.1.0's client, booted from ADTPro's disk in an emulated Apple. The PC's side
//  is the wizard's sequence: CassoLinkConnections starts the connection from
//  LinkWizardRoutes::MakeAdtProSettings for the checklist and offers the
//  CassoLink disk under the wizard's file name. The keys typed follow the steps
//  the ADTPro page lists: the startup key, Receive, the file name, and drive 2
//  to write it to. The routes over a serial cable and Ethernet are in
//  CassoLinkWizardAdtProMachineTests.
//
//  The connection's session runs the machine through the stream it reads,
//  and the keys after the session starts are pressed from that stream's
//  reads, so the machine runs on one thread at a time.
//
////////////////////////////////////////////////////////////////////////////////

TEST_CLASS (CassoLinkWizardAdtProTests)
{
public:

    using Client = AdtProClient;

    static constexpr int       kDiskSlot   = 6;
    static constexpr uint64_t  kScanCycles = 6 * Client::kClockHz;
    static constexpr DWORD     kAudioMs    = 3 * 60 * 1000;



    //  The keys pressed from the session's reads: each step's keys once its
    //  text is on the screen. A step's failure text ends the script, since an
    //  assert off the test's thread would end the run. The screen, the
    //  screens each step acted on, and the failure are copied for the test's
    //  thread.
    struct GuestScript
    {
        struct Step
        {
            std::string                                    needle;
            std::function<std::string (TestMachine &)>     act;
        };

        TestMachine                * machine = nullptr;
        std::vector<Step>            steps;
        size_t                       next    = 0;
        mutable std::mutex           lock;
        std::string                  screen;
        std::string                  log;
        std::string                  failure;

        void  OnRead()
        {
            std::string  now     = Client::GetScreen (*machine);
            bool         acted   = failure.empty() && next < steps.size() && now.find (steps[next].needle) != std::string::npos;
            std::string  problem;



            if (acted)
            {
                problem = steps[next].act (*machine);
                next++;
            }

            std::lock_guard<std::mutex>  guard (lock);

            if (acted)
            {
                log += std::format ("---- step {}, at {}:\n{}", next, steps[next - 1].needle, now);
            }

            if (!problem.empty())
            {
                failure = problem;
            }

            screen = Client::GetScreen (*machine);
        }

        std::string  GetScreenCopy() const
        {
            std::lock_guard<std::mutex>  guard (lock);

            return screen;
        }

        std::string  GetLogCopy() const
        {
            std::lock_guard<std::mutex>  guard (lock);

            return log;
        }

        std::string  GetFailureCopy() const
        {
            std::lock_guard<std::mutex>  guard (lock);

            return failure;
        }

        //  The latest bytes the session read from the Apple and wrote to it.
        std::vector<Byte>  fromApple;
        std::vector<Byte>  toApple;

        static void  Append (std::vector<Byte> & latest, const Byte * data, size_t count)
        {
            static constexpr size_t  kLatest = 32;

            latest.insert (latest.end(), data, data + count);

            if (latest.size() > kLatest)
            {
                latest.erase (latest.begin(), latest.end() - (ptrdiff_t) kLatest);
            }
        }

        void  OnBytes (bool fromTheApple, const Byte * data, size_t count)
        {
            std::lock_guard<std::mutex>  guard (lock);

            Append (fromTheApple ? fromApple : toApple, data, count);
        }

        std::string  GetLineCopy() const
        {
            std::lock_guard<std::mutex>  guard (lock);
            std::string                  text = "from the Apple:";

            for (Byte b : fromApple)
            {
                text += std::format (" {:02X}", b);
            }

            text += "\nto the Apple:";

            for (Byte b : toApple)
            {
                text += std::format (" {:02X}", b);
            }

            return text + "\n";
        }
    };


    //  A stream that calls the script after each read and runs the machine
    //  for a pause, over the stream a connection opens. A close does not
    //  close the in-process line, as closing a COM port does not unplug the
    //  cable, so a port search that closes the port can open it again.
    struct ScriptedStream : IByteStream
    {
        std::shared_ptr<IByteStream>    inner;
        TestMachine                   * machine = nullptr;
        GuestScript                   * script  = nullptr;

        HRESULT  Write (const Byte * data, size_t count) override
        {
            if (script != nullptr)
            {
                script->OnBytes (false, data, count);
            }

            return inner->Write (data, count);
        }

        size_t    GetReadableCount() override                     { return inner->GetReadableCount(); }
        bool      IsClosed() const override                       { return inner->IsClosed(); }
        void      Close() override                                { }
        uint64_t  GetTickMs() override                            { return inner->GetTickMs(); }
        void      Pause (uint64_t microseconds) override          { machine->GetRunner().RunCycles (microseconds * Client::kClockHz / 1'000'000); }

        HRESULT  Read (Byte * buffer, size_t capacity, DWORD timeoutMs, size_t & outRead) override
        {
            HRESULT  hr = inner->Read (buffer, capacity, timeoutMs, outRead);



            if (script != nullptr)
            {
                script->OnBytes (true, buffer, outRead);
                script->OnRead();
            }

            return hr;
        }
    };


    //  The PC's sound devices: the machine's cassette ports through the stream
    //  Win32ByteStreamFactory::OpenCassette opens.
    struct Factory : IByteStreamFactory
    {
        TestMachine  * machine = nullptr;
        GuestScript  * script  = nullptr;

        HRESULT  ListComPorts (std::vector<std::wstring> & outPorts) override                                { outPorts.clear(); return S_OK; }
        HRESULT  ListenTcp    (uint16_t, LinkTransport, std::unique_ptr<IByteStream> &) override           { return E_NOTIMPL; }
        HRESULT  ConnectTcp   (const std::string &, uint16_t, std::unique_ptr<IByteStream> &) override     { return E_NOTIMPL; }

        std::unique_ptr<IByteStream>  Wrap (std::shared_ptr<IByteStream> inner)
        {
            auto  wrapped = std::make_unique<ScriptedStream>();



            wrapped->inner   = std::move (inner);
            wrapped->machine = machine;
            wrapped->script  = script;
            return wrapped;
        }

        HRESULT  OpenComPort (const std::wstring &, const ComSettings &, std::unique_ptr<IByteStream> &) override { return E_NOTIMPL; }

        HRESULT  OpenCassette (const std::wstring &, const std::wstring &, std::unique_ptr<IByteStream> & outStream) override
        {
            MachineLoan::ClaimForThisThread (*machine);
            outStream = Wrap (std::make_shared<DualCassetteByteStream> (std::make_shared<EmulatedCassetteAudio> (*machine)));
            return S_OK;
        }
    };


    //  The page's steps from Receive on: its key, the file name and Return,
    //  then drive 2 in ADTPro's volume list, which appears once the PC
    //  replies. The list is drawn as the drives are scanned, and keys are
    //  read once it is whole.
    static void  AddReceiveSteps (GuestScript & script, const std::vector<std::string> & steps, const std::string & fileName)
    {
        size_t       next    = 0;
        std::string  receive = Client::GetStepKey (Client::TakeStep (steps, next, "to choose Receive."));



        Client::TakeStep (steps, next, "Type " + fileName + ", and press Return.");
        Client::TakeStep (steps, next, "ADTPro lists your drives. Select the drive with your blank disk, and press Return.");

        script.steps.push_back ({ Client::kMainMenu, [receive] (TestMachine & m) { return Client::TypeFromRead (m, receive); } });
        script.steps.push_back ({ Client::kFileName, [fileName] (TestMachine & m) { return Client::TypeFromRead (m, fileName + "\r"); } });
        script.steps.push_back ({ Client::kVolumes,  [] (TestMachine & m) { m.GetRunner().RunCycles (kScanCycles); return Client::PickDrive2 (m); } });
    }


    static std::vector<Byte>  ReadDrive2 (TestMachine & machine)
    {
        std::vector<Byte>  image;



        AssertSucceeded (Denibblizer::Denibblize (*machine.GetDiskStore().GetImage (kDiskSlot, 1), DiskFormat::Dsk, image));
        return image;
    }



    //  An offer's outcome: the offered image, drive 2's disk, the progress
    //  and screen at the end, a script step's failure, and the latest bytes
    //  each way on the line.
    struct OfferRun
    {
        std::vector<Byte>  offered;
        std::vector<Byte>  received;
        LinkOfferProgress  progress;
        std::string        screen;
        std::string        failure;
        std::string        line;
        bool               isDone = false;
    };

    //  The ADTPro page's offer on the connection `settings` opens, and the
    //  guest's Receive of the wizard's file name to drive 2, from ADTPro's
    //  main menu. The run ends at the transfer's end or the timeout.
    static OfferRun  RunOffer (
        TestMachine                       & machine,
        Factory                           & factory,
        const LinkWizardChecklist         & checklist,
        const LinkWizardConnectionFields  & fields,
        const CassoLinkSettings           & settings,
        DWORD                               timeoutMs)
    {
        std::string              fileName = TextEncoding::WideToNarrow (LinkWizardAdtProPage::kpszFile140);
        GuestScript              script;
        InMemoryCassoLinkFolder  folder;
        FakeDiskFileIo           fileIo;
        OfferRun                 run;



        script.machine  = &machine;
        factory.machine = &machine;
        factory.script  = &script;
        AddReceiveSteps (script, Client::GetPageSteps (checklist, settings.baud, {}), fileName);

        run.offered = Client::MakeOfferedDisk (checklist, CassoLinkShimBuilder::MakeShimOptions (CassoLinkShimBuilder::GetPcName(), LinkWizardRoutes::MakeSettings (checklist, fields)));

        {
            MachineLoan           loan (machine);
            CassoLinkConnections  connections (factory, folder, fileIo);

            auto  isReceived = [&] ()
            {
                return connections.GetOfferProgress (settings.name).isDone && script.GetScreenCopy().find ("COMPLETE") != std::string::npos;
            };

            connections.SetWizardLink (&settings);
            AssertSucceeded (connections.Start (settings.name));
            AssertSucceeded (connections.OfferDisk (settings.name, fileName, run.offered));

            MachineTime::WaitUntil (machine, [&] () { return isReceived() || !script.GetFailureCopy().empty(); }, timeoutMs);

            run.failure  = script.GetFailureCopy();
            run.line     = script.GetLineCopy();
            run.isDone   = isReceived() && run.failure.empty();
            run.progress = connections.GetOfferProgress (settings.name);
            connections.SetWizardLink (nullptr);
        }

        Logger::WriteMessage (script.GetLogCopy().c_str());
        run.screen   = Client::GetScreen (machine);
        run.received = ReadDrive2 (machine);
        return run;
    }


    //  An audio cable: ADTPro's audio client's Receive against the cassette
    //  connection MakeAdtProSettings returns, on the stream
    //  Win32ByteStreamFactory::OpenCassette opens. A cassette session serves
    //  both clients.
    TEST_METHOD (OnDemand_TheAudioRoute_SendsTheDisk_ToAnApple2e)
    {
        LinkWizardChecklist         checklist;
        LinkWizardConnectionFields  fields;
        CassoLinkSettings           settings;
        TestMachine                 machine ("Apple2e");
        Factory                     factory;
        OfferRun                    run;
        std::vector<std::string>    steps;
        size_t                      next = 0;



        checklist.model         = AppleModel::AppleIIe;
        checklist.hasAudioCable = true;
        checklist.hasAdtProDisk = true;
        checklist.hasBlank525   = true;
        LinkWizardRoutes::ApplyModel (checklist);

        settings = LinkWizardRoutes::MakeAdtProSettings (checklist, fields);
        Assert::IsTrue (settings.transport == LinkTransport::Cassette, L"MakeAdtProSettings returns a cassette connection for an audio cable");

        steps = Client::GetPageSteps (checklist, settings.baud, {});
        Assert::IsFalse (std::any_of (steps.begin(), steps.end(), [] (const std::string & step) { return step.find ("Configure") != std::string::npos; }), L"nothing to configure for an audio cable");

        machine.EnsureVideoTiming();
        AssertSucceeded (machine.GetDiskStore().MountFromBytes (kDiskSlot, 0, "", DiskFormat::Dsk, Client::ReadAdtProDisk()));
        AssertSucceeded (machine.GetDiskStore().MountFromBytes (kDiskSlot, 1, "", DiskFormat::Dsk, std::vector<Byte> (NibbleFormat::kImageByteSize, 0)));
        machine.PowerCycle();

        Client::TakeStep (steps, next, "Boot your ADTPro disk");
        Client::PressStartupKey (machine, steps, next);

        run = RunOffer (machine, factory, checklist, fields, settings, kAudioMs);

        Assert::IsTrue (run.failure.empty(), Client::Widen (run.failure).c_str());
        Assert::IsTrue (run.isDone, Client::Widen (std::format ("ADTPro receives the disk ({} of {} blocks):\n{}{}", run.progress.blocksSent, run.progress.totalBlocks, run.screen, run.line)).c_str());
        Assert::IsTrue (run.received == run.offered, L"drive 2 has the offered image");
    }
};
