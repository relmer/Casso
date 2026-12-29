#include "Pch.h"

#include "../UnitTest/Z80/TestZ80Bus.h"
#include "Core/TextEncoding.h"
#include "Z80/CpuZ80.h"





using namespace Microsoft::VisualStudio::CppUnitTestFramework;





////////////////////////////////////////////////////////////////////////////////
//
//  Z80ExerciserTests
//
//  Frank Cringle's ZEXDOC and ZEXALL on a Z80 with no Apple around it. Each
//  has a table of test groups, and a group compares a CRC of many thousands of
//  results with the CRC from a real Z80. The groups don't depend on each other,
//  so each runs on a Z80 and memory for that group alone, several at a time.
//
//  scripts/RunZ80Exercisers.ps1 downloads the programs and sets
//  CASSO_Z80_EXERCISER_DIR. Without it these tests log that they didn't run.
//
////////////////////////////////////////////////////////////////////////////////

TEST_CLASS (Z80ExerciserTests)
{
public:

    TEST_METHOD (ZexdocReportsNoErrors)
    {
        RunExerciser ("zexdoc.com");
    }

    TEST_METHOD (ZexallReportsNoErrors)
    {
        RunExerciser ("zexall.com");
    }

private:

    static constexpr Word        kLoadAddress   = 0x0100;
    static constexpr Word        kBdosEntry     = 0x0005;
    static constexpr Word        kBdosAddress   = 0x0006;    // the program sets its stack from this word
    static constexpr Word        kTopOfMemory   = 0xF000;
    static constexpr int         kGroupCount    = 67;
    static constexpr uint64_t    kMostSteps     = 8'000'000'000;





    ////////////////////////////////////////////////////////////////////////////////
    //
    //  RunExerciser
    //
    ////////////////////////////////////////////////////////////////////////////////

    static void RunExerciser (const char * fileName)
    {
        std::vector<Byte>           program;
        std::vector<std::string>    outputs (kGroupCount);
        std::vector<std::thread>    threads;
        std::atomic<int>            next    = 0;
        unsigned                    count   = (std::max) (1u, std::thread::hardware_concurrency() / 2);
        std::string                 failures;



        if (!TryReadProgram (fileName, program))
        {
            Logger::WriteMessage ("Not run. Use scripts/RunZ80Exercisers.ps1.");
            return;
        }

        for (unsigned i = 0; i < count; i++)
        {
            threads.emplace_back ([&]
            {
                for (int group = next++; group < kGroupCount; group = next++)
                {
                    outputs[(size_t) group] = RunGroup (program, group);
                }
            });
        }

        for (std::thread & thread : threads)
        {
            thread.join();
        }

        for (const std::string & output : outputs)
        {
            Logger::WriteMessage (output.c_str());

            if (output.find ("OK") == std::string::npos || output.find ("ERROR") != std::string::npos)
            {
                failures += output + "|";
            }
        }

        Assert::IsTrue (failures.empty(), TextEncoding::NarrowToWide (failures).c_str());
    }





    ////////////////////////////////////////////////////////////////////////////////
    //
    //  TryReadProgram
    //
    //  False when the folder isn't set. A program missing from the folder fails
    //  the test.
    //
    ////////////////////////////////////////////////////////////////////////////////

    static bool TryReadProgram (const char * fileName, std::vector<Byte> & program)
    {
        char           * folder = nullptr;
        size_t           length = 0;
        std::ifstream    file;



        if (_dupenv_s (&folder, &length, "CASSO_Z80_EXERCISER_DIR") != 0 || folder == nullptr)
        {
            return false;
        }

        file.open (std::string (folder) + "\\" + fileName, std::ios::binary);
        free (folder);

        program.assign (std::istreambuf_iterator<char> (file), std::istreambuf_iterator<char>());
        Assert::IsFalse (program.empty(), L"the exerciser isn't in CASSO_Z80_EXERCISER_DIR");

        return true;
    }





    ////////////////////////////////////////////////////////////////////////////////
    //
    //  RunGroup
    //
    //  Runs the program with a table that has only this group, and returns what
    //  it prints, on one line. CP/M's entry point at 0005H is this function: call 2 prints
    //  the character in E, and call 9 the text at DE up to a dollar sign.
    //
    ////////////////////////////////////////////////////////////////////////////////

    static std::string RunGroup (const std::vector<Byte> & program, int group)
    {
        static constexpr int  kPrintCharacter = 2;
        static constexpr int  kPrintText      = 9;

        TestZ80Bus      bus;
        CpuZ80          cpu       (bus);
        Z80Registers    registers = cpu.GetRegisters();
        std::string     output;
        uint64_t        step      = 0;
        uint32_t        tStates   = 0;



        std::copy (program.begin(), program.end(), bus.memory.begin() + kLoadAddress);
        WriteWord (bus, kBdosAddress, kTopOfMemory);

        if (!TrySelectGroup (bus, group))
        {
            return "ERROR: the program doesn't start with the code the test patches\n";
        }

        registers.pc = kLoadAddress;
        cpu.SetRegisters (registers);

        for (step = 0; step < kMostSteps && cpu.GetRegisters().pc != 0; step++)
        {
            if (cpu.GetRegisters().pc == kBdosEntry)
            {
                registers = cpu.GetRegisters();

                if ((registers.bc & 0xFF) == kPrintCharacter)
                {
                    output += (char) (registers.de & 0xFF);
                }
                else if ((registers.bc & 0xFF) == kPrintText)
                {
                    for (Word address = registers.de; bus.memory[address] != '$'; address++)
                    {
                        output += (char) bus.memory[address];
                    }
                }

                registers.pc  = ReadWord (bus, registers.sp);
                registers.sp += 2;
                cpu.SetRegisters (registers);
                continue;
            }

            cpu.Step (tStates);
        }

        // The test log has one line for each message.
        std::replace_if (output.begin(), output.end(), [] (char c) { return c == '\r' || c == '\n'; }, ' ');

        return std::format ("{} {}after {} instructions", output, step == kMostSteps ? "ERROR: the group doesn't end " : "", step);
    }





    ////////////////////////////////////////////////////////////////////////////////
    //
    //  TrySelectGroup
    //
    //  The program starts with a jump to LD HL,(6), LD SP,HL, LD DE,nn, LD C,9,
    //  CALL 5, LD HL,table. This points the last at the group's entry and ends
    //  the table after it. False if the code or the table is different.
    //
    ////////////////////////////////////////////////////////////////////////////////

    static bool TrySelectGroup (TestZ80Bus & bus, int group)
    {
        static constexpr Byte  kLoadHl       = 0x21;
        static constexpr Word  kTableOperand = 13;

        Word    start = ReadWord (bus, kLoadAddress + 1);
        Word    entry = 0;
        Word    end   = 0;



        if (bus.memory[start + kTableOperand - 1] != kLoadHl)
        {
            return false;
        }

        entry = ReadWord (bus, start + kTableOperand);
        end   = (Word) (entry + kGroupCount * 2);

        // The table has exactly this many groups.
        if (ReadWord (bus, end) != 0 || ReadWord (bus, (Word) (end - 2)) == 0)
        {
            return false;
        }

        entry = (Word) (entry + group * 2);
        WriteWord (bus, start + kTableOperand, entry);
        WriteWord (bus, (Word) (entry + 2), 0);

        return true;
    }





    ////////////////////////////////////////////////////////////////////////////////
    //
    //  ReadWord / WriteWord
    //
    ////////////////////////////////////////////////////////////////////////////////

    static Word ReadWord (const TestZ80Bus & bus, Word address)
    {
        return (Word) (bus.memory[address] | (bus.memory[(Word) (address + 1)] << 8));
    }

    static void WriteWord (TestZ80Bus & bus, Word address, Word value)
    {
        bus.memory[address]              = (Byte) value;
        bus.memory[(Word) (address + 1)] = (Byte) (value >> 8);
    }
};
