#include "Pch.h"

#include "Devices/Acia6551.h"
#include "Ui/Debugger/Panes/SerialLogRuns.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





////////////////////////////////////////////////////////////////////////////////
//
//  SerialLogRunsTests
//
//  Which bytes of the serial log are one row, checked as text: the runs in
//  order, each with its direction and its bytes.
//
////////////////////////////////////////////////////////////////////////////////

TEST_CLASS (SerialLogRunsTests)
{
public:

    static constexpr uint64_t  kCharacter = 1'000;

    void  Add (IoEventKind kind, std::string_view bytes, Byte errors = 0, Byte port = 1)
    {
        for (char value : bytes)
        {
            IoLogRow  row;

            m_cycle        += kCharacter;
            row.position    = m_cycle;
            row.cycle       = m_cycle;
            row.event.kind  = kind;
            row.event.value = (Byte) value;
            row.event.reg   = errors;
            row.event.chip  = port;
            m_rows.push_back (row);
        }
    }

    void  Send    (std::string_view bytes) { Add (IoEventKind::SerialSent,     bytes); }
    void  Receive (std::string_view bytes) { Add (IoEventKind::SerialReceived, bytes); }


    //  "S:AT|R:OK", built in one call and again a row at a time, which must
    //  make the same runs.
    std::string  GetRuns()
    {
        SerialLogRuns        whole;
        SerialLogRuns        extended;
        SerialLogRuns::Rows  rows;



        whole.Build (m_rows, true);

        for (const IoLogRow & row : m_rows)
        {
            rows.push_back (row);
            extended.Build (rows, false);
        }

        Assert::AreEqual (Format (whole), Format (extended), L"built a row at a time");

        return Format (whole);
    }

    std::string  Format (const SerialLogRuns & runs) const
    {
        std::string        text;
        std::vector<Byte>  bytes;
        size_t             i     = 0;



        for (i = 0; i < m_rows.size(); i++)
        {
            if (!runs.IsFirst (i))
            {
                continue;
            }

            runs.GetBytes (m_rows, i, UINT64_MAX, bytes);

            text += text.empty() ? "" : "|";
            text += (m_rows[i].event.kind == IoEventKind::SerialSent) ? "S:" : (m_rows[i].event.kind == IoEventKind::SerialReceived) ? "R:" : "L:";
            text.append (bytes.begin(), bytes.end());
        }

        return text;
    }


    TEST_METHOD (ALineAndItsEndAreOneRun)
    {
        Send ("ATDT\rATH\r\nATA\n");

        Assert::AreEqual (std::string ("S:ATDT\r|S:ATH\r\n|S:ATA\n"), GetRuns());
    }


    TEST_METHOD (AnAppleLineEndEndsALine)
    {
        Send ("\xC1\xD4\x8D\xC1");

        Assert::AreEqual (std::string ("S:\xC1\xD4\x8D|S:\xC1"), GetRuns());
    }


    TEST_METHOD (AModemResultIsOneRun)
    {
        Receive ("\r\nRING\r\n\r\nRING\r\n");

        Assert::AreEqual (std::string ("R:\r\nRING\r\n|R:\r\nRING\r\n"), GetRuns());
    }


    TEST_METHOD (AnEchoDoesNotSplitALine)
    {
        for (char each : std::string ("ATH\r"))
        {
            Send    (std::string (1, each));
            Receive (std::string (1, each));
        }

        Assert::AreEqual (std::string ("S:ATH\r|R:ATH\r"), GetRuns());
    }


    TEST_METHOD (AnAnswerEndsARun)
    {
        Send    ("\x06");
        Receive ("12345");
        Send    ("\x06");

        Assert::AreEqual (std::string ("S:\x06|R:12345|S:\x06"), GetRuns());
    }


    TEST_METHOD (APauseEndsARun)
    {
        Send ("AB");
        m_cycle += SerialLogRuns::kMaxPauseCycles - kCharacter;
        Send ("C");
        m_cycle += SerialLogRuns::kMaxPauseCycles;
        Send ("D");

        Assert::AreEqual (std::string ("S:ABC|S:D"), GetRuns());
    }


    TEST_METHOD (ARunHasAMostBytes)
    {
        std::string  full (SerialLogRuns::kMaxBytes, 'A');



        Send (full + "A");

        Assert::AreEqual ("S:" + full + "|S:A", GetRuns());
    }


    //  Bytes the port lost are in the run with those around them, and one with
    //  other receive errors starts a run.
    TEST_METHOD (LostBytesAreInTheRunAndBadOnesAreApart)
    {
        SerialLogRuns            runs;
        SerialLogRuns::Arrivals  arrivals;



        Receive ("AB");
        Add     (IoEventKind::SerialOverrun, "CD");
        Receive ("E");
        Add     (IoEventKind::SerialReceived, "F", Acia6551::kRxErrorFraming);

        Assert::AreEqual (std::string ("R:ABCDE|R:F"), GetRuns());

        runs.Build (m_rows, true);
        arrivals = runs.CountArrivals (m_rows, 0, UINT64_MAX);
        Assert::AreEqual<size_t> (3, arrivals.received);
        Assert::AreEqual<size_t> (2, arrivals.lost);
    }


    //  A command typed slowly is one row, and other text with the same pauses
    //  isn't.
    TEST_METHOD (APauseDoesNotEndACommand)
    {
        for (char each : std::string ("ATDT5551234\r"))
        {
            m_cycle += SerialLogRuns::kMaxPauseCycles * 2;
            Send    (std::string (1, each));
            Receive (std::string (1, each));
        }

        m_cycle += SerialLogRuns::kMaxPauseCycles * 2;
        Send ("A");
        m_cycle += SerialLogRuns::kMaxPauseCycles * 2;
        Send ("B");

        Assert::AreEqual (std::string ("S:ATDT5551234\r|R:ATDT5551234\r|S:A|S:B"), GetRuns());
    }


    TEST_METHOD (EachPortHasItsRuns)
    {
        Add (IoEventKind::SerialSent, "A", 0, 1);
        Add (IoEventKind::SerialSent, "B", 0, 2);
        Add (IoEventKind::SerialSent, "C", 0, 1);

        Assert::AreEqual (std::string ("S:AC|S:B"), GetRuns());
    }


    TEST_METHOD (AConnectionOrAResetEndsARun)
    {
        IoLogRow  reset;



        Send ("A");
        Add  (IoEventKind::SerialConnection, "\1");
        Send ("B");

        reset.kind     = DebugLogRowKind::Reset;
        reset.position = m_cycle;
        reset.cycle    = m_cycle;
        m_rows.push_back (reset);

        Send ("C");

        Assert::AreEqual (std::string ("S:A|S:B|S:C"), GetRuns());
    }


    //  The rows from the oldest run that can grow are not settled; a run that
    //  ended, or that a pause ended, is.
    TEST_METHOD (OnlyARunThatCanGrowIsUnsettled)
    {
        SerialLogRuns  runs;



        Send ("AT\r\n");
        runs.Build (m_rows, true);
        Assert::AreEqual<size_t> (4, runs.GetSettledCount(), L"the line has ended");

        Send ("AB");
        runs.Build (m_rows, false);
        Assert::AreEqual<size_t> (4, runs.GetSettledCount(), L"the second line can grow");

        m_cycle += SerialLogRuns::kMaxPauseCycles;
        Add (IoEventKind::SerialReceived, "X", 0, 2);
        runs.Build (m_rows, false);
        Assert::AreEqual<size_t> (6, runs.GetSettledCount(), L"a pause ended it, and the newest can grow");
    }


private:
    SerialLogRuns::Rows  m_rows;
    uint64_t             m_cycle = 0;
};
