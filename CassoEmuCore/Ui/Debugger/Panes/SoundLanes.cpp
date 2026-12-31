#include "Pch.h"

#include "Ui/Debugger/Panes/SoundLanes.h"

#include "Core/TextEncoding.h"
#include "Debugger/DeviceValueText.h"
#include "Devices/Ay8910.h"
#include "Devices/Ssi263.h"
#include "Ui/Debugger/Panes/LogLanes.h"





static constexpr wchar_t  s_kLaneChannel[] = L"ABC";





////////////////////////////////////////////////////////////////////////////////
//
//  SoundLanes::GetLevel
//
//  A step for each semitone up from C1.
//
////////////////////////////////////////////////////////////////////////////////

int SoundLanes::GetLevel (double hz)
{
    constexpr double  kLowest    = 32.703;
    constexpr double  kSemitones = 12.0;



    return (hz <= kLowest) ? kBaseLevel : std::min (kMaxLevel, kBaseLevel + (int) std::lround (kSemitones * std::log2 (hz / kLowest)));
}





////////////////////////////////////////////////////////////////////////////////
//
//  SoundLanes::GetSound
//
////////////////////////////////////////////////////////////////////////////////

SoundLanes::Sound SoundLanes::GetSound (const Chip & chip, int channel)
{
    return chip.isSpeech ? GetSpeech (chip) : GetTone (chip, channel);
}





////////////////////////////////////////////////////////////////////////////////
//
//  SoundLanes::GetSpeech
//
//  The card runs the chip from the machine's clock, as it does the AY-3-8910.
//
////////////////////////////////////////////////////////////////////////////////

SoundLanes::Sound SoundLanes::GetSpeech (const Chip & chip)
{
    auto    isKnown   = [&chip] (int reg) { return ((chip.registers.known >> reg) & 1) != 0; };
    Byte    phoneme   = chip.registers.values[Ssi263::kRegDurationPhoneme] & Ssi263::kPhonemeMask;
    Byte    control   = chip.registers.values[Ssi263::kRegCtlArtAmp];
    int     amplitude = control & Ssi263::kAmplitudeMask;
    double  hz        = 0.0;
    Sound   sound;



    if (!isKnown (Ssi263::kRegDurationPhoneme) || phoneme == Ssi263::kPausePhoneme)
    {
        return sound;
    }

    if (isKnown (Ssi263::kRegCtlArtAmp) && ((control & Ssi263::kCtl) != 0 || amplitude == 0))
    {
        return sound;
    }

    if (isKnown (Ssi263::kRegInflection) && isKnown (Ssi263::kRegRateInflection))
    {
        hz = Ssi263::GetInflectionFrequencyHz (Ssi263::GetInflectionValue (chip.registers.values[Ssi263::kRegInflection], chip.registers.values[Ssi263::kRegRateInflection]),
                                               Ay8910::kDefaultClockHz);
    }

    sound.level = GetLevel (hz);
    sound.note  = TextEncoding::NarrowToWide (std::format ("phoneme {}{}{}",
                                                           Ssi263::GetPhonemeName (phoneme),
                                                           (hz > 0.0) ? ", " + DeviceValueText::FormatTone (hz) : std::string(),
                                                           isKnown (Ssi263::kRegCtlArtAmp) ? std::format (", amplitude {}", amplitude) : std::string()));

    return sound;
}





////////////////////////////////////////////////////////////////////////////////
//
//  SoundLanes::GetTone
//
//  A channel with its tone and noise both off is silent, since its output
//  stays at its volume.
//
////////////////////////////////////////////////////////////////////////////////

SoundLanes::Sound SoundLanes::GetTone (const Chip & chip, int channel)
{
    constexpr Byte    kCoarseMask  = 0x0F;
    constexpr Byte    kVolumeMask  = 0x0F;
    constexpr Byte    kEnvelopeBit = 0x10;
    constexpr Byte    kNoiseMask   = 0x1F;
    constexpr double  kToneDivisor = 16.0;
    auto              isKnown      = [&chip] (int reg) { return ((chip.registers.known >> reg) & 1) != 0; };
    int               fine         = Ay8910::kRegToneAFine + 2 * channel;
    Byte              volume       = chip.registers.values[Ay8910::kRegAmpA + channel];
    Byte              mixer        = chip.registers.values[Ay8910::kRegMixer];
    bool              isTone       = !isKnown (Ay8910::kRegMixer) || ((mixer >> channel) & 1) == 0;
    bool              isNoise      = isKnown (Ay8910::kRegMixer) && ((mixer >> (channel + kChannels)) & 1) == 0;
    int               period       = chip.registers.values[fine] | ((chip.registers.values[fine + 1] & kCoarseMask) << 8);
    double            hz           = Ay8910::kDefaultClockHz / (kToneDivisor * std::max (period, 1));
    std::string       text;
    Sound             sound;



    if (!isKnown (Ay8910::kRegAmpA + channel) || (volume & (kVolumeMask | kEnvelopeBit)) == 0)
    {
        return sound;
    }

    if (isTone && isKnown (fine) && isKnown (fine + 1))
    {
        text        = DeviceValueText::FormatTone (hz);
        sound.level = GetLevel (hz);
    }

    if (isNoise && isKnown (Ay8910::kRegNoisePeriod))
    {
        text += std::format ("{}noise {:.0f} Hz", text.empty() ? "" : ", ",
                             Ay8910::kDefaultClockHz / (kToneDivisor * std::max (chip.registers.values[Ay8910::kRegNoisePeriod] & kNoiseMask, 1)));

        sound.level = std::max (sound.level, kBaseLevel);
    }

    if (!text.empty())
    {
        text += (volume & kEnvelopeBit) != 0 ? std::string (", volume from the envelope") : std::format (", volume {}", volume & kVolumeMask);
    }

    sound.note = TextEncoding::NarrowToWide (text);

    return sound;
}





