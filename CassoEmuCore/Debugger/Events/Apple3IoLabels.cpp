#include "Pch.h"

#include "Debugger/Events/Apple3IoLabels.h"





//  The blocks of addresses that have one function each: the first and last
//  address, and the label.
static constexpr std::tuple<Word, Word, const char *>  s_kRanges[] =
{
    { 0xC000, 0xC007, "Keyboard KA port"        },
    { 0xC008, 0xC00F, "Keyboard KB port"        },
    { 0xC010, 0xC01F, "Clear keyboard strobe"   },
    { 0xC020, 0xC02F, "Deselect $C800 space"    },
    { 0xC030, 0xC03F, "Speaker toggle"          },
    { 0xC040, 0xC04F, "Beeper"                  },
    { 0xC070, 0xC07F, "Clock chip"              },
};

//  The blocks that have a label for each address.
static constexpr const char * s_kDisplayLabels[] =
{
    "Black and white",   "Color",             "40 columns",        "80 columns",
    "Page 1",            "Page 2",            "Text",              "Graphics",
    "A/D select 0 off",  "A/D select 0 on",   "A/D select 2 off",  "A/D select 2 on",
    "A/D ramp charge",   "A/D ramp start",    "A/D select 1 off",  "A/D select 1 on",
};

static constexpr const char * s_kSwitchLabels[] =
{
    "Joystick port B switch 1",  "Joystick port A switch 0",  "Joystick port B switch 0",  "Joystick port A switch 1",
    "Slot 2 interrupt request",  "Slot 1 interrupt request",  "A/D timeout",
};

static constexpr const char * s_kControlLabels[] =
{
    "External drive 2 motor deselect",  "External drive 2 motor select",
    "External drive 1 motor deselect",  "External drive 1 motor select",
    "Internal drive motor select",      "Internal drive motor deselect",
    "",                                 "",
    "Smooth scroll off",                "Smooth scroll on",
    "Character download off",           "Character download on",
    "ENSEL off",                        "ENSEL on",
    "ENSIO input",                      "ENSIO output",
};

static constexpr const char * s_kDiskLabels[] =
{
    "Disk stepper phase 0 off",  "Disk stepper phase 0 on",  "Disk stepper phase 1 off",  "Disk stepper phase 1 on",
    "Disk stepper phase 2 off",  "Disk stepper phase 2 on",  "Disk stepper phase 3 off",  "Disk stepper phase 3 on",
    "Disk motors off, timeout starts",                       "Disk motors on",
    "Disk I/O select: internal drive",                       "Disk I/O select: external drives",
    "Disk Q6 low",               "Disk Q6 high",             "Disk Q7 low",               "Disk Q7 high",
};

static constexpr const char * s_kAciaLabels[] =
{
    "6551 data",  "6551 status",  "6551 command",  "6551 control",
};

//  The 6522's registers by address, as its datasheet has them.
static constexpr const char * s_kViaRegisters[] =
{
    "ORB/IRB",         "ORA/IRA",          "DDRB",            "DDRA",
    "T1 counter low",  "T1 counter high",  "T1 latch low",    "T1 latch high",
    "T2 counter low",  "T2 counter high",  "shift register",  "ACR",
    "PCR",             "IFR",              "IER",             "ORA/IRA, no handshake",
};





////////////////////////////////////////////////////////////////////////////////
//
//  Apple3IoLabels::GetLabel
//
//  Decoded in blocks of 16: $C00x keyboard read, $C01x reset keyboard, $C03x
//  speaker toggle, $C04x beeper, $C05x display and A/D register, $C06x
//  switch register, $C07x real time clock, $C09x-$C0Cx slots 1 to 4, $C0Dx
//  I/O control register, $C0Ex disk register, $C0Fx ACIA.
//
////////////////////////////////////////////////////////////////////////////////

std::string Apple3IoLabels::GetLabel (Word address)
{
    constexpr Word  kDisplayFirst = 0xC050;
    constexpr Word  kSwitchFirst  = 0xC060;
    constexpr Word  kControlFirst = 0xC0D0;
    constexpr Word  kDiskFirst    = 0xC0E0;
    constexpr Word  kAciaFirst    = 0xC0F0;
    constexpr Word  kSlotFirst    = 0xC090;
    constexpr Word  kSlotLast     = 0xC0CF;
    constexpr Word  kSlotBase     = 0xC080;
    constexpr int   kSlotShift    = 4;
    std::string     label;



    if (address >= kFirstVia && address <= kLastVia)
    {
        return GetViaLabel (address);
    }

    if (address < kFirstIo || address > kLastIo)
    {
        return label;
    }

    for (const auto & [first, last, text] : s_kRanges)
    {
        if (address >= first && address <= last)
        {
            return text;
        }
    }

    if (address >= kSlotFirst && address <= kSlotLast)
    {
        return std::format ("Slot {} device I/O", (address - kSlotBase) >> kSlotShift);
    }

    if (address >= kDisplayFirst && address < kDisplayFirst + std::size (s_kDisplayLabels))
    {
        label = s_kDisplayLabels[address - kDisplayFirst];
    }
    else if (address >= kSwitchFirst && address < kSwitchFirst + std::size (s_kSwitchLabels))
    {
        label = s_kSwitchLabels[address - kSwitchFirst];
    }
    else if (address >= kControlFirst && address < kControlFirst + std::size (s_kControlLabels))
    {
        label = s_kControlLabels[address - kControlFirst];
    }
    else if (address >= kDiskFirst && address < kDiskFirst + std::size (s_kDiskLabels))
    {
        label = s_kDiskLabels[address - kDiskFirst];
    }
    else if (address >= kAciaFirst && address < kAciaFirst + std::size (s_kAciaLabels))
    {
        label = s_kAciaLabels[address - kAciaFirst];
    }

    return label;
}





////////////////////////////////////////////////////////////////////////////////
//
//  Apple3IoLabels::GetViaLabel
//
//  The D VIA at $FFD0 has the zero page register on port B and the
//  environment register on port A; the E VIA at $FFE0 the sound register on
//  port B and the bank register on port A. Its other registers are the
//  6522's.
//
////////////////////////////////////////////////////////////////////////////////

std::string Apple3IoLabels::GetViaLabel (Word address)
{
    constexpr Word  kRegisterMask = 0x0F;
    constexpr Word  kPortB        = 0;
    constexpr Word  kPortA        = 1;
    constexpr Word  kPortANoShake = 15;
    bool            isEVia        = address >= kFirstEVia;
    Word            index         = (Word) (address & kRegisterMask);
    const char    * name          = isEVia ? "E VIA" : "D VIA";
    const char    * portB         = isEVia ? "sound register" : "zero page register";
    const char    * portA         = isEVia ? "bank register"  : "environment register";



    if (address < kFirstVia || address > kLastVia)
    {
        return {};
    }

    if (index == kPortB)
    {
        return std::format ("{} port B: {}", name, portB);
    }

    if (index == kPortA || index == kPortANoShake)
    {
        return std::format ("{} port A: {}", name, portA);
    }

    return std::format ("{} {}", name, s_kViaRegisters[index]);
}
