#pragma once

#include "Pch.h"

#include "../EhmTestHelper.h"
#include "../TestHelpers.h"
#include "CassoLink/CassoLinkCodec.h"
#include "CassoLink/LinkProgram.h"
#include "Core/TextEncoding.h"





////////////////////////////////////////////////////////////////////////////////
//
//  CaptureModuleCpu
//
//  A 6502 with flat memory, the link program and the capture module loaded,
//  and a 6551 in slot 2 that is always ready to send. Each byte stored to the
//  6551's data register goes into `sent`, and the CPU's cycle count into
//  `sentAt`, so a test can check both the bytes of a read and how fast they go out.
//
//  With `hasCard`, a language card: $C080 to $C08F select its bank and
//  whether $D000 to $FFFF are read from it or from the ROM, and written to
//  it after two reads of an odd switch, as Sather's Understanding the Apple
//  II has them. The ROM is the flat memory there. A reset changes nothing
//  of the card, as on a ][ Plus. Without a card the switches do nothing and
//  a write to the ROM has no effect.
//
//  Encode runs the module's encoder over CAPBUF as a test fills it, as the
//  module does once its read ends.
//
////////////////////////////////////////////////////////////////////////////////

class CaptureModuleCpu : public TestCpu
{
public:
    using Assert = Microsoft::VisualStudio::CppUnitTestFramework::Assert;

    static constexpr Word      kAciaData   = 0xC0A8;
    static constexpr Word      kAciaStatus = 0xC0A9;
    static constexpr Byte      kTdre       = 0x10;
    static constexpr Byte      kSlotIndex  = 0x20;
    static constexpr Word      kStub       = 0x0300;
    static constexpr Word      kCapBuf     = 0x5B00;
    static constexpr Word      kCardCapBuf = 0x5C00;
    static constexpr Word      kCapEnd     = 0x9000;
    static constexpr size_t    kReadBytes  = kCapEnd - kCapBuf;
    static constexpr size_t    kCardBytes  = kCapEnd - kCardCapBuf;
    static constexpr uint64_t  kMaxCycles  = 40'000'000;
    static constexpr Byte      kDelay8     = 0;
    static constexpr Byte      kDelay10    = 2;

    static constexpr Word    kSwitches    = 0xC080;
    static constexpr Word    kSwitchEnd   = 0xC090;
    static constexpr Word    kCardStart   = 0xD000;
    static constexpr Word    kStoredStart = 0xD100;
    static constexpr Word    kSlotRom     = 0xC800;   // a slot card's ROM, to $CFFF
    static constexpr Word    kCardBank    = 0xE000;   // the card's 8K above its two 4K banks
    static constexpr Word    kStoredEnd   = 0xFF00;
    static constexpr Word    kKeyboard    = 0xC000;
    static constexpr Word    kSoftEntry   = 0x03F2;
    static constexpr Word    kRomReset    = 0xFA62;
    static constexpr Byte    kJmpIndirect = 0x6C;
    static constexpr size_t  kBankBytes   = 0x1000;
    static constexpr size_t  kUpperBytes  = 0x2000;

    std::vector<Byte>                       sent;
    std::vector<uint64_t>                   sentAt;
    std::unordered_map<std::string, Word>   programSymbols;
    std::unordered_map<std::string, Word>   moduleSymbols;
    std::vector<Byte>                       module;
    uint64_t                                cycles = 0;

    bool                                    hasCard      = false;
    bool                                    readsCard    = false;   // $D000 to $FFFF read from the card
    bool                                    writesCard   = false;
    bool                                    isBank1      = false;
    bool                                    isPrewritten = false;   // an odd switch read once
    std::vector<Byte>                       bank1        = std::vector<Byte> (kBankBytes, 0);
    std::vector<Byte>                       bank2        = std::vector<Byte> (kBankBytes, 0);
    std::vector<Byte>                       upper        = std::vector<Byte> (kUpperBytes, 0);
    Word                                    lowestHigh   = 0xFFFF;  // the lowest address read from $C800 up

    Byte  ReadByteSlow (Word address) override
    {
        if (address >= kSlotRom)
        {
            lowestHigh = std::min (lowestHigh, address);
        }

        if (address == kAciaStatus)
        {
            return kTdre;
        }

        if (hasCard && address >= kSwitches && address < kSwitchEnd)
        {
            Select (address, true);
        }

        if (hasCard && readsCard && address >= kCardStart)
        {
            return GetCardByte (address);
        }

        return memory[address];
    }

    void  WriteByte (Word address, Byte value) override
    {
        if (address == kAciaData)
        {
            sent.push_back (value);
            sentAt.push_back (cycles);
        }
        else if (hasCard && address >= kSwitches && address < kSwitchEnd)
        {
            Select (address, false);
        }
        else if (address >= kCardStart)
        {
            if (hasCard && writesCard)
            {
                GetCardByte (address) = value;
            }
        }
        else
        {
            memory[address] = value;
        }
    }

