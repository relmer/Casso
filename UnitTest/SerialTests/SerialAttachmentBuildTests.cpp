#include "Pch.h"

#include "Core/MachineConfig.h"
#include "Devices/Acia6551.h"
#include "Devices/AciaEndpoints.h"
#include "Devices/IAciaEndpoint.h"
#include "Devices/Serial/AciaComPortEndpoint.h"
#include "Devices/Serial/AciaModemEndpoint.h"
#include "Devices/Serial/AciaTcpEndpoint.h"
#include "Devices/Serial/SerialLinkReports.h"
#include "Machines/Apple2/Common/SuperSerialCard.h"
#include "../EmuTests/TestMachine.h"
#include "FakeHostSerialPorts.h"
#include "../NetworkTests/FakeHostNetwork.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





namespace SerialAttachmentBuildTestNs
{
    ////////////////////////////////////////////////////////////////////////////
    //
    //  SerialAttachmentBuildTests
    //
    //  What MachineBuilder plugs into each 6551: the Super Serial Card's
    //  connector from its slot's first port, and each //c port from the
    //  machine's ports list by name.
    //
    ////////////////////////////////////////////////////////////////////////////

    TEST_CLASS (SerialAttachmentBuildTests)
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


        static void AttachToCard (MachineConfig & config, const char * device)
        {
            for (SlotConfig & slot : config.slots)
            {
                if (slot.device == kpszSuperSerialCardDevice)
                {
                    slot.enabled = true;
                    slot.ports   = { PortConfig { std::string(), device } };
                }
            }
        }


