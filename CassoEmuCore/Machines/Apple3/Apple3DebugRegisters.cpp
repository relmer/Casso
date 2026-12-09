#include "Pch.h"

#include "Apple3DebugRegisters.h"

#include "Apple3System.h"
#include "Debugger/Reply.h"





//  Each environment bit's function when clear and when set, bit 0 first.
static constexpr std::pair<const char *, const char *>  s_kEnvironmentBits[] =
{
    { "RAM at $F000-$FFFF",          "ROM at $F000-$FFFF"           },
    { "ROM select 2 off",            "ROM select 2 on"              },
    { "Alternate stack",             "Primary stack, page $01"      },
    { "$C000-$FFFF writable",        "$C000-$FFFF write-protected"  },
    { "Reset key and slot NMI off",  "Reset key on"                 },
    { "Video blanked",               "Video on"                     },
    { "RAM at $C000-$CFFF",          "I/O at $C000-$CFFF"           },
    { "Full speed",                  "1 MHz"                        },
};





////////////////////////////////////////////////////////////////////////////////
//
//  Apple3DebugRegisters::GetRegisters
//
//  E, B and Z as the memory map has them.
//
////////////////////////////////////////////////////////////////////////////////

void Apple3DebugRegisters::GetRegisters (Apple3System & system, std::vector<DebugMachineRegister> & registers)
{
    Apple3Mmu  & mmu         = system.GetMmu();
    Byte         environment = mmu.GetEnvironment();
    Byte         bank        = mmu.GetBank();
    Byte         zeroPage    = mmu.GetZeroPage();



    registers = { { "E", environment, DescribeEnvironment (environment)                 },
                  { "B", bank,        DescribeBank        (bank, mmu.GetBankCount())    },
                  { "Z", zeroPage,    DescribeZeroPage    (zeroPage)                    } };
}





////////////////////////////////////////////////////////////////////////////////
//
//  Apple3DebugRegisters::TrySetRegister
//
//  Through the VIA outputs that drive the registers, so the memory map and
//  the VIAs match; false for a name that is not E, B or Z.
//
////////////////////////////////////////////////////////////////////////////////

bool Apple3DebugRegisters::TrySetRegister (Apple3System & system, const std::string & name, Byte value)
{
    Apple3SystemVias  & vias = system.GetVias();



    if      (name == "E") { vias.SetEnvironment (value); }
    else if (name == "B") { vias.SetBank        (value); }
    else if (name == "Z") { vias.SetZeroPage    (value); }
    else
    {
        return false;
    }

    return true;
}





////////////////////////////////////////////////////////////////////////////////
//
//  Apple3DebugRegisters::DescribeEnvironment
//
//  A line for each bit, bit 7 first, with its value and its function.
//
////////////////////////////////////////////////////////////////////////////////

std::string Apple3DebugRegisters::DescribeEnvironment (Byte value)
{
    std::string  text = std::format ("Environment register ${:02X}", value);



    for (int bit = (int) std::size (s_kEnvironmentBits) - 1; bit >= 0; bit--)
    {
        bool  isSet = ((value >> bit) & 1) != 0;



        text += std::format ("\nBit {} = {}: {}", bit, isSet ? 1 : 0,
                             isSet ? s_kEnvironmentBits[bit].second : s_kEnvironmentBits[bit].first);
    }

    return text;
}





////////////////////////////////////////////////////////////////////////////////
//
//  Apple3DebugRegisters::DescribeBank
//
//  The bank at $2000-$9FFF, and whether it is installed.
//
////////////////////////////////////////////////////////////////////////////////

std::string Apple3DebugRegisters::DescribeBank (Byte value, size_t bankCount)
{
    std::string  text = std::format ("Bank register ${:02X}\nBank {} at $2000-$9FFF", value, value);



    if (value >= bankCount)
    {
        text += "\nNot installed: reads $FF, and writes are discarded";
    }

    return text;
}





////////////////////////////////////////////////////////////////////////////////
//
//  Apple3DebugRegisters::DescribeZeroPage
//
//  The zero page, the alternate stack and the extension page it selects,
//  and whether enhanced indirect addressing is on, which it is for $18-$1F.
//
////////////////////////////////////////////////////////////////////////////////

std::string Apple3DebugRegisters::DescribeZeroPage (Byte value)
{
    static constexpr Byte  kAlternateStackXor = 0x01;
    static constexpr Byte  kExtensionXor      = 0x0C;
    static constexpr Byte  kFirstExtended     = 0x18;
    static constexpr Byte  kLastExtended      = 0x1F;
    bool                   isExtended         = value >= kFirstExtended && value <= kLastExtended;



    return std::format ("Zero page register ${:02X}\nZero page at ${:02X}00\nAlternate stack at ${:02X}00\n"
                        "Extension page at ${:02X}00\nEnhanced indirect addressing {}",
                        value, value, (Byte) (value ^ kAlternateStackXor), (Byte) (value ^ kExtensionXor),
                        isExtended ? "on" : "off");
}
