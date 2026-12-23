#include "Pch.h"

#include "EhmTestHelper.h"
#include "FixtureProvider.h"
#include "GuestSession.h"
#include "Machines/Apple2/Common/SectorInterleave.h"
#include "SharedBoot.h"
#include "TestMachine.h"
#include "TextScreenScraper.h"
#include "CassoLink/CassoLinkHost.h"
#include "CassoLink/LinkBootstrap.h"
#include "CassoLink/Session/CassoLinkConnector.h"
#include "Core/TextEncoding.h"
#include "Devices/Disk/DiskImageStore.h"
#include "Seams/InProcessByteStream.h"
#include "CassoLink/InMemoryCassoLinkFolder.h"
#include "CassoLink/SteppedByteStream.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





////////////////////////////////////////////////////////////////////////////////
//
//  CassoLinkDosProbeTests
//
//  The prompt probe and the typed bootstrap on a //c's firmware under DOS 3.3,
//  with IN#2 and Ctrl-A 14B typed, all on one boot. The probe's and
//  the loader's lines are written to port 2 at the session's pace, converted
//  to the machine's cycles, and each $A5 has to arrive within the session's
//  wait for it, also in cycles. The machine runs only when the test runs it,
//  so nothing depends on the PC's clock.
//
////////////////////////////////////////////////////////////////////////////////