    //  A switch's access: its bank, and whether the card is read; an odd
    //  switch read twice in a row allows writes, and an even one stops them.
    void  Select (Word address, bool isRead)
    {
        static constexpr Word  kBankBit = 0x08;
        static constexpr Word  kMode    = 0x03;
        static constexpr Word  kRamBoth = 0x03;

        Word  mode = (Word) (address & kMode);



        isBank1   = (address & kBankBit) != 0;
        readsCard = mode == 0 || mode == kRamBoth;

        if ((address & 1) == 0)
        {
            writesCard   = false;
            isPrewritten = false;
        }
        else if (isRead)
        {
            writesCard   = writesCard || isPrewritten;
            isPrewritten = true;
        }
        else
        {
            isPrewritten = false;
        }
    }

    Byte &  GetCardByte (Word address)
    {
        if (address >= kCardBank)
        {
            return upper[address - kCardBank];
        }

        return isBank1 ? bank1[address - kCardStart] : bank2[address - kCardStart];
    }

    //  The address an NMOS 6502 reads first for the indexed read at the
    //  program counter, when adding its index crosses a page: the same
    //  low byte on the base's page. 0 for any other instruction. The CPU core
    //  doesn't model these reads, so a test calls this before each step.
    Word  GetPageCrossRead()
    {
        static constexpr Byte  kAbsoluteY[]  = { 0x19, 0x39, 0x59, 0x79, 0xB9, 0xD9, 0xF9, 0xBE };
        static constexpr Byte  kAbsoluteX[]  = { 0x1D, 0x3D, 0x5D, 0x7D, 0xBD, 0xDD, 0xFD, 0xBC };
        static constexpr Byte  kIndirectY[]  = { 0x11, 0x31, 0x51, 0x71, 0xB1, 0xD1, 0xF1 };

        Byte  opcode = Peek (RegPC());
        Word  base   = 0;
        Byte  index  = 0;



        if (std::ranges::find (kAbsoluteY, opcode) != std::end (kAbsoluteY) || std::ranges::find (kAbsoluteX, opcode) != std::end (kAbsoluteX))
        {
            base  = (Word) (Peek ((Word) (RegPC() + 1)) | (Peek ((Word) (RegPC() + 2)) << 8));
            index = std::ranges::find (kAbsoluteY, opcode) != std::end (kAbsoluteY) ? RegY() : RegX();
        }
        else if (std::ranges::find (kIndirectY, opcode) != std::end (kIndirectY))
        {
            Byte  pointer = Peek ((Word) (RegPC() + 1));

            base  = (Word) (Peek (pointer) | (Peek ((Byte) (pointer + 1)) << 8));
            index = RegY();
        }
        else
        {
            return 0;
        }

        if ((base & 0xFF) + index <= 0xFF)
        {
            return 0;
        }

        return (Word) ((base & 0xFF00) | ((base + index) & 0xFF));
    }

    //  The stored turn as the card's bank 2 has it, from $D100.
    std::vector<Byte>  GetStoredTurn() const
    {
        std::vector<Byte>  turn (bank2.begin() + (kStoredStart - kCardStart), bank2.end());



        turn.insert (turn.end(), upper.begin(), upper.begin() + (kStoredEnd - kCardBank));
        return turn;
    }

    void  SetStoredTurn (const std::vector<Byte> & turn)
    {
        for (size_t at = 0; at < turn.size(); at++)
        {
            Word  address = (Word) (kStoredStart + at);

            if (address >= kCardBank)
            {
                upper[address - kCardBank] = turn[at];
            }
            else
            {
                bank2[address - kCardStart] = turn[at];
            }
        }
    }

    //  The program and the module in memory, the 6551's addresses set in the
    //  program's code as its startup sets them, and the CRC tables built.
    //  With `card`, the capture module's build for a language card.
    void  Load (bool card = false)
    {
        LoadWith (card ? LinkProgram::GetCaptureCardModuleSource() : LinkProgram::GetCaptureModuleSource());
    }

