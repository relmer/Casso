#include "Pch.h"

#include "Devices/Disk/DiskImage.h"
#include "EhmTestHelper.h"
#include "FixtureProvider.h"
#include "GuestWait.h"
#include "Machines/Apple2/Common/Denibblizer.h"
#include "Machines/Apple2/Common/Disk2Controller.h"
#include "Machines/Apple2/Common/NibbleFormat.h"
#include "MachineLoan.h"
#include "MachineTime.h"
#include "TestMachine.h"
#include "CassoLink/CassetteLinkRig.h"
#include "CassoLink/EmulatedCassetteAudio.h"
#include "CassoLink/InMemoryCassoLinkFolder.h"
#include "CassoLink/Audio/CassetteByteStream.h"
#include "CassoLink/Audio/DiskAudioRecording.h"
#include "CassoLink/Audio/DualCassetteByteStream.h"
#include "CassoLink/Audio/WasapiCassetteAudio.h"
#include "CassoLink/CassoLinkHost.h"
#include "CassoLink/LinkAudioBootstrap.h"
#include "CassoLink/LinkProgram.h"
#include "CassoLink/Session/CassoLinkThirteenSector.h"
#include "Machines/Apple2/Common/SectorDecodeReport.h"
#include "Machines/Apple2/Common/ThirteenSectorCodec.h"
#include "CassoLink/CassoLinkSession.h"
#include "FakeDiskFileIo.h"
#include "Core/TextEncoding.h"
#include "Devices/Disk/DiskImageStore.h"
#include "Devices/Tape/ITapeAudioDecoder.h"
#include "Devices/Tape/TapeImageLoader.h"
#include "Devices/Tape/WavCodec.h"
#include "Seams/IByteStreamFactory.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





////////////////////////////////////////////////////////////////////////////////
//
//  CassoLinkCassetteScenarioTests
//
//  The parts of the link over the cassette ports that take too long for a
//  unit test: the program's tape is over a minute of the machine's time, and
//  a track's nibbles most of one. CassetteLinkTests in UnitTest has the
//  sector reads and writes.
//
////////////////////////////////////////////////////////////////////////////////