////////////////////////////////////////////////////////////////////////////////
//
//  SoundLanes::AddSound
//
////////////////////////////////////////////////////////////////////////////////

void SoundLanes::AddSound (const Channel & channel, uint64_t first, uint64_t last, CommLane & lane)
{
    uint64_t  since = std::max (channel.since, (first > 0) ? first - 1 : 0);



    if (!channel.sound.note.empty() && last > since)
    {
        lane.segments.push_back ({ since, last, channel.sound.level, channel.sound.note });
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  SoundLanes::EndUpdate
//
//  A program writes a note a register at a time, so the channels change once
//  all of the update's writes are in.
//
////////////////////////////////////////////////////////////////////////////////

void SoundLanes::EndUpdate (Chip & chip, uint64_t first, CommLane * lanes)
{
    if (!chip.isUpdating)
    {
        return;
    }

    for (int channel = 0; channel < chip.channelCount; channel++)
    {
        Channel  & current = chip.channels[channel];
        Sound      next    = GetSound (chip, channel);

        if (next == current.sound)
        {
            continue;
        }

        AddSound (current, first, chip.updateCycle, lanes[channel]);
        current = { std::move (next), chip.updateCycle };
    }

    chip.isUpdating = false;
}





////////////////////////////////////////////////////////////////////////////////
//
//  SoundLanes::Silence
//
//  A reset or a power cycle clears the chip's registers, and what they are after
//  a stretch that can't be rebuilt isn't known.
//
////////////////////////////////////////////////////////////////////////////////

void SoundLanes::Silence (Chip & chip, uint64_t first, uint64_t cycle, CommLane * lanes)
{
    EndUpdate (chip, first, lanes);

    for (int channel = 0; channel < chip.channelCount; channel++)
    {
        AddSound (chip.channels[channel], first, cycle, lanes[channel]);

        chip.channels[channel] = Channel();
    }

    chip.registers = SoundLogGrouper::Registers();
}





////////////////////////////////////////////////////////////////////////////////
//
//  SoundLanes::AddSpeaker
//
//  The runs with toggles in the entries, the first of which can begin before
//  them.
//
////////////////////////////////////////////////////////////////////////////////

void SoundLanes::AddSpeaker (
    const std::map<size_t, ToggleRuns::Run>  & runs,
    std::pair<size_t, size_t>                  entries,
    uint64_t                                   first,
    uint64_t                                   last,
    CommLane                                 & lane)
{
    std::map<size_t, ToggleRuns::Run>::const_iterator  run = runs.upper_bound (entries.first);



    if (entries.first >= entries.second)
    {
        return;
    }

    if (run != runs.begin())
    {
        --run;
    }

    for (; run != runs.end() && run->first < entries.second; ++run)
    {
        double        hz   = ToggleRuns::GetRate (run->second);
        uint64_t      end  = run->second.lastCycle + 1 + ((hz > 0.0) ? (uint64_t) (ToggleRuns::kClockHz / (2.0 * hz)) : 0);
        std::wstring  note = (hz > 0.0) ? TextEncoding::NarrowToWide (DeviceValueText::FormatTone (hz)) : std::wstring (L"no steady tone");

        AddSound ({ { std::move (note), GetLevel (hz) }, run->second.firstCycle }, first, std::min (end, last), lane);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  SoundLanes::AddChip
//
//  With the sounds from the writes before the entries.
//
////////////////////////////////////////////////////////////////////////////////

void SoundLanes::AddChip (
    const VoiceKey                    & key,
    const SoundLogGrouper::Registers  * earlier,
    std::map<VoiceKey, Chip>          & chips)
{
    Chip  & chip = chips[key];



    chip.isSpeech     = std::get<IoEventKind> (key) == IoEventKind::SpeechWrite;
    chip.channelCount = chip.isSpeech ? 1 : kChannels;

    if (earlier == nullptr)
    {
        return;
    }

    chip.registers = *earlier;

    for (int channel = 0; channel < chip.channelCount; channel++)
    {
        chip.channels[channel].sound = GetSound (chip, channel);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  SoundLanes::AddNames
//
//  A lane for each channel, with the slot in its name when there is more than
//  one card, and a speech chip's number when a card has more than one.
//
////////////////////////////////////////////////////////////////////////////////

void SoundLanes::AddNames (std::map<VoiceKey, Chip> & chips, std::vector<CommLane> & lanes)
{
    bool          hasSlots   = !chips.empty() && std::get<0> (chips.begin()->first) != std::get<0> (chips.rbegin()->first);
    bool          hasNumbers = std::ranges::any_of (chips, [] (const auto & each) { return each.second.isSpeech && std::get<2> (each.first) > 0; });
    std::wstring  prefix;
    std::wstring  name;



    for (auto & [key, chip] : chips)
    {
        chip.lane = lanes.size();
        prefix    = hasSlots ? std::format (L"Slot {} ", std::get<0> (key)) : std::wstring();

        for (int channel = 0; channel < chip.channelCount; channel++)
        {
            if (chip.isSpeech)
            {
                name = hasNumbers ? std::format (L"SSI-263 #{}", std::get<2> (key) + 1) : std::wstring (L"SSI-263");
            }
            else
            {
                name = std::format (L"AY {} {}", std::get<2> (key) + 1, s_kLaneChannel[channel]);
            }

            lanes.emplace_back();
            lanes.back().name = prefix + name;
        }
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  SoundLanes::Build
//
////////////////////////////////////////////////////////////////////////////////

void SoundLanes::Build (
    const Rows             & rows,
    const SoundLogGrouper  & sounds,
    uint64_t                 before,
    uint64_t                 first,
    uint64_t                 last,
    std::vector<CommLane>  & outLanes)
{
    std::pair<size_t, size_t>  entries    = LogLanes::FindEntries (rows, IoLogKind::Sound, before, first, last);
    bool                       hasEntries = entries.first < entries.second;
    uint64_t                   previous   = 0;
    std::map<VoiceKey, Chip>   chips;



    outLanes.assign (1, CommLane());
    outLanes[0].name = L"Speaker";

    for (const ChipKey & key : sounds.GetAyChips())
    {
        AddChip ({ key.first, IoEventKind::AyWrite, key.second }, hasEntries ? sounds.FindRegisters (key, entries.first) : nullptr, chips);
    }

    for (const ChipKey & key : sounds.GetSpeechChips())
    {
        AddChip ({ key.first, IoEventKind::SpeechWrite, key.second }, hasEntries ? sounds.FindSpeech (key, entries.first) : nullptr, chips);
    }

    AddNames (chips, outLanes);

    for (CommLane & each : outLanes)
    {
        each.restLevel = 0;
        each.maxLevel  = kMaxLevel;
        each.restNote  = L"silent";
    }

    for (size_t i = entries.first; i < entries.second; i++)
    {
        const IoEvent                       & event = rows[i].event;
        std::map<VoiceKey, Chip>::iterator    found = chips.find ({ event.slot, event.kind, event.chip });

        if (!LogLanes::IsEntry (rows[i], IoLogKind::Sound))
        {
            for (auto & [key, chip] : chips)
            {
                Silence (chip, first, std::min (LogLanes::GetBreakCycle (rows[i], previous), last), &outLanes[chip.lane]);
            }

            continue;
        }

        previous = event.cycle;

        if (found == chips.end())
        {
            continue;
        }

        Chip  & chip = found->second;

        if (chip.isUpdating && event.cycle > chip.lastCycle + kMaxGap)
        {
            EndUpdate (chip, first, &outLanes[chip.lane]);
        }

        chip.updateCycle = chip.isUpdating ? chip.updateCycle : event.cycle;
        chip.isUpdating  = true;
        chip.lastCycle   = event.cycle;

        chip.registers.values[event.reg % SoundLogGrouper::kRegisters] = event.value;
        chip.registers.known                                          |= (uint16_t) (1u << (event.reg % SoundLogGrouper::kRegisters));
    }

    AddSpeaker (sounds.GetSpeaker().GetRuns(), entries, first, last, outLanes[0]);

    for (auto & [key, chip] : chips)
    {
        EndUpdate (chip, first, &outLanes[chip.lane]);

        for (int channel = 0; channel < chip.channelCount; channel++)
        {
            AddSound (chip.channels[channel], first, last, outLanes[chip.lane + channel]);
        }
    }
}
