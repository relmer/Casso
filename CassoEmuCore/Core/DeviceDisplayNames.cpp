#include "Pch.h"

#include "Core/DeviceDisplayNames.h"
#include "Core/MachineConfig.h"





////////////////////////////////////////////////////////////////////////////////
//
//  DeviceDisplayNames::Get
//
////////////////////////////////////////////////////////////////////////////////

std::string DeviceDisplayNames::Get (const std::string & type)
{
    static const struct { const char * id; const char * display; }  s_kNames[] =
    {
        { "disk-ii",                        "Disk ][" },
        { "disk-ii-drive",                  "Disk ][ drive" },
        { "imagewriter",                    "ImageWriter II" },
        { "serial-loopback",                "Loopback plug" },
        { "serial-file-out",                "Output file" },
        { "serial-file-in",                 "Input file" },
        { "smartport",                      "SmartPort" },
        { "mockingboard",                   "Mockingboard A (sound)" },
        { "mockingboard-c",                 "Mockingboard C (sound + speech)" },
        { kpszNetworkCardDevice,            kpszNetworkCardName },
        { "passport",                       "Passport MIDI" },
        { "serial",                         "Super Serial Card" },
        { "super-serial-card",              "Super Serial Card" },
        { "parallel",                       "Parallel printer" },
        { "parallel-printer",               "Parallel printer card" },
        { kpszThunderClockDevice,           "ThunderClock card" },
        { kpszSoftCardDevice,               "Microsoft Z-80 SoftCard" },
        { kpszPremiumSoftCard,              "Microsoft Premium SoftCard IIe" },
        { "zram-2",                         "Z-RAM II (memory, Z80)" },
        { "zram-ultra-1",                   "Z-RAM Ultra 1 (memory)" },
        { "zram-ultra-2",                   "Z-RAM Ultra 2 (memory, clock)" },
        { "zram-ultra-3",                   "Z-RAM Ultra 3 (memory, clock, Z80)" },
        { "videx",                          "Videx 80-Column" },
        { kpszRamWorksDevice,               "RamWorks III" },
        { kpszMemoryExpansionDevice,        "Memory expansion card" },
        { "ramfactor",                      "RAMFactor" },
        { "saturn128",                      "Saturn 128K" },
        { "language-card",                  "Language Card" },
        { "extended-80-column",             "Extended 80-column card" },
        { "cassette",                       "Cassette" },
        { "speaker",                        "Speaker" },
        { "keyboard",                       "Keyboard" },
        { "joystick",                       "Joystick" },
        { "paddle",                         "Paddle" },
        { "monitor",                        "Monitor" },
        { "apple2-family-keyboard",         "Keyboard" },
        { "apple2-family-speaker",          "Speaker" },
        { "apple2-family-softswitches",     "Soft switches" },
        { "apple2-family-cassette",         "Cassette port" },
        { "apple3-profile-card",            "ProFile interface card" },

        // The //e-generation keyboard/soft-switch controllers are shared by the
        // //e and the //c, so the label stays machine-neutral (the machine name
        // is already at the top of the panel) rather than hardcoding //e.
        { "apple2e-family-keyboard",        "Keyboard" },
        { "apple2e-family-softswitches",    "Soft switches" },
        { "apple2e-family-mmu",             "Memory management unit" },
        { "scc8530",                        "8530 serial controller" },
        { "fpi-clock",                      "IIgs CPU clock" },
    };



    for (const auto & each : s_kNames)
    {
        if (type == each.id)
        {
            return each.display;
        }
    }

    return type;
}
