#include "Pch.h"

#include "Ui/Debugger/Panes/SerialModemLines.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





////////////////////////////////////////////////////////////////////////////////
//
//  SerialModemLinesTests
//
//  The runs found to be a modem's, as text: each run's first characters, with
//  a star after a modem's.
//
////////////////////////////////////////////////////////////////////////////////

TEST_CLASS (SerialModemLinesTests)
{
public:

    static constexpr uint64_t  kCharacter = 1'000;
    static constexpr uint64_t  kPause     = SerialLogRuns::kMaxPauseCycles + 1;

    void  Add (IoEventKind kind, std::string_view bytes)
    {
        m_cycle += kPause;

        for (char value : bytes)
        {
            IoLogRow  row;

            m_cycle        += kCharacter;
            row.position    = m_cycle;
            row.cycle       = m_cycle;
            row.event.kind  = kind;
            row.event.value = (Byte) value;
            m_rows.push_back (row);
        }
    }

    void  Send    (std::string_view bytes) { Add (IoEventKind::SerialSent,     bytes); }
    void  Receive (std::string_view bytes) { Add (IoEventKind::SerialReceived, bytes); }
    void  Open    ()                       { Add (IoEventKind::SerialConnection, std::string_view ("\1", 1)); }
    void  Close   ()                       { Add (IoEventKind::SerialConnection, std::string_view ("\0", 1)); }


    //  Built in one call and again a row at a time, which must agree.
    std::string  GetMarks()
    {
        SerialLogRuns           whole;
        SerialLogRuns           extended;
        SerialModemLines        lines;
        SerialModemLines        extendedLines;
        SerialModemLines::Rows  rows;



        whole.Build (m_rows, true);
        lines.Build (m_rows, whole, true);

        for (const IoLogRow & row : m_rows)
        {
            rows.push_back (row);
            extended.Build      (rows, false);
            extendedLines.Build (rows, extended, false);
        }

        Assert::AreEqual (Format (whole, lines), Format (extended, extendedLines), L"built a row at a time");

        return Format (whole, lines);
    }

    std::string  Format (const SerialLogRuns & runs, const SerialModemLines & lines) const
    {
        std::string        text;
        std::vector<Byte>  bytes;



        for (size_t i = 0; i < m_rows.size(); i++)
        {
            if (!runs.IsFirst (i))
            {
                continue;
            }

            runs.GetBytes (m_rows, i, UINT64_MAX, bytes);
            text += text.empty() ? "" : "|";

            for (Byte value : bytes)
            {
                text += (value > ' ') ? std::string (1, (char) value) : std::string();
            }

            text += lines.IsModemLine (i) ? "*" : "";
        }

        return text;
    }


    TEST_METHOD (ADialAndItsRepliesAreTheModemsAndTheCallIsNot)
    {
        Send ("ATE0\r");    Receive ("\r\nOK\r\n");
        Send ("ATDTHOST\r"); Open(); Receive ("\r\nCONNECT 9600\r\n");
        Receive ("WELCOME\r\n");
        Send ("AT NOON\r"); Receive ("OK\r\n");
        Close(); Receive ("\r\nNO CARRIER\r\n");

        Assert::AreEqual (std::string ("ATE0*|OK*|ATDTHOST*|CONNECT9600*|WELCOME|ATNOON|OK|NOCARRIER*"), GetMarks());
    }


    TEST_METHOD (TheEscapeEndsACallsDataUntilItIsBackOnline)
    {
        Send ("ATDTHOST\r"); Open(); Receive ("CONNECT\r\n");
        Send ("+++");        Receive ("OK\r\n");
        Send ("ATO\r");      Receive ("CONNECT\r\n");
        Send ("ATH\r");

        Assert::AreEqual (std::string ("ATDTHOST*|CONNECT*|+++*|OK*|ATO*|CONNECT*|ATH"), GetMarks());
    }


    //  A call answered, with the modem's echo and the digits of ATV0.
    TEST_METHOD (AnAnswerWithEchoAndDigits)
    {
        Receive ("RING\r\n");
        Send ("ATA\r"); Receive ("ATA\r"); Open(); Receive ("CONNECT\r\n");
        Receive ("1\r");
        Close(); Receive ("3\r");

        Assert::AreEqual (std::string ("RING*|ATA*|ATA*|CONNECT*|1|3*"), GetMarks());
    }


    //  A reply the program didn't read in time is the modem's too.
    TEST_METHOD (ALostReplyIsTheModems)
    {
        Send ("ATDTHOST\r"); Open(); Add (IoEventKind::SerialOverrun, "CONNECT\r\n");
        Receive ("OK\r\n");

        Assert::AreEqual (std::string ("ATDTHOST*|CONNECT*|OK"), GetMarks());
    }


    //  An echo with bytes missing at its ends is the modem's.
    TEST_METHOD (PartOfAnEchoIsTheModems)
    {
        Send ("ATDTHOST\r"); Receive ("TDTHO"); Receive ("ZZ\r\n");

        Assert::AreEqual (std::string ("ATDTHOST*|TDTHO*|ZZ"), GetMarks());
    }


    TEST_METHOD (ATcpPortsTextIsNeverTheModems)
    {
        Open(); Receive ("OK\r\n"); Send ("HELLO\r");

        Assert::AreEqual (std::string ("OK|HELLO"), GetMarks());
    }

private:
    std::vector<IoLogRow>  m_rows;
    uint64_t               m_cycle = 0;
};
