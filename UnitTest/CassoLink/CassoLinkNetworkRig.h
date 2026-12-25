#pragma once

#include "Pch.h"

#include "../EhmTestHelper.h"
#include "../EmuTests/FixtureProvider.h"
#include "../EmuTests/TestMachine.h"
#include "../EmuTests/TextScreenScraper.h"
#include "../NetworkTests/FakeHostNetwork.h"
#include "CassoLink/CassoLinkHost.h"
#include "CassoLink/LinkProgram.h"
#include "Devices/Disk/DiskImageStore.h"
#include "Machines/Apple2/Common/SectorInterleave.h"
#include "BlockLinkRig.h"
#include "FakeNetworkCards.h"
#include "InMemoryCassoLinkFolder.h"
#include "MachineSocketStream.h"
#include "SteppedByteStream.h"





////////////////////////////////////////////////////////////////////////////////
//
//  NetworkRigBase
//
//  A machine, its images and a host, and the DOS 3.3 fixture for drive 2.
//
////////////////////////////////////////////////////////////////////////////////

struct NetworkRigBase
{
    static constexpr int       kSlot       = 3;
    static constexpr uint64_t  kStepCycles = 17'030;       // a frame
    static constexpr uint64_t  kWaitCycles = 20'000'000;

    FakeDiskFileIo                  io;
    std::unique_ptr<TestMachine>    machine;
    LinkNetworkConfig               network;
    InMemoryCassoLinkFolder         folder;
    std::unique_ptr<CassoLinkHost>  host;
    std::vector<Byte>               disk;


    void  MountDosInDrive2()
    {
        FixtureProvider       fixtures;
        std::vector<uint8_t>  bytes;



        AssertSucceeded (fixtures.OpenFixture ("CassoExplorer/dos33.dsk", bytes));
        disk.assign (bytes.begin(), bytes.end());

        AssertSucceeded (machine->GetDiskStore().MountFromBytes (6, 1, "", DiskFormat::Dsk, disk));
    }


    //  The machine run a frame at a time until `done` returns true.
    void  RunUntil (const std::function<bool()> & done, const wchar_t * what)
    {
        uint64_t  spent = 0;



        while (!done() && spent < kWaitCycles)
        {
            machine->RunCycles (kStepCycles);
            spent += kStepCycles;
        }

        Microsoft::VisualStudio::CppUnitTestFramework::Assert::IsTrue (done(), what);
    }


    //  `bytes` in memory at `address`, and the processor at its first byte.
    void  StartAt (Word address, const std::vector<Byte> & bytes)
    {
        Word  at = address;



        for (Byte b : bytes)
        {
            machine->GetCpu()->WriteByte (at++, b);
        }

        machine->GetCpu()->SetPC (address);
    }


    //  A track's 16 sectors read from drive 2 over the link.
    std::vector<Byte>  ReadTrack (Byte track)
    {
        std::vector<Byte>  sectors (16);
        std::vector<Byte>  data;
        CassoLinkStatus    status;



        for (size_t i = 0; i < sectors.size(); i++)
        {
            sectors[i] = (Byte) i;
        }

        AssertSucceeded (host->ReadSectors (2, track, sectors, data, status));
        Microsoft::VisualStudio::CppUnitTestFramework::Assert::AreEqual<int> (CassoLinkHost::kErrorNone, status.error, std::format (L"track {}", track).c_str());
        return data;
    }


    //  A track's 16 physical sectors from drive 2's image, in order.
    std::vector<Byte>  ImageTrack (Byte track)
    {
        std::vector<Byte>  data;



        for (int p = 0; p < 16; p++)
        {
            size_t  offset = (size_t) (track * 16 + SectorInterleave::GetDosFileIndexForPhysicalSector (p)) * 256;

            data.insert (data.end(), disk.begin() + (ptrdiff_t) offset, disk.begin() + (ptrdiff_t) offset + 256);
        }

        return data;
    }


    //  `count` blocks read over the link from `first` on, compared with the
    //  volume's.
    void  ReadsAsTheVolume (const CassoLinkBlockDevice & device, const std::vector<Byte> & volume, uint32_t first, Byte count)
    {
        std::vector<Byte>  data;
        CassoLinkStatus    status;



        AssertSucceeded (host->ReadBlocks (device, first, count, false, data, status));
        Microsoft::VisualStudio::CppUnitTestFramework::Assert::AreEqual (count, status.done, std::format (L"the run from block {}", first).c_str());
        Microsoft::VisualStudio::CppUnitTestFramework::Assert::AreEqual (count * BlockLinkRig::kBlock, data.size());
        Microsoft::VisualStudio::CppUnitTestFramework::Assert::IsTrue (BlockLinkRig::IsImageAt (volume, first, data), std::format (L"the run from block {} is the image's", first).c_str());
    }
};





