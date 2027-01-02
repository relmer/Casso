#include "Pch.h"

#include "IZ80Bus.h"
#include "Z80/CpuZ80.h"
#include "Z80/Z80Disassembler.h"
#include "Z80/Z80InstructionSemantics.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





namespace Z80InstructionSemanticsTests
{
    using Table = Z80InstructionSemantics;



    ////////////////////////////////////////////////////////////////////////////////
    //
    //  ListingBus
    //
    //  Memory that is only read, and a list of each access. One instruction runs
    //  from any number of states over the same memory.
    //
    ////////////////////////////////////////////////////////////////////////////////

    class ListingBus : public IZ80Bus
    {
    public:
        struct Access
        {
            char  kind    = 0;
            Word  address = 0;
            Byte  value   = 0;

            bool operator== (const Access &) const = default;
        };

        Byte  ReadMemory           (Word address) override             { accesses.push_back ({ 'R', address, 0 });     return memory[address]; }
        void  WriteMemory          (Word address, Byte value) override { accesses.push_back ({ 'W', address, value }); }
        Byte  PeekMemory           (Word address) override             { return memory[address]; }
        Byte  ReadPort             (Word port) override                { accesses.push_back ({ 'I', port, 0 });        return (Byte) (port * 7); }
        void  WritePort            (Word port, Byte value) override    { accesses.push_back ({ 'O', port, value }); }
        Byte  AcknowledgeInterrupt() override                          { return 0xFF; }

        std::vector<Byte>    memory = std::vector<Byte> (0x10000);
        std::vector<Access>  accesses;
    };



    struct Outcome
    {
        Z80Registers                     after;
        std::vector<ListingBus::Access>  accesses;
        uint32_t                         tStates = 0;
    };



    //  A register, or half of one, as an input and an output.
    struct Part
    {
        uint32_t             bit;
        Word Z80Registers::* word;
        Word                 mask;
    };

    static constexpr Part  kParts[] =
    {
        { Table::kA,        &Z80Registers::af,    0xFF00 },
        { Table::kB,        &Z80Registers::bc,    0xFF00 }, { Table::kC,        &Z80Registers::bc,    0x00FF },
        { Table::kD,        &Z80Registers::de,    0xFF00 }, { Table::kE,        &Z80Registers::de,    0x00FF },
        { Table::kH,        &Z80Registers::hl,    0xFF00 }, { Table::kL,        &Z80Registers::hl,    0x00FF },
        { Table::kIX,       &Z80Registers::ix,    0xFF00 }, { Table::kIX,       &Z80Registers::ix,    0x00FF },
        { Table::kIY,       &Z80Registers::iy,    0xFF00 }, { Table::kIY,       &Z80Registers::iy,    0x00FF },
        { Table::kSP,       &Z80Registers::sp,    0xFFFF }, { Table::kAfAlt,    &Z80Registers::afAlt, 0xFFFF },
        { Table::kOtherAlt, &Z80Registers::bcAlt, 0xFFFF }, { Table::kOtherAlt, &Z80Registers::deAlt, 0xFFFF },
        { Table::kOtherAlt, &Z80Registers::hlAlt, 0xFFFF },
    };

    static constexpr Byte  kFlags[] = { Table::kCarry, Table::kSubtract, Table::kParity, Table::kHalfCarry, Table::kZero, Table::kSign };





    ////////////////////////////////////////////////////////////////////////////////
    //
    //  Z80InstructionSemanticsTests
    //
    //  Each instruction runs on the CPU from many states, and again with one
    //  register or flag changed. An output that isn't the input is a write. A
    //  change in anything else, or in an output it writes, is a read.
    //
    ////////////////////////////////////////////////////////////////////////////////

