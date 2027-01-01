#include "Pch.h"

#include "Ui/Debugger/Panes/SoundLogGrouper.h"
#include "Core/TextEncoding.h"
#include "Debugger/DeviceValueText.h"
#include "Devices/Ay8910.h"
#include "Ui/Debugger/Panes/IoLogPane.h"





static constexpr int   s_kChannels      = 3;
static constexpr Byte  s_kRegNoise      = 6;
static constexpr Byte  s_kRegMixer      = 7;
static constexpr Byte  s_kRegVolume     = 8;
static constexpr Byte  s_kRegEnvFine    = 11;
static constexpr Byte  s_kRegEnvCoarse  = 12;
static constexpr Byte  s_kRegEnvForm    = 13;
static constexpr Byte  s_kRegPortA      = 14;
static constexpr Byte  s_kRegPortB      = 15;
static constexpr char  s_kChannelName[] = "ABC";





////////////////////////////////////////////////////////////////////////////////
//
//  SoundLogGrouper::Restart
//
////////////////////////////////////////////////////////////////////////////////

void SoundLogGrouper::Restart()
{
    m_speaker.Restart();
    m_chips.clear();
    m_updates.clear();
    m_speech.clear();
    m_chipUpdates.clear();
    m_resets.clear();
    m_lastRow = 0;
}





////////////////////////////////////////////////////////////////////////////////
//
//  SoundLogGrouper::EndGroups
//
//  A reset clears the chips' registers.
//
////////////////////////////////////////////////////////////////////////////////

void SoundLogGrouper::EndGroups (bool isUnknown)
{
    (void) isUnknown;

    m_speaker.End();
    m_chips.clear();
    m_resets.push_back (m_lastRow + 1);
}





////////////////////////////////////////////////////////////////////////////////
//
//  SoundLogGrouper::GetAyChips
//
////////////////////////////////////////////////////////////////////////////////

std::vector<SoundLogGrouper::ChipKey> SoundLogGrouper::GetAyChips() const
{
    std::vector<ChipKey>  chips;



    for (const std::pair<const ChipKey, std::vector<size_t>> & each : m_chipUpdates)
    {
        chips.push_back (each.first);
    }

    return chips;
}





////////////////////////////////////////////////////////////////////////////////
//
//  SoundLogGrouper::FindRegisters
//
////////////////////////////////////////////////////////////////////////////////

const SoundLogGrouper::Registers * SoundLogGrouper::FindRegisters (ChipKey chip, size_t row) const
{
    std::map<ChipKey, std::vector<size_t>>::const_iterator  found = m_chipUpdates.find (chip);
    std::vector<size_t>::const_iterator                     update;



    if (found == m_chipUpdates.end())
    {
        return nullptr;
    }

    update = std::ranges::lower_bound (found->second, row);

    if (update == found->second.begin())
    {
        return nullptr;
    }

    --update;

    return IsReset (*update, row) ? nullptr : &m_updates.at (*update);
}





////////////////////////////////////////////////////////////////////////////////
//
//  SoundLogGrouper::IsReset
//
//  Whether there is a reset between two rows.
//
////////////////////////////////////////////////////////////////////////////////

bool SoundLogGrouper::IsReset (size_t from, size_t to) const
{
    std::vector<size_t>::const_iterator  reset = std::ranges::upper_bound (m_resets, from);



    return reset != m_resets.end() && *reset <= to;
}





////////////////////////////////////////////////////////////////////////////////
//
//  SoundLogGrouper::GetSpeechChips
//
////////////////////////////////////////////////////////////////////////////////

std::vector<SoundLogGrouper::ChipKey> SoundLogGrouper::GetSpeechChips() const
{
    std::vector<ChipKey>  chips;



    for (const std::pair<const ChipKey, std::map<size_t, Registers>> & each : m_speech)
    {
        chips.push_back (each.first);
    }

    return chips;
}





////////////////////////////////////////////////////////////////////////////////
//
//  SoundLogGrouper::FindSpeech
//
////////////////////////////////////////////////////////////////////////////////

