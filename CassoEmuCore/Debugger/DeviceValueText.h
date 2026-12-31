#pragma once

#include "Pch.h"





////////////////////////////////////////////////////////////////////////////////
//
//  DeviceValueText
//
//  What the device panels and the logs list for a device's value: a tone's note,
//  a key, and the volume on a block device.
//
////////////////////////////////////////////////////////////////////////////////

class DeviceValueText
{
public:
    //  "A4", or "A4 +12" with the cents a tone is off its note; empty for a
    //  tone outside the notes MIDI has a number for.
    static std::string  GetNote       (double hz);

    //  "440 Hz (A4)", and "none" for no tone.
    static std::string  FormatTone    (double hz);

    //  A key by its character or name: "A", "Return", "Ctrl+C".
    static std::string  GetKeyName    (Byte ascii);

    //  The same with a character in quotes: "'A'", "Return".
    static std::string  FormatKey     (Byte ascii);

    //  "0:02:05.3" for a number of cycles at a clock rate.
    static std::string  FormatElapsed (uint64_t cycles, double clockHz);

    //  The volume whose directory or volume header is in block 2, as ProDOS
    //  writes a path or HFS a name; empty for any other block.
    static std::string  GetVolumeName (std::span<const Byte> block);
};