    TEST_CLASS (Z80InstructionSemanticsTests)
    {
    public:

        static constexpr int   kStates  = 12;
        static constexpr Word  kProgram = 0x4000;

        ListingBus    bus;
        CpuZ80        cpu    { bus };
        std::mt19937  random { 1 };



        TEST_METHOD_INITIALIZE (Fill)
        {
            std::ranges::generate (bus.memory, [this]() { return (Byte) random(); });
        }



        //  Random registers, and the ones where a count ends or a high half
        //  changes.
        Z80Registers MakeState (int index)
        {
            static constexpr int   kKinds   = 6;
            static constexpr Word  kLow     = 0x00FF;
            int                    kind     = index % kKinds;
            Z80Registers           state;



            for (const Part & part : kParts)
            {
                state.*part.word = (Word) random();
                state.*part.word = (Word) ((kind == 2) ? (state.*part.word | kLow) : (kind == 3) ? (state.*part.word & ~kLow) : state.*part.word);
            }

            state.af = (Word) random();
            state.bc = (kind == 0) ? (Word) 0x0101 : (kind == 1) ? (Word) 1 : state.bc;
            state.i  = (Byte) random();
            state.r  = (Byte) random();
            state.pc = kProgram;
            return state;
        }



        Outcome Run (const Z80Registers & state)
        {
            Outcome  outcome;



            bus.accesses.clear();
            cpu.SetRegisters (state);
            Assert::AreEqual (S_OK, cpu.Step (outcome.tStates));

            outcome.after    = cpu.GetRegisters();
            outcome.accesses = bus.accesses;
            return outcome;
        }



        //  Everything but what a program can't see, with a register or some flags left out.
        static bool IsSame (const Outcome & left, const Outcome & right, Word Z80Registers::* word, Word mask, bool isR = false, bool isI = false)
        {
            static constexpr Word  kUnnamed = 0x0028;
            Z80Registers           a        = left.after;
            Z80Registers           b        = right.after;



            for (Z80Registers * each : { &a, &b })
            {
                each->wz  = 0;
                each->q   = 0;
                each->af  = (Word) (each->af & ~kUnnamed);
                each->r   = isR ? 0 : each->r;
                each->i   = isI ? 0 : each->i;

                if (word != nullptr)
                {
                    each->*word = (Word) (each->*word & ~mask);
                }
            }

            return a == b && left.tStates == right.tStates && left.accesses == right.accesses;
        }



        Table::Use Measure()
        {
            Table::Use  use;



            for (int index = 0; index < kStates; index++)
            {
                Z80Registers  before = MakeState (index);
                Outcome       base   = Run (before);
                Z80Registers  other;
                Outcome       result;
                Word          bits   = 0;



                for (const Part & part : kParts)
                {
                    other              = before;
                    other.*part.word   = (Word) (other.*part.word ^ (part.mask & (Word) (random() | 0x0101)));
                    result               = Run (other);
                    bits                 = (Word) ((base.after.*part.word ^ before.*part.word) & part.mask);
                    use.writesRegisters |= (bits != 0) ? part.bit : 0;
                    use.readsRegisters  |= IsSame (base, result, part.word, part.mask) ? 0 : part.bit;
                    use.readsRegisters  |= (bits != 0 && ((base.after.*part.word ^ result.after.*part.word) & part.mask) != 0) ? part.bit : 0;
                }

                for (Byte flag : kFlags)
                {
                    other            = before;
                    other.af         = (Word) (other.af ^ flag);
                    result           = Run (other);
                    bits             = (Word) ((base.after.af ^ before.af) & flag);
                    use.writesFlags |= (bits != 0) ? flag : (Byte) 0;
                    use.readsFlags  |= IsSame (base, result, &Z80Registers::af, flag) ? (Byte) 0 : flag;
                    use.readsFlags  |= (bits != 0 && ((base.after.af ^ result.after.af) & flag) != 0) ? flag : (Byte) 0;
                }

                //  Every instruction adds to R, so a write to it is one that has no
                //  trace of the value before.
                other                = before;
                other.r              = (Byte) (other.r ^ 0x55);
                use.readsRegisters  |= IsSame (base, Run (other), nullptr, 0, true) ? 0 : Table::kR;
                use.writesRegisters |= (Run (other).after.r == base.after.r) ? Table::kR : 0;
                other                = before;
                other.i              = (Byte) (other.i ^ 0x55);
                use.readsRegisters  |= IsSame (base, Run (other), nullptr, 0, false, true) ? 0 : Table::kI;
                use.writesRegisters |= (base.after.i != before.i) ? Table::kI : 0;
            }

            return use;
        }



        //  The table's entry in the terms of the measurement: F in AF is all of the
        //  flags.
        static Table::Use GetListed (std::span<const Byte> bytes)
        {
            Table::Use  use = Table::Find (bytes);



            use.readsFlags      |= (use.readsRegisters  & Table::kF) != 0 ? Table::kNamedFlags : (Byte) 0;
            use.writesFlags     |= (use.writesRegisters & Table::kF) != 0 ? Table::kNamedFlags : (Byte) 0;
            use.readsRegisters  &= ~Table::kF;
            use.writesRegisters &= ~Table::kF;
            return use;
        }



        void Check (const std::vector<Byte> & all, bool isSelf)
        {
            std::span<const Byte>  bytes (all.data(), Z80Disassembler::GetLength (all));
            Table::Use    listed   = GetListed (bytes);
            Table::Use    found;
            std::wstring  where    = L"opcode";
            uint32_t      ignored  = listed.usesStack ? Table::kSP : 0;



            for (Byte each : bytes)
            {
                where += std::format (L" {:02X}", each);
            }

            std::ranges::copy (all, bus.memory.begin() + kProgram);
            found = Measure();

            Assert::AreEqual (0u, found.readsRegisters  & ~listed.readsRegisters  & ~ignored, (where + L" reads a register that isn't listed").c_str());
            Assert::AreEqual (0u, found.writesRegisters & ~listed.writesRegisters & ~ignored, (where + L" writes a register that isn't listed").c_str());
            Assert::AreEqual (0,  found.readsFlags      & ~listed.readsFlags,                 (where + L" reads a flag that isn't listed").c_str());
            Assert::AreEqual (0,  found.writesFlags     & ~listed.writesFlags,                (where + L" writes a flag that isn't listed").c_str());

            if (!isSelf)
            {
                Assert::AreEqual (0,  listed.readsFlags      & ~found.readsFlags,      (where + L" doesn't read a listed flag").c_str());
                Assert::AreEqual (0,  listed.writesFlags     & ~found.writesFlags,     (where + L" doesn't write a listed flag").c_str());
                Assert::AreEqual (0u, listed.readsRegisters  & ~found.readsRegisters,  (where + L" doesn't read a listed register").c_str());
                Assert::AreEqual (0u, listed.writesRegisters & ~found.writesRegisters, (where + L" doesn't write a listed register").c_str());
            }

            if (listed.usesStack)
            {
                Assert::AreNotEqual (0u, found.writesRegisters & Table::kSP, (where + L" doesn't change SP").c_str());
            }
        }



        //  LD r,r with one register, and an operation of A on A, can have the same
        //  result with no use of it.
        static bool IsSelf (Byte opcode)
        {
            static constexpr int  kA = 7;
            int                   to = (opcode >> 3) & 7;



            return ((opcode >> 6) == 1 && to == (opcode & 7)) || ((opcode >> 6) == 2 && (opcode & 7) == kA);
        }



        void CheckMain (std::vector<Byte> prefix)
        {
            for (int opcode = 0; opcode < 0x100; opcode++)
            {
                std::vector<Byte>  bytes = prefix;



                if (opcode == 0xCB || opcode == 0xED)
                {
                    continue;
                }

                bytes.insert (bytes.end(), { (Byte) opcode, 0x12, 0x34 });
                bytes.resize ((std::min) (bytes.size(), Z80Disassembler::kMaxInstructionBytes));
                Check (bytes, IsSelf ((Byte) opcode));
            }
        }



        TEST_METHOD (TheMainOpcodes)      { CheckMain ({}); }
        TEST_METHOD (TheOpcodesWithIX)    { CheckMain ({ 0xDD }); }
        TEST_METHOD (TheOpcodesWithIY)    { CheckMain ({ 0xFD }); }



        TEST_METHOD (TheCbOpcodes)
        {
            for (int opcode = 0; opcode < 0x100; opcode++)
            {
                Check ({ 0xCB, (Byte) opcode }, false);
            }
        }



        TEST_METHOD (TheEdOpcodes)
        {
            static constexpr int  kSbcHlHl = 0x62;    // has the same carry after it



            for (int opcode = 0; opcode < 0x100; opcode++)
            {
                std::vector<Byte>  bytes = { 0xED, (Byte) opcode, 0x12, 0x34 };



                Check (bytes, opcode == kSbcHlHl);
            }
        }



        TEST_METHOD (TheCbOpcodesWithIX)
        {
            for (int opcode = 0; opcode < 0x100; opcode++)
            {
                Check ({ 0xDD, 0xCB, 0x05, (Byte) opcode }, false);
            }
        }



        TEST_METHOD (TheCbOpcodesWithIY)
        {
            for (int opcode = 0; opcode < 0x100; opcode++)
            {
                Check ({ 0xFD, 0xCB, 0x05, (Byte) opcode }, false);
            }
        }



        TEST_METHOD (PairsAreListedWhenBothHalvesAre)
        {
            auto  join = [] (uint32_t registers)
            {
                std::string  text;



                for (const Table::Name & each : Table::GetNames (registers))
                {
                    text += (text.empty() ? "" : " ") + std::string (each.name);
                }

                return text;
            };



            Assert::AreEqual (std::string ("A"),           join (Table::kA));
            Assert::AreEqual (std::string ("AF BC"),       join (Table::kAF | Table::kBC));
            Assert::AreEqual (std::string ("B HL"),        join (Table::kB | Table::kHL));
            Assert::AreEqual (std::string ("IX IY SP I R"), join (Table::kIX | Table::kIY | Table::kSP | Table::kI | Table::kR));
            Assert::AreEqual (std::string ("AF AF'"),      join (Table::kAF | Table::kAfAlt));
            Assert::AreEqual (std::string ("BC' DE' HL'"), join (Table::kOtherAlt));
            Assert::AreEqual (std::string (""),            join (0));
        }



        TEST_METHOD (BytesThatEndEarlyHaveNoUse)
        {
            Assert::AreEqual (0u, Table::Find ({}).writesRegisters);
            Assert::AreEqual (0u, Table::Find (std::vector<Byte> { 0x21, 0x00 }).writesRegisters);
            Assert::AreEqual (0u, Table::Find (std::vector<Byte> { 0xDD, 0xCB, 0x05 }).readsRegisters);
        }
    };
}