const SoundLogGrouper::Registers * SoundLogGrouper::FindSpeech (ChipKey chip, size_t row) const
{
    std::map<ChipKey, std::map<size_t, Registers>>::const_iterator  found = m_speech.find (chip);
    std::map<size_t, Registers>::const_iterator                     write;



    if (found == m_speech.end())
    {
        return nullptr;
    }

    write = found->second.lower_bound (row);

    if (write == found->second.begin())
    {
        return nullptr;
    }

    --write;

    return IsReset (write->first, row) ? nullptr : &write->second;
}





////////////////////////////////////////////////////////////////////////////////
//
//  SoundLogGrouper::AddSpeech
//
////////////////////////////////////////////////////////////////////////////////

void SoundLogGrouper::AddSpeech (const IoEvent & event, size_t index)
{
    ChipKey            chip      = { event.slot, event.chip };
    const Registers  * earlier   = FindSpeech (chip, index);
    Registers          registers = (earlier != nullptr) ? *earlier : Registers();



    registers.values[event.reg % kRegisters] = event.value;
    registers.known                         |= (uint16_t) (1u << (event.reg % kRegisters));

    m_speech[chip][index] = registers;
}





////////////////////////////////////////////////////////////////////////////////
//
//  SoundLogGrouper::FindGroup
//
////////////////////////////////////////////////////////////////////////////////

