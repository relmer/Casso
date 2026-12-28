#include "Pch.h"

#include "Core/MachineConfig.h"
#include "Devices/Acia6551.h"
#include "Devices/AciaEndpoints.h"
#include "Devices/IAciaEndpoint.h"
#include "../EmuTests/TestMachine.h"
#include "FakeHostSerialPorts.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





namespace SerialAttachmentMachineTestNs
{
    ////////////////////////////////////////////////////////////////////////////
    //
    //  SerialAttachmentMachineTests
    //
    //  The attachments of the //c ports on a running machine.
    //
    ////////////////////////////////////////////////////////////////////////////

    TEST_CLASS (SerialAttachmentMachineTests)
    {
    public:
        static void SetApple2cPort (MachineConfig & config, const char * name, const char * device)
        {
            for (PortConfig & port : config.ports)
            {
                if (port.name == name)
                {
                    port.device = device;
                }
            }
        }


        //  With the printer on both ports, what each port sends is printed,
        //  and both ports' lines drop while the ring is nearly full.
        TEST_METHOD (AnApple2cPrintsFromBothPorts)
        {
            TestMachine        machine ("Apple2c", [] (MachineConfig & config)
            {
                SetApple2cPort (config, kpszSerialPort2Name, kpszImageWriterDevice);
            });
            PrinterByteRing  & ring    = machine.GetPrinterRing();
            Acia6551         & port1   = *machine.GetRefs().serialChips[0];
            Acia6551         & port2   = *machine.GetRefs().serialChips[1];
            Byte               out     = 0;
            uint32_t           i       = 0;



            Assert::IsNotNull (dynamic_cast<AciaPrinterEndpoint *> (port1.GetEndpoint()));
            Assert::IsNotNull (dynamic_cast<AciaPrinterEndpoint *> (port2.GetEndpoint()));

            port1.GetEndpoint()->OnByteTransmitted ('1');
            port2.GetEndpoint()->OnByteTransmitted ('2');

            Assert::IsTrue (ring.TryPop (out));
            Assert::AreEqual<Byte> ('1', out);
            Assert::IsTrue (ring.TryPop (out));
            Assert::AreEqual<Byte> ('2', out);

            for (i = 0; i < PrinterByteRing::kByteRingCapacity - AciaPrinterEndpoint::kBusyFreeBytes; i++)
            {
                Assert::IsTrue (ring.TryPush (0));
            }

            Assert::IsTrue (port1.IsCtsTrue() && port2.IsCtsTrue(), L"both ready before either sends");

            port1.GetEndpoint()->OnByteTransmitted ('1');
            port2.GetEndpoint()->OnByteTransmitted ('2');

            machine.GetRunner().RunCycles (5000);

            Assert::IsFalse (port1.IsCtsTrue(), L"port 1 is busy near full");
            Assert::IsFalse (port2.IsCtsTrue(), L"port 2 is busy near full");
        }


        //  A COM port with a rate runs at it whatever rate the program sets;
        //  without one, it runs at the program's rate.
        TEST_METHOD (AComPortAtAFixedRateKeepsIt)
        {
            constexpr Word                        kControl = 0xC09B;      // port 1's 6551
            constexpr Byte                        k9600    = 0x1E;        // 8 bits, 9,600 baud
            FakeHostSerialPorts                   ports;
            std::shared_ptr<FakeSerialPortState>  com3     = ports.AddPort ("COM3");
            TestMachine                           machine  ("Apple2c", TestMachine::Slots::AsShipped, [&] (MachineConfig &, MachineBuildServices & services)
            {
                services.hostSerialPorts = &ports;
            });



            machine.PowerCycle();

            AssertSucceeded (machine.GetConnectors().ConnectSerialPort (1, "com:COM3@300"));
            machine.GetMemoryBus().WriteByte (kControl, k9600);
            machine.GetRunner().RunCycles (20000);
            Assert::IsFalse  (com3->formats.empty());
            Assert::AreEqual (300.0, com3->formats.back().baud, L"the fixed rate");

            AssertSucceeded (machine.GetConnectors().ConnectSerialPort (1, "com:COM3"));
            machine.GetMemoryBus().WriteByte (kControl, k9600);
            machine.GetRunner().RunCycles (20000);
            Assert::AreEqual (9600.0, com3->formats.back().baud, L"the program's rate");
        }
    };
}
