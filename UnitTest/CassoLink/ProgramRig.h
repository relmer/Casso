#pragma once

#include "Pch.h"

#include "../EhmTestHelper.h"
#include "../EmuTests/TestMachine.h"
#include "CassoLink/CassoLinkHost.h"
#include "CassoLink/LinkProgram.h"
#include "Devices/Disk/DiskImageStore.h"
#include "Machines/Apple2/Common/SectorDecodeReport.h"
#include "Machines/Apple2/Common/VolumeImage.h"
#include "Seams/InProcessByteStream.h"
#include "InMemoryCassoLinkFolder.h"
#include "SteppedByteStream.h"





////////////////////////////////////////////////////////////////////////////////
//
//  ProgramRig
//
//  An emulated //c running the shim from $0300 at the link's speed, on port
//  2, with the host on the test's thread through a SteppedByteStream. The
//  host's first request loads the program into the shim. Nothing waits on
//  the PC's clock.
//
////////////////////////////////////////////////////////////////////////////////

struct ProgramRig
{
    static constexpr DWORD  kLinkBaud = 115200;
    static constexpr int    kPort     = 2;
    static constexpr int    kSlot     = 6;

    TestMachine                           machine;
    std::shared_ptr<InProcessByteStream>  machineEnd;
    std::shared_ptr<InProcessByteStream>  pcEnd;
    std::shared_ptr<SteppedByteStream>    stream;
    InMemoryCassoLinkFolder               folder;
    std::unique_ptr<CassoLinkHost>        host;
    int                                   port = kPort;

    //  `drive1` and `drive2` as DOS-ordered images, and the shim built for
    //  `shimBaud`. For an empty image, no disk is mounted in that drive.
    explicit ProgramRig (const std::vector<Byte> & drive1, const std::vector<Byte> & drive2 = {}, DWORD shimBaud = kLinkBaud)
        : machine ("Apple2c")
    {
        std::vector<Byte>  shim;



        AssertSucceeded (LinkProgram::BuildShim (shimBaud, shim));
        Start (drive1, drive2, shim);
    }

    //  Another machine, `machineId`, with its config passed to `configure`
    //  before the build, and the shim built for the serial card in slot
    //  `serialSlot` at kLinkBaud. No disk is mounted.
    ProgramRig (const std::string & machineId, const std::function<void (MachineConfig &)> & configure, int serialSlot)
        : machine (machineId, configure),
          port (serialSlot)
    {
        std::vector<Byte>  shim;
        LinkShimOptions    options;



        options.baud = kLinkBaud;
        options.slot = serialSlot;

        AssertSucceeded (LinkProgram::BuildShim (options, shim));
        Start ({}, {}, shim);
    }

    //  A new pair of streams on the machine's serial port and a new host on
    //  them, as when the PC connects again after the line dropped. The
    //  machine goes on from where it is.
    void  Reconnect()
    {
        InProcessByteStream::CreateVirtualPair (machineEnd, pcEnd);
        AssertSucceeded (machine.AttachSerialStream (port, machineEnd));

        stream = std::make_shared<SteppedByteStream> (machine, pcEnd);
        host   = std::make_unique<CassoLinkHost> (stream, folder, [] () { return std::array<Byte, 4> {}; });
    }

    void  Start (const std::vector<Byte> & drive1, const std::vector<Byte> & drive2, const std::vector<Byte> & shim)
    {
        Word  at = LinkProgram::kShimAddress;



        machine.SetVideoTiming (std::make_unique<VideoTiming>());
        machine.GetCpu()->SetVideoTiming (machine.GetVideoTiming());
        machine.PowerCycle();

        if (!drive1.empty())
        {
            AssertSucceeded (machine.GetDiskStore().MountFromBytes (kSlot, 0, "", DiskFormat::Dsk, drive1));
        }

        if (!drive2.empty())
        {
            AssertSucceeded (machine.GetDiskStore().MountFromBytes (kSlot, 1, "", DiskFormat::Dsk, drive2));
        }

        Reconnect();

        for (Byte b : shim)
        {
            machine.GetCpu()->WriteByte (at++, b);
        }

        machine.GetCpu()->SetPC (LinkProgram::kShimAddress);
    }

    //  A drive's disk, as DOS-logical sectors; `drive` is 1 or 2.
    std::vector<Byte>  Sectors (int drive = 1)
    {
        std::vector<Byte>   file;
        std::vector<Byte>   sectors;
        SectorDecodeReport  report;



        AssertSucceeded (machine.GetDiskStore().GetImage (kSlot, drive - 1)->Serialize (file));
        AssertSucceeded (VolumeImage::Load (file, "d.dsk", sectors, report));
        return sectors;
    }

    void  Press (Byte key)
    {
        machine.GetRefs().iieKeyboard->PressKey (key);
    }
};
