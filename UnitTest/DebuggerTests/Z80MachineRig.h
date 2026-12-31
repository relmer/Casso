#pragma once

#include "Debugger/DebugHandlerSet.h"
#include "Machines/Apple2/Apple2c/ZRam.h"
#include "Machines/Apple2/Apple2e/PremiumSoftCard.h"
#include "HandlerTestRig.h"





////////////////////////////////////////////////////////////////////////////////
//
//  Z80MachineRig
//
//  A machine with one of the Z80 cards, and a debug session on it with every
//  handler.
//
////////////////////////////////////////////////////////////////////////////////

struct Z80MachineRig : MachineHandlerRig<RegisterHandlers>
{
    enum class Card { SoftCard, ZRam, Premium };

    static constexpr Word      kMain   = 0x0300;
    static constexpr Word      kCell   = 0x2000;
    static constexpr uint64_t  kBudget = 3000;

    DebugHandlerSet  all;
    Card             card;

    static const char * GetMachineId (Card card)
    {
        return card == Card::ZRam ? "Apple2c" : "Apple2e";
    }

    static TestMachine::Customize With (Card card)
    {
        return [card] (MachineConfig & config, MachineBuildServices &)
        {
            SlotConfig  slot;



            slot.slot   = 4;
            slot.device = kpszSoftCardDevice;

            switch (card)
            {
            case Card::SoftCard: config.slots     = { slot };                      break;
            case Card::ZRam:     config.zramModel = (int) ZRam::Model::kUltra3;    break;
            default:             config.auxCard   = kpszPremiumSoftCard;           break;
            }
        };
    }

    explicit Z80MachineRig (Card which) :
        MachineHandlerRig (GetMachineId (which), TestMachine::Slots::Empty, With (which)),
        card (which)
    {
        all.Attach (session);
    }

    void PutZ80 (Word address, std::initializer_list<Byte> bytes)
    {
        for (Byte value : bytes)
        {
            if (card == Card::Premium)
            {
                machine.GetPremiumSoftCard()->WriteMemory (address++, value);
            }
            else
            {
                machine.GetMemoryBus().WriteByte ((Word) (address++ + 0x1000), value);
            }
        }
    }

    //  The program, with the Z80 ready to run it. On a SoftCard or a
    //  Z-RAM the 6502 has just switched to it; on a Premium SoftCard
    //  IIe both processors run.
    void Start()
    {
        PutZ80 (0x0000, { 0x3E, 0x5A,                   // LD A,5AH
                          0x32, 0x00, 0x20,             // LD (2000H),A
                          0x3C,                         // INC A
                          0x32, 0x00, 0x20,             // LD (2000H),A
                          0x3A, 0x00, 0x20,             // LD A,(2000H)
                          0x18, 0xFE });                // JR $
        PutZ80 (kCell,  { 0x11 });

        if (card == Card::Premium)
        {
            Load (kMain, { 0x4C, 0x00, 0x03 }, kMain);
            machine.GetMemoryBus().WriteByte (PremiumSoftCard::kRegisterAddress, PremiumSoftCard::kRun | PremiumSoftCard::kNotReset);
            session.ExecuteLine ("CPU Z80");
            return;
        }

        Load (kMain, { 0x8D, 0x00, (Byte) (card == Card::ZRam ? 0xC7 : 0xC4),
                       0x4C, 0x06, 0x03,
                       0x4C, 0x06, 0x03 }, kMain);
        (void) machine.GetRunner().StepOne();
        RunOk ("CPU Z80");
    }

    const StopEvent & Go()
    {
        static const StopEvent  s_none;
        RunRequest              request;



        request.budget = kBudget;
        sink.stops.clear();
        Microsoft::VisualStudio::CppUnitTestFramework::Assert::AreEqual (S_OK, target.StartRun (request));

        return sink.stops.empty() ? s_none : sink.stops.back();
    }

    void CheckStop (StopReason reason, DebugProcessor processor, Word pc, const char * what)
    {
        const StopEvent  & stop  = Go();
        std::wstring       where = TextEncoding::NarrowToWide (std::format ("{} on card {}", what, (int) card));



        Microsoft::VisualStudio::CppUnitTestFramework::Assert::AreEqual ((int) reason,    (int) stop.reason,    where.c_str());
        Microsoft::VisualStudio::CppUnitTestFramework::Assert::AreEqual ((int) processor, (int) stop.processor, where.c_str());
        Microsoft::VisualStudio::CppUnitTestFramework::Assert::AreEqual ((int) pc,        (int) stop.pc,        where.c_str());
    }
};
