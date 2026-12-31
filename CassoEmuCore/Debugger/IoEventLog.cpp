#include "Pch.h"

#include "Debugger/IoEventLog.h"
#include "Debugger/DeviceEventText.h"
#include "Debugger/Reply.h"
#include "Devices/ISerialChannel.h"
#include "Devices/Ssi263.h"
#include "Machines/Apple2/Common/VideoTiming.h"





////////////////////////////////////////////////////////////////////////////////
//
//  s_kVideoModeNames
//
//  Each video mode bit and the soft switch it comes from, in bit order.
//
////////////////////////////////////////////////////////////////////////////////

static constexpr IoEventLog::VideoModeName s_kVideoModeNames[] =
{
    { IoEventLog::kText,       "TEXT"       },
    { IoEventLog::kMixed,      "MIXED"      },
    { IoEventLog::kPage2,      "PAGE2"      },
    { IoEventLog::kHires,      "HIRES"      },
    { IoEventLog::k80Col,      "80COL"      },
    { IoEventLog::kDhires,     "DHIRES"     },
    { IoEventLog::kAltCharset, "ALTCHARSET" },
    { IoEventLog::k80Store,    "80STORE"    },
    { IoEventLog::kColor,      "COLOR"      },
    { IoEventLog::kScroll,     "SCROLL"     },
};





////////////////////////////////////////////////////////////////////////////////
//
//  s_kViaRegisterNames
//
//  The 6522's sixteen registers, by number.
//
////////////////////////////////////////////////////////////////////////////////

static constexpr const char * s_kViaRegisterNames[] =
{
    "ORB",  "ORA",  "DDRB", "DDRA",
    "T1CL", "T1CH", "T1LL", "T1LH",
    "T2CL", "T2CH", "SR",   "ACR",
    "PCR",  "IFR",  "IER",  "ORA (no handshake)",
};





////////////////////////////////////////////////////////////////////////////////
//
//  IoEventLog::GetVideoModeBits
//
////////////////////////////////////////////////////////////////////////////////

uint16_t IoEventLog::GetVideoModeBits (const std::vector<SoftSwitch> & switches)
{
    uint16_t  bits = 0;



    for (const SoftSwitch & entry : switches)
    {
        if (!entry.value)
        {
            continue;
        }

        for (const IoEventLog::VideoModeName & mode : s_kVideoModeNames)
        {
            if (entry.name == mode.name)
            {
                bits |= mode.bit;
            }
        }
    }

    return bits;
}





////////////////////////////////////////////////////////////////////////////////
//
//  IoEventLog::GetLog
//
////////////////////////////////////////////////////////////////////////////////

IoLogKind IoEventLog::GetLog (IoEventKind kind)
{
    switch (kind)
    {
    case IoEventKind::VideoMode:
    case IoEventKind::VblRead:
    case IoEventKind::BusRead:
        return IoLogKind::Video;

    case IoEventKind::Speaker:
    case IoEventKind::ViaWrite:
    case IoEventKind::AyWrite:
    case IoEventKind::SpeechWrite:
    case IoEventKind::DacLevel:
    case IoEventKind::Beeper:
        return IoLogKind::Sound;

    case IoEventKind::SerialSettings:
    case IoEventKind::SerialLines:
    case IoEventKind::SerialSent:
    case IoEventKind::SerialReceived:
    case IoEventKind::SerialOverrun:
    case IoEventKind::SerialConnection:
        return IoLogKind::Serial;

    case IoEventKind::SocketState:
    case IoEventKind::SocketSent:
    case IoEventKind::SocketReceived:
    case IoEventKind::NetworkRegister:
    case IoEventKind::NetworkCommand:
    case IoEventKind::NetworkDhcp:
        return IoLogKind::Network;

    case IoEventKind::ProDosCall:
    case IoEventKind::ProDosError:
    case IoEventKind::DosFileCall:
    case IoEventKind::DosFileError:
    case IoEventKind::DosSectorCall:
    case IoEventKind::DosSectorError:
    case IoEventKind::DosData:
    case IoEventKind::DosReturn:
        return IoLogKind::Dos;

    case IoEventKind::MemorySwitch:
    case IoEventKind::Apple3Register:
        return IoLogKind::Memory;

    case IoEventKind::InterruptOn:
    case IoEventKind::InterruptOff:
    case IoEventKind::InterruptTaken:
    case IoEventKind::InterruptMissed:
    case IoEventKind::InterruptBreak:
    case IoEventKind::InterruptHandler:
    case IoEventKind::InterruptReturn:
    case IoEventKind::InterruptMask:
        return IoLogKind::Interrupt;

    case IoEventKind::PrinterByte:
    case IoEventKind::MouseMoved:
    case IoEventKind::MouseInterrupts:
    case IoEventKind::TapeOut:
    case IoEventKind::TapeIn:
    case IoEventKind::ClockRead:
        return IoLogKind::Device;
    }

    return IoLogKind::Device;
}