size_t SoundLogGrouper::FindGroup (const Rows & rows, size_t index)
{
    const IoEvent  & event = rows[index].event;



    m_lastRow = index;

    switch (event.kind)
    {
    case IoEventKind::Speaker:
        return m_speaker.Add (event.cycle, index);

    case IoEventKind::ViaWrite:
    case IoEventKind::AyWrite:
        return FindUpdate (event, index);

    case IoEventKind::SpeechWrite:
        AddSpeech (event, index);
        return index;

    default:
        return index;
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  SoundLogGrouper::FindUpdate
//
////////////////////////////////////////////////////////////////////////////////

size_t SoundLogGrouper::FindUpdate (const IoEvent & event, size_t index)
{
    Chip      & chip = m_chips[{ event.slot, event.chip }];
    uint16_t    bit  = (uint16_t) (1u << (event.reg % kRegisters));



    if (chip.first == kNone || event.cycle > chip.lastCycle + kMaxGap || event.cycle > chip.firstCycle + kMaxLength)
    {
        chip.first             = index;
        chip.firstCycle        = event.cycle;
        chip.registers.written = 0;
    }

    chip.lastCycle = event.cycle;

    if (event.kind == IoEventKind::AyWrite)
    {
        chip.registers.values[event.reg % kRegisters] = event.value;
        chip.registers.known                         |= bit;
        chip.registers.written                       |= bit;

        std::vector<size_t>  & updates = m_chipUpdates[{ event.slot, event.chip }];

        if (updates.empty() || updates.back() != chip.first)
        {
            updates.push_back (chip.first);
        }
    }

    m_updates[chip.first] = chip.registers;

    return chip.first;
}





////////////////////////////////////////////////////////////////////////////////
//
//  SoundLogGrouper::HasAyWrites
//
////////////////////////////////////////////////////////////////////////////////

bool SoundLogGrouper::HasAyWrites (size_t first) const
{
    std::map<size_t, Registers>::const_iterator  found = m_updates.find (first);



    return found != m_updates.end() && found->second.written != 0;
}





////////////////////////////////////////////////////////////////////////////////
//
//  SoundLogGrouper::FormatMixer
//
//  The channels with a tone and with noise, whose bits are off.
//
////////////////////////////////////////////////////////////////////////////////

std::string SoundLogGrouper::FormatMixer (Byte mixer)
{
    auto  format = [mixer] (const char * sound, int firstBit)
    {
        std::vector<std::string>  names;
        std::string               text;



        for (int channel = 0; channel < s_kChannels; channel++)
        {
            if (((mixer >> (firstBit + channel)) & 1) == 0)
            {
                names.push_back (std::string (1, s_kChannelName[channel]));
            }
        }

        for (size_t i = 0; i < names.size(); i++)
        {
            text += (i == 0) ? "" : (names.size() == 2) ? " and " : (i + 1 == names.size()) ? ", and " : ", ";
            text += names[i];
        }

        return text.empty() ? std::format ("no {}", sound) : std::format ("{} on {}", sound, text);
    };



    return format ("tone", 0) + ", " + format ("noise", s_kChannels);
}





////////////////////////////////////////////////////////////////////////////////
//
//  SoundLogGrouper::FormatUpdate
//
//  What the registers written set, with a channel's tone and volume together.
//
////////////////////////////////////////////////////////////////////////////////

std::string SoundLogGrouper::FormatUpdate (const Registers & registers)
{
    constexpr Byte    kCoarseMask  = 0x0F;
    constexpr Byte    kVolumeMask  = 0x0F;
    constexpr Byte    kEnvelopeBit = 0x10;
    constexpr Byte    kNoiseMask   = 0x1F;
    constexpr double  kToneDivisor = 16.0;
    auto              has          = [] (uint16_t bits, int reg) { return ((bits >> reg) & 1) != 0; };
    std::string       text;
    auto              add          = [&text] (const std::string & part) { text += (text.empty() ? "" : ", ") + part; };
    int               period       = 0;
    int               fine         = 0;
    Byte              volume       = 0;



    for (int channel = 0; channel < s_kChannels; channel++)
    {
        fine = 2 * channel;

        if (has (registers.written, fine) || has (registers.written, fine + 1))
        {
            period = registers.values[fine] | ((registers.values[fine + 1] & kCoarseMask) << 8);

            add (std::format ("tone {} {}", s_kChannelName[channel],
                              !has (registers.known, fine) || !has (registers.known, fine + 1) ? std::string ("period")
                                                                                               : DeviceValueText::FormatTone (Ay8910::kDefaultClockHz / (kToneDivisor * std::max (period, 1)))));
        }

        if (has (registers.written, s_kRegVolume + channel))
        {
            volume = registers.values[s_kRegVolume + channel];

            add (std::format ("volume {} {}", s_kChannelName[channel], (volume & kEnvelopeBit) != 0 ? std::string ("from the envelope") : std::format ("{}", volume & kVolumeMask)));
        }
    }

    if (has (registers.written, s_kRegNoise))
    {
        add (std::format ("noise {:.0f} Hz", Ay8910::kDefaultClockHz / (kToneDivisor * std::max (registers.values[s_kRegNoise] & kNoiseMask, 1))));
    }

    if (has (registers.written, s_kRegMixer))
    {
        add (FormatMixer (registers.values[s_kRegMixer]));
    }

    if (has (registers.written, s_kRegEnvFine) || has (registers.written, s_kRegEnvCoarse))
    {
        add ("envelope period");
    }

    if (has (registers.written, s_kRegEnvForm))
    {
        add (std::format ("envelope ${:X}", registers.values[s_kRegEnvForm] & kCoarseMask));
    }

    if (has (registers.written, s_kRegPortA))
    {
        add (std::format ("port A ${:02X}", registers.values[s_kRegPortA]));
    }

    if (has (registers.written, s_kRegPortB))
    {
        add (std::format ("port B ${:02X}", registers.values[s_kRegPortB]));
    }

    if (!text.empty())
    {
        text[0] = (char) std::toupper ((unsigned char) text[0]);
    }

    return text;
}





////////////////////////////////////////////////////////////////////////////////
//
//  SoundLogGrouper::AddGroupCells
//
////////////////////////////////////////////////////////////////////////////////

void SoundLogGrouper::AddGroupCells (const Rows & rows, size_t first, Cells & out) const
{
    std::map<size_t, Registers>::const_iterator  found = m_updates.find (first);
    IoEvent                                      ay    = rows[first].event;



    if (ay.kind == IoEventKind::Speaker)
    {
        out[IoLogPane::kEvent].text = m_speaker.Format (first);
        return;
    }

    if (!HasAyWrites (first))
    {
        out[IoLogPane::kEvent].text = std::format (L"{} writes", GetCount (first));
        return;
    }

    ay.kind = IoEventKind::AyWrite;

    out[IoLogPane::kAddress].text.clear();
    out[IoLogPane::kSource].text = TextEncoding::NarrowToWide (IoEventLog::GetSoundSource (ay));
    out[IoLogPane::kEvent].text  = TextEncoding::NarrowToWide (FormatUpdate (found->second));
}
