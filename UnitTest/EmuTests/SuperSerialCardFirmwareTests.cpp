#include "Pch.h"

#include "SscMachine.h"
#include "Devices/AciaEndpoints.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





////////////////////////////////////////////////////////////////////////////////
//
//  SuperSerialCardFirmwareTests
//
//  The Super Serial Card driven by Apple's firmware, from ROM BASIC, the way
//  the manual has a user drive it: PR#2 to print, IN#2 to read from the port.
//  The test is on the card's connector.
//
////////////////////////////////////////////////////////////////////////////////

TEST_CLASS (SuperSerialCardFirmwareTests)
{
public:

    //  Printer mode, 9,600 baud, 40 characters echoed to the screen: the
    //  listing is sent to the connector and drawn on the screen.
    TEST_METHOD (ListingInPrinterMode_IsSentAndDrawn_OnAnApple2e)    { RunListingWithTheScreenOn ("Apple2e"); }
    TEST_METHOD (ListingInPrinterMode_IsSentAndDrawn_OnAnApple2Plus) { RunListingWithTheScreenOn ("Apple2Plus"); }
    TEST_METHOD (ListingInPrinterMode_IsSentAndDrawn_OnAnApple2)     { RunListingWithTheScreenOn ("Apple2"); }


    //  Printer mode at the switch settings it ships with: 80 characters with
    //  no echo to the screen, and a quarter second after each carriage return.
    //  The listing is sent, after the delays, and isn't drawn.
    TEST_METHOD (ListingInPrinterMode_WithTheScreenOff_IsOnlySent)
    {
        SscMachine  rig (MakeSetup ("Apple2e", SscFirmware::kPrinterSw1, SscFirmware::kShippedSw2));
        Recorder    recorder;



        StartWithProgram (rig, recorder);
        rig.Type ("PR#2\r");
        rig.Type ("LIST\r");
        RunUntilSent (rig, recorder, kListingLine20);

        Assert::IsTrue  (recorder.text.find (kListingLine10) != std::string::npos, rig.Widen ("line 10 is sent: " + recorder.text).c_str());
        Assert::IsFalse (GuestSession::AnyRowIs (rig.Rows(), kListingLine10), rig.Widen ("and not on the screen, which is off at this line width: " + rig.Screen()).c_str());
    }


    //  The same 80-character setting with the //e's 80-column display on
    //  (PR#3). In Apple's manual up to 80 characters echo with an
    //  80-column card, but the firmware echoes only at 40, whatever the
    //  display: the listing is sent and not drawn. A line printed before PR#2
    //  is read back whole, so the screen is read in 80 columns.
    TEST_METHOD (ListingAtEightyCharacters_IsNotDrawn_EvenOnAnEightyColumnScreen)
    {
        SscMachine  rig (MakeSetup ("Apple2e", SscFirmware::kPrinterSw1, SscFirmware::kShippedSw2));
        Recorder    recorder;



        StartWithProgram (rig, recorder);
        rig.Type ("PR#3\r");
        rig.RunUntilPrompt (L"the prompt on the 80-column screen");
        rig.Type ("PRINT \"80 COLUMNS\"\r");
        rig.Type ("PR#2\r");
        rig.Type ("LIST\r");
        RunUntilSent (rig, recorder, kListingLine20);

        Assert::IsTrue  (GuestSession::AnyRowIs (rig.Rows(), "80 COLUMNS"), rig.Widen ("the 80-column screen reads back whole: " + rig.Screen()).c_str());
        Assert::IsTrue  (recorder.text.find (kListingLine10) != std::string::npos, rig.Widen ("line 10 is sent: " + recorder.text).c_str());
        Assert::IsFalse (GuestSession::AnyRowIs (rig.Rows(), kListingLine10), rig.Widen ("and not on the screen: " + rig.Screen()).c_str());
    }


    //  Communications mode with a loopback plug: IN#2 selects the port for
    //  input, so each typed key is sent, comes back through the plug, and is
    //  what BASIC reads.
    TEST_METHOD (ALineTypedInCommunicationsMode_ComesBackThroughALoopbackPlug)
    {
        for (const char * machineId : kMachines)
        {
            SscMachine            rig  (MakeSetup (machineId, SscFirmware::kCommunicationsSw1, SscFirmware::kShippedSw2));
            AciaLoopbackEndpoint  plug (&rig.GetCard().GetAcia());



            rig.GetCard().GetAcia().SetEndpoint (&plug);
            rig.StartAtPrompt();
            rig.Type ("IN#2\r");
            rig.Type ("PRINT 6*7\r");
            rig.RunUntil ([&rig] () { return GuestSession::AnyRowIs (rig.Rows(), "42"); }, SscMachine::kMostCycles, L"the line's result");

            Assert::IsTrue (GuestSession::AnyRowIs (rig.Rows(), rig.GetPrompt() + std::string ("PRINT 6*7")), rig.Widen ("the line came back through the plug: " + rig.Screen()).c_str());

            rig.GetCard().GetAcia().SetEndpoint (nullptr);
        }
    }


    //  Communications mode with text arriving at the connector: after IN#2,
    //  BASIC reads its lines as input, the last line, IN#0, selects the
    //  keyboard again, and the program runs. With no handshake on the line, a
    //  character arriving every 1,070 cycles at 9,600 baud overruns the 6551
    //  while BASIC stores a line, as it would on the real card, so the line
    //  runs at 300 baud.
    TEST_METHOD (AProgramArrivingInCommunicationsMode_IsEntered_OnAnApple2e)    { RunProgramArriving ("Apple2e"); }
    TEST_METHOD (AProgramArrivingInCommunicationsMode_IsEntered_OnAnApple2Plus) { RunProgramArriving ("Apple2Plus"); }
    TEST_METHOD (AProgramArrivingInCommunicationsMode_IsEntered_OnAnApple2)     { RunProgramArriving ("Apple2"); }


    //  The firmware's commands, sent from BASIC through PR#2: the
    //  command character (Ctrl+I in printer mode, Ctrl+A in communications
    //  mode), then a number and a letter. B sets the baud rate, D the data
    //  format and P the parity, in the 6551's control and command registers.
    TEST_METHOD (CommandsInPrinterMode_SetTheBaudRateDataFormatAndParity_OnAnApple2e)           { RunCommands ("Apple2e",    true); }
    TEST_METHOD (CommandsInPrinterMode_SetTheBaudRateDataFormatAndParity_OnAnApple2Plus)        { RunCommands ("Apple2Plus", true); }
    TEST_METHOD (CommandsInPrinterMode_SetTheBaudRateDataFormatAndParity_OnAnApple2)            { RunCommands ("Apple2",     true); }
    TEST_METHOD (CommandsInCommunicationsMode_SetTheBaudRateDataFormatAndParity_OnAnApple2e)    { RunCommands ("Apple2e",    false); }
    TEST_METHOD (CommandsInCommunicationsMode_SetTheBaudRateDataFormatAndParity_OnAnApple2Plus) { RunCommands ("Apple2Plus", false); }
    TEST_METHOD (CommandsInCommunicationsMode_SetTheBaudRateDataFormatAndParity_OnAnApple2)     { RunCommands ("Apple2",     false); }


private:

    //  The machines the card is checked on with Apple's firmware. The tests
    //  allow for the ][ with Integer BASIC: its prompt, its listing and its
    //  missing CHR$.
    static constexpr const char *  kMachines[] = { "Apple2e", "Apple2Plus", "Apple2" };

    static constexpr int           kSlot = 2;

    //  Communications mode at 300 baud.
    static constexpr const char *  kCommunications300Sw1 = "on off off on on on on";

    //  In printer mode: no delay after a carriage return (SW2-2 off), 40
    //  characters echoed to the screen (SW2-3 and SW2-4 on).
    static constexpr const char *  kPrinterScreenOnSw2 = "on off on on off off off";

    //  The firmware's command characters: Ctrl+I in printer mode, Ctrl+A in
    //  communications mode.
    static constexpr char  kCtrlI = '\x09';
    static constexpr char  kCtrlA = '\x01';

    //  The 6551's baud-rate field (control bits 0-3).
    static constexpr Byte  kBaudBits       = 0x0F;
    static constexpr Byte  kBaud9600       = 0x0E;
    static constexpr Byte  kBaud300        = 0x06;

    //  The 6551's word length (control bits 5-6) and parity (command bits
    //  5-7) fields.
    static constexpr Byte  kWordLengthBits = 0x60;
    static constexpr Byte  kSevenDataBits  = 0x20;
    static constexpr Byte  kParityBits     = 0xE0;
    static constexpr Byte  kEvenParity     = 0x60;

    //  How LIST prints the program StartWithProgram types, in Applesoft and in
    //  Integer BASIC.
    static constexpr const char *  kListingLine10    = "10  PRINT \"HELLO\"";
    static constexpr const char *  kListingLine20    = "20  END";
    static constexpr const char *  kIntListingLine10 = "   10 PRINT \"HELLO\"";
    static constexpr const char *  kIntListingLine20 = "   20 END";


    //  What the card sends, as text: the high bit cleared, and each carriage
    //  return a line break.
    struct Recorder : IAciaEndpoint
    {
        std::string  text;

        void  OnByteTransmitted (Byte value) override
        {
            char  ch = (char) (value & 0x7F);



            text += ch == '\r' ? '\n' : ch;
        }
    };


    static SscMachine::Setup  MakeSetup (const char * machineId, const char * sw1, const char * sw2)
    {
        SscMachine::Setup  setup;



        setup.machineId   = machineId;
        setup.slot        = kSlot;
        setup.firmware    = SscFirmware::Require();
        setup.switchesSw1 = sw1;
        setup.switchesSw2 = sw2;
        setup.hasDiskII   = false;

        return setup;
    }


    //  `recorder` on the connector, with its clear to send, data set ready and
    //  carrier detect on. With clear to send off the 6551 doesn't transmit.
    static void  Attach (SscMachine & rig, Recorder & recorder)
    {
        rig.GetCard().GetAcia().SetEndpoint    (&recorder);
        rig.GetCard().GetAcia().SetModemInputs (true, true, true);
    }


    //  At the prompt with `recorder` on the connector and a program entered.
    static void  StartWithProgram (SscMachine & rig, Recorder & recorder)
    {
        Attach (rig, recorder);
        rig.StartAtPrompt();
        rig.Type ("10 PRINT \"HELLO\"\r");
        rig.Type ("20 END\r");
    }


    static void  RunUntilSent (SscMachine & rig, const Recorder & recorder, const std::string & line)
    {
        uint64_t  spent = 0;



        while (recorder.text.find (line) == std::string::npos && spent < SscMachine::kMostCycles)
        {
            spent += rig.machine.GetRunner().RunCycles (SscMachine::kStepCycles);
        }

        Assert::IsTrue (recorder.text.find (line) != std::string::npos, rig.Widen ("the listing is sent: " + recorder.text + " | " + rig.Screen()).c_str());
    }


    static void  RunListingWithTheScreenOn (const char * machineId)
    {
        SscMachine   rig (MakeSetup (machineId, SscFirmware::kPrinterSw1, kPrinterScreenOnSw2));
        Recorder     recorder;
        std::string  line10 = rig.IsIntegerBasic() ? kIntListingLine10 : kListingLine10;
        std::string  line20 = rig.IsIntegerBasic() ? kIntListingLine20 : kListingLine20;



        StartWithProgram (rig, recorder);
        rig.Type ("PR#2\r");
        rig.Type ("LIST\r");
        RunUntilSent (rig, recorder, line20);

        Assert::IsTrue (recorder.text.find (line10) != std::string::npos, rig.Widen ("line 10 is sent: " + recorder.text).c_str());
        Assert::IsTrue (GuestSession::AnyRowIs (rig.Rows(), line10), rig.Widen ("and on the screen, which is on at this line width: " + rig.Screen()).c_str());
        Assert::IsTrue (GuestSession::AnyRowIs (rig.Rows(), line20), rig.Widen (rig.Screen()).c_str());

        rig.GetCard().GetAcia().SetEndpoint (nullptr);
    }


    static void  RunProgramArriving (const char * machineId)
    {
        static constexpr std::string_view  kProgram = "1PRINT\"IN\"\rIN#0\r";

        SscMachine  rig (MakeSetup (machineId, kCommunications300Sw1, SscFirmware::kShippedSw2));
        Recorder    recorder;



        Attach (rig, recorder);
        rig.StartAtPrompt();
        rig.Type ("IN#2\r");

        rig.GetCard().GetAcia().EnqueueReceivedBytes (reinterpret_cast<const Byte *> (kProgram.data()), kProgram.size());
        rig.RunUntil ([&rig] () { return GuestSession::AnyRowIs (rig.Rows(), rig.GetPrompt() + std::string ("IN#0")) && rig.IsAtPrompt (rig.GetPrompt()); }, SscMachine::kMostCycles, L"the lines entered");

        rig.Type ("RUN\r");
        rig.RunUntil ([&rig] () { return GuestSession::AnyRowIs (rig.Rows(), "IN"); }, SscMachine::kMostCycles, L"the program's output");

        rig.GetCard().GetAcia().SetEndpoint (nullptr);
    }


    //  A PRINT that sends the firmware's command character and `command`.
    //  Integer BASIC has no CHR$, so on the ][ the character is typed inside
    //  the quotes.
    static std::string  MakeCommand (const SscMachine & rig, bool isPrinter, const std::string & command)
    {
        std::string  prefix = isPrinter ? "PRINT CHR$(9)\"" : "PRINT CHR$(1)\"";



        if (rig.IsIntegerBasic())
        {
            prefix = std::string ("PRINT \"") + (isPrinter ? kCtrlI : kCtrlA);
        }

        return prefix + command + "\"\r";
    }


    static void  RunCommands (const char * machineId, bool isPrinter)
    {
        SscMachine     rig (MakeSetup (machineId, isPrinter ? SscFirmware::kPrinterSw1 : SscFirmware::kCommunicationsSw1, SscFirmware::kShippedSw2));
        Acia6551     & acia = rig.GetCard().GetAcia();



        rig.StartAtPrompt();
        rig.Type ("PR#2\r");
        rig.RunUntil ([&acia] () { return (acia.GetControl() & kBaudBits) == kBaud9600; }, SscMachine::kMostCycles, L"9,600 baud");

        rig.Type (MakeCommand (rig, isPrinter, "6B"));
        rig.RunUntil ([&acia] () { return (acia.GetControl() & kBaudBits) == kBaud300; }, SscMachine::kMostCycles, L"300 baud");

        rig.Type (MakeCommand (rig, isPrinter, "1D"));
        rig.RunUntil ([&acia] () { return (acia.GetControl() & kWordLengthBits) == kSevenDataBits; }, SscMachine::kMostCycles, L"7 data bits");

        rig.Type (MakeCommand (rig, isPrinter, "3P"));
        rig.RunUntil ([&acia] () { return (acia.GetCommand() & kParityBits) == kEvenParity; }, SscMachine::kMostCycles, L"even parity");
    }
};
