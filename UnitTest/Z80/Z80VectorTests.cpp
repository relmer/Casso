#include "Pch.h"

#include "TestZ80Bus.h"
#include "Z80VectorFile.h"
#include "Core/TextEncoding.h"
#include "Z80/CpuZ80.h"





using namespace Microsoft::VisualStudio::CppUnitTestFramework;





namespace Z80Tests
{
    ////////////////////////////////////////////////////////////////////////////////
    //
    //  HarteZ80Vectors
    //
    //  Each vector is a register set and the memory before one instruction, and
    //  the same after it, with the port accesses and the T-states. The class name
    //  has "Harte" in it because RunHarteTests.ps1 filters on that word.
    //
    ////////////////////////////////////////////////////////////////////////////////

    TEST_CLASS (HarteZ80Vectors)
    {
    public:

        ////////////////////////////////////////////////////////////////////////////////
        //
        //  EveryOpcodeHasVectors
        //
        //  An opcode with no vectors would pass the tests below without a check.
        //
        ////////////////////////////////////////////////////////////////////////////////

        TEST_METHOD (EveryOpcodeHasVectors)
        {
            static constexpr int  kExpected[Z80VectorFile::kGroupCount] = { 252, 256, 80, 252, 252, 256, 256 };

            Z80VectorFile  file;
            int            counts[Z80VectorFile::kGroupCount] = {};
            int64_t        total                              = 0;



            Assert::IsTrue (file.TryLoad(), L"the Z80 vectors are missing or damaged; run scripts/GenerateZ80Vectors.py");

            for (const Z80VectorFile::Opcode & opcode : file.GetOpcodes())
            {
                Assert::IsTrue (opcode.vectorCount > 0, L"an opcode has no vectors");
                counts[opcode.group]++;
                total += opcode.vectorCount;
            }

            for (int group = 0; group < Z80VectorFile::kGroupCount; group++)
            {
                Assert::AreEqual (kExpected[group], counts[group]);
            }

            Logger::WriteMessage (std::format ("Z80: {} vectors, {} set", total, file.IsFullSet() ? "full" : "reduced").c_str());
        }

        TEST_METHOD (MainGroup)  { RunGroup (0); }
        TEST_METHOD (CbGroup)    { RunGroup (1); }
        TEST_METHOD (EdGroup)    { RunGroup (2); }
        TEST_METHOD (DdGroup)    { RunGroup (3); }
        TEST_METHOD (FdGroup)    { RunGroup (4); }
        TEST_METHOD (DdCbGroup)  { RunGroup (5); }
        TEST_METHOD (FdCbGroup)  { RunGroup (6); }

    private:

        ////////////////////////////////////////////////////////////////////////////////
        //
        //  RunGroup
        //
        //  Runs every vector of the group before it fails, so one run reports each
        //  opcode with an error and its first difference.
        //
        ////////////////////////////////////////////////////////////////////////////////

        static void RunGroup (int group)
        {
            static constexpr size_t  kReportChars = 1500;

            Z80VectorFile            file;
            Z80VectorFile::Vector    vector;
            TestZ80Bus               bus;
            CpuZ80                   cpu (bus);
            std::string              report;
            int                      opcodesRun = 0;



            Assert::IsTrue (file.TryLoad(), L"the Z80 vectors are missing or damaged; run scripts/GenerateZ80Vectors.py");

            for (const Z80VectorFile::Opcode & opcode : file.GetOpcodes())
            {
                size_t       offset   = opcode.offset;
                int          failures = 0;
                std::string  first;



                if (opcode.group != group)
                {
                    continue;
                }

                for (int i = 0; i < opcode.vectorCount; i++)
                {
                    std::string  difference;



                    file.ReadVector (offset, vector);
                    difference = RunVector (bus, cpu, vector);

                    if (!difference.empty() && failures++ == 0)
                    {
                        first = std::format ("vector {}:{}", i, difference);
                    }
                }

                if (failures > 0)
                {
                    report += std::format ("{} {:02X}: {} of {} failed, {}\n", Z80VectorFile::GetGroupName (group),
                                           opcode.opcode, failures, opcode.vectorCount, first);
                }

                opcodesRun++;
            }

            Assert::IsTrue (opcodesRun > 0, L"no opcodes were run");

            if (!report.empty())
            {
                Logger::WriteMessage (report.c_str());
                Assert::Fail (TextEncoding::NarrowToWide (report.substr (0, kReportChars)).c_str());
            }
        }





        ////////////////////////////////////////////////////////////////////////////////
        //
        //  RunVector
        //
        //  Returns the differences, or an empty string. Memory is all zero between
        //  vectors.
        //
        ////////////////////////////////////////////////////////////////////////////////

        static std::string RunVector (TestZ80Bus & bus, CpuZ80 & cpu, const Z80VectorFile::Vector & vector)
        {
            uint32_t     tStates = 0;
            std::string  difference;



            for (auto [address, value] : vector.before.ram)
            {
                bus.memory[address] = value;
            }

            bus.accesses.clear();
            bus.portValue = vector.ports.empty() ? 0xFF : vector.ports[0].value;

            cpu.SetRegisters (vector.before.registers);
            Assert::AreEqual (S_OK, cpu.Step (tStates));

            difference = CompareRegisters (vector.after.registers, cpu.GetRegisters());

            AddDifference (difference, "T-states", vector.tStates, (int) tStates);
            AddDifference (difference, "port accesses", (int) vector.ports.size(), (int) bus.accesses.size());

            for (size_t i = 0; i < (std::min) (vector.ports.size(), bus.accesses.size()); i++)
            {
                AddDifference (difference, "port",       vector.ports[i].port,    bus.accesses[i].port);
                AddDifference (difference, "port value", vector.ports[i].value,   bus.accesses[i].value);
                AddDifference (difference, "port write", vector.ports[i].isWrite, bus.accesses[i].isWrite);
            }

            for (auto [address, value] : vector.after.ram)
            {
                AddDifference (difference, "memory", value, bus.memory[address]);
                bus.memory[address] = 0;
            }

            for (auto [address, value] : vector.before.ram)
            {
                bus.memory[address] = 0;
            }

            return difference;
        }





        ////////////////////////////////////////////////////////////////////////////////
        //
        //  CompareRegisters
        //
        ////////////////////////////////////////////////////////////////////////////////

        static std::string CompareRegisters (const Z80Registers & expected, const Z80Registers & actual)
        {
            std::string  difference;



            AddDifference (difference, "AF",   expected.af,            actual.af);
            AddDifference (difference, "BC",   expected.bc,            actual.bc);
            AddDifference (difference, "DE",   expected.de,            actual.de);
            AddDifference (difference, "HL",   expected.hl,            actual.hl);
            AddDifference (difference, "AF'",  expected.afAlt,         actual.afAlt);
            AddDifference (difference, "BC'",  expected.bcAlt,         actual.bcAlt);
            AddDifference (difference, "DE'",  expected.deAlt,         actual.deAlt);
            AddDifference (difference, "HL'",  expected.hlAlt,         actual.hlAlt);
            AddDifference (difference, "IX",   expected.ix,            actual.ix);
            AddDifference (difference, "IY",   expected.iy,            actual.iy);
            AddDifference (difference, "SP",   expected.sp,            actual.sp);
            AddDifference (difference, "PC",   expected.pc,            actual.pc);
            AddDifference (difference, "WZ",   expected.wz,            actual.wz);
            AddDifference (difference, "I",    expected.i,             actual.i);
            AddDifference (difference, "R",    expected.r,             actual.r);
            AddDifference (difference, "Q",    expected.q,             actual.q);
            AddDifference (difference, "IM",   expected.interruptMode, actual.interruptMode);
            AddDifference (difference, "IFF1", expected.iff1,          actual.iff1);
            AddDifference (difference, "IFF2", expected.iff2,          actual.iff2);
            AddDifference (difference, "EI",   expected.isEiPending,   actual.isEiPending);

            return difference;
        }





        ////////////////////////////////////////////////////////////////////////////////
        //
        //  AddDifference
        //
        ////////////////////////////////////////////////////////////////////////////////

        static void AddDifference (std::string & difference, const char * what, int expected, int actual)
        {
            if (expected != actual)
            {
                difference += std::format (" {} expected {:04X} got {:04X},", what, expected, actual);
            }
        }
    };
}
