#pragma once

#include "Pch.h"

#include "GuestRun.h"
#include "GuestSession.h"
#include "TestMachine.h"





////////////////////////////////////////////////////////////////////////////////
//
//  RomBasicRig
//
//  A machine with empty slots at its ROM's BASIC prompt, with no disk and no
//  DOS: Applesoft, or Integer BASIC on the original ][.
//
//  Text is typed through the monitor's input vector at $38. A short routine
//  in page 3 returns the next character of a buffer, so BASIC reads a line
//  exactly as it reads one from the keyboard, without the keyboard's wait for
//  each key. With isEchoOn false the output vector at $36 goes to an RTS, so
//  a long listing doesn't scroll the screen.
//
////////////////////////////////////////////////////////////////////////////////

class RomBasicRig
{
public:
    static constexpr uint64_t  kBootCap = 10'000'000ULL;
    static constexpr uint64_t  kTypeCap = 40'000'000ULL;


    explicit RomBasicRig (const char * machineId, bool isIntegerBasic = false)
        : m_machine (machineId, TestMachine::Slots::Empty)
    {
        constexpr Byte  kReturn = 0x0D;
        constexpr Byte  kCtrlB  = 0x02;



        m_machine.PowerCycle();

        if (isIntegerBasic)
        {
            GuestRun::RunUntil (m_machine, [this] () { return HasPrompt ('*'); }, kBootCap, L"the monitor's prompt");
            PressKey (kCtrlB);
            PressKey (kReturn);
        }

        GuestRun::RunUntil (m_machine, [this, isIntegerBasic] () { return HasPrompt (isIntegerBasic ? '>' : ']'); }, kBootCap, L"BASIC's prompt");

        m_screenVector = ReadWord (kOutputVector);
        InstallReader();

        //  BASIC is waiting in the keyboard's input routine. A Return ends
        //  that line, and the next one comes from the buffer.
        PressKey (kReturn);
        RunUntilBufferRead();
    }


    TestMachine & GetMachine() { return m_machine; }


    //  Types `text`, a Return at each line end, and runs until BASIC has read
    //  all of it and waits for more. Returns the cycles that ran.
    uint64_t  Type (const std::string & text, bool isEchoOn = true)
    {
        constexpr Byte  kHighBit = 0x80;

        size_t  at = 0;



        WriteWord (kOutputVector, isEchoOn ? m_screenVector : kQuietOutput);

        for (char c : text)
        {
            if (c != '\r')
            {
                m_machine.GetMemoryBus().WriteByte (static_cast<Word> (kBuffer + 1 + at++), static_cast<Byte> ((c == '\n' ? '\r' : c) | kHighBit));
            }
        }

        Microsoft::VisualStudio::CppUnitTestFramework::Assert::IsTrue (kBuffer + 1 + at < kBufferEnd, L"the text fits in the buffer");

        m_machine.GetMemoryBus().WriteByte (static_cast<Word> (kBuffer + 1 + at), 0);
        WriteWord (kReaderAddress, static_cast<Word> (kBuffer + 1));

        return RunUntilBufferRead();
    }


    Word  ReadWord (Word address)
    {
        std::vector<Byte>  bytes = GuestSession::GuestBytesAt (m_machine, address, 2);



        return static_cast<Word> (bytes[0] | (bytes[1] << 8));
    }


    std::vector<std::string>  GetRows()
    {
        std::vector<std::string>  rows;



        GuestSession::CollectRows (m_machine, rows);

        return rows;
    }


    //  The rows printed after the last RUN, without the prompt rows.
    std::vector<std::string>  GetOutputOfRun()
    {
        std::vector<std::string>  rows   = GetRows();
        std::vector<std::string>  output;
        size_t                    runRow = rows.size();



        for (size_t i = 0; i < rows.size(); i++)
        {
            std::string  row = GuestSession::TrimTrailingBlanks (rows[i]);

            if (row == "]RUN" || row == ">RUN")
            {
                runRow = i;
            }
        }

        for (size_t i = runRow + 1; i < rows.size(); i++)
        {
            std::string  row = GuestSession::TrimTrailingBlanks (rows[i]);

            if (!row.empty() && row[0] != ']' && row[0] != '>')
            {
                output.push_back (row);
            }
        }

        return output;
    }


private:
    static constexpr Word  kOutputVector  = 0x0036;
    static constexpr Word  kInputVector   = 0x0038;
    static constexpr Word  kReader        = 0x0300;
    static constexpr Word  kReaderAddress = 0x0301;
    static constexpr Word  kReaderBranch  = 0x0303;
    static constexpr Word  kQuietOutput   = 0x030E;
    static constexpr Word  kBuffer        = 0x6000;
    static constexpr Word  kBufferEnd     = 0x9000;


    //  A zero in the buffer is the end of the text: the routine waits on it.
    void  InstallReader()
    {
        constexpr Byte  kCode[] =
        {
            0xAD, 0x00, 0x60,        //  $300  LDA $6000
            0xF0, 0xFB,              //  $303  BEQ $300
            0xEE, 0x01, 0x03,        //  $305  INC $301
            0xD0, 0x03,              //  $308  BNE $30D
            0xEE, 0x02, 0x03,        //  $30A  INC $302
            0x60,                    //  $30D  RTS
            0x60,                    //  $30E  RTS
        };

        for (size_t i = 0; i < std::size (kCode); i++)
        {
            m_machine.GetMemoryBus().WriteByte (static_cast<Word> (kReader + i), kCode[i]);
        }

        m_machine.GetMemoryBus().WriteByte (kBuffer, 0);
        WriteWord (kInputVector, kReader);
    }


    uint64_t  RunUntilBufferRead()
    {
        return GuestRun::RunUntil (m_machine, [this] ()
        {
            Word  pc = m_machine.GetCpu()->GetPC();
            Word  at = ReadWord (kReaderAddress);



            return (pc == kReader || pc == kReaderBranch) && m_machine.GetMemoryBus().ReadByte (at) == 0;
        }, kTypeCap, L"BASIC reads all of the text and waits for more");
    }


    void  PressKey (Byte key)
    {
        m_machine.GetRefs().keyboard->PressKey (key);
        GuestRun::RunUntil (m_machine, [this] () { return m_machine.GetRefs().keyboard->IsStrobeClear(); }, kBootCap, L"the guest reads the key");
    }


    //  Whether the last row with text on it begins with `prompt`.
    bool  HasPrompt (char prompt)
    {
        std::vector<std::string>  rows = GetRows();



        return !rows.empty() && !rows.back().empty() && rows.back()[0] == prompt;
    }


    void  WriteWord (Word address, Word value)
    {
        m_machine.GetMemoryBus().WriteByte (address,                          static_cast<Byte> (value));
        m_machine.GetMemoryBus().WriteByte (static_cast<Word> (address + 1),  static_cast<Byte> (value >> 8));
    }


    TestMachine  m_machine;
    Word         m_screenVector = 0;
};
