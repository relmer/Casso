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
#include "Net/ListenGate.h"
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
                std::unique_ptr<TestMachine>  rebuilt = std::make_unique<TestMachine> ("Apple2c", TestMachine::Slots::AsShipped, customize);

                Assert::IsTrue (com3->isOpen);
                Assert::AreEqual<size_t> (0, rebuilt->GetSerialLinkReports().GetReports().size());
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
            Assert::IsFalse (machine.GetRefs().serialChips[0]->IsDcdTrue(), L"DCD off");
        }


        TEST_METHOD (ABuiltInPortsFailureIsReportedWhileTheMachineRuns)
        {
            TestMachine                             machine ("Apple2c");
            MachineConnectors                     & links   = machine.GetConnectors();
            std::vector<SerialLinkReports::Report>  reports;
            HRESULT                                 hr      = S_OK;



            hr      = links.ConnectSerialPort (2, "serial-unknown-device");
            reports = machine.GetSerialLinkReports().GetReports();

            Assert::IsTrue (FAILED (hr));
            Assert::AreEqual<size_t> (1, reports.size());
            Assert::AreEqual (std::string ("Serial port 2"), reports[0].portTitle);
            Assert::AreEqual (std::string ("Unknown serial attachment \"serial-unknown-device\"."), reports[0].text);

            AssertSucceeded (links.ConnectSerialPort (2, ""));
            Assert::AreEqual<size_t> (0, machine.GetSerialLinkReports().GetReports().size());
        }


        TEST_METHOD (AFileAttachmentWithNoFileIsReportedAsSuch)
        {
            Assert::AreEqual (std::string ("No file is selected for the serial connector."), MachineConnectors::DescribeAttachmentFailure (kpszSerialFileOut, ""));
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
            Acia6551                            & acia    = static_cast<Acia6551 &> (*machine.GetRefs().serialChips[0]);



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


        //  A TCP connection that listens and a modem that takes calls, both
        //  blocked by the firewall and then allowed.
        TEST_METHOD (PortsTheFirewallBlocksOpenOnceTheyAreAllowed)
        {
            static constexpr uint16_t  kTcpPort   = 1977;
            static constexpr uint16_t  kModemPort = 6400;

            FakeHostNetwork   network;
            ListenGate        gate;
            FirewallSnapshot  snapshot;
            FirewallProgram   program;
            FirewallRule      rule;
            TestMachine       machine ("Apple2c", TestMachine::Slots::AsShipped, [&] (MachineConfig &, MachineBuildServices & services)
            {
                services.hostNetwork = &network;
                services.listenGate  = &gate;
            });
            MachineConnectors  & links = machine.GetConnectors();



            program.path     = L"C:\\Casso\\Casso.exe";
            rule.name        = L"Casso";
            rule.application = program.path;
            rule.profiles    = FirewallProfile::Private;
            snapshot.active  = FirewallProfile::Private;
            gate.Set (snapshot, program);

            AssertSucceeded (links.ConnectSerialPort (1, "tcp:1977"));
            AssertSucceeded (links.ConnectSerialPort (2, "modem:6400"));

            Assert::IsTrue   (links.GetDeferredPorts() == std::vector<FirewallPort> { { HostSocketKind::Tcp, kTcpPort }, { HostSocketKind::Tcp, kModemPort } });
            Assert::AreEqual (0, links.GetSerialPortOnTcp (kTcpPort), L"the port isn't open, so nothing can connect to it");
            Assert::IsNull   (network.FindBound (HostSocketKind::Tcp, kTcpPort).get());
            Assert::AreEqual<size_t> (0, machine.GetSerialLinkReports().GetReports().size(), L"a blocked port is not a failed one");

            snapshot.rules.push_back (rule);
            gate.Set (snapshot, program);

            for (ISerialChannel * acia : machine.GetRefs().serialChips)
            {
                acia->Tick (Acia6551::kIdlePollCycles);
            }

            links.PublishOpenedPorts();

            Assert::IsTrue    (links.GetDeferredPorts().empty());
            Assert::AreEqual  (1, links.GetSerialPortOnTcp (kTcpPort));
            Assert::IsNotNull (network.FindBound (HostSocketKind::Tcp, kTcpPort).get());
            Assert::IsNotNull (network.FindBound (HostSocketKind::Tcp, kModemPort).get());
        }
    };
}