////////////////////////////////////////////////////////////////////////////////
//
//  CassoLinkNetworkRig
//
//  A //e with an original Uthernet's CS8900A or a LANceGS's LAN91C96 in slot
//  3, each a fake with its frames to and from a fake network. The universal
//  disk's payload is put in memory and started, and the host is on the fake
//  network's PC, through a SteppedByteStream.
//
////////////////////////////////////////////////////////////////////////////////

struct CassoLinkNetworkRig : NetworkRigBase
{
    enum class Chip { Cs8900a, Lan91c96 };

    FakeNetworkPeer                    peer { LinkNetworkConfig().mac, LinkNetworkConfig().port };
    std::unique_ptr<FakeNetworkCard>   card;
    std::shared_ptr<SteppedByteStream> stream;


    //  The DOS 3.3 fixture in drive 2. With dhcp, the header has no address.
    CassoLinkNetworkRig (Chip chip, bool dhcp)
    {
        machine = std::make_unique<TestMachine> ("Apple2e", [] (MachineConfig & config)
        {
            std::erase_if (config.slots, [] (const SlotConfig & slot) { return slot.slot == kSlot || slot.device == kpszSuperSerialCardDevice; });
        });

        BlockLinkRig::AttachVideoTiming (*machine);
        machine->PowerCycle();
        MountDosInDrive2();
        Start (chip, dhcp);
    }


    //  An enhanced //e with the volume on an HD20SC in slot 7, and the block
    //  module in memory with the program started.
    CassoLinkNetworkRig (Chip chip, const std::vector<Byte> & volume)
    {
        io.files[BlockLinkRig::kDiskPath]  = volume;
        io.stamps[BlockLinkRig::kDiskPath] = FileStamp { volume.size(), 1 };

        machine = std::make_unique<TestMachine> ("Apple2eEnhanced", TestMachine::Slots::AsShipped, std::vector<TestMachine::BlockCard> { BlockLinkRig::MakeCard (kpszAppleScsiCardDevice, kpszHd20scDevice) }, io,
                                                 [] (MachineConfig & config, MachineBuildServices &)
                                                 {
                                                     std::erase_if (config.slots, [] (const SlotConfig & slot) { return slot.slot == kSlot || slot.device == kpszSuperSerialCardDevice; });
                                                 });

        BlockLinkRig::Boot (*machine);
        Start (chip, false);
        RunToTheShim();
        StartProgram();
    }


    //  A //e booted from the universal boot disk built from `options`, with
    //  the DOS 3.3 fixture in drive 2. The PC connects at peer.Connect, and
    //  there is no host.
    CassoLinkNetworkRig (Chip chip, const LinkShimOptions & options)
    {
        std::vector<Byte>  boot;



        machine = std::make_unique<TestMachine> ("Apple2e", [] (MachineConfig & config)
        {
            std::erase_if (config.slots, [] (const SlotConfig & slot) { return slot.slot == kSlot || slot.slot == 7 || slot.device == kpszSuperSerialCardDevice; });
        });

        AssertSucceeded (LinkProgram::BuildUniversalBootDisk (options, boot));

        BlockLinkRig::AttachVideoTiming (*machine);
        machine->PowerCycle();
        AddCard (chip);
        peer.SetHold (true);

        AssertSucceeded (machine->GetDiskStore().MountFromBytes (6, 0, "", DiskFormat::Dsk, boot));
        MountDosInDrive2();
    }


    ~CassoLinkNetworkRig()
    {
        machine->GetMemoryBus().RemoveDevice (card.get());
    }


    void  AddCard (Chip chip)
    {
        if (chip == Chip::Cs8900a)
        {
            card = std::make_unique<FakeCs8900a> (kSlot, peer);
        }
        else
        {
            card = std::make_unique<FakeLan91c96> (kSlot, peer);
        }

        machine->GetMemoryBus().AddDevice (card.get());
    }


    void  Start (Chip chip, bool dhcp)
    {
        std::vector<Byte>  payload;
        LinkShimOptions    options;



        AddCard (chip);

        network.address = dhcp ? std::array<Byte, 4> {} : FakeNetworkPeer::kAppleIp;
        options.network = network;

        AssertSucceeded (LinkProgram::BuildUniversalPayload (options, payload));
        StartAt (LinkProgram::kUniversalAddress, payload);

        stream = std::make_shared<SteppedByteStream> (*machine, peer.GetPcEnd());
        host   = std::make_unique<CassoLinkHost> (stream, folder, [] () { return std::array<Byte, 4> {}; });
    }


    //  The machine run to the network shim's first packet to the PC, for a
    //  peer that connects at the first announcement.
    void  RunToTheShim()
    {
        RunUntil ([this] () { return stream->GetReadableCount() > 0; }, L"the shim starts and sends its Ready packet");
    }


