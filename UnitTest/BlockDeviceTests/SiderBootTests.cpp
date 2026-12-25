#include "Pch.h"

#include "../EmuTests/FakeDiskFileIo.h"
#include "../EmuTests/TestMachine.h"
#include "Devices/BlockDevice/BlockDeviceCatalog.h"
#include "Devices/BlockDevice/SiderCard.h"
#include "Shell/MachineRefs.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





////////////////////////////////////////////////////////////////////////////////
//
//  SiderBootTests
//
//  A Sider card booted on an emulated //e.
//
////////////////////////////////////////////////////////////////////////////////

TEST_CLASS (SiderBootTests)
{
public:

    //  THE CARD'S ROM BOOTS from the drive: power-on reads sector 0.
    TEST_METHOD (Sider_Boot_ReadsSectorZero)
    {
        class Sink : public IBlockDeviceEventSink
        {
        public:
            void OnBlockDeviceEvent (const BlockDeviceEvent & event) override { events.push_back (event); }

            std::vector<BlockDeviceEvent>  events;
        };

        constexpr uint64_t      kBootCycles = 2'000'000;
        constexpr size_t        kImageBytes = BlockDeviceMedia::kSider20MbBlocks * 512;
        constexpr const char *  kPath       = "sider.img";
        FakeDiskFileIo          io;
        TestMachine::BlockCard  card;
        Sink                    sink;
        bool                    isRead      = false;



        io.files[kPath]  = std::vector<Byte> (kImageBytes, 0);
        io.stamps[kPath] = FileStamp { kImageBytes, 1 };

        card.slot   = 7;
        card.device = kpszSiderCardDevice;
        card.ports.assign (1, PortConfig {});
        card.ports[0].device = kpszSider20Device;
        card.ports[0].image  = kPath;

        TestMachine  machine ("Apple2eEnhanced", TestMachine::Slots::Empty, { card }, io);
        SiderCard  & sider = *machine.GetRefs().siderCards[0];



        Assert::IsTrue (sider.HasFirmware(), L"the fixture ROM is installed");

        sider.SetBlockDeviceEventSink (&sink);
        machine.GetRunner().RunCycles (kBootCycles);

        for (const BlockDeviceEvent & event : sink.events)
        {
            isRead |= event.op == BlockDeviceOp::Read && event.firstBlock == 0;
        }

        Assert::IsTrue (isRead, L"the boot code reads sector 0");
    }
};
