#include "Pch.h"

#include "SccLinkRig.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





////////////////////////////////////////////////////////////////////////////////
//
//  CassoLinkSccTests
//
//  The link over a IIgs's modem port, on an enhanced //e made to look like a
//  IIgs. The universal disk boots, waits on both ports, and starts the shim on
//  port 2 at the host's prompt; the host loads the program and reads a sector
//  of drive 2 over the 8530's channel B.
//
////////////////////////////////////////////////////////////////////////////////

TEST_CLASS (CassoLinkSccTests)
{
public:

    static constexpr DWORD  kBaud   = 115200;
    static constexpr Byte   kTrack  = 17;
    static constexpr Byte   kSector = 0;


    //  The universal disk lists both ports, the shim starts on port 2 at the
    //  host's prompt, and the program reads a sector over channel B.
    TEST_METHOD (AIIgsModemPort_ReadsADisk)
    {
        SccLinkRig         rig (kBaud);
        const Byte         sectors[] = { kSector };
        std::vector<Byte>  data;
        CassoLinkStatus    status;
        HRESULT            hr        = S_OK;



        rig.BootUntilText ("SERIAL PORT 2, 115200");
        Assert::IsTrue (rig.Screen().find ("SERIAL PORT 1, 115200") != std::string::npos, TextEncoding::NarrowToWide (rig.Screen()).c_str());

        AssertSucceeded (rig.host->PromptReady());
        ProgramPreload::Load (rig.machine, *rig.pcEnd);

        hr = rig.host->ReadSectors (2, kTrack, sectors, data, status);

        Assert::IsTrue (SUCCEEDED (hr), std::format (L"{:08X}: {} bytes sent on port 2 at {} baud, {} garbled | {}", (uint32_t) hr, rig.scc.GetSent (FakeScc8530::kB).size(), rig.scc.GetBaud (FakeScc8530::kB), rig.scc.GetGarbled (FakeScc8530::kB), TextEncoding::NarrowToWide (rig.Screen())).c_str());
        Assert::AreEqual<int> (CassoLinkHost::kErrorNone, status.error);
        Assert::IsTrue (data == rig.GetImageSector (kTrack, kSector), L"drive 2's sector over the modem port");
        Assert::IsTrue (rig.scc.GetSent (FakeScc8530::kA).empty(), L"nothing on port 1");
        Assert::AreEqual (0, rig.scc.GetGarbled (FakeScc8530::kB), L"every byte at the port's rate");
    }
};