    //  The program and the block module started in memory, once the shim has
    //  sent its first packet.
    void  StartProgram()
    {
        BlockLinkRig::EnterProgram (*machine, LinkChip::Network, [this] () { BlockLinkRig::RunToAPacket (*stream); });
    }


    std::string  ScreenText()
    {
        std::string  joined;



        for (const std::string & row : TextScreenScraper::Scrape40 (machine->GetMemoryBus(), 0x0400))
        {
            joined += row + "|";
        }

        return joined;
    }
};





////////////////////////////////////////////////////////////////////////////////
//
//  UthernetLinkRig
//
//  A machine with an Uthernet II in slot 3 on a FakeHostNetwork, and the shim
//  built for its W5100. The host is the PC's end of a TCP connection to the
//  card's listener.
//
////////////////////////////////////////////////////////////////////////////////

struct UthernetLinkRig : NetworkRigBase
{
    static constexpr uint16_t  kPort   = 26503;
    static constexpr uint16_t  kPcPort = 50000;

    FakeHostNetwork                       hostNetwork;
    LinkShimOptions                       options;
    std::shared_ptr<MachineSocketStream>  stream;


    //  An enhanced //e with the volume on an HD20SC in slot 7, and the shim,
    //  the program and the block module started in memory.
    explicit UthernetLinkRig (const std::vector<Byte> & volume)
    {
        std::vector<Byte>  shim;



        io.files[BlockLinkRig::kDiskPath]  = volume;
        io.stamps[BlockLinkRig::kDiskPath] = FileStamp { volume.size(), 1 };

        machine = std::make_unique<TestMachine> ("Apple2eEnhanced", TestMachine::Slots::AsShipped, std::vector<TestMachine::BlockCard> { BlockLinkRig::MakeCard (kpszAppleScsiCardDevice, kpszHd20scDevice) }, io, MakeCustomize());
        SetOptions();

        BlockLinkRig::Boot (*machine);
        AssertSucceeded (LinkProgram::BuildShim (options, shim));
        StartAt (LinkProgram::kShimAddress, shim);
        Connect();

        BlockLinkRig::RunToAPacket (*stream);
        BlockLinkRig::EnterProgram (*machine, LinkChip::W5100, [this] () { BlockLinkRig::RunToAPacket (*stream); });
    }


    //  `machineId` booted from the link disk in drive 1, with the DOS 3.3
    //  fixture in drive 2.
    explicit UthernetLinkRig (const char * machineId)
    {
        std::vector<Byte>  boot;



        machine = std::make_unique<TestMachine> (machineId, TestMachine::Slots::AsShipped, MakeCustomize());
        SetOptions();

        AssertSucceeded (LinkProgram::BuildBootDisk (options, boot));
        machine->PowerCycle();
        AssertSucceeded (machine->GetDiskStore().MountFromBytes (6, 0, "", DiskFormat::Dsk, boot));
        MountDosInDrive2();
        Connect();
    }


    //  The machine's card closes its sockets, so it goes before hostNetwork.
    ~UthernetLinkRig()
    {
        host.reset();
        stream.reset();
        machine.reset();
    }


    //  The card turned on, and slot 7 empty unless it has the hard disk.
    TestMachine::Customize  MakeCustomize()
    {
        return [this] (MachineConfig & config, MachineBuildServices & services)
        {
            for (SlotConfig & slot : config.slots)
            {
                if (slot.device == "uthernet2")
                {
                    slot.enabled = true;
                }
            }

            std::erase_if (config.slots, [] (const SlotConfig & slot) { return slot.slot == 7; });
            services.hostNetwork = &hostNetwork;
        };
    }


    void  SetOptions()
    {
        Microsoft::VisualStudio::CppUnitTestFramework::Assert::IsNotNull (machine->GetRefs().uthernet, L"the card must be installed");

        options.chip            = LinkChip::W5100;
        options.slot            = kSlot;
        options.network.address = { 127, 0, 0, 1 };
        options.network.port    = kPort;
    }


    //  The machine run until the card listens, and a host on a connection to
    //  it.
    void  Connect()
    {
        std::shared_ptr<FakeSocketState>  listener;
        std::shared_ptr<FakeSocketState>  connection;



        RunUntil ([&] ()
        {
            listener = hostNetwork.FindBound (HostSocketKind::Tcp, kPort);
            return listener && listener->listening && !listener->destroyed;
        }, L"the card listens");

        connection = hostNetwork.OfferConnection (listener, HostEndpoint { FakeHostNetwork::kLoopback, kPcPort });
        stream     = std::make_shared<MachineSocketStream> (*machine, connection);
        host       = std::make_unique<CassoLinkHost> (stream, folder, [] () { return std::array<Byte, 4> {}; });
    }
};