TEST_CLASS (CassoLinkDosProbeTests)
{
public:

    static constexpr uint64_t  kClockHz       = 1'020'484;
    static constexpr uint64_t  kKeyCycles     = 100'000;
    static constexpr uint64_t  kStepCycles    = 17'030;
    static constexpr uint64_t  kCharCycles    = (uint64_t) LinkBootstrap::kCharPauseUs * kClockHz / 1'000'000;
    static constexpr uint64_t  kLineCycles    = (uint64_t) LinkBootstrap::kLinePauseMs * kClockHz / 1'000;
    static constexpr uint64_t  kProbeWait     = (uint64_t) CassoLinkConnector::kPromptProbeWaitMs * kClockHz / 1'000;
    static constexpr uint64_t  kLoaderWait    = (uint64_t) LinkBootstrap::kLoaderReadyWaitMs * kClockHz / 1'000;
    static constexpr DWORD     kBootstrapBaud = 9600;
    static constexpr int       kPort          = 2;
    static constexpr Word      kRwtsStart     = 0xBD00;
    static constexpr Word      kRwtsEnd       = 0xBFFF;
    static constexpr Byte      kCatalogTrack  = 17;

    struct Rig
    {
        TestMachine                           machine { "Apple2c" };
        std::shared_ptr<InProcessByteStream>  machineEnd;
        std::shared_ptr<InProcessByteStream>  pcEnd;

        //  Under DOS 3.3 booted from its master, with IN#2 and Ctrl-A 14B
        //  typed.
        Rig()
        {
            machine.SetVideoTiming (std::make_unique<VideoTiming>());
            machine.GetCpu()->SetVideoTiming (machine.GetVideoTiming());
            machine.PowerCycle();

            AssertSucceeded (machine.GetDiskStore().MountFromBytes (6, 0, "master.dsk", DiskFormat::Dsk, GuestSession::RequireDos33Master()));
            SharedBoot::Boot (machine, L"DOS 3.3's master");

            InProcessByteStream::CreatePair (machineEnd, pcEnd);
            Assert::AreEqual (S_OK, machine.AttachSerialStream (kPort, machineEnd));

            Type ("IN#2\r");
            Type ("\x01" "14B");
        }

        void  Type (const char * text)
        {
            for (size_t i = 0; text[i] != '\0'; i++)
            {
                machine.GetRefs().iieKeyboard->PressKey ((Byte) text[i]);
                machine.RunCycles (kKeyCycles);
            }
        }

        //  Each line a character at a time, as LinkBootstrap::Send writes it,
        //  with its first `dropped` characters left out.
        void  Send (const std::vector<std::string> & lines, size_t dropped = 0)
        {
            for (const std::string & line : lines)
            {
                for (size_t at = std::min (dropped, line.size()); at < line.size(); at++)
                {
                    AssertSucceeded (pcEnd->Write (reinterpret_cast<const Byte *> (line.data() + at), 1));
                    machine.RunCycles (kCharCycles);
                }

                machine.RunCycles (kLineCycles);
            }
        }

        //  Runs the machine until $A5 arrives or `budget` cycles pass, and
        //  returns the cycles it took, or UINT64_MAX when it never arrived.
        uint64_t  AwaitReady (uint64_t budget)
        {
            Byte      got[64] = {};
            size_t    read    = 0;
            uint64_t  spent   = 0;

            while (spent <= budget)
            {
                AssertSucceeded (pcEnd->Read (got, sizeof (got), 0, read));

                if (std::find (got, got + read, LinkBootstrap::kLoaderReady) != got + read)
                {
                    return spent;
                }

                machine.RunCycles (kStepCycles);
                spent += kStepCycles;
            }

            return UINT64_MAX;
        }

        static std::vector<std::string>  ProbeLines()
        {
            std::vector<std::string>  lines (std::begin (CassoLinkConnector::kPromptProbe), std::end (CassoLinkConnector::kPromptProbe));



            lines.insert (lines.begin(), LinkBootstrap::kCancelLine);
            return lines;
        }

        std::string  Screen()
        {
            std::string  text;

            for (const std::string & row : TextScreenScraper::Scrape (machine))
            {
                text += row + "|";
            }

            return text;
        }
    };

    static void  AssertReadyInTime (uint64_t spent, uint64_t budget, const wchar_t * what)
    {
        Assert::IsTrue (spent != UINT64_MAX, std::format (L"{}: no $A5 within {} cycles", what, budget).c_str());
    }



    //  The probe, first with the first two characters of each line missing.
    //  On a real //c under DOS 3.3, the first characters of a probe line typed
    //  after the line before it ran were dropped. Then the loader typed into
    //  the monitor and the shim sent to it, the program loaded by the host and
    //  both drives read, and Escape. RWTS at $BD00 to $BFFF is intact, and
    //  DOS's CATALOG reads drive 1 with no I/O error.
    TEST_METHOD (UnderDos_TheProbesTheBootstrapAndALink_LeaveDosWorkingAfterEscape)
    {
        static constexpr size_t  kDropped = 2;



        Rig                                  rig;
        FixtureProvider                      fixtures;
        std::vector<uint8_t>                 bytes;
        std::vector<Byte>                    disk;
        std::vector<Byte>                    rwts;
        std::vector<std::string>             lines;
        std::vector<Byte>                    transfer;
        std::vector<Byte>                    data;
        CassoLinkStatus                      status;
        InMemoryCassoLinkFolder              folder;
        const Byte                           sector[] = { 0 };
        std::string                          screen;
        std::vector<std::string>             rows;

        AssertSucceeded (fixtures.OpenFixture ("CassoExplorer/dos33.dsk", bytes));
        disk.assign (bytes.begin(), bytes.end());
        AssertSucceeded (rig.machine.GetDiskStore().MountFromBytes (6, 1, "", DiskFormat::Dsk, disk));

        for (Word at = kRwtsStart; at <= kRwtsEnd; at++)
        {
            rwts.push_back (rig.machine.GetMemoryBus().ReadByte (at));
        }

        rig.Send ({ std::begin (CassoLinkConnector::kPromptProbe), std::end (CassoLinkConnector::kPromptProbe) }, kDropped);
        AssertReadyInTime (rig.AwaitReady (kProbeWait), kProbeWait, L"the probe with characters missing");
        rig.machine.RunCycles (kLineCycles);

        rig.Send (Rig::ProbeLines());
        AssertReadyInTime (rig.AwaitReady (kProbeWait), kProbeWait, L"the probe");

        AssertSucceeded (LinkBootstrap::BuildLines (lines));
        rig.Send (lines);
        AssertReadyInTime (rig.AwaitReady (kLoaderWait), kLoaderWait, L"the loader");

        AssertSucceeded (LinkBootstrap::BuildShimTransfer (kBootstrapBaud, transfer));
        AssertSucceeded (rig.pcEnd->Write (transfer.data(), transfer.size()));

        {
            CassoLinkHost  host (std::make_shared<SteppedByteStream> (rig.machine, rig.pcEnd), folder, [] () { return std::array<Byte, 4> {}; });

            AssertSucceeded (host.SetColumns (true));

            for (Byte drive : { (Byte) 1, (Byte) 2 })
            {
                AssertSucceeded (host.ReadSectors (drive, kCatalogTrack, sector, data, status));
                Assert::AreEqual<int> (CassoLinkHost::kErrorNone, status.error, std::format (L"drive {}'s catalog", drive).c_str());
            }

            size_t  offset = (size_t) (kCatalogTrack * 16 + SectorInterleave::GetDosFileIndexForPhysicalSector (0)) * 256;

            Assert::IsTrue (std::equal (data.begin(), data.end(), disk.begin() + (ptrdiff_t) offset), L"drive 2's catalog sector");
        }

        screen = rig.Screen();
        Assert::AreNotEqual (std::string::npos, screen.find ("CassoLink"), L"the program's status screen, before Escape");

        rig.machine.GetRefs().iieKeyboard->PressKey (0x1B);
        SharedBoot::RunToPrompt (rig.machine, 2 * kClockHz, SharedBoot::kLineQuietCycles, L"DOS after Escape");

        for (size_t i = 0; i < rwts.size(); i++)
        {
            Word  at = (Word) (kRwtsStart + i);

            Assert::AreEqual<int> (rwts[i], rig.machine.GetMemoryBus().ReadByte (at), std::format (L"RWTS at ${:04X}", at).c_str());
        }

        rows = SharedBoot::Type (rig.machine, "CATALOG");
        Assert::IsFalse (GuestSession::AnyRowContains (rows, "ERROR"), L"CATALOG reads drive 1");
        Assert::IsTrue  (GuestSession::AnyRowContains (rows, "HELLO"), L"CATALOG lists the master's greeting");
    }
};
