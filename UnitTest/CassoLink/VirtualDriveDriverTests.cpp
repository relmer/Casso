#include "Pch.h"

#include "../EhmTestHelper.h"
#include "../TestHelpers.h"
#include "CassoLink/CassoLinkCodec.h"
#include "CassoLink/LinkAnnouncement.h"
#include "CassoLink/LinkProgram.h"
#include "Devices/Network/IW5100Backend.h"
#include "Devices/Network/W5100.h"
#include "Core/TextEncoding.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





////////////////////////////////////////////////////////////////////////////////
//
//  VirtualDriveDriverTests
//
//  The virtual drives' installer and block driver, the CASSOLINK file, on a
//  6502 with flat memory: a //c's identification byte, ProDOS's device table,
//  BASIC.SYSTEM's GETBUFR and the monitor's COUT as stubs, and a fake 6551
//  at the //c's port 2, whose bytes from the Apple go to a scripted PC. The
//  installer puts the driver at GETBUFR's page and lists it for slot 7's
//  drives, and each test calls the driver as ProDOS does.
//
//  Some tests are on a //e's identification byte instead, with a Super Serial
//  Card's ROM bytes in slot 2, a W5100 in a slot, both or neither.
//
//  A request is the envelope ($C1, the length, Virtual block, the header's
//  EOR), then the drive, the operation, the block and for a write its 512
//  bytes and their CRC, then the payload's EOR. A reply is the envelope,
//  ProDOS's error, then for a status the drive's blocks and for a read the
//  block and its CRC, then the payload's EOR.
//
////////////////////////////////////////////////////////////////////////////////

