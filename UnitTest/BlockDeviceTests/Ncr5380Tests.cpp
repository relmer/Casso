#include "Pch.h"

#include "Core/StateReader.h"
#include "Core/StateWriter.h"
#include "Devices/BlockDevice/Ncr5380.h"
#include "Devices/BlockDevice/ScsiBus.h"
#include "Devices/BlockDevice/ScsiHardDisk.h"
#include "../EmuTests/FakeDiskFileIo.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





////////////////////////////////////////////////////////////////////////////////
//
//  Ncr5380Tests
//
//  The 5380's registers, arbitration, selection, the phase-match bit, and
//  transfers by programmed I/O and by DMA, against a hard disk target on the
//  bus. The sequences are the data sheet's initiator procedures.
//
////////////////////////////////////////////////////////////////////////////////

TEST_CLASS (Ncr5380Tests)
{
public:

    static constexpr int       kOwnId    = 7;
    static constexpr int       kTargetId = 6;
    static constexpr uint32_t  kBlocks   = 64;
    static constexpr size_t    kBlock    = 512;

    //  Register numbers.
    static constexpr int  kRegData   = 0;
    static constexpr int  kRegIcr    = 1;
    static constexpr int  kRegMode   = 2;
    static constexpr int  kRegTcr    = 3;
    static constexpr int  kRegStatus = 4;
    static constexpr int  kRegBsr    = 5;
    static constexpr int  kRegIdr    = 6;
    static constexpr int  kRegReset  = 7;

    //  Target command register phases: MSG, C/D, I/O.
    static constexpr Byte  kPhaseDataOut = 0x00;
    static constexpr Byte  kPhaseDataIn  = 0x01;
    static constexpr Byte  kPhaseCommand = 0x02;
    static constexpr Byte  kPhaseStatus  = 0x03;
    static constexpr Byte  kPhaseMsgIn   = 0x07;


    struct Rig
    {
        FakeDiskFileIo  io;
        ScsiBus         bus;
        Ncr5380         chip { bus };
        ScsiHardDisk    disk { kTargetId, 7 };

        Rig()
        {
            std::vector<Byte>  image ((size_t) kBlocks * kBlock);
            std::wstring       error;



            for (size_t i = 0; i < image.size(); i++)
            {
                image[i] = (Byte) (i / kBlock);
            }

            io.files["d.po"]  = image;
            io.stamps["d.po"] = FileStamp { image.size(), 1 };

            Assert::AreEqual (S_OK, disk.GetMedia().Attach (io, "d.po", 65535, {}, error));
            bus.AttachTarget (&disk);
        }
    };


    //  Arbitration then selection of `id`, as the data sheet's procedure has
    //  it. True when the target answered with BSY.
    static bool Select (Ncr5380 & chip, int id)
    {
        bool  answered = false;



        chip.WriteRegister (kRegData, (Byte) (1 << kOwnId));
        chip.WriteRegister (kRegMode, Ncr5380::kModeArbitrate);
        Assert::IsTrue ((chip.ReadRegister (kRegIcr) & Ncr5380::kIcrAip) != 0, L"arbitration in progress");

        chip.WriteRegister (kRegIcr,  Ncr5380::kIcrAssertSel | Ncr5380::kIcrAssertBsy);
        chip.WriteRegister (kRegData, (Byte) ((1 << kOwnId) | (1 << id)));
        chip.WriteRegister (kRegIcr,  Ncr5380::kIcrAssertSel | Ncr5380::kIcrAssertBsy | Ncr5380::kIcrAssertData);
        chip.WriteRegister (kRegMode, 0);
        chip.WriteRegister (kRegIcr,  Ncr5380::kIcrAssertSel | Ncr5380::kIcrAssertData);

        answered = (chip.ReadRegister (kRegStatus) & Ncr5380::kBusBsy) != 0;

        chip.WriteRegister (kRegIcr, 0);

        return answered;
    }


    //  One byte out by programmed I/O in `phase`.
    static void SendByte (Ncr5380 & chip, Byte phase, Byte value)
    {
        chip.WriteRegister (kRegTcr, phase);
        Assert::IsTrue ((chip.ReadRegister (kRegStatus) & Ncr5380::kBusReq) != 0, L"the target requests a byte");

        chip.WriteRegister (kRegData, value);
        chip.WriteRegister (kRegIcr,  Ncr5380::kIcrAssertData);
        chip.WriteRegister (kRegIcr,  Ncr5380::kIcrAssertData | Ncr5380::kIcrAssertAck);
        chip.WriteRegister (kRegIcr,  Ncr5380::kIcrAssertData);
        chip.WriteRegister (kRegIcr,  0);
    }


    //  One byte in by programmed I/O in `phase`.
    static Byte ReceiveByte (Ncr5380 & chip, Byte phase)
    {
        Byte  value = 0;



        chip.WriteRegister (kRegTcr, phase);
        Assert::IsTrue ((chip.ReadRegister (kRegBsr) & Ncr5380::kBsrPhaseMatch) != 0, L"the bus is in the expected phase");

        value = chip.ReadRegister (kRegData);
        chip.WriteRegister (kRegIcr, Ncr5380::kIcrAssertAck);
        chip.WriteRegister (kRegIcr, 0);

        return value;
    }


    static void SendCommand (Ncr5380 & chip, std::initializer_list<Byte> cdb)
    {
        for (Byte value : cdb)
        {
            SendByte (chip, kPhaseCommand, value);
        }
    }


    //  REGISTERS READ BACK what was written, in the bits the chip keeps.
    TEST_METHOD (RegistersReadBack)
    {
        Rig  rig;



        rig.chip.WriteRegister (kRegMode, Ncr5380::kModeDma);
        rig.chip.WriteRegister (kRegTcr,  0xFF);
        rig.chip.WriteRegister (kRegIcr,  Ncr5380::kIcrAssertAtn);

        Assert::AreEqual ((Byte) Ncr5380::kModeDma,      rig.chip.ReadRegister (kRegMode));
        Assert::AreEqual ((Byte) 0x0F,                   rig.chip.ReadRegister (kRegTcr), L"the target command register has four bits");
        Assert::AreEqual ((Byte) Ncr5380::kIcrAssertAtn, rig.chip.ReadRegister (kRegIcr));
        Assert::IsTrue   ((rig.chip.ReadRegister (kRegBsr) & Ncr5380::kBsrAtn) != 0, L"ATN is on the bus");
    }


    //  ARBITRATION PUTS THE CHIP'S ID ON THE BUS, and a selection with no
    //  target at the ID is not answered.
    TEST_METHOD (ArbitrationAndSelection)
    {
        Rig  rig;



        rig.chip.WriteRegister (kRegData, (Byte) (1 << kOwnId));
        rig.chip.WriteRegister (kRegMode, Ncr5380::kModeArbitrate);

        Assert::AreEqual ((Byte) (1 << kOwnId), rig.chip.ReadRegister (kRegData));
        Assert::IsTrue   ((rig.chip.ReadRegister (kRegIcr) & Ncr5380::kIcrLa) == 0, L"arbitration is never lost");

        rig.chip.WriteRegister (kRegMode, 0);

        Assert::IsFalse (Select (rig.chip, 2), L"no target at ID 2");
        Assert::IsTrue  (Select (rig.chip, kTargetId));
        Assert::AreEqual ((int) ScsiPhase::Command, (int) rig.bus.GetPhase());
    }


    //  THE PHASE-MATCH BIT COMPARES THE BUS'S PHASE WITH THE TARGET COMMAND
    //  REGISTER.
    TEST_METHOD (PhaseMatchFollowsTheTargetCommandRegister)
    {
        Rig  rig;



        Assert::IsTrue (Select (rig.chip, kTargetId));

        rig.chip.WriteRegister (kRegTcr, kPhaseCommand);
        Assert::IsTrue ((rig.chip.ReadRegister (kRegBsr) & Ncr5380::kBsrPhaseMatch) != 0);

        rig.chip.WriteRegister (kRegTcr, kPhaseDataIn);
        Assert::IsTrue ((rig.chip.ReadRegister (kRegBsr) & Ncr5380::kBsrPhaseMatch) == 0);
    }


    //  TEST UNIT READY BY PROGRAMMED I/O: command, status GOOD, message
    //  COMMAND COMPLETE, and the bus is free.
    TEST_METHOD (TestUnitReadyByProgrammedIo)
    {
        Rig  rig;



        Assert::IsTrue (Select (rig.chip, kTargetId));
        SendCommand (rig.chip, { 0x00, 0, 0, 0, 0, 0 });

        Assert::AreEqual ((Byte) 0, ReceiveByte (rig.chip, kPhaseStatus));
        Assert::AreEqual ((Byte) 0, ReceiveByte (rig.chip, kPhaseMsgIn));
        Assert::AreEqual ((int) ScsiPhase::BusFree, (int) rig.bus.GetPhase());
        Assert::IsTrue   ((rig.chip.ReadRegister (kRegStatus) & Ncr5380::kBusBsy) == 0);
    }


    //  A READ BY DMA: DRQ for each byte, the bytes of the block through the
    //  DACK port, then a phase mismatch at status raises the interrupt, which
    //  register 7 clears.
    TEST_METHOD (ReadByDma)
    {
        Rig    rig;
        size_t count = 0;



        Assert::IsTrue (Select (rig.chip, kTargetId));
        SendCommand (rig.chip, { 0x08, 0, 0, 5, 1, 0 });

        rig.chip.WriteRegister (kRegTcr,   kPhaseDataIn);
        rig.chip.WriteRegister (kRegMode,  Ncr5380::kModeDma);
        rig.chip.WriteRegister (kRegReset, 0);

        while (rig.chip.IsDrq())
        {
            Assert::AreEqual ((Byte) 5, rig.chip.ReadDma());
            count++;
        }

        Assert::AreEqual (kBlock, count);
        Assert::IsTrue   (rig.chip.IsIrq(), L"the status phase is a phase mismatch");
        Assert::AreEqual ((Byte) 5, rig.chip.ReadRegister (kRegIdr), L"the input data register has the last byte");

        rig.chip.ReadRegister (kRegReset);
        rig.chip.WriteRegister (kRegMode, 0);
        Assert::IsFalse  (rig.chip.IsIrq());
        Assert::AreEqual ((Byte) 0, ReceiveByte (rig.chip, kPhaseStatus));
        Assert::AreEqual ((Byte) 0, ReceiveByte (rig.chip, kPhaseMsgIn));
    }


    //  A WRITE BY DMA: the bytes through the DACK port reach the image.
    TEST_METHOD (WriteByDma)
    {
        Rig    rig;
        size_t count = 0;



        Assert::IsTrue (Select (rig.chip, kTargetId));
        SendCommand (rig.chip, { 0x0A, 0, 0, 9, 1, 0 });

        rig.chip.WriteRegister (kRegTcr,  kPhaseDataOut);
        rig.chip.WriteRegister (kRegIcr,  Ncr5380::kIcrAssertData);
        rig.chip.WriteRegister (kRegMode, Ncr5380::kModeDma);
        rig.chip.WriteRegister (kRegBsr,  0);

        while (rig.chip.IsDrq())
        {
            rig.chip.WriteDma (0xEE);
            count++;
        }

        rig.chip.WriteRegister (kRegMode, 0);
        rig.chip.WriteRegister (kRegIcr,  0);

        Assert::AreEqual (kBlock, count);
        Assert::AreEqual ((Byte) 0, ReceiveByte (rig.chip, kPhaseStatus));
        Assert::AreEqual ((Byte) 0, ReceiveByte (rig.chip, kPhaseMsgIn));
        Assert::AreEqual (S_OK, rig.disk.GetMedia().Flush());
        Assert::AreEqual ((Byte) 0xEE, rig.io.files["d.po"][9 * kBlock + 100]);
    }


    //  THE STATUS BYTE AFTER A WRITE is the target's, with ASSERT DATA BUS left
    //  on and the block's last byte in the output data register.
    TEST_METHOD (StatusAfterAWriteIsTheTargets)
    {
        Rig  rig;



        Assert::IsTrue (Select (rig.chip, kTargetId));
        SendCommand (rig.chip, { 0x0A, 0, 0, 9, 1, 0 });

        rig.chip.WriteRegister (kRegTcr,  kPhaseDataOut);
        rig.chip.WriteRegister (kRegIcr,  Ncr5380::kIcrAssertData);
        rig.chip.WriteRegister (kRegMode, Ncr5380::kModeDma);
        rig.chip.WriteRegister (kRegBsr,  0);

        while (rig.chip.IsDrq())
        {
            rig.chip.WriteDma (0xFF);
        }

        rig.chip.WriteRegister (kRegMode, 0);

        Assert::AreEqual ((Byte) 0, ReceiveByte (rig.chip, kPhaseStatus));
        Assert::AreEqual ((Byte) 0, ReceiveByte (rig.chip, kPhaseMsgIn));
    }


    //  RST FREES THE BUS mid-command, and the chip's reset clears its
    //  registers.
    TEST_METHOD (ResetLineAndChipReset)
    {
        Rig  rig;



        Assert::IsTrue (Select (rig.chip, kTargetId));

        rig.chip.WriteRegister (kRegIcr, Ncr5380::kIcrAssertRst);
        rig.chip.WriteRegister (kRegIcr, 0);

        Assert::AreEqual ((int) ScsiPhase::BusFree, (int) rig.bus.GetPhase());

        rig.chip.WriteRegister (kRegMode, Ncr5380::kModeDma);
        rig.chip.Reset();

        Assert::AreEqual ((Byte) 0, rig.chip.ReadRegister (kRegMode));
    }

    //  With ARBITRATE set, each register's peek is the byte its read returns.
    TEST_METHOD (Peek_EachRegisterIsTheByteItsReadReturns)
    {
        Rig  rig;



        rig.chip.WriteRegister (kRegData, (Byte) (1 << kOwnId));
        rig.chip.WriteRegister (kRegMode, Ncr5380::kModeArbitrate);

        Assert::AreEqual ((Byte) Ncr5380::kIcrAip, rig.chip.PeekRegister (kRegIcr), L"arbitration in progress");
        Assert::AreEqual ((Byte) Ncr5380::kBusBsy, rig.chip.PeekRegister (kRegStatus), L"BSY is on the bus");
        Assert::AreEqual ((Byte) (1 << kOwnId),    rig.chip.PeekRegister (kRegData),   L"the chip's ID is on the data lines");

        for (int reg = kRegData; reg <= kRegIdr; reg++)
        {
            Byte  peeked = rig.chip.PeekRegister (reg);



            Assert::AreEqual (rig.chip.ReadRegister (reg), peeked, std::format (L"register {}", reg).c_str());
        }
    }


    //  A peek of the bus and status register has the interrupt and busy
    //  error a read sets, and sets neither. Register 7 peeks as 0 and
    //  clears nothing.
    TEST_METHOD (Peek_InterruptIsShownNotSetOrCleared)
    {
        Rig   rig;
        Byte  peeked = 0;



        rig.chip.WriteRegister (kRegMode, Ncr5380::kModeMonitorBsy);

        peeked = rig.chip.PeekRegister (kRegBsr);
        Assert::AreEqual ((Byte) (Ncr5380::kBsrIrq | Ncr5380::kBsrBusyError), (Byte) (peeked & (Ncr5380::kBsrIrq | Ncr5380::kBsrBusyError)));
        Assert::IsFalse  (rig.chip.IsIrq(), L"the peek set no interrupt");

        Assert::AreEqual (peeked, rig.chip.ReadRegister (kRegBsr));
        Assert::IsTrue   (rig.chip.IsIrq(), L"the read set it");

        Assert::AreEqual ((Byte) 0, rig.chip.PeekRegister (kRegReset));
        Assert::IsTrue   (rig.chip.IsIrq(), L"the peek of register 7 cleared nothing");

        rig.chip.ReadRegister (kRegReset);
        Assert::IsFalse  (rig.chip.IsIrq(), L"the read cleared it");
    }


    //  A peek of the DMA port returns the byte on the bus and doesn't take it
    //  off it: the whole block comes through the port a byte at a time.
    TEST_METHOD (Peek_DmaByteIsNotTaken)
    {
        Rig    rig;
        size_t count = 0;



        Assert::IsTrue (Select (rig.chip, kTargetId));
        SendCommand (rig.chip, { 0x08, 0, 0, 5, 1, 0 });

        rig.chip.WriteRegister (kRegTcr,   kPhaseDataIn);
        rig.chip.WriteRegister (kRegMode,  Ncr5380::kModeDma);
        rig.chip.WriteRegister (kRegReset, 0);

        for (int i = 0; i < 4; i++)
        {
            Assert::IsTrue   (rig.chip.PeekDrq());
            Assert::AreEqual ((Byte) 5, rig.chip.PeekDma());
        }

        while (rig.chip.IsDrq())
        {
            Assert::AreEqual ((Byte) 5, rig.chip.ReadDma());
            count++;
        }

        Assert::AreEqual (kBlock, count, L"the peeks took no byte of the block");
    }

    //  One step of a command, with the bytes it read added to the output.
    using Step = std::function<void (Rig &, std::vector<Byte> &)>;


    static void AddCommandSteps (std::vector<Step> & steps, const std::vector<Byte> & cdb)
    {
        steps.push_back ([] (Rig & rig, std::vector<Byte> &) { Assert::IsTrue (Select (rig.chip, kTargetId)); });

        for (Byte value : cdb)
        {
            steps.push_back ([value] (Rig & rig, std::vector<Byte> &) { SendByte (rig.chip, kPhaseCommand, value); });
        }
    }


    static void AddReceiveSteps (std::vector<Step> & steps, Byte phase, size_t count)
    {
        for (size_t i = 0; i < count; i++)
        {
            steps.push_back ([phase] (Rig & rig, std::vector<Byte> & read) { read.push_back (ReceiveByte (rig.chip, phase)); });
        }
    }


    static std::vector<Byte> SaveRig (const Rig & rig)
    {
        StateWriter  writer;



        Assert::AreEqual (S_OK, rig.chip.SaveState (writer));
        Assert::AreEqual (S_OK, rig.bus.SaveState  (writer));
        Assert::AreEqual (S_OK, rig.disk.SaveState (writer));

        return writer.GetBytes();
    }


    //  Saves before each step, loads into a machine at power-on, and runs the
    //  rest of the steps there. The bytes read and the state at the end must
    //  match a run with no save.
    static void CheckASaveAtEachStep (const std::vector<Step> & steps)
    {
        constexpr size_t   kEnds   = 12;
        constexpr size_t   kStride = 173;
        Rig                whole;
        std::vector<Byte>  wholeRead;
        std::vector<Byte>  wholeEnd;



        for (const Step & step : steps)
        {
            step (whole, wholeRead);
        }

        wholeEnd = SaveRig (whole);

        //  Every step near each end, and one in 173 between.
        for (size_t at = 0; at <= steps.size(); at++)
        {
            Rig                source;
            Rig                target;
            std::vector<Byte>  read;
            std::wstring       label = std::format (L"saved before step {}", at);



            if (at >= kEnds && at + kEnds <= steps.size() && at % kStride != 0)
            {
                continue;
            }

            for (size_t i = 0; i < at; i++)
            {
                steps[i] (source, read);
            }

            std::vector<Byte>  saved = SaveRig (source);
            StateReader        reader (saved);

            Assert::AreEqual (S_OK, target.chip.LoadState (reader), label.c_str());
            Assert::AreEqual (S_OK, target.bus.LoadState  (reader), label.c_str());
            Assert::AreEqual (S_OK, target.disk.LoadState (reader), label.c_str());

            for (size_t i = at; i < steps.size(); i++)
            {
                steps[i] (target, read);
            }

            Assert::IsTrue (read == wholeRead,            label.c_str());
            Assert::IsTrue (SaveRig (target) == wholeEnd, label.c_str());
        }
    }


    //  A state saved at any point of a read, a write, or a command that fails
    //  loads, and the command ends the same.
    TEST_METHOD (StateSavedAtEachPhaseLoads)
    {
        std::vector<Step>  read;
        std::vector<Step>  write;
        std::vector<Step>  failed;



        AddCommandSteps (read, { 0x08, 0, 0, 5, 1, 0 });
        AddReceiveSteps (read, kPhaseDataIn, kBlock);
        AddReceiveSteps (read, kPhaseStatus, 1);
        AddReceiveSteps (read, kPhaseMsgIn,  1);
        CheckASaveAtEachStep (read);

        AddCommandSteps (write, { 0x0A, 0, 0, 9, 1, 0 });

        for (size_t i = 0; i < kBlock; i++)
        {
            write.push_back ([i] (Rig & rig, std::vector<Byte> &) { SendByte (rig.chip, kPhaseDataOut, (Byte) i); });
        }

        AddReceiveSteps (write, kPhaseStatus, 1);
        AddReceiveSteps (write, kPhaseMsgIn,  1);
        CheckASaveAtEachStep (write);

        AddCommandSteps (failed, { 0x08, 0, 0, kBlocks, 1, 0 });
        AddReceiveSteps (failed, kPhaseStatus, 1);
        AddReceiveSteps (failed, kPhaseMsgIn,  1);
        CheckASaveAtEachStep (failed);
    }


    //  A WRITE (10) has up to 65,535 blocks. A state saved in the largest
    //  one loads.
    TEST_METHOD (StateSavedInTheLargestTransferLoads)
    {
        constexpr uint32_t  kMostBlocks = 65535;
        FakeDiskFileIo      io;
        ScsiBus             bus;
        ScsiBus             target;
        Ncr5380             chip        { bus };
        ScsiHardDisk        disk        { kTargetId, 7 };
        std::wstring        error;
        StateWriter         writer;



        io.files["big.po"]  = std::vector<Byte> ((size_t) kMostBlocks * kBlock);
        io.stamps["big.po"] = FileStamp { (uint64_t) kMostBlocks * kBlock, 1 };

        Assert::AreEqual (S_OK, disk.GetMedia().Attach (io, "big.po", kMostBlocks, {}, error));
        bus.AttachTarget    (&disk);
        target.AttachTarget (&disk);

        Assert::IsTrue (Select (chip, kTargetId));
        SendCommand (chip, { 0x2A, 0, 0, 0, 0, 0, 0, 0xFF, 0xFF, 0 });
        SendByte    (chip, kPhaseDataOut, 0x55);

        Assert::AreEqual ((int) ScsiPhase::DataOut, (int) bus.GetPhase());
        Assert::AreEqual (S_OK, bus.SaveState (writer));

        StateReader  reader (writer.GetBytes());

        Assert::AreEqual (S_OK, target.LoadState (reader));
        Assert::AreEqual ((int) ScsiPhase::DataOut, (int) target.GetPhase());
    }


    //  A transfer with no target selected is bad data.
    TEST_METHOD (StateWithATransferAndNoTargetFails)
    {
        constexpr size_t   kPhaseAt = 11;
        ScsiBus            bus;
        StateWriter        writer;
        std::vector<Byte>  saved;



        Assert::AreEqual (S_OK, bus.SaveState (writer));
        saved = writer.GetBytes();
        Assert::AreEqual ((Byte) ScsiPhase::BusFree, saved[kPhaseAt]);
        saved[kPhaseAt] = (Byte) ScsiPhase::DataIn;

        StateReader  reader (saved);

        Assert::AreEqual (HRESULT_FROM_WIN32 (ERROR_INVALID_DATA), bus.LoadState (reader));
    }

};