////////////////////////////////////////////////////////////////////////////////
//
//  IoEventLog::IsSameFrame
//
//  Whether a video entry fell in the same frame as the one before it. An
//  Apple ///'s CPU runs from one to two cycles for each of the beam's, so
//  within a frame the cycles between two entries are at most twice the
//  beam's, and across a frame's end they are at least the beam's and a
//  frame more. The margin is for an access in the middle of an instruction.
//
////////////////////////////////////////////////////////////////////////////////

bool IoEventLog::IsSameFrame (const IoEvent & previous, const IoEvent & event)
{
    constexpr uint64_t  kMargin = 32;
    uint64_t            cycles  = event.cycle        - previous.cycle;
    uint64_t            beam    = event.cycleInFrame - previous.cycleInFrame;



    return event.cycle >= previous.cycle && event.cycleInFrame >= previous.cycleInFrame &&
           cycles + kMargin < beam + VideoTiming::kCyclesPerFrame;
}





////////////////////////////////////////////////////////////////////////////////
//
//  IoEventLog::FormatEntries
//
//  A video entry is grouped under the frame it fell in, by the cycle the
//  frame began at, so a frame's changes read together. Each speaker or
//  Mockingboard entry has the cycles since the one before it of its own
//  kind, the card's writes counting as one kind. A stretch that cannot be
//  rebuilt has a separate line, and the entries before it are not counted
//  from.
//
////////////////////////////////////////////////////////////////////////////////