TEST_CLASS (CassoLinkCassetteScenarioTests)
{
public:

    //  A factory whose cassette link is the machine's cassette port, over the
    //  stream a cassette connection opens; it has no other line. Its time is
    //  the machine's, as the stream's is the audio it hears.
    class CassetteFactory : public IByteStreamFactory
    {
    public:
        explicit CassetteFactory (TestMachine & machine) : m_machine (machine) {}

        HRESULT  ListComPorts (std::vector<std::wstring> & outPorts) override                                                     { outPorts.clear(); return S_OK; }
        HRESULT  OpenComPort  (const std::wstring &, const ComSettings &, std::unique_ptr<IByteStream> &) override               { return E_NOTIMPL; }
        HRESULT  ListenTcp    (uint16_t, LinkTransport, std::unique_ptr<IByteStream> &) override                                 { return E_NOTIMPL; }
        HRESULT  ConnectTcp   (const std::string &, uint16_t, std::unique_ptr<IByteStream> &) override                           { return E_NOTIMPL; }

        HRESULT  OpenCassette (const std::wstring &, const std::wstring &, std::unique_ptr<IByteStream> & outStream) override
        {
            MachineLoan::ClaimForThisThread (m_machine);

            m_audio   = std::make_shared<EmulatedCassetteAudio> (m_machine);
            outStream = std::make_unique<DualCassetteByteStream> (m_audio);
            return S_OK;
        }

        uint64_t  GetTickMs() override
        {
            return MachineTime::GetMs (m_machine);
        }

        void  WaitIdle (std::condition_variable_any &, std::unique_lock<std::mutex> & lock, std::stop_token stop, DWORD ms, const std::function<bool()> & isReady) override
        {
            MachineTime::RunIdle (m_machine, lock, stop, ms, isReady);
        }

    private:
        TestMachine                             & m_machine;
        std::shared_ptr<EmulatedCassetteAudio>    m_audio;
    };

    struct SessionSink : ICassoLinkSessionSink
    {
        std::mutex                                    lock;
        std::condition_variable                       changed;
        std::vector<std::shared_ptr<LinkOperation>>   done;
        std::vector<LinkState>                        states;

        void  OnStateChanged (LinkState state) override
        {
            std::lock_guard<std::mutex>  guard (lock);

            states.push_back (state);
            changed.notify_all();
        }

        void  OnProgress (const std::shared_ptr<LinkOperation> &) override
        {
        }

        void  OnDone (const std::shared_ptr<LinkOperation> & operation) override
        {
            std::lock_guard<std::mutex>  guard (lock);

            done.push_back (operation);
            changed.notify_all();
        }

        bool  WaitForDone (const std::shared_ptr<LinkOperation> & operation, DWORD timeoutMs)
        {
            std::unique_lock<std::mutex>  guard (lock);

            return changed.wait_for (guard, std::chrono::milliseconds (timeoutMs), [&] () { return std::find (done.begin(), done.end(), operation) != done.end(); });
        }

        bool  WaitForState (LinkState state, DWORD timeoutMs)
        {
            std::unique_lock<std::mutex>  guard (lock);

            return changed.wait_for (guard, std::chrono::milliseconds (timeoutMs), [&] () { return !states.empty() && states.back() == state; });
        }
    };

    static CassoLinkSettings  MakeCassetteSettings()
    {
        CassoLinkSettings  settings;



        settings.transport = LinkTransport::Cassette;
        settings.name      = CassoLinkSettings::MakeName (settings);
        return settings;
    }

    static std::vector<Byte>  OpenDos33()
    {
        FixtureProvider       fixtures;
        std::vector<uint8_t>  bytes;



        AssertSucceeded (fixtures.OpenFixture ("CassoExplorer/dos33.dsk", bytes));
        return std::vector<Byte> (bytes.begin(), bytes.end());
    }


    //  Whether the screen has the program's connection. A ][+ has it in
    //  uppercase.
    static bool  HasProgramStarted (CassetteLinkRig & rig)
    {
        std::string  screen = rig.Screen();



        std::transform (screen.begin(), screen.end(), screen.begin(), [] (char c) { return (char) toupper ((unsigned char) c); });
        return screen.find ("CASSETTE PORTS") != std::string::npos;
    }


    //  The Monitor entered, the read command typed, and the tape's audio
    //  fed into the cassette input from the machine's recorder.
    static void  LoadFromTape (CassetteLinkRig & rig)
    {
        static constexpr double  kStartSeconds = 2.0;

        TapeAudio             audio;
        std::vector<Byte>     wav;
        std::string           command;
        NullTapeAudioDecoder  mp3;
        TapeImage             image;
        std::string           error;
        double                seconds = 0.0;



        AssertSucceeded (LinkAudioBootstrap::BuildCassetteLinkAudio (audio, command));
        WavCodec::Encode (audio, wav);
        Assert::AreEqual (S_OK, TapeImageLoader::Load (wav, "cassette.wav", false, mp3, image, error), TextEncoding::NarrowToWide (error).c_str());

        seconds = (double) image.signal.lengthSamples / image.signal.sampleRate;

        rig.Type ("CALL -151\r");
        rig.Type (command);

        rig.machine.GetTape().GetDeck().Insert (std::move (image));
        rig.machine.GetTape().GetDeck().Play (*rig.machine.GetCpu()->GetBusCyclePtr());
        GuestWait::RunUntil (rig.machine, [&rig] () { return HasProgramStarted (rig); }, (uint64_t) ((seconds + kStartSeconds) * rig.machine.GetConfig().clockSpeed), L"the program is on the screen");
        rig.machine.GetTape().GetDeck().Update (*rig.machine.GetCpu()->GetBusCyclePtr());
    }


    //  The monitor reads the program from tape at its prompt, and the link
    //  then runs over the same cassette ports.
    TEST_METHOD (OnDemand_TheProgram_LoadsFromTape_AndReadsASector)
    {
        LoadsFromTapeAndReadsASector ("Apple2e");
    }

    TEST_METHOD (OnDemand_TheProgram_LoadsFromTape_AndReadsASector_OnAnApple2Plus)
    {
        LoadsFromTapeAndReadsASector ("Apple2Plus");
    }

    static void  LoadsFromTapeAndReadsASector (const char * model)
    {
        static constexpr Byte  kTrack = 17;

        const Byte       sectors[] = { 6 };
        CassetteLinkRig  rig (model, CassetteLinkRig::MakeDisk(), CassetteLinkRig::Start::AtPrompt);



        LoadFromTape (rig);
        rig.Connect();
        Assert::IsTrue (rig.ReadSectors (kTrack, sectors) == rig.GetImageSectors (kTrack, sectors));
    }


    //  A cassette connection's session on a //e whose program is running:
    //  Read disk to image writes the drive's disk over the cassette ports.
    //  The disk's data is on a full track and a partly blank one. A blank
    //  sector is sent as a short packet, so the other tracks take little time.
    TEST_METHOD (OnDemand_ACassetteSession_ReadsTheDiskToAnImage)
    {
        static constexpr DWORD   kWaitMs         = 10 * 60 * 1000;
        static constexpr size_t  kFirstDataTrack = 24;

        CassetteLinkRig                    rig ("Apple2e", OpenDos33());
        CassetteFactory                    factory (rig.machine);
        InMemoryCassoLinkFolder            folder;
        FakeDiskFileIo                     fileIo;
        SessionSink                        sink;
        std::optional<MachineLoan>         loan;
        std::unique_ptr<CassoLinkSession>  session;
        std::shared_ptr<LinkOperation>     read;



        std::fill_n (rig.disk.begin(), kFirstDataTrack * CassetteLinkRig::kTrackBytes, (Byte) 0);
        Assert::IsTrue (std::any_of (rig.disk.begin(), rig.disk.end(), [] (Byte b) { return b != 0; }), L"the disk has data");
        AssertSucceeded (rig.machine.GetDiskStore().MountFromBytes (CassetteLinkRig::kDiskSlot, 0, "", DiskFormat::Dsk, rig.disk));

        loan.emplace (rig.machine);
        session = std::make_unique<CassoLinkSession> (factory, folder, fileIo, sink);
        AssertSucceeded (session->Start (MakeCassetteSettings()));

        read = session->ReadDisk (1, "out.dsk", false);
        Assert::IsTrue (sink.WaitForDone (read, kWaitMs), L"the read finishes");
        AssertSucceeded (read->result);
        Assert::IsTrue (fileIo.files["out.dsk"] == rig.disk, L"the image is the drive's disk");

        session.reset();
    }


    //  Bootstrap on a cassette connection sends the program's tape through
    //  the output, the monitor's read command typed first, and the link
    //  connects on the same cables.
    TEST_METHOD (OnDemand_ACassetteSession_SendsTheTape_AndConnects)
    {
        static constexpr DWORD  kWaitMs = 5 * 60 * 1000;

        CassetteLinkRig                    rig ("Apple2e", OpenDos33(), CassetteLinkRig::Start::AtPrompt);
        CassetteFactory                    factory (rig.machine);
        InMemoryCassoLinkFolder            folder;
        FakeDiskFileIo                     fileIo;
        SessionSink                        sink;
        std::optional<MachineLoan>         loan;
        std::unique_ptr<CassoLinkSession>  session;
        std::shared_ptr<LinkOperation>     bootstrap;
        std::vector<double>                halves;
        std::string                        command;



        AssertSucceeded (LinkAudioBootstrap::BuildCassetteLinkRecord (halves, command));
        rig.Type ("CALL -151\r");
        rig.Type (command);

        loan.emplace (rig.machine);
        session = std::make_unique<CassoLinkSession> (factory, folder, fileIo, sink);
        AssertSucceeded (session->StartWithBootstrap (MakeCassetteSettings(), bootstrap));

        Assert::IsTrue (sink.WaitForDone (bootstrap, kWaitMs), L"the bootstrap finishes");
        AssertSucceeded (bootstrap->result);
        Assert::IsTrue (sink.WaitForState (LinkState::Ready, kWaitMs), L"the link is ready");

        session.reset();
    }


    //  A 13-sector disk's first track written over the cassette ports of a
    //  //e, then the write canceled: the track's stream is longer than a
    //  burst, so it arrives in two, the second after the Apple stores the
    //  first. The tracks after it have the 16-sector disk's data.
    TEST_METHOD (OnDemand_AThirteenSectorTrack_IsWrittenOverTheCassettePorts)
    {
        static constexpr int     kTracks       = 1;
        static constexpr size_t  kWrittenBytes = kTracks * ThirteenSectorCodec::kSectorsPerTrack * ThirteenSectorCodec::kSectorByteSize;

        CassetteLinkRig     rig ("Apple2e", CassetteLinkRig::MakeDisk());
        std::vector<Byte>   module;
        std::vector<Byte>   sectors (ThirteenSectorCodec::kImageByteSize);
        CassoLinkStatus     status;
        std::vector<Byte>   onDisk;
        std::vector<Byte>   others;
        SectorDecodeReport  report;
        int                 written = 0;
        HRESULT             result  = S_OK;



        for (size_t at = 0; at < sectors.size(); at++)
        {
            sectors[at] = (Byte) (at * 7 + at / 256 + 5);
        }

        AssertSucceeded (LinkProgram::BuildThirteenSectorModule (module, LinkChip::Cassette));
        AssertSucceeded (rig.host->EnsureModule (module));

        result = CassoLinkThirteenSector::WriteDisk (*rig.host, 1, sectors, [&] (int) { written++; }, [&] () { return written == kTracks; }, status);
        Assert::AreEqual (HRESULT_FROM_WIN32 (ERROR_CANCELLED), result);
        Assert::AreEqual ((Byte) 0, status.error);

        ThirteenSectorCodec::Denibblize (*rig.machine.GetDiskStore().GetImage (CassetteLinkRig::kDiskSlot, 0), onDisk, report);
        Assert::IsTrue (std::equal (onDisk.begin(), onDisk.begin() + (ptrdiff_t) kWrittenBytes, sectors.begin()), L"the drive's disk has the sectors written");

        AssertSucceeded (Denibblizer::Denibblize (*rig.machine.GetDiskStore().GetImage (CassetteLinkRig::kDiskSlot, 0), DiskFormat::Dsk, others, report));
        Assert::AreEqual (rig.disk.size(), others.size());
        Assert::IsTrue (std::equal (others.begin() + (ptrdiff_t) (kTracks * CassetteLinkRig::kTrackBytes), others.end(), rig.disk.begin() + (ptrdiff_t) (kTracks * CassetteLinkRig::kTrackBytes)), L"the other tracks are not written");
    }


    //  Convert to disk audio's recording, sent into a //e at the monitor
    //  with its read command typed and no PC answering, writes the disk in
    //  drive 1. It stops when the arm is on the second track, before that
    //  track's stream, so only the first is written. The program and that
    //  track are well within the part of the recording played.
    TEST_METHOD (OnDemand_ADiskRecording_WritesItsFirstTrack_WithNoPcAnswering)
    {
        static constexpr uint32_t  kRate       = 44100;
        static constexpr int       kTracks     = 1;
        static constexpr size_t    kPlayedPart = 10;
        static constexpr DWORD     kStepMs     = 100;

        CassetteLinkRig     rig ("Apple2e", CassetteLinkRig::MakeDisk(), CassetteLinkRig::Start::AtPrompt);
        std::vector<Byte>   sectors  (NibbleFormat::kImageByteSize);
        std::vector<Byte>   expected = rig.disk;
        std::vector<float>  samples;
        std::vector<float>  heard;
        std::vector<Byte>   written;
        std::string         command;
        double              ms       = 0.0;



        for (size_t at = 0; at < sectors.size(); at++)
        {
            sectors[at] = (Byte) (at * 11 + at / 256 + 3);
        }

        std::copy_n (sectors.begin(), kTracks * CassetteLinkRig::kTrackBytes, expected.begin());

        AssertSucceeded (DiskAudioRecording::Build (sectors, kRate, samples, command));
        samples.resize (samples.size() / kPlayedPart);

        rig.Type ("CALL -151\r");
        rig.Type (command);
        rig.Connect (EmulatedCassetteAudio::Faults(), kRate);

        AssertSucceeded (rig.audio->Play (samples));
        ms = (double) samples.size() * 1000.0 / kRate;

        for (double played = 0.0; played < ms && rig.machine.GetRefs().diskController->GetLines().GetCurrentTrack() < kTracks; played += kStepMs)
        {
            AssertSucceeded (rig.audio->Capture (kStepMs, heard));
        }

        Assert::AreEqual (kTracks, rig.machine.GetRefs().diskController->GetLines().GetCurrentTrack(), rig.WideScreen().c_str());
        AssertSucceeded (Denibblizer::Denibblize (*rig.machine.GetDiskStore().GetImage (CassetteLinkRig::kDiskSlot, 0), DiskFormat::Dsk, written));
        Assert::IsTrue (written == expected, rig.WideScreen().c_str());
    }


    //  This PC's default sound devices, run only when CASSO_CASSETTE_AUDIO is
    //  set: they open, a burst is sent, and the input is captured. With
    //  CASSO_CASSETTE_LOOPBACK set too, and the output cabled to the input,
    //  the burst decodes.
    TEST_METHOD (OnDemand_TheSoundDevices_SendABurst)
    {
        static constexpr DWORD  kListenMs = 3000;

        std::vector<AudioDeviceChoice>  outputs;
        std::vector<AudioDeviceChoice>  inputs;
        std::vector<Byte>               bytes   = { 1, 2, 3, 0x55, 0xAA, 0xFF };
        std::vector<double>             halves;
        std::vector<float>              samples;
        std::vector<float>              heard;
        std::vector<Byte>               burst;
        WasapiCassetteAudio             audio;
        CassetteDecoder                 decoder (WasapiCassetteAudio::kSampleRate);
        size_t                          length  = 0;
        char                          * value   = nullptr;
        bool                            enabled = _dupenv_s (&value, &length, "CASSO_CASSETTE_AUDIO") == 0 && value != nullptr;
        bool                            looped  = false;



        free (value);
        value = nullptr;

        if (!enabled)
        {
            return;
        }

        looped = _dupenv_s (&value, &length, "CASSO_CASSETTE_LOOPBACK") == 0 && value != nullptr;
        free (value);

        AssertSucceeded (WasapiCassetteAudio::ListDevices (false, outputs));
        AssertSucceeded (WasapiCassetteAudio::ListDevices (true, inputs));
        Logger::WriteMessage (std::format ("{} outputs, {} inputs\n", outputs.size(), inputs.size()).c_str());

        AssertSucceeded (audio.Open (L"", L""));

        CassetteCodec::AppendBurst (bytes, halves);
        CassetteCodec::Render (halves, audio.GetSampleRate(), CassetteByteStream::kAmplitude, samples);
        AssertSucceeded (audio.Play (samples));
        Assert::IsTrue (audio.GetPlayingMs() > 0.0);

        AssertSucceeded (audio.Capture (kListenMs, heard));
        Assert::IsFalse (heard.empty(), L"the input is captured");

        decoder.Push (heard);

        if (looped)
        {
            Assert::IsTrue (decoder.PopBurst (burst) && burst == bytes, L"the burst comes back through the cable");
        }
    }
};
