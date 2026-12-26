#pragma once

#include "Pch.h"

#include "Machines/Apple2/Apple2eEnhanced/Apple2eEnhanced.h"





////////////////////////////////////////////////////////////////////////////////
//
//  Apple2eGs
//
//  A test machine, not one Apple made: an Enhanced //e with a IIgs's serial
//  chip and CPU clock, for testing programs that use them without a IIgs. It
//  is left out of the lists of machines; `--machine Apple2eGs` starts it.
//
//  From a IIgs:
//
//    - the 8530 serial chip at $C038 to $C03B, with its clocks and its
//      channels: A is the printer port, port 1, and B the modem port, port 2;
//    - the speed register at $C036 and the 2.8 MHz CPU clock behind it;
//    - the speaker at $C030 only;
//    - the ROM's ID call at $FE1F, which returns with the C flag clear.
//
//  From an Enhanced //e: everything else, with a 65C02 in place of the
//  65C816. There are no banks past the auxiliary memory, no shadowing, no
//  super hi-res video, no Ensoniq sound, no Apple Desktop Bus, and no IIgs
//  ROM. The two ports' firmware in slots 1 and 2 is only what identifies a
//  port, and each of its entries is an RTS.
//
//  specs/058-cassolink-heartbeat/research.md, R15, lists what
//  this machine has in common with a real IIgs and what differs.
//
////////////////////////////////////////////////////////////////////////////////

class Apple2eGs : public Apple2eEnhanced
{
public:
    std::string  GetId () const override { return ("Apple2eGs"); }

    std::vector<InternalDevice>  GetInternalDevices () const override;

    bool  IsExperimental () const override { return (true); }

    void  PatchSystemRom (std::span<Byte> rom) const override;

    //  The firmware that identifies a serial port, for slots 1 and 2: the
    //  Pascal signature and the Super Serial Card's ID byte.
    static std::vector<Byte>  MakePortFirmware ();
};