void IoEventLog::FormatEntries (
    const std::vector<DebugEventEntry<IoEvent>>  & entries,
    std::vector<std::string>                     & lines)
{
    IoEvent      lastVideo;
    uint64_t     lastSpeaker = 0;
    uint64_t     lastBoard   = 0;
    bool         hasFrame    = false;
    bool         hasSpeaker  = false;
    bool         hasBoard    = false;
    std::string  line;



    for (const DebugEventEntry<IoEvent> & entry : entries)
    {
        const IoEvent  & event    = entry.event;
        bool             isVideo  = GetLog (event.kind) == IoLogKind::Video;
        bool             isSound  = event.kind == IoEventKind::Speaker;
        uint64_t       & last     = isSound ? lastSpeaker : lastBoard;
        bool           & hasLast  = isSound ? hasSpeaker  : hasBoard;
        bool             hasSince = false;

        if (entry.kind != DebugEventEntryKind::Event)
        {
            lines.push_back ("The entries before here cannot be rebuilt: other disks were in the drives.");

            hasFrame   = false;
            hasSpeaker = false;
            hasBoard   = false;
            continue;
        }

        if (isVideo && (!hasFrame || !IsSameFrame (lastVideo, event)))
        {
            hasFrame = true;
            lines.push_back (std::format ("Frame from cycle {}:", event.cycle - event.cycleInFrame));
        }

        if (isVideo)
        {
            lastVideo = event;
        }

        hasSince = !isVideo && hasLast && event.cycle >= last;

        FormatEntry (event, hasSince ? event.cycle - last : 0, hasSince, line);
        lines.push_back (line);

        if (!isVideo)
        {
            last    = event.cycle;
            hasLast = true;
        }
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  IoEventLog::FormatEntry
//
//  An AY write has no address, so its line has the card's slot in its place:
//  S4 for slot 4.
//
////////////////////////////////////////////////////////////////////////////////

void IoEventLog::FormatEntry (
    const IoEvent  & entry,
    uint64_t         since,
    bool             hasSince,
    std::string    & line)
{
    std::string  sinceText = hasSince ? std::format ("+{}", since) : std::string();



    switch (entry.kind)
    {
    case IoEventKind::VideoMode:
    case IoEventKind::VblRead:
    case IoEventKind::BusRead:
        line = std::format ("  cycle {:>12}  line {:>3}  h {:>2}  ${:04X}  {}", entry.cycle, entry.scanline, entry.cycleInLine, entry.address, FormatEvent (entry));
        break;

    case IoEventKind::Speaker:
    case IoEventKind::ViaWrite:
    case IoEventKind::SpeechWrite:
    case IoEventKind::DacLevel:
    case IoEventKind::Beeper:
        line = std::format ("cycle {:>12}  {:>8}  ${:04X}  {}", entry.cycle, sinceText, entry.address, FormatEvent (entry));
        break;

    case IoEventKind::AyWrite:
        line = std::format ("cycle {:>12}  {:>8}  {:<5}  {}", entry.cycle, sinceText, (entry.slot > 0) ? std::format ("S{}", entry.slot) : std::string(), FormatEvent (entry));
        break;

    default:
        line = std::format ("cycle {:>12}  {}", entry.cycle, FormatEvent (entry));
        break;
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  IoEventLog::FormatEvent
//
////////////////////////////////////////////////////////////////////////////////

std::string IoEventLog::FormatEvent (const IoEvent & entry, std::span<const Byte> bytes)
{
    std::string  text;



    switch (entry.kind)
    {
    case IoEventKind::VideoMode:
        FormatModeBits (entry.turnedOn,  "on",  text);
        FormatModeBits (entry.turnedOff, "off", text);
        break;

    case IoEventKind::VblRead:
        text = std::format ("VBL switch read, bit 7 {}", ((entry.value & kVblBit) != 0) ? "on" : "off");
        break;

    case IoEventKind::BusRead:
        text = std::format ("Floating bus read in a loop, first value ${:02X}", entry.value);
        break;

    case IoEventKind::Speaker:
        text = "Speaker toggled";
        break;

    case IoEventKind::ViaWrite:
    case IoEventKind::AyWrite:
    case IoEventKind::SpeechWrite:
    case IoEventKind::DacLevel:
    case IoEventKind::Beeper:
        text = GetSoundSource (entry) + " " + FormatSoundAction (entry);
        break;

    case IoEventKind::SerialSettings:
        text = std::format ("{} command ${:02X} control ${:02X}", GetSerialPortName (entry.chip), entry.command, entry.control);
        break;

    case IoEventKind::SerialLines:
        text = std::format ("{} lines ${:02X}", GetSerialPortName (entry.chip), entry.lines);
        break;

    case IoEventKind::SerialSent:
        text = std::format ("{} sent ${:02X}", GetSerialPortName (entry.chip), entry.value);
        break;

    case IoEventKind::SerialReceived:
        text = std::format ("{} received ${:02X}{}", GetSerialPortName (entry.chip), entry.value, FormatReceiveErrors (entry.reg));
        break;

    case IoEventKind::SerialOverrun:
        text = std::format ("{} overrun", GetSerialPortName (entry.chip));
        break;

    case IoEventKind::SerialConnection:
        text = std::format ("{} connection {}", GetSerialPortName (entry.chip), (entry.value != 0) ? "opened" : "closed");
        break;

    case IoEventKind::SocketState:
        text = std::format ("socket {} state ${:02X} from ${:02X}", entry.chip, entry.value, entry.reg);
        break;

    case IoEventKind::SocketSent:
        text = std::format ("socket {} sent {} bytes", entry.chip, entry.length);
        break;

    case IoEventKind::SocketReceived:
        text = std::format ("socket {} received {} bytes", entry.chip, entry.length);
        break;

    default:
        text = DeviceEventText::Format (entry, bytes);
        break;
    }

    return text;
}





////////////////////////////////////////////////////////////////////////////////
//
//  IoEventLog::FormatSerialLines
//
////////////////////////////////////////////////////////////////////////////////

std::string IoEventLog::FormatSerialLines (Byte lines)
{
    static constexpr std::pair<Byte, const char *>  kNames[] =
    {
        { kLineDtr, "DTR" }, { kLineRts, "RTS" }, { kLineCts, "CTS" }, { kLineDsr, "DSR" }, { kLineDcd, "DCD" }, { kLineIrq, "IRQ" },
    };
    std::string  text;



    for (const auto & [bit, name] : kNames)
    {
        if ((lines & bit) != 0)
        {
            text += text.empty() ? name : std::string (" ") + name;
        }
    }

    return text.empty() ? std::string ("none") : text;
}





////////////////////////////////////////////////////////////////////////////////
//
//  IoEventLog::FormatReceiveErrors
//
//  Joined as English lists: "parity and framing errors", "parity, framing
//  and overrun errors".
//
////////////////////////////////////////////////////////////////////////////////

std::string IoEventLog::FormatReceiveErrors (Byte errors)
{
    std::vector<const char *>  names;
    std::string                text;
    size_t                     i     = 0;



    if (errors & ISerialChannel::kRxErrorParity)
    {
        names.push_back ("parity");
    }

    if (errors & ISerialChannel::kRxErrorFraming)
    {
        names.push_back ("framing");
    }

    if (errors & ISerialChannel::kRxErrorOverrun)
    {
        names.push_back ("overrun");
    }

    for (i = 0; i < names.size(); i++)
    {
        text += (i == 0) ? ", " : (i + 1 == names.size()) ? " and " : ", ";
        text += names[i];
    }

    if (!names.empty())
    {
        text += (names.size() == 1) ? " error" : " errors";
    }

    return text;
}





////////////////////////////////////////////////////////////////////////////////
//
//  IoEventLog::GetSoundSource
//
////////////////////////////////////////////////////////////////////////////////

std::string IoEventLog::GetSoundSource (const IoEvent & entry)
{
    switch (entry.kind)
    {
    case IoEventKind::Speaker:     return "Speaker";
    case IoEventKind::ViaWrite:    return std::format ("6522 {}", entry.chip + 1);
    case IoEventKind::AyWrite:     return std::format ("AY {}",   entry.chip + 1);
    case IoEventKind::SpeechWrite: return "SSI-263";
    case IoEventKind::DacLevel:    return "DAC";
    case IoEventKind::Beeper:      return "Beeper";
    default:                       return std::string();
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  IoEventLog::FormatSoundAction
//
////////////////////////////////////////////////////////////////////////////////

std::string IoEventLog::FormatSoundAction (const IoEvent & entry)
{
    switch (entry.kind)
    {
    case IoEventKind::Speaker:     return "Toggled";
    case IoEventKind::ViaWrite:    return std::format ("{} = ${:02X}", s_kViaRegisterNames[entry.reg & kRegisterMask], entry.value);
    case IoEventKind::AyWrite:     return std::format ("R{:02} = ${:02X}", entry.reg, entry.value);
    case IoEventKind::SpeechWrite: return FormatSpeechWrite (entry);
    case IoEventKind::DacLevel:    return std::format ("level ${:02X}", entry.value);
    case IoEventKind::Beeper:      return "started";
    default:                       return std::string();
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  IoEventLog::FormatSpeechWrite
//
//  The value as the register's fields. The inflection register has I10-I3,
//  and the rate register's low nibble has I11 and I2-I0.
//
////////////////////////////////////////////////////////////////////////////////

std::string IoEventLog::FormatSpeechWrite (const IoEvent & entry)
{
    constexpr Byte  kLowNibble = 0x0F;



    switch (entry.reg)
    {
    case Ssi263::kRegDurationPhoneme:
        return std::format ("phoneme ${:02X} {}, duration ${:X}",
                            entry.value & Ssi263::kPhonemeMask,
                            Ssi263::GetPhonemeName (entry.value),
                            entry.value >> Ssi263::kDurationShift);

    case Ssi263::kRegInflection:
        return std::format ("inflection = ${:02X}", entry.value);

    case Ssi263::kRegRateInflection:
        return std::format ("rate ${:X}, inflection bits ${:X}", (entry.value & Ssi263::kRateMask) >> Ssi263::kRateShift, entry.value & kLowNibble);

    case Ssi263::kRegCtlArtAmp:
        return std::format ("power {}, articulation ${:X}, amplitude ${:X}",
                            (entry.value & Ssi263::kCtl) != 0 ? "down" : "on",
                            (entry.value & Ssi263::kArticMask) >> Ssi263::kArticShift,
                            entry.value & Ssi263::kAmplitudeMask);

    default:
        return std::format ("filter = ${:02X}", entry.value);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  IoEventLog::GetSerialPortName
//
////////////////////////////////////////////////////////////////////////////////

std::string IoEventLog::GetSerialPortName (Byte port)
{
    if (port == ISerialChannel::kCommPortBuiltIn)
    {
        return "Built-in";
    }

    if (port & ISerialChannel::kCommPortBuiltIn)
    {
        return std::format ("Port {}", port & ~ISerialChannel::kCommPortBuiltIn);
    }

    return std::format ("Slot {}", port);
}





////////////////////////////////////////////////////////////////////////////////
//
//  IoEventLog::FormatModeBits
//
////////////////////////////////////////////////////////////////////////////////

void IoEventLog::FormatModeBits (uint16_t bits, const char * state, std::string & text)
{
    for (const IoEventLog::VideoModeName & mode : s_kVideoModeNames)
    {
        if ((bits & mode.bit) == 0)
        {
            continue;
        }

        if (!text.empty())
        {
            text += ", ";
        }

        text += std::format ("{} {}", mode.name, state);
    }
}
