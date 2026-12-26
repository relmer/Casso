#include "Pch.h"

#include "Core/StateReader.h"
#include "Core/StateWriter.h"
#include "Devices/Acia6551.h"
#include "Machines/Apple2/Common/PrinterCard.h"
#include "Devices/Printer/PrinterByteRing.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





////////////////////////////////////////////////////////////////////////////////
//
//  SerialPrinterStateTests
//
//  Save and load of the 6551 ACIA behind the //c serial ports and of the
//  parallel printer card. The ACIA round trip fills every saved register of a
//  source and a target with different values and compares every one after the
//  load; the run test receives and reads bytes after a save and checks that a
//  load puts the ACIA back to answer the same way.
//
////////////////////////////////////////////////////////////////////////////////

namespace SerialPrinterState
{
    static constexpr Word  kAciaBase = static_cast<Word> (Acia6551::kSlotIoBase + 2 * Acia6551::kSlotIoStride + Acia6551::kAciaRegOffset);
    static constexpr int   kSlot     = 1;


    template <typename T>
    static std::vector<Byte> Save (const T & part)
    {
        StateWriter  writer;
        HRESULT      hr = S_OK;



        hr = part.SaveState (writer);
        Assert::AreEqual (S_OK, hr);

        return writer.GetBytes();
    }


    // Loads a blob into a part; on success the part must have consumed it all.
    static HRESULT LoadFrom (IMachineState & target, const std::vector<Byte> & bytes)
    {
        StateReader  reader (bytes);
        HRESULT      hr = S_OK;



        hr = target.LoadState (reader);

        if (SUCCEEDED (hr))
        {
            Assert::IsTrue (reader.IsAtEnd());
        }

        return hr;
    }


    ////////////////////////////////////////////////////////////////////////////
    //
    //  StateProbeAcia
    //
    ////////////////////////////////////////////////////////////////////////////

    class StateProbeAcia : public Acia6551
    {
    public:
        StateProbeAcia() : Acia6551 (kAciaBase) {}

        void Fill (Byte seed)
        {
            m_status  = static_cast<Byte> (seed + 1);
            m_command = static_cast<Byte> (seed + 2);
            m_control = static_cast<Byte> (seed + 3);
            m_rxData  = static_cast<Byte> (seed + 4);
        }

        void AssertSameState (const StateProbeAcia & other) const
        {
            Assert::AreEqual (m_status,  other.m_status,  L"status");
            Assert::AreEqual (m_command, other.m_command, L"command");
            Assert::AreEqual (m_control, other.m_control, L"control");
            Assert::AreEqual (m_rxData,  other.m_rxData,  L"receive data");
        }

        // Queues a received byte and runs the ACIA long enough for it to land
        // in the receive data register.
        void Land (Byte value)
        {
            static constexpr uint32_t  kLandCycles = 100000;



            EnqueueReceivedBytes (&value, 1);
            Tick (kLandCycles);
        }

        // Receives two bytes and reads back the data and status registers
        // after each.
        std::vector<Byte> Exchange()
        {
            std::vector<Byte>  out;



            Land (0x41);
            out.push_back (Read (static_cast<Word> (kAciaBase + kRegStatus)));
            out.push_back (Read (static_cast<Word> (kAciaBase + kRegData)));

            Land (0x42);
            Land (0x43);
            out.push_back (Read (static_cast<Word> (kAciaBase + kRegStatus)));
            out.push_back (Read (static_cast<Word> (kAciaBase + kRegData)));
            out.push_back (Read (static_cast<Word> (kAciaBase + kRegStatus)));

            return out;
        }
    };