TEST_CLASS (VirtualDriveDriverTests)
{
public:

    static constexpr Word      kFile              = 0x2000;
    static constexpr Word      kStub              = 0x0300;
    static constexpr Word      kGetBufr           = 0xBEF5;
    static constexpr Word      kCout              = 0xFDED;
    static constexpr Word      kDevAdr            = 0xBF10;
    static constexpr Word      kDevCnt            = 0xBF31;
    static constexpr Word      kDevLst            = 0xBF32;
    static constexpr Word      kAciaData          = 0xC0A8;
    static constexpr Word      kAciaStat          = 0xC0A9;
    static constexpr Word      kAciaCmd           = 0xC0AA;
    static constexpr Word      kAciaCtl           = 0xC0AB;
    static constexpr Word      kPort1Data         = 0xC098;   // a //c's port 1, with no cable
    static constexpr Word      kPort1Stat         = 0xC099;
    static constexpr Word      kBuffer            = 0x4000;
    static constexpr Word      kPrinted           = 0x5000;   // COUT's characters, from the stub
    static constexpr Word      kPrintedCount      = 0x5100;
    static constexpr Word      kBottomLine        = 0x07D0;
    static constexpr Word      kRd80Vid           = 0xC01F;
    static constexpr Word      kPage2Off          = 0xC054;
    static constexpr Word      kPage2On           = 0xC055;
    static constexpr Byte      kDriverPage        = 0x90;
    static constexpr Word      kNoDevice          = 0xDEAD;
    static constexpr Word      kOtherDevice       = 0x1234;
    static constexpr Byte      kStart             = 0xC1;
    static constexpr Byte      kStatus            = 0;
    static constexpr Byte      kRead              = 1;
    static constexpr Byte      kWrite             = 2;
    static constexpr Byte      kFormat            = 3;
    static constexpr Byte      kErrIo             = 0x27;
    static constexpr Byte      kErrWriteProtected = 0x2B;
    static constexpr int       kTries             = 4;
    static constexpr uint32_t  kCallCycles        = 60'000'000;
    static constexpr size_t    kBlock             = 512;
    static constexpr int       kSerialSlot        = 2;
    static constexpr int       kCardSlot          = 5;
    static constexpr uint16_t  kDhcpPort          = 67;



    //  A request from the Apple, as the scripted PC reads it.
    struct Request
    {
        std::vector<Byte>  bytes;
        Byte               drive = 0;
        Byte               op    = 0;
        Word               block = 0;
        std::vector<Byte>  data;
        Word               crc   = 0;
    };


    //  A W5100 on a network with no DHCP server and no PC: each SEND is
    //  complete at once and its bytes are in `sent`, and nothing arrives.
    class QuietCard : public IW5100Backend
    {
    public:
        struct Sent
        {
            uint16_t           port = 0;
            std::vector<Byte>  bytes;
        };

        W5100              chip;
        std::vector<Sent>  sent;

        QuietCard()
        {
            chip.HardwareReset();
            chip.SetBackend (this);
        }

        void  OnCommand (int socket, Byte command) override
        {
            Sent  datagram;



            if (command == W5100Registers::kCmdListen)
            {
                chip.SetSocketStatus (socket, W5100Registers::kSockListen);
            }
            else if (command == W5100Registers::kCmdSend)
            {
                datagram.port = chip.GetDestinationPort (socket);
                chip.CopyTx   (socket, 0, chip.GetTxPending (socket), datagram.bytes);
                chip.CommitTx (socket, datagram.bytes.size());
                chip.RaiseSocketInterrupt (socket, W5100Registers::kSnIrSendOk);
                sent.push_back (std::move (datagram));
            }
        }

        void  OnReset() override {}

        size_t  CountTo (uint16_t port) const
        {
            return (size_t) std::count_if (sent.begin(), sent.end(), [port] (const Sent & datagram) { return datagram.port == port; });
        }
    };




    //  The 6551 at slot 2's $C0A8 to $C0AB: the transmitter always empty, and
    //  a byte received while the PC's reply has one left. Each complete
    //  request is passed to `answer`, whose bytes are the reply.
    class DriverCpu : public TestCpu
    {
    public:
        std::function<std::vector<Byte> (const Request &)>  answer;
        std::vector<Request>  requests;
        std::vector<Request>  installRequests;   // the installer's, from Install
        std::deque<Byte>      arriving;
        std::vector<Byte>     sending;
        Byte                  command         = 0;
        Byte                  control         = 0;
        size_t                port1Bytes      = 0;
        size_t                dataReads       = 0;   // of either port's data register
        bool                  page2           = false;
        std::array<Byte, 40>  auxLine         = {};   // auxiliary memory's bottom line

        //  The W5100, when there is one, at $C0n4 to $C0n7 for its slot.
        std::unique_ptr<QuietCard>  card;
        Word                        cardStart = 0;

        //  A Wi-Fi modem on the 6551, when `modem` is set. Until a reply
        //  with CONNECT, each line from the Apple is a command. The command
        //  is stored in `dialed` and the count of requests before it in
        //  `requestsWhenDialed`, and `modemReply` is queued as the reply.
        bool                      modem      = false;
        bool                      connected  = false;
        std::string               modemReply;
        std::string               line;
        std::vector<std::string>  dialed;
        std::vector<size_t>       requestsWhenDialed;

        Byte  ReadByteSlow (Word address) override
        {
            Byte  value = memory[address];



            if (address == kAciaData || address == kPort1Data)
            {
                dataReads++;
            }

            if (IsCard (address))
            {
                value = card->chip.ReadIndirect (address - cardStart);
            }
            else if (address == kPort1Stat)
            {
                value = 0x10;
            }
            else if (address == kAciaStat)
            {
                value = (Byte) (0x10 | (arriving.empty() ? 0x00 : 0x08));
            }
            else if (address == kAciaData)
            {
                value = 0;

                if (!arriving.empty())
                {
                    value = arriving.front();
                    arriving.pop_front();
                }
            }

            return value;
        }

        void  WriteByte (Word address, Byte value) override
        {
            if (IsCard (address))
            {
                card->chip.WriteIndirect (address - cardStart, value);
            }
            else if (address == kPort1Data)
            {
                port1Bytes++;
            }
            else if (address == kPage2On || address == kPage2Off)
            {
                page2 = address == kPage2On;
            }
            else if (page2 && address >= kBottomLine && address < kBottomLine + auxLine.size())
            {
                auxLine[(size_t) (address - kBottomLine)] = value;
            }
            else if (address == kAciaData && modem && !connected)
            {
                TakeModemByte (value);
            }
            else if (address == kAciaData)
            {
                sending.push_back (value);
                TakeRequest();
            }
            else if (address == kAciaCmd)
            {
                command = value;
            }
            else if (address == kAciaCtl)
            {
                control = value;
            }
            else if (address != kAciaStat)
            {
                memory[address] = value;
            }
        }

    private:
        bool  IsCard (Word address) const
        {
            static constexpr Word  kRegisters = 4;



            return card && address >= cardStart && address < cardStart + kRegisters;
        }

        void  TakeModemByte (Byte value)
        {
            if (value != '\r')
            {
                line += (char) value;
                return;
            }

            dialed.push_back (line);
            requestsWhenDialed.push_back (requests.size());
            line.clear();

            arriving.insert (arriving.end(), modemReply.begin(), modemReply.end());
            connected = modemReply.find ("CONNECT") != std::string::npos;
        }

        void  TakeRequest()
        {
            size_t   length = 0;
            Request  request;



            if (sending.size() < 5)
            {
                return;
            }

            length = (size_t) sending[1] | ((size_t) sending[2] << 8);

            if (sending.size() < 5 + length + 1)
            {
                return;
            }

            request.bytes = sending;
            request.drive = sending[5];
            request.op    = sending[6];
            request.block = (Word) (sending[7] | (sending[8] << 8));

            if (request.op == kWrite)
            {
                request.data.assign (sending.begin() + 9, sending.begin() + 9 + (ptrdiff_t) kBlock);
                request.crc = (Word) (sending[9 + kBlock] | (sending[10 + kBlock] << 8));
            }

            requests.push_back (request);
            sending.clear();

            if (answer)
            {
                for (Byte b : answer (request))
                {
                    arriving.push_back (b);
                }
            }
        }
    };




    //  A reply: the envelope, then `payload` and its EOR.
    static std::vector<Byte>  MakeReply (const std::vector<Byte> & payload)
    {
        std::vector<Byte>  reply  = { kStart, (Byte) (payload.size() & 0xFF), (Byte) (payload.size() >> 8), CassoLinkCodec::kVirtualBlock };
        Byte               header = 0;



        for (Byte b : reply)
        {
            header ^= b;
        }

        reply.push_back (header);
        reply.insert (reply.end(), payload.begin(), payload.end());
        reply.push_back (CassoLinkCodec::ComputeEor (payload));
        return reply;
    }


    //  A read's reply: no error, the block and its CRC, `crcDelta` added to
    //  the CRC for a damaged one.
    static std::vector<Byte>  MakeReadReply (const std::vector<Byte> & block, Word crcDelta = 0)
    {
        std::vector<Byte>  payload = { 0 };
        Word               crc     = (Word) (CassoLinkCodec::ComputeCrc (block) + crcDelta);



        payload.insert (payload.end(), block.begin(), block.end());
        payload.push_back ((Byte) (crc & 0xFF));
        payload.push_back ((Byte) (crc >> 8));
        return MakeReply (payload);
    }


    static std::vector<Byte>  MakeBlock (Byte seed)
    {
        std::vector<Byte>  block (kBlock);



        for (size_t i = 0; i < block.size(); i++)
        {
            block[i] = (Byte) (seed + i * 7);
        }

        return block;
    }


    static Word  PeekWord (DriverCpu & cpu, Word address)
    {
        return (Word) (cpu.Peek (address) | (cpu.Peek ((Word) (address + 1)) << 8));
    }


    //  A JSR to `entry`, run until it returns.
    static void  Call (DriverCpu & cpu, Word entry)
    {
        cpu.Poke (kStub, 0x20);
        cpu.PokeWord ((Word) (kStub + 1), entry);
        cpu.RegPC() = kStub;
        cpu.RegSP() = 0xFF;

        Assert::IsTrue (cpu.RunUntil ((Word) (kStub + 3), kCallCycles) == TestCpu::StopReason::ReachedTarget, L"the call returns");
    }


    //  The text COUT was given, high bits off.
    static std::string  GetPrinted (DriverCpu & cpu)
    {
        std::string  text;



        for (Word i = 0; i < cpu.Peek (kPrintedCount); i++)
        {
            text += (char) (cpu.Peek ((Word) (kPrinted + i)) & 0x7F);
        }

        return text;
    }


    //  The text screen's bottom line in 40 columns, high bits off, or in 80
    //  columns with the even columns from auxiliary memory.
    static std::string  GetBottomLine (DriverCpu & cpu, bool eighty)
    {
        std::string  text;



        for (size_t i = 0; i < (eighty ? 80u : 40u); i++)
        {
            Byte  b = eighty ? (i % 2 == 0 ? cpu.auxLine[i / 2] : cpu.Peek ((Word) (kBottomLine + i / 2))) : cpu.Peek ((Word) (kBottomLine + i));

            text += (char) (b & 0x7F);
        }

        return text;
    }


    //  The CASSOLINK file at $2000 and the //c it runs on: ProDOS's slot 0
    //  entries are the no-device entry, which slot 7's drives have too,
    //  GETBUFR returns kDriverPage, and COUT's stub logs each character at
    //  kPrinted.
    static void  Load (DriverCpu & cpu, const LinkShimOptions & options)
    {
        std::vector<Byte>  file;
        std::string        errors;



        AssertSucceeded (LinkProgram::BuildVirtualDrive (options, file, errors));

        cpu.InitForTest (kFile);

        for (size_t i = 0; i < file.size(); i++)
        {
            cpu.Poke ((Word) (kFile + i), file[i]);
        }

        cpu.Poke (0xFBC0, 0x00);
        cpu.WriteBytes (kGetBufr, { 0xA9, kDriverPage, 0x18, 0x60 });
        cpu.WriteBytes (kCout, { 0x8E, 0x01, 0x51,      // STX $5101
                                 0xAE, 0x00, 0x51,      // LDX $5100
                                 0x9D, 0x00, 0x50,      // STA $5000,X
                                 0xEE, 0x00, 0x51,      // INC $5100
                                 0xAE, 0x01, 0x51,      // LDX $5101
                                 0x60 });               // RTS

        for (Word slot = 0; slot < 8; slot++)
        {
            Word  device = (slot == 0 || slot == 7) ? kNoDevice : kOtherDevice;

            cpu.PokeWord ((Word) (kDevAdr + slot * 2), device);
            cpu.PokeWord ((Word) (kDevAdr + 0x10 + slot * 2), device);
        }

        cpu.Poke (kDevCnt, 0);
        cpu.Poke (kDevLst, 0x60);
    }


    //  The same machine as a //e, with a Super Serial Card's identification
    //  bytes in slot 2, a W5100 in kCardSlot, both or neither.
    static void  LoadOnA2e (DriverCpu & cpu, const LinkShimOptions & options, bool serial, bool card)
    {
        constexpr Word  kSlotRom   = 0xC000 + kSerialSlot * 0x100;
        constexpr Word  kCardStart = 0xC084 + kCardSlot * 0x10;



        Load (cpu, options);
        cpu.Poke (0xFBB3, 0x06);
        cpu.Poke (0xFBC0, 0xEA);

        if (serial)
        {
            cpu.Poke ((Word) (kSlotRom + 0x05), 0x38);
            cpu.Poke ((Word) (kSlotRom + 0x07), 0x18);
            cpu.Poke ((Word) (kSlotRom + 0x0B), 0x01);
            cpu.Poke ((Word) (kSlotRom + 0x0C), 0x31);
        }

        if (card)
        {
            cpu.card      = std::make_unique<QuietCard>();
            cpu.cardStart = kCardStart;
        }
    }


    static LinkShimOptions  MakeCardOptions (const std::array<Byte, 4> & address)
    {
        LinkShimOptions  options;



        options.chip            = LinkChip::W5100;
        options.network.address = address;
        return options;
    }


    //  Slot 7's entries in ProDOS's table are as Load wrote them.
    static void  AssertNothingInstalled (DriverCpu & cpu)
    {
        Assert::AreEqual (kNoDevice, PeekWord (cpu, (Word) (kDevAdr + 14)), L"drive 1's entry");
        Assert::AreEqual (kNoDevice, PeekWord (cpu, (Word) (kDevAdr + 0x10 + 14)), L"drive 2's entry");
        Assert::AreEqual ((Byte) 0, cpu.Peek (kDevCnt), L"no device added");
    }


    static bool  IsPrinted (DriverCpu & cpu, const std::string & text)
    {
        return GetPrinted (cpu).find (text) != std::string::npos;
    }


    //  Load, and the installer run. Its status call has a reply when
    //  `pcAnswers`, and is taken out of the requests after.
    static void  Install (DriverCpu & cpu, bool pcAnswers = false, const LinkShimOptions & options = LinkShimOptions())
    {
        Byte  speed = 0;



        Assert::IsTrue (LinkProgram::GetSpeedControl (options.baud, speed));
        Load (cpu, options);

        if (pcAnswers)
        {
            cpu.answer = [] (const Request &) { return MakeReply ({ 0, 0x18, 0x01 }); };
        }

        Call (cpu, kFile);
        Assert::AreEqual (speed, cpu.control, L"the 6551 at the connection's speed");

        cpu.answer          = nullptr;
        cpu.installRequests = cpu.requests;
        cpu.requests.clear();
        cpu.port1Bytes = 0;
    }


    //  A ProDOS call to the driver: the command, the unit, the buffer and
    //  the block at $42 to $47.
    static void  CallDriver (DriverCpu & cpu, Byte command, Byte unit, Word block)
    {
        cpu.Poke (0x42, command);
        cpu.Poke (0x43, unit);
        cpu.PokeWord (0x44, kBuffer);
        cpu.PokeWord (0x46, block);
        Call (cpu, (Word) (kDriverPage << 8));
    }


    //  The envelope and both EORs of a request are right.
    static void  AssertWellFormed (const Request & request)
    {
        size_t  length = (size_t) request.bytes[1] | ((size_t) request.bytes[2] << 8);
        Byte    header = (Byte) (request.bytes[0] ^ request.bytes[1] ^ request.bytes[2] ^ request.bytes[3]);



        Assert::AreEqual (kStart, request.bytes[0]);
        Assert::AreEqual (CassoLinkCodec::kVirtualBlock, request.bytes[3]);
        Assert::AreEqual (header, request.bytes[4], L"the header's EOR");
        Assert::AreEqual (CassoLinkCodec::ComputeEor (std::span<const Byte> (request.bytes).subspan (5, length)), request.bytes[5 + length], L"the payload's EOR");
    }




    //  The installer lists the driver for both of slot 7's drives, its first
    //  three pages at GETBUFR's page, and sets up the 6551 with DTR on and no
    //  interrupts.
    TEST_METHOD (TheInstaller_ListsTheDriverForSlot7sDrives)
    {
        DriverCpu  cpu;



        Install (cpu);

        Assert::AreEqual ((Word) (kDriverPage << 8), PeekWord (cpu, (Word) (kDevAdr + 14)), L"drive 1's entry");
        Assert::AreEqual ((Word) (kDriverPage << 8), PeekWord (cpu, (Word) (kDevAdr + 0x10 + 14)), L"drive 2's entry");
        Assert::AreEqual ((Byte) 2, cpu.Peek (kDevCnt), L"two devices added");
        Assert::AreEqual ((Byte) 0x70, cpu.Peek ((Word) (kDevLst + 1)));
        Assert::AreEqual ((Byte) 0xF0, cpu.Peek ((Word) (kDevLst + 2)));
        Assert::AreEqual ((Byte) 0x0B, cpu.command);
    }


    //  A read of drive 1 requests the block, and the block from the PC is in
    //  the buffer, with no error.
    TEST_METHOD (ARead_PutsThePcsBlockInTheBuffer)
    {
        DriverCpu          cpu;
        std::vector<Byte>  block = MakeBlock (3);
        std::vector<Byte>  read  (kBlock);



        Install (cpu);
        cpu.answer = [&] (const Request &) { return MakeReadReply (block); };

        CallDriver (cpu, kRead, 0x70, 0x0123);

        Assert::AreEqual ((size_t) 1, cpu.requests.size());
        AssertWellFormed (cpu.requests[0]);
        Assert::AreEqual ((Byte) 1, cpu.requests[0].drive);
        Assert::AreEqual (kRead, cpu.requests[0].op);
        Assert::AreEqual ((Word) 0x0123, cpu.requests[0].block);

        for (size_t i = 0; i < kBlock; i++)
        {
            read[i] = cpu.Peek ((Word) (kBuffer + i));
        }

        Assert::IsTrue (read == block, L"the block in the buffer");
        Assert::IsFalse (cpu.Status().flags.carry != 0, L"no error");
        Assert::AreEqual ((Word) kBuffer, PeekWord (cpu, 0x44), L"the buffer's address as ProDOS set it");
    }


    //  A write of drive 2 sends the buffer's block and its CRC.
    TEST_METHOD (AWrite_SendsTheBlockAndItsCrc)
    {
        DriverCpu          cpu;
        std::vector<Byte>  block = MakeBlock (9);



        Install (cpu);

        for (size_t i = 0; i < kBlock; i++)
        {
            cpu.Poke ((Word) (kBuffer + i), block[i]);
        }

        cpu.answer = [&] (const Request &) { return MakeReply ({ 0 }); };

        CallDriver (cpu, kWrite, 0xF0, 0x0005);

        Assert::AreEqual ((size_t) 1, cpu.requests.size());
        AssertWellFormed (cpu.requests[0]);
        Assert::AreEqual ((Byte) 2, cpu.requests[0].drive);
        Assert::AreEqual (kWrite, cpu.requests[0].op);
        Assert::AreEqual ((Word) 5, cpu.requests[0].block);
        Assert::IsTrue (cpu.requests[0].data == block, L"the buffer's block");
        Assert::AreEqual (CassoLinkCodec::ComputeCrc (block), cpu.requests[0].crc, L"its CRC");
        Assert::IsFalse (cpu.Status().flags.carry != 0, L"no error");
    }


    //  A status call returns the drive's blocks from the PC in X and Y.
    TEST_METHOD (AStatus_ReturnsTheDrivesBlocks)
    {
        DriverCpu  cpu;



        Install (cpu);
        cpu.answer = [] (const Request &) { return MakeReply ({ 0, 0x18, 0x01 }); };

        CallDriver (cpu, kStatus, 0x70, 0);

        AssertWellFormed (cpu.requests[0]);
        Assert::AreEqual (kStatus, cpu.requests[0].op);
        Assert::AreEqual ((size_t) (5 + 4 + 5 + 1), cpu.requests[0].bytes.size(), L"the ROM's ID bytes after the block");
        Assert::AreEqual ((Byte) 0x18, cpu.RegX(), L"280 blocks, low");
        Assert::AreEqual ((Byte) 0x01, cpu.RegY(), L"280 blocks, high");
        Assert::IsFalse (cpu.Status().flags.carry != 0, L"no error");
    }


    //  ProDOS's error from the PC is returned in A with C set.
    TEST_METHOD (ThePcsError_IsReturnedToProDos)
    {
        DriverCpu  cpu;



        Install (cpu);
        cpu.answer = [] (const Request &) { return MakeReply ({ kErrWriteProtected }); };

        CallDriver (cpu, kWrite, 0x70, 0);

        Assert::IsTrue (cpu.Status().flags.carry != 0, L"an error");
        Assert::AreEqual (kErrWriteProtected, cpu.RegA());
        Assert::AreEqual ((size_t) 1, cpu.requests.size(), L"an error isn't requested again");
    }


    //  A read whose block arrives damaged is requested again; once the reply is
    //  whole, the block is in the buffer.
    TEST_METHOD (ADamagedRead_IsAskedAgain)
    {
        DriverCpu          cpu;
        std::vector<Byte>  block = MakeBlock (5);



        Install (cpu);
        cpu.answer = [&] (const Request &) { return MakeReadReply (block, cpu.requests.size() == 1 ? 1 : 0); };

        CallDriver (cpu, kRead, 0x70, 7);

        Assert::AreEqual ((size_t) 2, cpu.requests.size(), L"requested once more");
        Assert::AreEqual (block[0], cpu.Peek (kBuffer));
        Assert::AreEqual (block[kBlock - 1], cpu.Peek ((Word) (kBuffer + kBlock - 1)));
        Assert::IsFalse (cpu.Status().flags.carry != 0, L"no error");
    }


    //  A read damaged every time is requested four times in all, then is
    //  ProDOS's I/O error.
    TEST_METHOD (AReadDamagedEveryTime_IsAnIoErrorAfterFourTries)
    {
        DriverCpu          cpu;
        std::vector<Byte>  block = MakeBlock (1);



        Install (cpu);
        cpu.answer = [&] (const Request &) { return MakeReadReply (block, 1); };

        CallDriver (cpu, kRead, 0x70, 7);

        Assert::AreEqual ((size_t) kTries / 2, cpu.requests.size(), L"port 2 and port 1 in turn");
        Assert::IsTrue   (cpu.port1Bytes > 0);
        Assert::IsTrue (cpu.Status().flags.carry != 0, L"an error");
        Assert::AreEqual (kErrIo, cpu.RegA());
    }


    //  With no reply, each request times out, and after four the call is
    //  ProDOS's I/O error.
    TEST_METHOD (NoReply_IsAnIoErrorAfterFourTries)
    {
        DriverCpu  cpu;



        Install (cpu);

        CallDriver (cpu, kRead, 0x70, 0);

        Assert::AreEqual ((size_t) kTries / 2, cpu.requests.size(), L"port 2 and port 1 in turn");
        Assert::IsTrue   (cpu.port1Bytes > 0);
        Assert::IsTrue (cpu.Status().flags.carry != 0, L"an error");
        Assert::AreEqual (kErrIo, cpu.RegA());
    }


    //  Sending a byte doesn't read the 6551's data register, which would drop a
    //  byte received. With nothing received, the driver has no other reason to
    //  read it, on either port.
    TEST_METHOD (SendingARequest_DoesNotReadTheDataRegister)
    {
        DriverCpu  cpu;



        Install (cpu);
        cpu.dataReads = 0;
        CallDriver (cpu, kWrite, 0x70, 0);

        Assert::IsFalse  (cpu.requests.empty(), L"sent on port 2");
        Assert::IsTrue   (cpu.port1Bytes > 0,   L"sent on port 1");
        Assert::AreEqual ((size_t) 0, cpu.dataReads);
    }


    TEST_METHOD (DialingTheModem_DoesNotReadTheDataRegister)
    {
        DriverCpu  cpu;



        InstallOnAModem (cpu);
        cpu.dataReads = 0;
        CallDriver (cpu, kRead, 0x70, 0);

        Assert::IsFalse  (cpu.dialed.empty(), L"the dial command sent");
        Assert::AreEqual ((size_t) 0, cpu.dataReads);
    }


    //  With a reply to the installer's status call, the installer
    //  prints the drives' slot and no other message.
    TEST_METHOD (TheInstaller_PrintsNoMessage_WhenThePcAnswers)
    {
        DriverCpu    cpu;
        std::string  printed;



        Install (cpu, true);
        printed = GetPrinted (cpu);

        Assert::IsTrue (printed.find ("CASSOLINK DRIVES IN SLOT 7") != std::string::npos);
        Assert::IsTrue (printed.find ("ISN'T CONNECTED") == std::string::npos);
    }


    //  A status call has the ROM's identification bytes after the block:
    //  $FBB3, $FBC0, $FBBF, $FB1E, and 0 on a //c.
    TEST_METHOD (TheInstallersStatus_HasTheRomsIdBytes)
    {
        DriverCpu  cpu;



        Install (cpu, true);

        Assert::AreEqual ((size_t) 1, cpu.installRequests.size());
        AssertWellFormed (cpu.installRequests[0]);
        Assert::AreEqual (kStatus, cpu.installRequests[0].op);
        Assert::AreEqual ((size_t) (5 + 4 + 5 + 1), cpu.installRequests[0].bytes.size(), L"the block, then five ID bytes");
        Assert::AreEqual ((Byte) 0x00, cpu.installRequests[0].bytes[10], L"$FBC0, a //c");
    }


    //  With no reply to the installer's status call, the installer prints
    //  CASSOLINK ISN'T CONNECTED and writes nothing to the screen itself.
    //  The driver's calls after it send each request up to four times again.
    TEST_METHOD (TheInstaller_PrintsIsntConnected_WhenThePcDoesntAnswer)
    {
        DriverCpu  cpu;



        Install (cpu);

        Assert::IsTrue   (GetPrinted (cpu).find ("CASSOLINK ISN'T CONNECTED") != std::string::npos);
        Assert::AreEqual ((Byte) 0, cpu.Peek (kBottomLine), L"no screen message from the installer's call");

        CallDriver (cpu, kRead, 0x70, 0);

        Assert::AreEqual ((size_t) kTries / 2, cpu.requests.size());
    }


    //  With no byte back from the PC, the driver writes CASSOLINK ISN'T
    //  CONNECTED on the 40-column screen's bottom line.
    TEST_METHOD (NoReply_WritesIsntConnectedOnTheBottomLine)
    {
        DriverCpu  cpu;



        Install (cpu);

        CallDriver (cpu, kRead, 0x70, 0);

        Assert::AreEqual (std::string ("CASSOLINK ISN'T CONNECTED"), GetBottomLine (cpu, false).substr (0, 25));
        Assert::AreEqual ((Byte) ('C' | 0x80), cpu.Peek (kBottomLine), L"normal text");
    }


    //  In 80 columns, the message's even columns are in auxiliary memory.
    TEST_METHOD (NoReply_WritesIsntConnectedIn80Columns)
    {
        DriverCpu  cpu;



        Install (cpu);
        cpu.Poke (kRd80Vid, 0x80);

        CallDriver (cpu, kRead, 0x70, 0);

        Assert::AreEqual (std::string ("CASSOLINK ISN'T CONNECTED"), GetBottomLine (cpu, true).substr (0, 25));
        Assert::IsFalse  (cpu.page2, L"PAGE2 off after");
    }


    //  A reply that arrives damaged every time is from a connected PC, so
    //  the screen has no message.
    TEST_METHOD (ADamagedReply_WritesNoMessage)
    {
        DriverCpu          cpu;
        std::vector<Byte>  block = MakeBlock (1);



        Install (cpu);
        cpu.answer = [&] (const Request &) { return MakeReadReply (block, 1); };

        CallDriver (cpu, kRead, 0x70, 7);

        Assert::AreEqual ((Byte) 0, cpu.Peek (kBottomLine));
    }


    //  FORMAT isn't served: it is ProDOS's I/O error, with nothing sent.
    TEST_METHOD (Format_IsAnIoError_WithNothingSent)
    {
        DriverCpu  cpu;



        Install (cpu);

        CallDriver (cpu, kFormat, 0x70, 0);

        Assert::IsTrue (cpu.requests.empty());
        Assert::IsTrue (cpu.sending.empty());
        Assert::IsTrue (cpu.Status().flags.carry != 0, L"an error");
        Assert::AreEqual (kErrIo, cpu.RegA());
    }


    static constexpr const char *  kDial = "ATDT pc.local:6502";


    //  The driver built with kDial, installed with no reply from the modem
    //  to the installer's dial. The dial list is cleared after.
    static void  InstallOnAModem (DriverCpu & cpu)
    {
        LinkShimOptions  options;



        options.dial = kDial;
        cpu.modem    = true;

        Install (cpu, false, options);

        cpu.dialed.clear();
        cpu.requestsWhenDialed.clear();
        cpu.line.clear();
        cpu.arriving.clear();
    }


    //  On a Wi-Fi modem, the first call dials before its request. Past the
    //  modem's echo of the command and CONNECT, the read has the PC's block.
    TEST_METHOD (AModem_IsDialedFirst_ThenTheReadHasThePcsBlock)
    {
        DriverCpu          cpu;
        std::vector<Byte>  block = MakeBlock (4);



        InstallOnAModem (cpu);
        cpu.modemReply = std::string (kDial) + "\r\n\r\nCONNECT 115200\r\n";
        cpu.answer     = [&] (const Request &) { return MakeReadReply (block); };

        CallDriver (cpu, kRead, 0x70, 3);

        Assert::AreEqual ((size_t) 1, cpu.dialed.size(), L"one dial");
        Assert::AreEqual (std::string (kDial), cpu.dialed[0]);
        Assert::AreEqual ((size_t) 0, cpu.requestsWhenDialed[0], L"dialed before the request");
        Assert::AreEqual ((size_t) 1, cpu.requests.size());
        Assert::AreEqual (block[0], cpu.Peek (kBuffer));
        Assert::AreEqual (block[kBlock - 1], cpu.Peek ((Word) (kBuffer + kBlock - 1)));
        Assert::IsFalse  (cpu.Status().flags.carry != 0, L"no error");
    }


    //  After CONNECT from the modem, the next call doesn't dial.
    TEST_METHOD (AModem_IsNotDialedAgain_OnceConnected)
    {
        DriverCpu          cpu;
        std::vector<Byte>  block = MakeBlock (6);



        InstallOnAModem (cpu);
        cpu.modemReply = "CONNECT\r\n";
        cpu.answer     = [&] (const Request &) { return MakeReadReply (block); };

        CallDriver (cpu, kRead, 0x70, 3);
        CallDriver (cpu, kRead, 0x70, 4);

        Assert::AreEqual ((size_t) 1, cpu.dialed.size(), L"one dial");
        Assert::AreEqual ((size_t) 2, cpu.requests.size());
        Assert::IsFalse  (cpu.Status().flags.carry != 0, L"no error");
    }


    //  With NO CARRIER from the modem, no request is sent, and after the
    //  retries the call returns ProDOS's I/O error.
    TEST_METHOD (AModem_NoCarrier_IsAnIoErrorAfterTheTries)
    {
        DriverCpu  cpu;



        InstallOnAModem (cpu);
        cpu.modemReply = std::string (kDial) + "\r\nNO CARRIER\r\n";

        CallDriver (cpu, kRead, 0x70, 3);

        Assert::AreEqual ((size_t) kTries / 2, cpu.dialed.size(), L"a dial at each attempt on port 2");
        Assert::IsTrue   (cpu.requests.empty(), L"no request");
        Assert::IsTrue   (cpu.Status().flags.carry != 0, L"an error");
        Assert::AreEqual (kErrIo, cpu.RegA());
    }


    //  With no serial port and no W5100, the installer prints a message, and
    //  ProDOS's device table isn't changed.
    TEST_METHOD (NoPortOrCard_PrintsAMessage_AndInstallsNothing)
    {
        DriverCpu  cpu;



        LoadOnA2e (cpu, LinkShimOptions(), false, false);
        Call (cpu, kFile);

        Assert::IsTrue (IsPrinted (cpu, "CASSOLINK: NO SERIAL PORT OR CARD FOUND"), TextEncoding::NarrowToWide (GetPrinted (cpu)).c_str());
        AssertNothingInstalled (cpu);
    }


    //  A disk made for an Uthernet II, on a //e with only a Super Serial Card:
    //  the 6551's driver is installed, and a read has the PC's block.
    TEST_METHOD (ADiskForAnUthernetII_UsesASerialCard_WithNoUthernetII)
    {
        DriverCpu          cpu;
        std::vector<Byte>  block = MakeBlock (2);



        LoadOnA2e (cpu, MakeCardOptions ({ 192, 168, 1, 50 }), true, false);
        cpu.answer = [] (const Request &) { return MakeReply ({ 0, 0x18, 0x01 }); };
        Call (cpu, kFile);

        Assert::IsTrue  (IsPrinted (cpu, "CASSOLINK DRIVES IN SLOT 7"), TextEncoding::NarrowToWide (GetPrinted (cpu)).c_str());
        Assert::IsFalse (IsPrinted (cpu, "UTHERNET II"));
        Assert::IsFalse (IsPrinted (cpu, "ISN'T CONNECTED"));

        cpu.answer = [&] (const Request &) { return MakeReadReply (block); };
        CallDriver (cpu, kRead, 0x70, 0x0123);

        Assert::IsFalse  (cpu.Status().flags.carry != 0, L"no error");
        Assert::AreEqual (block[0], cpu.Peek (kBuffer));
        Assert::AreEqual (block[kBlock - 1], cpu.Peek ((Word) (kBuffer + kBlock - 1)));
    }


    //  With a serial card and an Uthernet II, each disk uses the connection it
    //  was made for.
    TEST_METHOD (WithBothCards_TheDisksConnectionIsUsed)
    {
        DriverCpu  serial;
        DriverCpu  network;



        LoadOnA2e (serial,  LinkShimOptions(),                    true, true);
        LoadOnA2e (network, MakeCardOptions ({ 192, 168, 1, 50 }), true, true);

        Call (serial,  kFile);
        Call (network, kFile);

        Assert::IsFalse (IsPrinted (serial, "UTHERNET II"));
        Assert::IsFalse (serial.requests.empty(), L"the status request is on the 6551");
        Assert::IsTrue  (serial.card->sent.empty());
        Assert::IsTrue  (IsPrinted (network, "CASSOLINK: UTHERNET II, SLOT 5"), TextEncoding::NarrowToWide (GetPrinted (network)).c_str());
        Assert::IsTrue  (network.requests.empty(), L"nothing is sent on the 6551");
    }


    //  With no address in the disk and no DHCP reply, the installer prints a
    //  message, and ProDOS's device table isn't changed.
    TEST_METHOD (NoDhcpReply_PrintsAMessage_AndInstallsNothing)
    {
        DriverCpu  cpu;



        LoadOnA2e (cpu, LinkShimOptions(), false, true);
        Call (cpu, kFile);

        Assert::IsTrue (IsPrinted (cpu, "CASSOLINK: UTHERNET II, SLOT 5"), TextEncoding::NarrowToWide (GetPrinted (cpu)).c_str());
        Assert::IsTrue (IsPrinted (cpu, "CASSOLINK: GETTING AN ADDRESS"));
        Assert::IsTrue (IsPrinted (cpu, "CASSOLINK: NO ADDRESS FROM DHCP"));
        Assert::IsTrue (cpu.card->CountTo (kDhcpPort) > 1, L"requested more than once");
        Assert::AreEqual ((size_t) 0, cpu.card->CountTo (LinkProgram::kAnnouncePort), L"no announcement without an address");
        AssertNothingInstalled (cpu);
    }


    //  An address in the disk is used with nothing sent for DHCP. It is in
    //  the installer's announcements while it polls for the PC, and in one
    //  from the driver at each attempt of a call with no connection.
    TEST_METHOD (AnAddressInTheDisk_IsUsedWithNoDhcp_AndAnnounced)
    {
        DriverCpu             cpu;
        std::array<Byte, 4>   address   = { 192, 168, 1, 50 };
        LinkAnnouncement      announcement;
        size_t                installed = 0;



        LoadOnA2e (cpu, MakeCardOptions (address), false, true);
        Call (cpu, kFile);
        installed = cpu.card->CountTo (LinkProgram::kAnnouncePort);

        Assert::IsTrue   (IsPrinted (cpu, "CASSOLINK: 192.168.1.50:6502\r"), TextEncoding::NarrowToWide (GetPrinted (cpu)).c_str());
        Assert::IsFalse  (IsPrinted (cpu, "GETTING AN ADDRESS"));
        Assert::IsTrue   (IsPrinted (cpu, "CASSOLINK DRIVES IN SLOT 7"));
        Assert::AreEqual ((size_t) 0, cpu.card->CountTo (kDhcpPort), L"nothing sent to a DHCP server");
        Assert::IsTrue   (installed > 1, L"more than one announcement");

        CallDriver (cpu, kRead, 0x70, 0);

        Assert::AreEqual (kErrIo, cpu.RegA());
        Assert::AreEqual (installed + kTries, cpu.card->CountTo (LinkProgram::kAnnouncePort), L"one for each attempt");

        for (const QuietCard::Sent & datagram : cpu.card->sent)
        {
            Assert::IsTrue (LinkAnnouncement::Parse (datagram.bytes, announcement), L"an announcement");
            Assert::IsTrue (announcement.address == address);
            Assert::AreEqual<int> (LinkNetworkConfig().port, announcement.port);
        }
    }
};
