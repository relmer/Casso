#include "Pch.h"

#include "Ui/Debugger/Panes/CommLogPane.h"
#include "Ui/Debugger/Panes/SerialLogRuns.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;
using namespace std::string_view_literals;





////////////////////////////////////////////////////////////////////////////////
//
//  FileTransferLogTests
//
//  The serial log's rows for the file transfer protocols. The checks in the
//  bytes come from another program's CRCs, not from the code under test.
//
////////////////////////////////////////////////////////////////////////////////

TEST_CLASS (FileTransferLogTests)
{
public:

    static constexpr uint64_t  kCharacter = 1'000;

    static std::string  Bytes (const char * bytes, size_t count) { return std::string (bytes, count); }

    static std::string  Pad (std::string_view data, size_t size = 128)
    {
        std::string  padded (data);



        padded.resize (size);
        return padded;
    }

    static std::string  Block (Byte number, const std::string & data, std::string_view check)
    {
        std::string  block = "\x01";



        block += (char) number;
        block += (char) ~number;
        block += data;
        block += check;

        return block;
    }

    void  Add (IoEventKind kind, std::string_view bytes)
    {
        for (char value : bytes)
        {
            IoLogRow  row;

            m_cycle        += kCharacter;
            row.position    = m_cycle;
            row.cycle       = m_cycle;
            row.event.kind  = kind;
            row.event.value = (Byte) value;
            row.event.chip  = 1;
            m_rows.push_back (row);
        }
    }

    void  Send    (std::string_view bytes) { Add (IoEventKind::SerialSent,     bytes); }
    void  Receive (std::string_view bytes) { Add (IoEventKind::SerialReceived, bytes); }


    //  The rows in order, "S:" or "R:" and its text, built in one call and
    //  again a row at a time, which must make the same ones.
    std::string  GetRows()
    {
        SerialLogRuns        whole;
        SerialLogRuns        extended;
        SerialLogRuns::Rows  rows;
        std::string          text;



        whole.Build (m_rows, true);

        for (const IoLogRow & row : m_rows)
        {
            rows.push_back (row);
            extended.Build (rows, false);
        }

        text = Format (whole, UINT64_MAX);
        Assert::AreEqual (text, Format (extended, UINT64_MAX), L"built a row at a time");

        return text;
    }

    //  One row, from the first `count` bytes of the log.
    std::string  GetRow (size_t index, size_t count = SIZE_MAX)
    {
        SerialLogRuns  runs;



        runs.Build (m_rows, true);
        Format (runs, (count < m_rows.size()) ? m_rows[count].position : UINT64_MAX);
        Assert::IsTrue (index < m_texts.size());

        return m_texts[index];
    }

    std::string  Format (const SerialLogRuns & runs, uint64_t before)
    {
        std::string        text;
        std::vector<Byte>  bytes;



        m_texts.clear();

        for (size_t i = 0; i < m_rows.size(); i++)
        {
            if (!runs.IsFirst (i))
            {
                continue;
            }

            runs.GetBytes (m_rows, i, before, bytes);

            m_texts.push_back ((m_rows[i].event.kind == IoEventKind::SerialSent) ? "S:" : "R:");

            for (wchar_t each : CommLogPane::FormatRun (bytes, runs.GetFrame (i)))
            {
                m_texts.back() += (char) each;
            }

            text += m_texts.back() + "|";
        }

        return text;
    }


    TEST_METHOD (AYmodemTransferHasItsFile)
    {
        std::string  header = Pad ("HELLO.BAS\0" "1234 5670 644"sv);



        Receive ("C");
        Send    (Block (0, header, "\x39\x9F"));
        Receive ("\x06");
        Receive ("C");
        Send    (Block (1, Pad ("10 PRINT"), "\x59\xDC"));
        Receive ("\x06");
        Send    ("\x04");
        Receive ("\x06");
        Receive ("C");
        Send    (Block (0, Pad (""), "\0\0"sv));
        Receive ("\x06");

        Assert::AreEqual (std::string ("R:C|"
                                      "S:YMODEM block 0, HELLO.BAS, 1234 bytes, CRC good|"
                                      "R:ACK, C|"
                                      "S:YMODEM block 1, CRC good|"
                                      "R:ACK, ACK, C|"
                                      "S:EOT|"
                                      "S:YMODEM block 0, end of batch, CRC good|"
                                      "R:ACK|"), GetRows());
    }


    TEST_METHOD (AYmodemGReceiverRequestsWithAG)
    {
        Receive ("G");
        Send    (Block (0, Pad ("HELLO.BAS\0" "1234 5670 644"sv), "\x39\x9F"));
        Receive ("G");
        Send    (Block (1, Pad ("10 PRINT"), "\x59\xDC"));

        Assert::AreEqual (std::string ("R:G|"
                                      "S:YMODEM-G block 0, HELLO.BAS, 1234 bytes, CRC good|"
                                      "R:G|"
                                      "S:YMODEM-G block 1, CRC good|"), GetRows());
    }


    TEST_METHOD (XmodemAfterYmodemIsXmodem)
    {
        Send    (Block (0, Pad ("HELLO.BAS\0" "1234 5670 644"sv), "\x39\x9F"));
        Receive ("\x06");
        Send    ("\x04");
        Receive ("\x06");
        Send    (Block (1, Pad ("10 PRINT"), "\x59\xDC"));

        Assert::AreEqual (std::string ("S:YMODEM block 0, HELLO.BAS, 1234 bytes, CRC good|"
                                      "R:ACK, ACK|"
                                      "S:EOT|"
                                      "S:XMODEM block 1, CRC good|"), GetRows());
    }


    //  And the same when it is sent again.
    TEST_METHOD (ABlock0AfterBlock255IsData)
    {
        Send    (Block (255, Pad ("10 PRINT"), "\x59\xDC"));
        Receive ("\x06");
        Send    (Block (0, Pad ("HELLO.BAS\0" "1234 5670 644"sv), "\x39\x9F"));
        Receive ("\x15");
        Send    (Block (0, Pad ("HELLO.BAS\0" "1234 5670 644"sv), "\x39\x9F"));

        Assert::AreEqual (std::string ("S:XMODEM block 255, CRC good|"
                                      "R:ACK|"
                                      "S:XMODEM block 0, CRC good|"
                                      "R:NAK|"
                                      "S:XMODEM block 0, CRC good|"), GetRows());
    }


    //  The sender doesn't wait for them, and a number can be an SOH or an LF.
    TEST_METHOD (SealinkRepliesHaveTheBlock)
    {
        std::string  header = Pad (Pad ("\xD2\x04\0\0\x10\x20\x30\x40HELLO.BAS"sv, 25) + "SEAlink");



        Send    (Block (0, header, "\x75\x7B"));
        Receive ("\x06\0\xFF"sv);
        Send    (Block (1, Pad ("10 PRINT"), "\x59\xDC"));

        for (Byte number : { (Byte) 1, (Byte) 10 })
        {
            Send    ("A");
            Receive ("\x06");
            Send    ("A");
            Receive (std::string (1, (char) number));
            Send    ("A");
            Receive (std::string (1, (char) ~number));
            Send    ("AAAAA");
        }

        Assert::AreEqual (std::string ("S:SEAlink block 0, HELLO.BAS, 1234 bytes, CRC good|"
                                      "R:ACK block 0|"
                                      "S:SEAlink block 1, CRC good|"
                                      "S:AAAAAAAAAAAAAAAA|"
                                      "R:ACK block 1|"
                                      "R:ACK block 10|"), GetRows());
    }


    TEST_METHOD (TelinkBeginsWithASyn)
    {
        std::string  header = Pad ("\xD2\x04\0\0\x10\x20\x30\x40HELLO.BAS       \x01TELIX"sv);



        Send    ("\x16" + Block (0, header, "\x55").substr (1));
        Receive ("\x06");
        Send    (Block (1, Pad ("10 PRINT"), "\x59\xDC"));

        Assert::AreEqual (std::string ("S:Telink block 0, HELLO.BAS, 1234 bytes, checksum good|"
                                      "R:ACK|"
                                      "S:Telink block 1, CRC good|"), GetRows());
    }


    TEST_METHOD (WxmodemEscapesItsBytes)
    {
        std::string  data = "\x10\x50\x10\x51\x10\x53\x10\x56 A";



        Send    ("\x16\x16" + Block (1, data + std::string (122, '\0'), "\x3F\x14"));
        Receive ("\x06\x01");
        Send    ("\x16\x16" + Block (2, Pad ("10 PRINT"), "\x59\xDC"));
        Receive ("\x06\x02");

        Assert::AreEqual (std::string ("S:WXMODEM block 1, CRC good|"
                                      "R:ACK 1|"
                                      "S:WXMODEM block 2, CRC good|"
                                      "R:ACK 2|"), GetRows());
    }


    //  The receiver acknowledges each character.
    TEST_METHOD (Modem7SendsTheNameFirst)
    {
        Receive ("\x15");

        for (char each : std::string ("\x06HELLO   BAS\x1A"))
        {
            Send    (std::string (1, each));
            Receive ((each == '\x06') ? "" : (each == '\x1A') ? "\x4D" : "\x06");
        }

        Send    ("\x06");
        Receive ("\x15");
        Send    (Block (1, Pad ("A"), "A"));

        Assert::AreEqual (std::string ("S:MODEM7 file HELLO.BAS"), GetRow (1));
        Assert::AreEqual (std::string ("S:XMODEM block 1, checksum good"), GetRow (m_texts.size() - 1));
    }


    TEST_METHOD (AChecksumLikeACrcIsAChecksum)
    {
        //  The CRC of this data begins with its checksum.
        std::string  data = Pad ("VV");



        Send    (Block (1, Pad ("A"), "A"));
        Receive ("\x06");
        Send    (Block (2, data, "\xAC"));
        Receive ("\x06");

        Assert::AreEqual (std::string ("S:XMODEM block 1, checksum good|"
                                      "R:ACK|"
                                      "S:XMODEM block 2, checksum good|"
                                      "R:ACK|"), GetRows());
    }


    TEST_METHOD (CansCancelATransfer)
    {
        Send ("\x18\x18\x18\x18\x18\x18\x18\x18\b\b\b\b\b\b\b\b");

        Assert::AreEqual (std::string ("S:Transfer canceled|"), GetRows());
    }


    TEST_METHOD (AZmodemTransferIsARowForEachPart)
    {
        Send    ("rz\r");
        Send    (Bytes ("**\x18" "B00000000000000\x0D\x8A\x11", 21));
        Receive (Bytes ("**\x18" "B0100000023be50\x0D\x8A\x11", 21));
        Send    (Bytes ("*\x18" "C\x04\x00\x00\x00\x00\xDDQ\xA2" "3", 12));
        Send    (Bytes ("HELLO.BAS\x00" "1234 5670 644\x00\x18k\xAD\x1Cs\x1B\x11", 31));
        Receive (Bytes ("**\x18" "B0900000000a87c\x0D\x8A\x11", 21));
        Send    (Bytes ("*\x18" "C\x0A\x00\x00\x00\x00\xBC\xEF\x92\x8C", 12));
        Send    (Bytes ("10 PRINT \x22" "A\x18X*\x22\x18iw\x8E\xFC\xD0", 21));
        Send    (Bytes ("END\x18h\xB2\xB4\xF6 ", 9));
        Send    (Bytes ("*\x18" "C\x0B\x18Q\x00\x00\x00\xF6\xF6WY", 13));
        Receive (Bytes ("**\x18" "B0100000023be50\x0D\x8A\x11", 21));
        Send    (Bytes ("**\x18" "B0800000000022d\x0D\x8A", 20));
        Receive (Bytes ("**\x18" "B0800000000022d\x0D\x8A", 20));
        Send    ("OO");

        Assert::AreEqual (std::string ("S:rz.|"
                                      "S:ZMODEM ZRQINIT, CRC good|"
                                      "R:ZMODEM ZRINIT, CRC good|"
                                      "S:ZMODEM ZFILE, CRC good|"
                                      "S:ZMODEM file HELLO.BAS, 1234 bytes, CRC good|"
                                      "R:ZMODEM ZRPOS, offset 0, CRC good|"
                                      "S:ZMODEM ZDATA, offset 0, CRC good|"
                                      "S:ZMODEM data at offset 0, 14 bytes, CRC good|"
                                      "S:ZMODEM data at offset 14, 3 bytes, CRC good|"
                                      "S:ZMODEM ZEOF, offset 17, CRC good|"
                                      "R:ZMODEM ZRINIT, CRC good|"
                                      "S:ZMODEM ZFIN, CRC good|"
                                      "R:ZMODEM ZFIN, CRC good|"
                                      "S:OO|"), GetRows());
    }


    TEST_METHOD (AZmodemHeaderCanHaveAShortCrc)
    {
        Send    (Bytes ("*\x18" "A\x0A\x00\x18P\x00\x00\x05\xCD", 11));
        Send    (Bytes ("HI\x18h\xEE\xF6", 6));

        Assert::AreEqual (std::string ("S:ZMODEM ZDATA, offset 4096, CRC good|"
                                      "S:ZMODEM data at offset 4096, 2 bytes, CRC good|"), GetRows());
    }


    //  It requests a part of the file again while the sender is in the middle of it.
    TEST_METHOD (AZmodemReceiverCanEndTheData)
    {
        Send    (Bytes ("*\x18" "C\x0A\x00\x00\x00\x00\xBC\xEF\x92\x8C", 12));
        Send    ("10 PRI");
        Receive (Bytes ("**\x18" "B09050000001439\x0D\x8A\x11", 21));
        Send    ("NT");
        Send    (Bytes ("*\x18" "C\x0A\x05\x00\x00\x00\x8E\x1FL\xBB", 12));
        Send    (Bytes ("NE\x18h\xF2\x2B\x22\x4B", 8));

        Assert::AreEqual (std::string ("S:ZMODEM ZDATA, offset 0, CRC good|"
                                      "S:ZMODEM data at offset 0, 8 bytes, incomplete|"
                                      "R:ZMODEM ZRPOS, offset 5, CRC good|"
                                      "S:ZMODEM ZDATA, offset 5, CRC good|"
                                      "S:ZMODEM data at offset 5, 2 bytes, CRC good|"), GetRows());
    }


    //  The CANs that cancel a transfer in the middle of a file's data are not
    //  part of the data.
    TEST_METHOD (ACancelEndsTheZmodemData)
    {
        Send    (Bytes ("*\x18" "C\x0A\x00\x00\x00\x00\xBC\xEF\x92\x8C", 12));
        Send    ("10 PRI");
        Send    ("\x18\x18\x18\x18\x18\x18\x18\x18\b\b\b\b\b\b\b\b");

        Assert::AreEqual (std::string ("S:ZMODEM ZDATA, offset 0, CRC good|"
                                      "S:ZMODEM data at offset 0, 6 bytes, incomplete|"
                                      "S:Transfer canceled|"), GetRows());
    }


    TEST_METHOD (AZmodemHeaderCanFollowText)
    {
        Send    ("ready *");
        Send    (Bytes ("**\x18" "B00000000000000\x0D\x8A\x11", 21));

        Assert::AreEqual (std::string ("S:ready *|"
                                      "S:ZMODEM ZRQINIT, CRC good|"), GetRows());
    }


    TEST_METHOD (AKermitTransferIsARowForEachPacket)
    {
        Send    (Bytes ("\x01, S~* @-#&3~1\x0D", 15));
        Receive (Bytes ("\x01, Y~* @-#&3~7\x0D", 15));
        Send    (Bytes ("\x01.!FHELLO.BAS  \x22\x0D", 17));
        Receive (Bytes ("\x01%!Y,\x5CI\x0D", 8));
        Send    (Bytes ("\x01" "1\x22" "D10 PRINT#M#J'!C\x0D", 20));
        Send    (Bytes ("\x01 #D\x22" "0<~ A", 10) + std::string (200, 'X') + Bytes ("-LX\x0D", 4));
        Send    (Bytes ("\x01%$Z(,*\x0D", 8));
        Send    (Bytes ("\x01%%B 8;\x0D", 8));
        Receive (Bytes ("\x01%%Y*A)\x0D", 8));
        Receive (Bytes ("\x01# N3\x0D", 6));

        Assert::AreEqual (std::string ("S:Kermit packet 0, send init, checksum good|"
                                      "R:Kermit packet 0, ACK, checksum good|"
                                      "S:Kermit packet 1, file HELLO.BAS, CRC good|"
                                      "R:Kermit packet 1, ACK, CRC good|"
                                      "S:Kermit packet 2, data, CRC good|"
                                      "S:Kermit packet 3, data, CRC good|"
                                      "S:Kermit packet 4, end of file, CRC good|"
                                      "S:Kermit packet 5, end of transfer, CRC good|"
                                      "R:Kermit packet 5, ACK, CRC good|"
                                      "R:Kermit packet 0, NAK, checksum good|"), GetRows());
    }


    TEST_METHOD (AKermitNameCanHaveARepeatCount)
    {
        Send    (Bytes ("\x01, S~* @-#&3~1\x0D", 15));
        Receive (Bytes ("\x01, Y~* @-#&3~7\x0D", 15));
        Send    (Bytes ("\x01-!FA~#B.TXT'*;\x0D", 16));

        Assert::AreEqual (std::string ("S:Kermit packet 1, file ABBB.TXT, CRC good"), GetRow (2));
    }


    TEST_METHOD (AKermitCheckIsShortUnlessBothAgree)
    {
        Send    (Bytes ("\x01, S~* @-#&3~1\x0D", 15));
        Receive (Bytes ("\x01) Y~* @-#]\x0D", 12));
        Receive (Bytes ("\x01,!EDisk fullS\x0D", 15));

        Assert::AreEqual (std::string ("S:Kermit packet 0, send init, checksum good|"
                                      "R:Kermit packet 0, ACK, checksum good|"
                                      "R:Kermit packet 1, error: Disk full, checksum good|"), GetRows());
    }


    //  Its check type isn't known, and the second has parity.
    TEST_METHOD (AKermitPacketCanBeAloneInTheLog)
    {
        Send    (Bytes ("\x01)'DHELLO((\x0D", 12));
        Receive (Bytes ("\x81'!D\xB1" "0\xA3M\xBE\x8D", 10));

        Assert::AreEqual (std::string ("S:Kermit packet 7, data, checksum good|"
                                      "R:Kermit packet 1, data, checksum good|"), GetRows());
    }


    TEST_METHOD (ABadKermitCheckIsBad)
    {
        Send    (Bytes ("\x01) S~* @-#W\x0D", 12));
        Receive (Bytes ("\x01) Y~* @-#]\x0D", 12));
        Send    ("\x01,!EDisk fullT\r");

        Assert::AreEqual (std::string ("S:Kermit packet 1, error: Disk full, checksum bad"), GetRow (2));
    }


    TEST_METHOD (AnSohInTextIsText)
    {
        Send ("\x01" "HELLO THERE\r");
        Send ("\x01" "2\r");

        Assert::AreEqual (std::string ("S:.HELLO THERE.|"
                                      "S:.2.|"), GetRows());
    }


    //  Bytes the program didn't read in time are part of the block they were
    //  sent in, and so are bytes with receive errors.
    TEST_METHOD (ABlockWithLostBytesIsABlock)
    {
        std::string  block = Block (1, Pad ("HELLO"), "\x74");



        Receive ("START YOUR RECEIVE NOW\r\n");
        Send    ("\x15");
        Receive (block.substr (0, 2));
        Add     (IoEventKind::SerialOverrun, block.substr (2, 60));
        Receive (block.substr (62));
        Send    ("\x06");

        Assert::AreEqual (std::string ("R:START YOUR RECEIVE NOW..|S:NAK|R:XMODEM block 1, checksum good|S:ACK|"), GetRows());
    }


    //  A block can begin right after a prompt, or after the echo of the NAK that
    //  requested it. An SOH in the middle of text isn't the start of one.
    TEST_METHOD (ABlockCanBeginInTheMiddleOfARow)
    {
        std::string  block = Block (1, Pad ("HELLO"), "\x74");



        Receive ("READY>" + block);
        Receive ("\x15" + block);
        Receive ("AB\x01" "CD\r");

        Assert::AreEqual (std::string ("R:READY>|R:XMODEM block 1, checksum good|R:NAK|R:XMODEM block 1, checksum good|R:AB.CD.|"), GetRows());
    }


    //  Each byte of a block, a header, and a packet is in one of its fields.
    TEST_METHOD (AFramesBytesAreInItsParts)
    {
        using Kind = TransferContext::Kind;

        auto  format = [] (Kind kind, std::string_view bytes)
        {
            static constexpr char  kLetters[] = ".YXSBLNIQTHPFDEKCRO";
            TransferContext        context;
            std::string            text;

            context.kind = kind;

            for (ITransferFrame::Part part : TransferFrame::GetParts (context, std::span<const Byte> ((const Byte *) bytes.data(), bytes.size())))
            {
                text += kLetters[(size_t) part];
            }

            return text;
        };



        Assert::AreEqual ("XNI" + std::string (128, 'D') + "K",  format (Kind::Xmodem, Block (1, Pad ("HELLO"), "\x74")));
        Assert::AreEqual (std::string ("BBBTPPPPCCCC"),          format (Kind::ZmodemHeader, Bytes ("*\x18" "C\x0A\x00\x00\x00\x00\xBC\xEF\x92\x8C", 12)));
        Assert::AreEqual (std::string ("XLQTKR"),                format (Kind::Kermit, "\x01# N3\r"));
        Assert::AreEqual (std::string ("BBBBTTFFFFFFFFCCCCRRO"), format (Kind::ZmodemHeader, Bytes ("**\x18" "B0100000023be50\x0D\x8A\x11", 21)), L"a line end and an XON");
        Assert::AreEqual (std::string ("DDDDEECC"),              format (Kind::ZmodemData, Bytes ("AB\x18\x58\x18h\x12\x34", 8)), L"an escape is part of its byte, and the end's ZDLE is part of the end");
        Assert::AreEqual (std::string ("YYXNI"),                 format (Kind::Xmodem, "\x16\x16\x01\x01\xFE"), L"WXMODEM's SYNs");
    }


    //  At an earlier position of the log, only the first bytes are there.
    TEST_METHOD (AFrameIsIncompleteUntilItsLastByte)
    {
        Send (Block (0, Pad ("HELLO.BAS\0" "1234 5670 644"sv), "\x39\x9F"));

        Assert::AreEqual (std::string ("S:YMODEM block 0, incomplete"), GetRow (0, 100));
    }


    TEST_METHOD (AConnectionEndsATransfer)
    {
        Send    (Bytes ("*\x18" "C\x0A\x00\x00\x00\x00\xBC\xEF\x92\x8C", 12));
        Add     (IoEventKind::SerialConnection, "\1");
        Send    ("HELLO\r");

        Assert::AreEqual (std::string ("S:ZMODEM ZDATA, offset 0, CRC good|"
                                      "S:HELLO.|"), GetRows());
    }


private:
    SerialLogRuns::Rows       m_rows;
    std::vector<std::string>  m_texts;
    uint64_t                  m_cycle = 0;
};
