#include "Pch.h"

#include "Debugger/DeviceValueText.h"





////////////////////////////////////////////////////////////////////////////////
//
//  DeviceValueText::GetNote
//
////////////////////////////////////////////////////////////////////////////////

std::string DeviceValueText::GetNote (double hz)
{
    static constexpr const char * kNames[] = { "C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B" };
    constexpr double  kA4Hz       = 440.0;
    constexpr int     kA4Midi     = 69;
    constexpr int     kMidiMax    = 127;
    constexpr int     kSemitones  = 12;
    constexpr int     kCents      = 100;
    constexpr int     kOctaveBase = 1;
    double            midi        = 0.0;
    int               nearest     = 0;
    int               cents       = 0;
    std::string       text;



    if (hz <= 0.0)
    {
        return text;
    }

    midi    = kA4Midi + kSemitones * std::log2 (hz / kA4Hz);
    nearest = (int) std::lround (midi);
    cents   = (int) std::lround ((midi - nearest) * kCents);

    if (nearest < 0 || nearest > kMidiMax)
    {
        return text;
    }

    text = std::format ("{}{}", kNames[nearest % kSemitones], nearest / kSemitones - kOctaveBase);

    if (cents != 0)
    {
        text += std::format (" {:+}", cents);
    }

    return text;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DeviceValueText::FormatTone
//
////////////////////////////////////////////////////////////////////////////////

std::string DeviceValueText::FormatTone (double hz)
{
    constexpr double  kWholeFrom = 100.0;
    std::string       note       = GetNote (hz);
    std::string       text;



    if (hz <= 0.0)
    {
        return "none";
    }

    text = (hz < kWholeFrom) ? std::format ("{:.1f} Hz", hz) : std::format ("{:.0f} Hz", hz);

    return note.empty() ? text : std::format ("{} ({})", text, note);
}





////////////////////////////////////////////////////////////////////////////////
//
//  DeviceValueText::GetKeyName
//
////////////////////////////////////////////////////////////////////////////////

std::string DeviceValueText::GetKeyName (Byte ascii)
{
    constexpr Byte  kAsciiMask   = 0x7F;
    constexpr Byte  kBackspace   = 0x08;
    constexpr Byte  kTab         = 0x09;
    constexpr Byte  kLineFeed    = 0x0A;
    constexpr Byte  kUpArrow     = 0x0B;
    constexpr Byte  kReturn      = 0x0D;
    constexpr Byte  kRightArrow  = 0x15;
    constexpr Byte  kEscape      = 0x1B;
    constexpr Byte  kSpace       = 0x20;
    constexpr Byte  kDelete      = 0x7F;
    constexpr Byte  kControlBase = 0x40;
    Byte            key          = (Byte) (ascii & kAsciiMask);



    switch (key)
    {
        case kBackspace:  return "Left arrow";
        case kTab:        return "Tab";
        case kLineFeed:   return "Down arrow";
        case kUpArrow:    return "Up arrow";
        case kReturn:     return "Return";
        case kRightArrow: return "Right arrow";
        case kEscape:     return "Esc";
        case kSpace:      return "Space";
        case kDelete:     return "Delete";
        default:          break;
    }

    if (key < kSpace)
    {
        return std::format ("Ctrl+{}", (char) (key + kControlBase));
    }

    return std::string (1, (char) key);
}





////////////////////////////////////////////////////////////////////////////////
//
//  DeviceValueText::FormatKey
//
////////////////////////////////////////////////////////////////////////////////

std::string DeviceValueText::FormatKey (Byte ascii)
{
    std::string  name = GetKeyName (ascii);



    return (name.size() == 1) ? std::format ("'{}'", name) : name;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DeviceValueText::FormatElapsed
//
////////////////////////////////////////////////////////////////////////////////

std::string DeviceValueText::FormatElapsed (uint64_t cycles, double clockHz)
{
    constexpr uint64_t  kTenths      = 10;
    constexpr uint64_t  kPerMinute   = 60;
    constexpr uint64_t  kPerHour     = 60 * kPerMinute;
    uint64_t            tenths       = (clockHz > 0.0) ? (uint64_t) ((double) cycles / clockHz * kTenths) : 0;
    uint64_t            seconds      = tenths / kTenths;



    return std::format ("{}:{:02}:{:02}.{}", seconds / kPerHour, seconds / kPerMinute % kPerMinute, seconds % kPerMinute, tenths % kTenths);
}





////////////////////////////////////////////////////////////////////////////////
//
//  DeviceValueText::GetVolumeName
//
//  Block 2 of a ProDOS volume starts its directory: two block links, then the
//  volume's header entry, whose first byte is $Fn for a name of n characters.
//  On an HFS volume it is the master directory block, "BD" and a name with its
//  length ahead of it.
//
////////////////////////////////////////////////////////////////////////////////

std::string DeviceValueText::GetVolumeName (std::span<const Byte> block)
{
    constexpr size_t  kProDosHeader   = 4;
    constexpr Byte    kVolumeHeader   = 0xF0;
    constexpr Byte    kStorageMask    = 0xF0;
    constexpr Byte    kLengthMask     = 0x0F;
    constexpr Byte    kFirstLetter    = 'A';
    constexpr Byte    kLastLetter     = 'Z';
    constexpr size_t  kHfsName        = 36;
    constexpr size_t  kHfsNameLongest = 27;
    size_t            length          = 0;
    std::string       name;



    if (block.size() <= kHfsName + kHfsNameLongest)
    {
        return name;
    }

    length = block[kProDosHeader] & kLengthMask;

    if ((block[kProDosHeader] & kStorageMask) == kVolumeHeader && length != 0 && block[kProDosHeader + 1] >= kFirstLetter && block[kProDosHeader + 1] <= kLastLetter)
    {
        name = "/";
        name.append (block.begin() + kProDosHeader + 1, block.begin() + kProDosHeader + 1 + length);
    }
    else if (block[0] == 'B' && block[1] == 'D')
    {
        length = std::min<size_t> (block[kHfsName], kHfsNameLongest);
        name.assign (block.begin() + kHfsName + 1, block.begin() + kHfsName + 1 + length);
    }

    return name;
}