    TEST_CLASS (SerialPrinterStateTests)
    {
    public:
        TEST_METHOD (AciaRoundTripsEveryField)
        {
            StateProbeAcia     source;
            StateProbeAcia     target;
            HRESULT            hr = S_OK;



            source.Fill (0x35);
            target.Fill (0xCA);

            hr = LoadFrom (target, Save (source));
            Assert::AreEqual (S_OK, hr);

            source.AssertSameState (target);
        }


        TEST_METHOD (AciaRunsTheSameAfterLoad)
        {
            StateProbeAcia     acia;
            StateProbeAcia     fresh;
            std::vector<Byte>  saved;
            std::vector<Byte>  expected;
            HRESULT            hr = S_OK;



            acia.Write (static_cast<Word> (kAciaBase + Acia6551::kRegControl), 0x1E);
            acia.Write (static_cast<Word> (kAciaBase + Acia6551::kRegCommand), Acia6551::kCommandDtr);
            acia.Land (0x7F);

            saved    = Save (acia);
            expected = acia.Exchange();

            hr = LoadFrom (acia, saved);
            Assert::AreEqual (S_OK, hr);
            Assert::IsTrue   (expected == acia.Exchange(), L"the same ACIA loaded back");

            hr = LoadFrom (fresh, saved);
            Assert::AreEqual (S_OK, hr);
            Assert::IsTrue   (expected == fresh.Exchange(), L"a fresh ACIA loaded from the save");
            Assert::IsTrue   (Save (acia) == Save (fresh));
        }


        //  A version 2 section has the attachment's lines and a changed flag
        //  where version 3 has the loopback plug. They are read and ignored.
        TEST_METHOD (AVersion2AciaSectionLoads)
        {
            static constexpr Byte  kCommand = 0x0B;
            StateWriter            writer;
            StateProbeAcia         acia;
            HRESULT                hr       = S_OK;
            int                    i        = 0;



            writer.BeginSection (Acia6551::kStateTag, 2);

            writer.WriteByte   (Acia6551::kStatusTxEmpty);
            writer.WriteByte   (kCommand);
            writer.WriteByte   (0x1E);
            writer.WriteByte   (0x41);
            writer.WriteByte   (0);          // the transmitter, idle
            writer.WriteBool   (false);
            writer.WriteByte   (0);
            writer.WriteBool   (false);
            writer.WriteUInt64 (0);
            writer.WriteBool   (false);      // the receiver, idle, with nothing waiting
            writer.WriteUInt64 (0);
            writer.WriteUInt32 (0);

            for (i = 0; i < 3; i++)
            {
                writer.WriteBool (true);     // the lines
            }

            for (i = 0; i < 4; i++)
            {
                writer.WriteBool (i == 3);   // the attachment's lines, false, and the flag
            }

            writer.WriteBool (true);         // DTR, RTS and break reported
            writer.WriteBool (true);
            writer.WriteBool (false);

            hr = writer.EndSection();
            Assert::AreEqual (S_OK, hr);

            hr = LoadFrom (acia, writer.GetBytes());
            Assert::AreEqual (S_OK, hr);
            Assert::AreEqual (kCommand, acia.GetCommand());

            acia.Tick (100);
            Assert::IsTrue (acia.IsCtsTrue(), L"nothing is attached, so CTS is true");
        }


        //  A version 3 section has the waiting bytes without their receive
        //  errors.
        TEST_METHOD (AVersion3AciaSectionLoads)
        {
            static constexpr Byte  kCommand = 0x0B;
            StateWriter            writer;
            StateProbeAcia         acia;
            HRESULT                hr       = S_OK;
            int                    i        = 0;



            writer.BeginSection (Acia6551::kStateTag, 3);

            writer.WriteByte   (Acia6551::kStatusTxEmpty);
            writer.WriteByte   (kCommand);
            writer.WriteByte   (0x1E);
            writer.WriteByte   (0);
            writer.WriteByte   (0);          // the transmitter, idle
            writer.WriteBool   (false);
            writer.WriteByte   (0);
            writer.WriteBool   (false);
            writer.WriteUInt64 (0);
            writer.WriteBool   (false);      // the receiver, idle, with two bytes waiting
            writer.WriteUInt64 (0);
            writer.WriteUInt32 (2);
            writer.WriteByte   (0x41);
            writer.WriteByte   (0x42);

            for (i = 0; i < 3; i++)
            {
                writer.WriteBool (true);     // the lines
            }

            writer.WriteBool (false);        // no loopback plug
            writer.WriteBool (true);         // DTR, RTS and break reported
            writer.WriteBool (true);
            writer.WriteBool (false);

            hr = writer.EndSection();
            Assert::AreEqual (S_OK, hr);

            hr = LoadFrom (acia, writer.GetBytes());
            Assert::AreEqual (S_OK, hr);
            Assert::AreEqual (kCommand, acia.GetCommand());

            for (i = 0; i < 1000 && (acia.GetStatus() & Acia6551::kStatusRxFull) == 0; i++)
            {
                acia.Tick (100);
            }

            Assert::AreEqual (0, acia.GetStatus() & (Acia6551::kStatusParityError | Acia6551::kStatusFramingError), L"no receive error");
            Assert::AreEqual (static_cast<Byte> (0x41), acia.Read (kAciaBase), L"the first waiting byte");
        }


        TEST_METHOD (PrinterRoundTripsTouched)
        {
            auto     touched = std::make_unique<PrinterCard> (kSlot);
            auto     fresh   = std::make_unique<PrinterCard> (kSlot);
            auto     other   = std::make_unique<PrinterCard> (kSlot);
            auto     ring    = std::make_unique<PrinterByteRing>();   // heap: the ring is 64KB (C6262)
            HRESULT  hr      = S_OK;



            //  Bytes written to a card with no printer on it are dropped.
            touched->SetByteRing (ring.get());
            touched->Write (touched->GetStart(), 'A');

            hr = LoadFrom (*fresh, Save (*touched));
            Assert::AreEqual (S_OK, hr);
            Assert::IsTrue   (fresh->HasBeenTouched());

            hr = LoadFrom (*touched, Save (*other));
            Assert::AreEqual (S_OK, hr);
            Assert::IsFalse  (touched->HasBeenTouched());
        }
    };
}
