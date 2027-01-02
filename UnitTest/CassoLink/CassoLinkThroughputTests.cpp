#include "Pch.h"

#include "../EhmTestHelper.h"
#include "FakeApple.h"
#include "InMemoryCassoLinkFolder.h"
#include "../EmuTests/FakeDiskFileIo.h"
#include "CassoLink/CassoLinkCodec.h"
#include "CassoLink/CassoLinkHost.h"
#include "CassoLink/CassoLinkSession.h"
#include "CassoLink/LinkProgram.h"
#include "CassoLink/LinkThroughput.h"
#include "Core/TextEncoding.h"
#include "Machines/Apple2/Common/NibbleFormat.h"
#include "Seams/InProcessByteStream.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





////////////////////////////////////////////////////////////////////////////////
//
//  CassoLinkThroughputTests
//
//  The host's counts of the bytes on the line each way, the time they took
//  and the share of it the line was busy, on an in-process line in virtual
//  time.
//
////////////////////////////////////////////////////////////////////////////////

TEST_CLASS (CassoLinkThroughputTests)
{
public:

    static constexpr DWORD   kBaud      = 115200;
    static constexpr double  kTolerance = 0.0001;

    struct Line
    {
        std::shared_ptr<InProcessByteStream>  hostEnd;
        std::shared_ptr<InProcessByteStream>  appleEnd;
        InMemoryCassoLinkFolder               folder;
        std::unique_ptr<CassoLinkHost>        host;

        Line()
        {
            InProcessByteStream::CreateVirtualPair (hostEnd, appleEnd, true);
            host = std::make_unique<CassoLinkHost> (hostEnd, folder, [] () { return std::array<Byte, 4> {}; });
        }

        //  A Ready from the Apple, read by the host, whose reply is an Idle.
        //  Returns the Ready's bytes on the line.
        size_t  ServeReady()
        {
            std::vector<Byte>  wire;



            Assert::AreEqual (S_OK, CassoLinkCodec::Encode (CassoLinkCodec::kReady, { { (Byte) (LinkProgram::kProgramVersion & 0xFF), (Byte) (LinkProgram::kProgramVersion >> 8), LinkProgram::kShimVersion, 0x03 } }, wire));
            Assert::AreEqual (S_OK, appleEnd->Write (wire.data(), wire.size()));
            Assert::AreEqual (S_OK, host->ServeOne (1000));

            return wire.size();
        }
    };



    TEST_METHOD (BytesEachWay_AreCountedAsTheyAreOnTheLine)
    {
        Line            line;
        LinkThroughput  figures;
        size_t          fromApple = 0;



        line.host->StartThroughput (kBaud);
        fromApple = line.ServeReady() + line.ServeReady();
        Assert::AreEqual (S_OK, line.host->PromptReady());
        figures   = line.host->GetThroughput();

        Assert::IsTrue (line.appleEnd->GetReadableCount() > 0, L"the host sent a Hello");
        Assert::AreEqual<uint64_t> (line.appleEnd->GetReadableCount(), figures.sentBytes);
        Assert::AreEqual<uint64_t> (fromApple, figures.receivedBytes);
        Assert::AreEqual (kBaud, figures.baud);
    }



    TEST_METHOD (BytesInTheTextForm_AreCountedAsTwoCharactersEach)
    {
        Line               line;
        std::vector<Byte>  wire;
        std::vector<Byte>  text;



        Assert::AreEqual (S_OK, CassoLinkCodec::Encode (CassoLinkCodec::kReady, { { (Byte) (LinkProgram::kProgramVersion & 0xFF), (Byte) (LinkProgram::kProgramVersion >> 8), LinkProgram::kShimVersion, 0x03 } }, wire));

        for (Byte b : wire)
        {
            text.push_back ((Byte) (0x40 | (b >> 4)));
            text.push_back ((Byte) (0x60 | (b & 0x0F)));
        }

        line.host->StartThroughput (kBaud);
        Assert::AreEqual (S_OK, line.appleEnd->Write (text.data(), text.size()));
        Assert::AreEqual (S_OK, line.host->ServeOne (1000));

        Assert::AreEqual<uint64_t> (text.size(), line.host->GetThroughput().receivedBytes);
        Assert::AreEqual<uint64_t> (line.appleEnd->GetReadableCount(), line.host->GetThroughput().sentBytes);
    }



    TEST_METHOD (ElapsedTime_IsTheLinksClockSinceTheStart)
    {
        Line  line;



        line.appleEnd->Advance (700);
        line.host->StartThroughput (kBaud);
        line.appleEnd->Advance (2500);

        Assert::AreEqual<uint64_t> (2500, line.host->GetThroughput().elapsedMs);
    }



    TEST_METHOD (AStart_ClearsTheCounts)
    {
        Line  line;



        line.host->StartThroughput (kBaud);
        line.ServeReady();
        line.appleEnd->Advance (100);
        line.host->StartThroughput (0);

        Assert::AreEqual<uint64_t> (0, line.host->GetThroughput().sentBytes);
        Assert::AreEqual<uint64_t> (0, line.host->GetThroughput().receivedBytes);
        Assert::AreEqual<uint64_t> (0, line.host->GetThroughput().elapsedMs);
        Assert::AreEqual<DWORD>    (0, line.host->GetThroughput().baud);
    }



    //  11,520 bytes take a second at 115,200 baud, 10 bits a byte.
    TEST_METHOD (LineBusy_IsTheLinesTimeForTheBytesOverTheElapsedTime)
    {
        LinkThroughput  figures { 1520, 10000, 4000, kBaud };



        Assert::IsTrue   (figures.GetLineBusy().has_value());
        Assert::AreEqual (0.25, *figures.GetLineBusy(), kTolerance);
        Assert::AreEqual (1520.0  / 1024.0 / 4.0, figures.GetSentRate(),     kTolerance);
        Assert::AreEqual (10000.0 / 1024.0 / 4.0, figures.GetReceivedRate(), kTolerance);
    }



    //  An emulated Apple's port moves bytes faster than its speed when the
    //  machine runs faster than real time.
    TEST_METHOD (LineBusy_IsOverOne_ForAnAppleFasterThanRealTime)
    {
        LinkThroughput  figures { 0, 115200, 1000, kBaud };



        Assert::AreEqual (10.0, *figures.GetLineBusy(), kTolerance);
    }



    TEST_METHOD (ALinkWithNoBaudRate_HasRatesAndNoLineBusy)
    {
        LinkThroughput  figures { 2048, 4096, 1000, 0 };



        Assert::IsFalse  (figures.GetLineBusy().has_value());
        Assert::AreEqual (2.0, figures.GetSentRate(),     kTolerance);
        Assert::AreEqual (4.0, figures.GetReceivedRate(), kTolerance);
        Assert::AreEqual (std::string ("2048 bytes to the computer (2.00 KB/s), 4096 bytes from it (4.00 KB/s), 1.000 s"), figures.Describe());
    }



    TEST_METHOD (NoElapsedTime_HasNoRates)
    {
        LinkThroughput  figures { 2048, 4096, 0, kBaud };



        Assert::IsFalse  (figures.GetLineBusy().has_value());
        Assert::AreEqual (0.0, figures.GetSentRate(),     kTolerance);
        Assert::AreEqual (0.0, figures.GetReceivedRate(), kTolerance);
    }



    TEST_METHOD (Describe_HasTheLineBusyShareAndTheBaudRate)
    {
        LinkThroughput  figures { 1520, 10000, 4000, kBaud };



        Assert::AreEqual (std::string ("1520 bytes to the computer (0.37 KB/s), 10000 bytes from it (2.44 KB/s), 4.000 s, line busy 25.0% at 115200 baud"), figures.Describe());
    }



    struct Sink : ICassoLinkSessionSink
    {
        std::mutex                lock;
        std::condition_variable   changed;
        std::vector<std::string>  figures;
        bool                      isDone  = false;
        bool                      isReady = false;

        void  OnThroughput (const std::string & text) override
        {
            std::lock_guard<std::mutex>  guard (lock);

            figures.push_back (text);
        }

        void  OnStateChanged (LinkState state) override
        {
            std::lock_guard<std::mutex>  guard (lock);

            isReady = isReady || state == LinkState::Ready;
            changed.notify_all();
        }

        void  OnProgress (const std::shared_ptr<LinkOperation> &) override
        {
        }

        void  OnDone (const std::shared_ptr<LinkOperation> &) override
        {
            std::lock_guard<std::mutex>  guard (lock);

            isDone = true;
            changed.notify_all();
        }

        bool  WaitFor (const bool & flag)
        {
            std::unique_lock<std::mutex>  guard (lock);

            return changed.wait_for (guard, std::chrono::seconds (20), [&flag] () { return flag; });
        }
    };



    //  FakeApple's line, on which each write takes kWriteMs, since the fake
    //  replies in no virtual time.
    struct TimedStream : IByteStream
    {
        static constexpr uint64_t  kWriteMs = 10;

        std::unique_ptr<IByteStream>  inner;
        std::atomic<uint64_t>         spentMs { 0 };

        HRESULT  Write (const Byte * data, size_t count) override                                    { spentMs += kWriteMs; return inner->Write (data, count); }
        HRESULT  Read  (Byte * buffer, size_t capacity, DWORD timeoutMs, size_t & outRead) override  { return inner->Read (buffer, capacity, timeoutMs, outRead); }
        void     Pause (uint64_t microseconds) override                                              { inner->Pause (microseconds); }

        size_t  GetReadableCount() override { return inner->GetReadableCount(); }

        bool  IsClosed() const override { return inner->IsClosed(); }

        void  Close() override { inner->Close(); }

        uint64_t  GetTickMs() override { return inner->GetTickMs() + spentMs; }
    };

    struct TimedFactory : FakeAppleFactory
    {
        using FakeAppleFactory::FakeAppleFactory;
        using FakeAppleFactory::ConnectTcp;

        HRESULT  ConnectTcp (const std::string & host, uint16_t port, std::unique_ptr<IByteStream> & outStream) override
        {
            auto     timed = std::make_unique<TimedStream>();
            HRESULT  hr    = FakeAppleFactory::ConnectTcp (host, port, timed->inner);



            outStream = std::move (timed);
            return hr;
        }
    };



    //  A whole disk read over a session on `transport`: its line in the log.
    static std::string  ReadADisk (LinkTransport transport)
    {
        FakeApple                          apple;
        TimedFactory                       factory { apple };
        InMemoryCassoLinkFolder            folder;
        FakeDiskFileIo                     fileIo;
        Sink                               sink;
        CassoLinkSettings                  settings;
        std::unique_ptr<CassoLinkSession>  session;



        apple.drives[0].resize (NibbleFormat::kImageByteSize);

        for (size_t at = 0; at < apple.drives[0].size(); at++)
        {
            apple.drives[0][at] = (Byte) (at * 7 + (at >> 8));
        }

        settings.name      = "Test";
        settings.transport = transport;
        settings.address   = "127.0.0.1:6502";

        session = std::make_unique<CassoLinkSession> (factory, folder, fileIo, sink);
        AssertSucceeded (session->Start (settings));
        Assert::IsTrue (sink.WaitFor (sink.isReady), L"the link is ready");

        session->ReadDisk (1, "C:\\Box\\d1.dsk", false);
        Assert::IsTrue (sink.WaitFor (sink.isDone), L"the read finishes");
        session.reset();

        Assert::AreEqual<size_t> (1, sink.figures.size(), L"one line for the operation");
        return sink.figures[0];
    }



    TEST_METHOD (AnOperation_HasItsThroughputInTheSessionsLog)
    {
        std::string  text = ReadADisk (LinkTransport::Emulated);



        Assert::IsTrue (text.starts_with ("Throughput: Sending D1 to PC: "), TextEncoding::NarrowToWide (text).c_str());
        Assert::IsTrue (text.find ("line busy")      != std::string::npos,  TextEncoding::NarrowToWide (text).c_str());
        Assert::IsTrue (text.find ("at 115200 baud") != std::string::npos,  TextEncoding::NarrowToWide (text).c_str());
    }



    TEST_METHOD (AnOperationOverAnUthernetII_HasNoLineBusy)
    {
        std::string  text = ReadADisk (LinkTransport::Uthernet);



        Assert::IsTrue (text.find ("bytes from it") != std::string::npos, TextEncoding::NarrowToWide (text).c_str());
        Assert::IsTrue (text.find ("baud")          == std::string::npos, TextEncoding::NarrowToWide (text).c_str());
    }
};
