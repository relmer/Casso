#pragma once

#include "Pch.h"

#include "Ui/Debugger/Panes/LogGrouper.h"
#include "Ui/Debugger/Panes/ToggleRuns.h"





////////////////////////////////////////////////////////////////////////////////
//
//  SoundLogGrouper
//
//  The sound log's entries as sounds: the speaker's toggles as tones, and the
//  writes a program makes to one 6522 at a time, with the AY-3-8910 registers
//  they set, as the notes and volumes that come of them.
//
//  The speech chips' registers are here for the graph; each write to one is a
//  row.
//
//  A tone's period is in two registers, so a write of one has a note only once
//  the log has a write of the other.
//
//  UI thread only.
//
////////////////////////////////////////////////////////////////////////////////

class SoundLogGrouper : public LogGrouper<IoEvent>
{
public:
    static constexpr int  kRegisters = 16;

    using ChipKey = std::pair<Byte, Byte>;     // the slot and the chip

    struct Registers
    {
        std::array<Byte, kRegisters>  values  = {};
        uint16_t                      known   = 0;
        uint16_t                      written = 0;     // since the update began
    };

    void  AddGroupCells (const Rows & rows, size_t first, Cells & out) const override;

    //  Whether a 6522's row has writes to its AY-3-8910 under it.
    bool  HasAyWrites   (size_t first) const;

    //  The speaker's sounds; the AY-3-8910s written to; and one's registers
    //  after its last update that begins before a row, or null for none since
    //  a reset.
    const ToggleRuns                  & GetSpeaker    () const { return m_speaker; }
    std::vector<ChipKey>                GetAyChips    () const;
    const Registers                   * FindRegisters (ChipKey chip, size_t row) const;

    //  The speech chips written to, and one's registers after its last write
    //  before a row, or null for none since a reset.
    std::vector<ChipKey>                GetSpeechChips () const;
    const Registers                   * FindSpeech     (ChipKey chip, size_t row) const;

protected:
    void    Restart   () override;
    void    EndGroups (bool isUnknown) override;
    size_t  FindGroup (const Rows & rows, size_t index) override;

private:
    static constexpr uint64_t  kMaxGap     = 2'000;      // cycles between writes of one update
    static constexpr uint64_t  kMaxLength  = 17'030;     // a frame, so a player's updates are apart

    struct Chip
    {
        Registers  registers;
        size_t     first      = kNone;
        uint64_t   firstCycle = 0;
        uint64_t   lastCycle  = 0;
    };

    static std::string  FormatUpdate (const Registers & registers);
    static std::string  FormatMixer  (Byte mixer);

    size_t  FindUpdate (const IoEvent & event, size_t index);
    void    AddSpeech  (const IoEvent & event, size_t index);
    bool    IsReset    (size_t from, size_t to) const;

    ToggleRuns                    m_speaker;
    std::map<ChipKey, Chip>       m_chips;
    std::map<size_t, Registers>   m_updates;     // each update's registers, by its first row

    //  Each speech chip's registers after each write, by the write's row.
    std::map<ChipKey, std::map<size_t, Registers>>  m_speech;

    //  Each chip's updates' first rows, and the rows after each reset.
    std::map<ChipKey, std::vector<size_t>>  m_chipUpdates;
    std::vector<size_t>                     m_resets;
    size_t                                  m_lastRow = 0;
};
