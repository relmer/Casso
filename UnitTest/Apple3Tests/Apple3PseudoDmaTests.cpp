#include "Pch.h"

#include "Apple3TestFixture.h"
#include "Machines/Apple3/Apple3PseudoDma.h"
#include "Machines/Apple3/Apple3Slots.h"
#include "Machines/Apple3/Apple3SystemVias.h"
#include "Machines/Apple3/IPseudoDmaCard.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





////////////////////////////////////////////////////////////////////////////////
//
//  Apple3PseudoDmaTests
//
//  The block transfer the ROM's page $F8 runs: a byte for each read of the
//  page, in both directions, at the zero page register's page, and the two
//  reads a taken branch adds. Nothing moves with the ROM off, with no card
//  selected, with a card that has no transfer, or for an interrupt.
//
////////////////////////////////////////////////////////////////////////////////

TEST_CLASS (Apple3PseudoDmaTests)
{
public:
    static constexpr int   kSlot         = 4;
    static constexpr Word  kSlotPage     = 0xC400;
    static constexpr Word  kDeselect     = 0xC020;
    static constexpr Word  kFirst        = 0xF800;
    static constexpr Word  kFirstBranch  = 0xF802;
    static constexpr Word  kFirstInUpper = 0xF882;
    static constexpr Word  kLast         = 0xF8FE;
    static constexpr Byte  kBufferPage   = 0x34;
    static constexpr Byte  kBank         = 1;
    static constexpr Word  kBufferOffset = 0x1400;       // of the page in its bank



    //  Its written bytes are stored, and its reads return 1, 2, 3 and so on.
    struct FakeDmaCard : RecordingDevice, IPseudoDmaCard
    {
        bool               isToMemory = false;
        Byte               next       = 1;
        std::vector<Byte>  written;

        bool  IsDmaToMemory() const override         { return isToMemory; }
        Byte  ReadDmaByte() override                 { return next++; }
        void  WriteDmaByte (Byte value) override     { written.push_back (value); }
    };



    //  A machine with the card selected, the ROM on, and a buffer page in a
    //  switched bank whose byte at each offset is the offset.
    struct Rig
    {
        std::unique_ptr<MemoryBus>    busOwner = std::make_unique<MemoryBus>();   // heap: the page tables overflow a test's frame (C6262)
        std::unique_ptr<Apple3Mmu>    mmuOwner = std::make_unique<Apple3Mmu>();
        MemoryBus                   & bus      = *busOwner;
        Apple3Mmu                   & mmu      = *mmuOwner;
        Apple3SystemVias              vias;
        Apple3Slots                   slots;
        Apple3PseudoDma               dma;
        FakeDmaCard                   card;

        Rig()
            : vias  (mmu),
              slots (bus, vias),
              dma   (bus, mmu, slots)
        {
            Assert::AreEqual (S_OK, mmu.Initialize (&bus, Apple3Mmu::kRam128K, MakeRom()));
            bus.AddDevice (&mmu);

            mmu.SetBank        (kBank);
            mmu.SetZeroPage    (kBufferPage);
            mmu.SetEnvironment (Apple3Mmu::kEnvRomSelect | Apple3Mmu::kEnvPrimaryStack);

            for (int i = 0; i < 0x100; i++)
            {
                bus.WriteByte ((Word) i, (Byte) i);
            }

            slots.SetCard (kSlot, &card);
            (void) slots.Read (kSlotPage);
        }

        //  Pairs of SBC #1 and BEQ, the lower half's to $F7FE and the upper
        //  half's to $F900.
        static std::vector<Byte> MakeRom()
        {
            constexpr Word     kRomBase = 0xF000;
            constexpr Word     kUpper   = 0xF880;
            std::vector<Byte>  rom (Apple3Mmu::kRomBytes, 0x60);

            for (Word pc = kFirst; pc < kFirst + 0x100; pc += 4)
            {
                Word    next   = (Word) (pc + 4);
                Word    target = (pc < kUpper) ? (Word) 0xF7FE : (Word) 0xF900;
                size_t  at     = (size_t) (pc - kRomBase);

                rom[at]     = 0xE9;
                rom[at + 1] = 0x01;
                rom[at + 2] = 0xF0;
                rom[at + 3] = (Byte) (target - next);
            }

            return rom;
        }

        Byte GetBufferByte (Word offset) const
        {
            return mmu.PeekPhysical (kBank, (Word) (kBufferOffset + offset));
        }

        void RunWholePage()
        {
            for (int pc = kFirst; pc <= kLast; pc += 2)
            {
                dma.OnInstruction ((Word) pc, 2);
            }
        }
    };



    TEST_METHOD (WholePage_ToTheCard_MovesEveryByteInOrder)
    {
        Rig  rig;



        rig.RunWholePage();

        Assert::AreEqual ((size_t) 0x100, rig.card.written.size());

        for (size_t i = 0; i < rig.card.written.size(); i++)
        {
            Assert::AreEqual ((Byte) i, rig.card.written[i]);
        }
    }



    TEST_METHOD (WholePage_ToMemory_FillsTheZeroPageRegistersPage)
    {
        Rig  rig;



        rig.card.isToMemory = true;
        rig.bus.ClearVideoDirty();

        rig.RunWholePage();

        for (int i = 0; i < 0x100; i++)
        {
            Assert::AreEqual ((Byte) (i + 1), rig.GetBufferByte ((Word) i));
        }

        Assert::IsTrue (rig.bus.IsVideoDirty(), L"the page can be on the screen");
        Assert::IsTrue (rig.card.written.empty());
    }



    //  A BEQ taken in the lower half goes to $F7FE: it reads the byte after
    //  it, then $F8FE before the high byte is corrected.
    TEST_METHOD (BranchOutOfTheLowerHalf_MovesTheNextByteAndOffsetFe)
    {
        Rig                rig;
        std::vector<Byte>  expected = { 0x02, 0x03, 0x04, 0xFE };



        rig.dma.OnInstruction (kFirstBranch, 4);

        Assert::IsTrue (rig.card.written == expected);
    }



    //  A BEQ taken in the upper half goes to $F900, and reads $F800 first.
    TEST_METHOD (BranchOutOfTheUpperHalf_MovesTheNextByteAndOffset0)
    {
        Rig                rig;
        std::vector<Byte>  expected = { 0x82, 0x83, 0x84, 0x00 };



        rig.dma.OnInstruction (kFirstInUpper, 4);

        Assert::IsTrue (rig.card.written == expected);
    }



    //  The last BEQ's target is the instruction after it, on the next page,
    //  so its third cycle reads $F900 and moves nothing.
    TEST_METHOD (LastBranchTaken_MovesNothingPastThePage)
    {
        Rig                rig;
        std::vector<Byte>  expected = { 0xFE, 0xFF };



        rig.dma.OnInstruction (kLast, 3);

        Assert::IsTrue (rig.card.written == expected);
    }



    TEST_METHOD (RomOff_MovesNothing)
    {
        Rig  rig;



        rig.mmu.SetEnvironment (Apple3Mmu::kEnvPrimaryStack);
        rig.RunWholePage();

        Assert::IsTrue (rig.card.written.empty());
    }



    TEST_METHOD (CardDeselected_MovesNothing)
    {
        Rig  rig;



        (void) rig.slots.Read (kDeselect);
        rig.RunWholePage();

        Assert::IsTrue (rig.card.written.empty());
    }



    TEST_METHOD (OtherPagesAndInterrupts_MoveNothing)
    {
        Rig  rig;



        rig.dma.OnInstruction (0xF7FE, 6);
        rig.dma.OnInstruction (0xF900, 6);
        rig.dma.OnInstruction (kFirst, 7);

        Assert::IsTrue (rig.card.written.empty());
    }



    //  The selected card is null for a card that has no transfer.
    TEST_METHOD (SelectedCard_IsTheOneWithATransfer)
    {
        Rig              rig;
        RecordingDevice  plain;



        rig.slots.SetCard (2, &plain);

        (void) rig.slots.Read (0xC200);
        Assert::IsNull (rig.slots.GetSelectedDmaCard());

        (void) rig.slots.Read (kSlotPage);
        Assert::IsTrue (rig.slots.GetSelectedDmaCard() == &rig.card);
    }
};