    //  As Load, with the module assembled from `source`.
    void  LoadWith (const std::string & source)
    {
        std::vector<Byte>  program;
        std::string        errors;
        HRESULT            hr     = S_OK;



        InitForTest (kStub);

        hr = LinkProgram::AssembleProgram (program, errors, LinkChip::Acia);
        Assert::IsTrue (SUCCEEDED (hr), TextEncoding::NarrowToWide (errors).c_str());

        hr = LinkProgram::GetProgramSymbols (LinkChip::Acia, programSymbols);
        Assert::IsTrue (SUCCEEDED (hr), L"the program's symbols");

        hr = LinkProgram::AssembleModule (source, module, errors, LinkChip::Acia, false, &moduleSymbols);
        Assert::IsTrue (SUCCEEDED (hr), TextEncoding::NarrowToWide (errors).c_str());

        for (size_t at = 0; at < program.size(); at++)
        {
            Poke ((Word) (LinkProgram::kProgramAddress + at), program[at]);
        }

        for (size_t at = 0; at < module.size(); at++)
        {
            Poke ((Word) (LinkProgram::kModuleAddress + at), module[at]);
        }

        Poke (GetProgramSymbol ("slotx"),               kSlotIndex);
        Poke ((Word) (GetProgramSymbol ("pbsta")  + 1), (Byte) kAciaData);
        Poke ((Word) (GetProgramSymbol ("sdsta")  + 1), (Byte) kAciaData);
        Poke ((Word) (GetProgramSymbol ("sdwait") + 1), (Byte) kAciaStatus);
        Poke ((Word) (GetProgramSymbol ("pgsta")  + 1), (Byte) kAciaData);
        Poke ((Word) (GetProgramSymbol ("pgwait") + 1), (Byte) kAciaStatus);

        Call (GetProgramSymbol ("mktables"));
    }

    //  The ROM's reset vector to a JMP through the soft entry, as the
    //  monitor's reset ends, and the soft entry at the program's exitlink,
    //  as the program's startup sets it.
    void  SetResetToExitlink()
    {
        Poke     (kRomReset, kJmpIndirect);
        PokeWord ((Word) (kRomReset + 1), kSoftEntry);
        PokeWord (resVector, kRomReset);
        PokeWord (kSoftEntry, GetProgramSymbol ("exitlink"));
    }

    //  A reset: the program counter from $FFFC as the 6502 reads it, with the
    //  card as it is.
    void  PressReset()
    {
        Byte  low  = ReadByte (resVector, kVectorCycle);
        Byte  high = ReadByte ((Word) (resVector + 1), kVectorCycle + 1);



        RegPC() = (Word) (low | (high << 8));
        RegSP() = 0xFF;
    }

    Word  GetProgramSymbol (const char * name) const
    {
        auto  found = programSymbols.find (name);



        Assert::IsTrue (found != programSymbols.end(), TextEncoding::NarrowToWide (name).c_str());
        return found->second;
    }

    Word  GetModuleSymbol (const char * name) const
    {
        auto  found = moduleSymbols.find (name);



        Assert::IsTrue (found != moduleSymbols.end(), TextEncoding::NarrowToWide (name).c_str());
        return found->second;
    }

    //  A JSR to `entry`, run until it returns.
    void  Call (Word entry)
    {
        uint64_t  start = cycles;



        Poke (kStub, 0x20);
        PokeWord ((Word) (kStub + 1), entry);
        RegPC() = kStub;
        RegSP() = 0xFF;

        while (RegPC() != kStub + 3 && cycles - start < kMaxCycles)
        {
            cycles += StepAndCountCycles();
        }

        Assert::AreEqual ((int) (kStub + 3), (int) RegPC(), L"the call returns");
    }

    //  Steps until the program counter is `address`, or the cycles pass
    //  `limit`; true when it got there.
    bool  RunTo (Word address, uint64_t limit = kMaxCycles)
    {
        uint64_t  start = cycles;



        while (RegPC() != address && cycles - start < limit)
        {
            cycles += StepAndCountCycles();
        }

        return RegPC() == address;
    }

    //  `read`, as the read loop stores it, in CAPBUF, and the module's
    //  encoder run over it, for a read with the second read's delay `delay`:
    //  0 for 8 cycles, 2 for 10. For the card's build, `request` is the
    //  request's bits for the stored turn.
    void  Encode (const std::vector<Byte> & read, Byte delay = kDelay10, Byte request = 0)
    {
        Fill (read, delay, request);
        Call (GetModuleSymbol ("encode"));
    }

    //  CAPBUF and the request's state, as Encode sets them, without the
    //  encoder run.
    void  Fill (const std::vector<Byte> & read, Byte delay = kDelay10, Byte request = 0)
    {
        Word  capBuf = GetModuleSymbol ("CAPBUF");



        Assert::AreEqual ((size_t) (kCapEnd - capBuf), read.size());

        Poke (GetModuleSymbol ("cdelay"), delay);

        if (moduleSymbols.contains ("creq"))
        {
            Poke (GetModuleSymbol ("creq"), request);
        }

        for (size_t at = 0; at < read.size(); at++)
        {
            Poke ((Word) (capBuf + at), read[at]);
        }

        sent.clear();
        sentAt.clear();
    }
};
