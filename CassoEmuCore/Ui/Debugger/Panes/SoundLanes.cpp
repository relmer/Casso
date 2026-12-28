#include "Pch.h"

#include "Ui/Debugger/Panes/SoundLanes.h"

#include "Core/TextEncoding.h"
#include "Debugger/DeviceValueText.h"
#include "Devices/Ay8910.h"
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
//  A channel with its tone and noise both off is silent, since its output
//  stays at its volume.
//
////////////////////////////////////////////////////////////////////////////////

SoundLanes::Sound SoundLanes::GetSound (const Chip & chip, int channel)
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

    for (int channel = 0; channel < kChannels; channel++)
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
//  SoundLanes::Build
//
////////////////////////////////////////////////////////////////////////////////

void SoundLanes::Build (
    const Rows             & rows,
    const SoundLogGrouper  & sounds,
    size_t                   anchor,
    uint64_t                 before,
    uint64_t                 first,
    uint64_t                 last,
    std::vector<CommLane>  & outLanes)
{
    std::pair<size_t, size_t>  entries   = LogLanes::FindEntries (rows, IoLogKind::Sound, anchor, before, first, last);
    std::vector<ChipKey>       chips     = sounds.GetAyChips();
    bool                       hasSlots  = !chips.empty() && chips.front().first != chips.back().first;
    size_t                     lane      = 1;
    std::map<ChipKey, Chip>    states;
    std::map<ChipKey, size_t>  lanes;



    outLanes.assign (1 + chips.size() * kChannels, CommLane());
    outLanes[0].name = L"Speaker";

    for (const ChipKey & key : chips)
    {
        const SoundLogGrouper::Registers  * earlier = (entries.first < entries.second) ? sounds.FindRegisters (key, entries.first) : nullptr;

        lanes[key] = lane;

        if (earlier != nullptr)
        {
            states[key].registers = *earlier;

            for (int channel = 0; channel < kChannels; channel++)
            {
                states[key].channels[channel].sound = GetSound (states[key], channel);
            }
        }

        for (int channel = 0; channel < kChannels; channel++)
        {
            outLanes[lane++].name = std::format (L"{}AY {} {}", hasSlots ? std::format (L"S{} ", key.first) : std::wstring(), key.second + 1, s_kLaneChannel[channel]);
        }
    }

    for (CommLane & each : outLanes)
    {
        each.restLevel = 0;
        each.maxLevel  = kMaxLevel;
        each.restNote  = L"silent";
    }

    for (size_t i = entries.first; i < entries.second; i++)
    {
        const IoEvent  & event = rows[i].event;
        ChipKey          key   = { event.slot, event.chip };

        if (event.kind != IoEventKind::AyWrite)
        {
            continue;
        }

        Chip  & chip = states[key];

        if (chip.isUpdating && event.cycle > chip.lastCycle + kMaxGap)
        {
            EndUpdate (chip, first, &outLanes[lanes[key]]);
        }

        chip.updateCycle = chip.isUpdating ? chip.updateCycle : event.cycle;
        chip.isUpdating  = true;
        chip.lastCycle   = event.cycle;

        chip.registers.values[event.reg % SoundLogGrouper::kRegisters] = event.value;
        chip.registers.known                                          |= (uint16_t) (1u << (event.reg % SoundLogGrouper::kRegisters));
    }

    AddSpeaker (sounds.GetSpeaker().GetRuns(), entries, first, last, outLanes[0]);

    for (std::pair<const ChipKey, Chip> & each : states)
    {
        EndUpdate (each.second, first, &outLanes[lanes[each.first]]);

        for (int channel = 0; channel < kChannels; channel++)
        {
            AddSound (each.second.channels[channel], first, last, outLanes[lanes[each.first] + channel]);
        }
    }
}
