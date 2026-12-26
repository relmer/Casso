#include "Pch.h"

#include "../EhmTestHelper.h"
#include "../Inspector/RepairFixtures.h"
#include "CassoLink/CassoLinkCodec.h"
#include "CassoLink/CassoLinkHost.h"
#include "CassoLink/LinkProgram.h"
#include "VirtualTimeRig.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





////////////////////////////////////////////////////////////////////////////////
//
//  CassoLinkIIgsBaudTests
//
//  The link on the machine with a IIgs's parts at 230,400 baud, and at 115,200
//  when the PC's port, its cable, or the start of a session doesn't work at
//  the faster rate. Each end of the line reads at its speed, so bytes sent at
//  the other speed arrive as a UART reads them (VirtualTimeLine).
//
////////////////////////////////////////////////////////////////////////////////

TEST_CLASS (CassoLinkIIgsBaudTests)
{
public:

    static constexpr DWORD         kFast      = LinkProgram::kIIgsBaud;
    static constexpr DWORD         kNormal    = LinkProgram::kFallbackBaud;
    static constexpr Byte          kTrack     = 17;
    static constexpr const char *  kSpeedLine = "> Set speed";

    static VirtualTimeRig::Options  MakeOptions()
    {
        VirtualTimeRig::Options  options;



        options.machineId = "Apple2eGs";
        options.disk      = RepairFixtures::MakeDos33();

        return options;
    }

    static void  AssertThat (const VirtualTimeRig & rig, bool condition, const std::string & what)
    {
        Assert::IsTrue (condition, TextEncoding::NarrowToWide (condition ? what : what + rig.Describe (0)).c_str());
    }

    static void  AssertSpeed (const VirtualTimeRig & rig, DWORD baud, const std::string & what)
    {
        AssertThat (rig, rig.isReady, what + ": the link is ready");
        Assert::AreEqual<DWORD> (baud, rig.line.GetPortBaud(), TextEncoding::NarrowToWide (what + ": the Apple's port").c_str());
        Assert::AreEqual<DWORD> (baud, rig.line.GetPcBaud(),   TextEncoding::NarrowToWide (what + ": the PC's port").c_str());
    }

    //  Reads a sector as an operation of the session, and returns whether it
    //  has the disk's bytes.
    static bool  ReadSector (VirtualTimeRig & rig, Byte sector)
    {
        std::vector<Byte>  sectors = { sector };
        std::vector<Byte>  data;
        bool               isDone  = rig.Await (rig.session->RunSiderReport ([&data, &sectors] (CassoLinkHost & host, LinkOperation &, const std::function<void (int)> &, const std::function<bool()> &)
        {
            CassoLinkStatus  status;



            return host.ReadSectors (1, kTrack, sectors, data, status);
        }));



        return isDone && data == VirtualTimeRig::GetSectors (rig.options.disk, kTrack, sectors);
    }

    //  Once the program finds the PC gone, its port goes back to the speed a
    //  new session starts at.
    TEST_METHOD (APcGoneAndBack_StartsAt115200AndGoesTo230400)
    {
        static constexpr uint64_t  kIdleMs = 3000;      // for the program to measure the time between heartbeats
        static constexpr uint64_t  kStepUs = 1'000'000;
        static constexpr int       kSteps  = 10;

        VirtualTimeRig  rig (MakeOptions());



        AssertSpeed (rig, kFast, "the first session");

        rig.RunFor (kIdleMs);
        rig.CutPc();

        for (int step = 0; step < kSteps && rig.line.GetPortBaud() == kFast; step++)
        {
            rig.line.Advance (kStepUs);
        }

        Assert::AreEqual<DWORD> (kNormal, rig.line.GetPortBaud(), L"with the PC gone");

        rig.ConnectAgain();
        AssertSpeed (rig, kFast, "the second session");
        AssertThat (rig, ReadSector (rig, 1), "a sector is read");
    }

    //  The Apple's port is at 230,400 as the PC opens its port at 115,200.
    TEST_METHOD (APcBackAtOnce_Connects)
    {
        VirtualTimeRig  rig (MakeOptions());



        AssertSpeed (rig, kFast, "the first session");

        rig.CutPc();
        rig.ConnectAgain();
        AssertSpeed (rig, kFast, "the second session");
        AssertThat (rig, ReadSector (rig, 1), "a sector is read");
    }

    TEST_METHOD (APcPortThatDoesntOpenAt230400_LinksAt115200)
    {
        VirtualTimeRig::Options  options = MakeOptions();



        options.mostBaud = kNormal;

        VirtualTimeRig  rig (std::move (options));

        AssertSpeed (rig, kNormal, "the session");
        AssertThat (rig, ReadSector (rig, 1), "a sector is read");
    }

    TEST_METHOD (ACableTooSlowFor230400_LinksAt115200)
    {
        VirtualTimeRig::Options  options = MakeOptions();



        options.cableBaud = kNormal;

        VirtualTimeRig  rig (std::move (options));

        AssertSpeed (rig, kNormal, "the session");
        AssertThat (rig, ReadSector (rig, 1), "a sector is read");
    }

    //  The rate passes the first short packets and then no more.
    TEST_METHOD (ALinkLostInItsFirstTransfer_IsAt115200AfterThat)
    {
        VirtualTimeRig  rig (MakeOptions());
        size_t          from = 0;



        AssertSpeed (rig, kFast, "the first connection");

        rig.line.SetCableBaud (kNormal);
        Assert::IsFalse (ReadSector (rig, 1), L"the transfer fails");
        AssertThat (rig, rig.line.RunUntil ([&rig] () { return rig.session->GetState() == LinkState::Ready; }, VirtualTimeRig::kConnectMs), "the link is ready again");
        AssertSpeed (rig, kNormal, "the second connection");
        AssertThat (rig, ReadSector (rig, 2), "a sector is read");

        from = rig.sink.lines.size();
        rig.RunFor (500);
        AssertThat (rig, rig.sink.CountLines (from, kSpeedLine) == 0, "the speed isn't set again");
    }

    //  No Acknowledge follows a damaged Set speed, so the PC looks for the
    //  Apple at each speed and then sends another.
    TEST_METHOD (ADamagedSetSpeed_IsSentAgain)
    {
        VirtualTimeRig  rig (MakeOptions());



        AssertSpeed (rig, kFast, "the first session");

        rig.CutPc();
        rig.line.Damage (CassoLinkCodec::kSetSpeed, "pc:flip@6");
        rig.ConnectAgain();
        AssertSpeed (rig, kFast, "the second session");
        AssertThat (rig, ReadSector (rig, 1), "a sector is read");
    }

    //  Bytes at the wrong speed are never a packet's start: at twice the
    //  speed, each bit but the first is read twice.
    TEST_METHOD (NoByteSentAt115200_IsReadAsAStartAt230400)
    {
        for (int value = 0; value < 256; value++)
        {
            const Byte         sent[] = { (Byte) value };
            std::vector<Byte>  read   = VirtualTimeLine::Resample (sent, kNormal, kFast);

            Assert::IsTrue (std::ranges::find (read, CassoLinkCodec::kStart) == read.end(), std::format (L"{:02X}", value).c_str());
        }
    }
};