        //  As a //c ships, the ImageWriter II is on port 1, the printer port,
        //  and nothing is on port 2.
        TEST_METHOD (TheApple2cShipsWithThePrinterOnPort1)
        {
            for (const char * id : { "Apple2c", "Apple2cPlus" })
            {
                TestMachine  machine (id);



                Assert::AreEqual<size_t> (2, machine.GetRefs().serialChips.size());
                Assert::IsNotNull (dynamic_cast<AciaPrinterEndpoint *> (machine.GetRefs().serialChips[0]->GetEndpoint()), L"the ImageWriter II");
                Assert::IsTrue    (machine.GetRefs().printerRing == &machine.GetPrinterRing());
                Assert::IsNull    (machine.GetRefs().serialChips[1]->GetEndpoint(), L"an empty device is nothing");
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


        TEST_METHOD (AnApple2cPortTakesItsConfiguredAttachment)
        {
            TestMachine  machine ("Apple2c", [] (MachineConfig & config)
            {
                SetApple2cPort (config, kpszSerialPort2Name, "serial-unknown-device");
            });



            Assert::IsNotNull (machine.GetRefs().serialChips[0]->GetEndpoint(), L"port 1 as shipped");
            Assert::IsNull    (machine.GetRefs().serialChips[1]->GetEndpoint(), L"port 2 has the attachment it was given");
            Assert::AreEqual<size_t> (1, machine.GetSerialLinkReports().GetReports().size(), L"an unknown attachment is reported");
            Assert::AreEqual (std::string ("Serial port 2"), machine.GetSerialLinkReports().GetReports()[0].portTitle);
        }


        TEST_METHOD (AnApple2cPortOpensItsComPort)
        {
            FakeHostSerialPorts                   ports;
            std::shared_ptr<FakeSerialPortState>  com3    = ports.AddPort ("COM3");
            TestMachine                           machine ("Apple2c", TestMachine::Slots::AsShipped, [&ports] (MachineConfig & config, MachineBuildServices & services)
            {
                for (PortConfig & port : config.ports)
                {
                    if (port.name == kpszSerialPort1Name)
                    {
                        port.device = "com:COM3";
                    }
                }

                services.hostSerialPorts = &ports;
            });



            Assert::IsNotNull (dynamic_cast<AciaComPortEndpoint *> (machine.GetRefs().serialChips[0]->GetEndpoint()));
            Assert::IsTrue (com3->isOpen);
            Assert::AreEqual<size_t> (0, machine.GetSerialLinkReports().GetReports().size());
        }


        //  FR-023: a rebuild closes the old machine's attachments before the
        //  new machine opens its attachments, so the same COM port opens again.
        TEST_METHOD (ClosingTheAttachmentsFreesTheirPortsForTheNextBuild)
        {
            FakeHostSerialPorts                   ports;
            std::shared_ptr<FakeSerialPortState>  com3      = ports.AddPort ("COM3");
            auto                                  customize = [&ports] (MachineConfig & config, MachineBuildServices & services)
            {
                for (PortConfig & port : config.ports)
                {
                    if (port.name == kpszSerialPort1Name)
                    {
                        port.device = "com:COM3";
                    }
                }

                services.hostSerialPorts = &ports;
            };
            TestMachine                           old       ("Apple2c", TestMachine::Slots::AsShipped, customize);



            Assert::IsTrue (com3->isOpen);

            {
                TestMachine  overlapping ("Apple2c", TestMachine::Slots::AsShipped, customize);

                Assert::AreEqual (std::string ("COM3 is in use by another program."), overlapping.GetSerialLinkReports().GetReports()[0].text,
                                  L"while the old machine has the port open, a new one cannot open it");
            }

            old.DetachSerialPorts();
            Assert::IsFalse (com3->isOpen);
            Assert::IsNull  (old.GetRefs().serialChips[0]->GetEndpoint(), L"the chip is detached first");

            {
                TestMachine  rebuilt ("Apple2c", TestMachine::Slots::AsShipped, customize);

                Assert::IsTrue (com3->isOpen);
                Assert::AreEqual<size_t> (0, rebuilt.GetSerialLinkReports().GetReports().size());
            }
        }


        TEST_METHOD (WithoutTheSeamsTheHostAttachmentsAreReported)
        {
            TestMachine  machine ("Apple2c", [] (MachineConfig & config)
            {
                SetApple2cPort (config, kpszSerialPort1Name, "com:COM3");
                SetApple2cPort (config, kpszSerialPort2Name, "tcp:peer.example.org:23");
            });



            Assert::AreEqual<size_t> (2, machine.GetSerialLinkReports().GetReports().size(), L"the scratch machine's case: nothing opened, both reported");
            Assert::IsTrue ((machine.GetRefs().serialChips[0]->GetStatus() & Acia6551::kStatusDcd) != 0, L"DCD off");
        }


        TEST_METHOD (TheCardsConnectorTakesTheSlotsFirstPort)
        {
            TestMachine  machine ("Apple2e", [] (MachineConfig & config)
            {
                AttachToCard (config, kpszSerialLoopback);
            });
            SuperSerialCard  * card = machine.GetRefs().superSerialCard;



            Assert::IsNotNull (card);
            Assert::IsNotNull (dynamic_cast<AciaLoopbackEndpoint *> (card->GetAcia().GetEndpoint()));
        }


        TEST_METHOD (TheCardsEmptyConnectorHasNothingOnIt)
        {
            TestMachine  machine ("Apple2e", [] (MachineConfig & config)
            {
                AttachToCard (config, "");
            });



            Assert::IsNull (machine.GetRefs().superSerialCard->GetAcia().GetEndpoint());
            Assert::AreEqual<size_t> (0, machine.GetSerialLinkReports().GetReports().size());
        }


        //  Each device string, connected while the machine runs, installs its
        //  attachment, and the next one closes it.
        TEST_METHOD (EachDeviceIsConnectedWhileTheMachineRuns)
        {
            FakeHostNetwork                       network;
            FakeHostSerialPorts                   ports;
            std::shared_ptr<FakeSerialPortState>  com3    = ports.AddPort ("COM3");
            TestMachine                           machine ("Apple2c", TestMachine::Slots::AsShipped, [&] (MachineConfig &, MachineBuildServices & services)
            {
                services.hostNetwork     = &network;
                services.hostSerialPorts = &ports;
            });
            MachineConnectors                   & links   = machine.GetConnectors();
            Acia6551                            & acia    = *machine.GetRefs().serialChips[0];



            AssertSucceeded (links.ConnectSerialPort (1, kpszSerialLoopback));
            Assert::IsNotNull (dynamic_cast<AciaLoopbackEndpoint *> (acia.GetEndpoint()));

            AssertSucceeded (links.ConnectSerialPort (1, "tcp:peer.example.org:23"));
            Assert::IsNotNull (dynamic_cast<AciaTcpEndpoint *> (acia.GetEndpoint()));

            AssertSucceeded (links.ConnectSerialPort (1, "modem:6400"));
            Assert::IsNotNull (dynamic_cast<AciaModemEndpoint *> (acia.GetEndpoint()));
            Assert::IsNotNull (network.FindBound (HostSocketKind::Tcp, 6400).get(), L"the modem listens on its port");

            AssertSucceeded (links.ConnectSerialPort (1, "com:COM3"));
            Assert::IsNotNull (dynamic_cast<AciaComPortEndpoint *> (acia.GetEndpoint()));
            Assert::IsTrue    (com3->isOpen);
            Assert::IsNull    (network.FindBound (HostSocketKind::Tcp, 6400).get(), L"and stops when it is replaced");

            AssertSucceeded (links.ConnectSerialPort (1, ""));
            Assert::IsNull  (acia.GetEndpoint());
            Assert::IsFalse (com3->isOpen);
            Assert::AreEqual<size_t> (0, machine.GetSerialLinkReports().GetReports().size(), L"the problems of each are cleared");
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
