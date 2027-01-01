#include "Pch.h"

#include "Debugger/AccessHeatMap.h"
#include "OpcodeTable.h"





////////////////////////////////////////////////////////////////////////////////
//
//  AccessHeatMap::Start
//
//  A map already on keeps its heat, unless the bank map now has a different
//  number of spaces; the instruction set is taken again, since a machine
//  switch may have brought another CPU. A machine without numbered banks has
//  the four spaces every machine has.
//
////////////////////////////////////////////////////////////////////////////////

void AccessHeatMap::Start (const Microcode * instructionSet, uint64_t cycle)
{
    size_t  spaces = kBaseSpaceCount + m_bankMap.GetBankSpaceCount();



    m_instructionSet = instructionSet;

    if (IsOn() && spaces == m_spaceCount)
    {
        return;
    }

    m_spaceCount = spaces;

    m_counts.resize    (GetEntryCount());
    m_heat.resize      (GetEntryCount());
    m_totals.resize    (GetEntryCount());
    m_last.resize      (m_spaceCount * 2 * kAddressCount);    // a write and a read per address
    m_opcodes.resize   ((m_spaceCount + 1) * kAddressCount);  // the Z80's last
    m_isListed.resize  (GetEntryCount());
    m_mostTotal.resize (m_spaceCount);
    m_written.resize   (kWrittenWords);
    m_edited.resize    (kEditedWords);

    Begin (cycle);
}





////////////////////////////////////////////////////////////////////////////////
//
//  AccessHeatMap::Restart
//
//  A map that is on is started again on the tables it has; one that is off
//  is started, as is one whose bank map has a different number of spaces
//  now. A scratch replay starts its map at each part it replays, and
//  in a debug build, freeing and filling the tables again each time took
//  about a third of a replay's time.
//
////////////////////////////////////////////////////////////////////////////////

void AccessHeatMap::Restart (const Microcode * instructionSet, uint64_t cycle)
{
    size_t  spaces = kBaseSpaceCount + m_bankMap.GetBankSpaceCount();



    if (!IsOn() || spaces != m_spaceCount)
    {
        Start (instructionSet, cycle);
        return;
    }

    m_instructionSet = instructionSet;
    Begin (cycle);
}





////////////////////////////////////////////////////////////////////////////////
//
//  AccessHeatMap::Begin
//
//  Every table zero but the written bits. At cycle zero the machine is at
//  power-on and nothing has written its RAM; later, what was written before
//  is not known, so every byte counts as written.
//
////////////////////////////////////////////////////////////////////////////////

void AccessHeatMap::Begin (uint64_t cycle)
{
    static_assert (HeatLastAccess().stamp == 0 && HeatLastAccess().cycle == 0);

    FillBytes (m_counts,    0);
    FillBytes (m_heat,      0);
    FillBytes (m_totals,    0);
    FillBytes (m_last,      0);
    FillBytes (m_opcodes,   0);
    FillBytes (m_isListed,  0);
    FillBytes (m_edited,    0);
    FillBytes (m_mostTotal, 0);
    m_listed.clear();

    m_forgottenFrom = kNoneForgotten;
    m_foldedAt      = cycle;
    m_countFrom     = (m_position != nullptr) ? *m_position : 0;
    m_lastFrom      = m_countFrom;
    m_operandsLeft  = 0;

    m_isStartedClear      = cycle == 0;
    m_isTracking          = m_isStartedClear;
    m_isKeptChanged    = true;
    m_isLastReadUnwritten = false;
    m_isLastReadStop      = false;
    m_tokenRead.reset();

    FillBytes (m_written, m_isStartedClear ? 0 : 0xFF);

    m_lastRead.reset();
    m_instruction.reset();
    m_z80Instruction.reset();
    m_previous.reset();
    m_unwrittenStop.reset();
}





////////////////////////////////////////////////////////////////////////////////
//
//  AccessHeatMap::Stop
//
////////////////////////////////////////////////////////////////////////////////

void AccessHeatMap::Stop()
{
    std::vector<uint32_t>        noCounts;
    std::vector<float>           noHeat;
    std::vector<int64_t>         noTotals;
    std::vector<HeatLastAccess>  noLast;
    std::vector<uint64_t>        noWritten;
    std::vector<uint64_t>        noEdited;
    std::vector<Byte>            noOpcodes;
    std::vector<uint32_t>        noListed;
    std::vector<Byte>            noIsListed;



    m_counts.swap  (noCounts);
    m_heat.swap    (noHeat);
    m_totals.swap  (noTotals);
    m_last.swap    (noLast);
    m_written.swap (noWritten);
    m_edited.swap  (noEdited);
    m_opcodes.swap (noOpcodes);
    m_listed.swap  (noListed);
    m_isListed.swap (noIsListed);

    m_mostTotal.clear();

    m_forgottenFrom  = kNoneForgotten;
    m_instructionSet = nullptr;
    m_operandsLeft   = 0;
    m_isTracking     = false;

    m_lastRead.reset();
    m_instruction.reset();
    m_z80Instruction.reset();
    m_previous.reset();
    m_unwrittenStop.reset();
}





////////////////////////////////////////////////////////////////////////////////
//
//  AccessHeatMap::Fold
//
//  The heat fades by the fade per frame for each frame of cycles since the
//  last fold, then takes the counts, which the totals take too. A cycle count
//  that went backward, as a rewind makes it, fades nothing.
//
//  Only the listed entries have heat or counts, so only they are visited,
//  and one gone cold leaves the list. A fold of all 1.3 million entries took
//  tens of milliseconds in a debug build, on the thread that runs the
//  machine, at every snapshot.
//
////////////////////////////////////////////////////////////////////////////////

void AccessHeatMap::Fold (uint64_t cycle)
{
    double  frames = 0.0;
    float   fade   = 1.0f;
    size_t  kept   = 0;



    if (!IsOn())
    {
        return;
    }

    if (cycle > m_foldedAt)
    {
        frames = (double) (cycle - m_foldedAt) / (double) kCyclesPerFrame;
    }

    fade       = (float) std::pow (m_fadePerFrame, frames);
    m_foldedAt = cycle;

    for (uint32_t i : m_listed)
    {
        float  heat = m_heat[i] * fade + (float) m_counts[i];



        m_heat[i]    = (heat < kColdHeat) ? 0.0f : heat;
        m_totals[i] += m_counts[i];
        m_counts[i]  = 0;

        RaiseMostTotal (i);

        if (m_heat[i] == 0.0f)
        {
            m_isListed[i] = 0;
            continue;
        }

        m_listed[kept++] = i;
    }

    m_listed.resize (kept);
}





////////////////////////////////////////////////////////////////////////////////
//
//  AccessHeatMap::Reset
//
//  The last accesses stay as they are, since history keeps them as they
//  change, and are shown only from here on.
//
////////////////////////////////////////////////////////////////////////////////

void AccessHeatMap::Reset()
{
    FillBytes (m_counts,  0);
    FillBytes (m_heat,    0);
    FillBytes (m_totals,  0);
    FillBytes (m_opcodes, 0);

    ClearListed();
    FillBytes (m_mostTotal, 0);

    m_lastFrom      = (m_position != nullptr) ? *m_position : 0;
    m_isKeptChanged = true;
}





////////////////////////////////////////////////////////////////////////////////
//
//  AccessHeatMap::Bump
//
//  An entry's first count since it went cold lists it for the next fold.
//
////////////////////////////////////////////////////////////////////////////////

void AccessHeatMap::Bump (size_t entry)
{
    m_counts[entry]++;

    if (m_isListed[entry] == 0)
    {
        m_isListed[entry] = 1;
        m_listed.push_back ((uint32_t) entry);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  AccessHeatMap::ClearListed
//
//  For when no entry has heat or counts left.
//
////////////////////////////////////////////////////////////////////////////////

void AccessHeatMap::ClearListed()
{
    for (uint32_t i : m_listed)
    {
        m_isListed[i] = 0;
    }

    m_listed.clear();
}





////////////////////////////////////////////////////////////////////////////////
//
//  AccessHeatMap::GetTotalsNow
//
////////////////////////////////////////////////////////////////////////////////

void AccessHeatMap::GetTotalsNow (std::vector<int64_t> & outTotals) const
{
    const int64_t   * totals = m_totals.data();
    const uint32_t  * counts = m_counts.data();
    int64_t         * out    = nullptr;
    size_t            count  = m_totals.size();



    outTotals.resize (count);
    out = outTotals.data();

    //  Through pointers, since this runs over every entry at every keyframe
    //  and a debug build checks each subscript.
    for (size_t i = 0; i < count; i++)
    {
        out[i] = totals[i] + counts[i];
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  AccessHeatMap::SetTotals
//
//  The machine was put back where these were the totals, so the counts made
//  since the last fold belong to positions it no longer stands after, and
//  go; so does what the last read left owed, and the instruction running.
//
////////////////////////////////////////////////////////////////////////////////

void AccessHeatMap::SetTotals (const std::vector<int64_t> & totals)
{
    bool  isSameSize = totals.size() == m_totals.size();



    if (!IsOn() || !isSameSize)
    {
        return;
    }

    m_totals = totals;

    std::ranges::fill (m_counts, 0u);

    m_lastRead.reset();
    m_instruction.reset();
    m_z80Instruction.reset();
    m_operandsLeft = 0;

    FindMostTotal();
}





////////////////////////////////////////////////////////////////////////////////
//
//  AccessHeatMap::GetLastAccess
//
//  A record from before the position the map was started or reset at is
//  none. One from at or after the machine's position is of the future the
//  machine has been back from, and the access before here is not known.
//
////////////////////////////////////////////////////////////////////////////////

HeatAccessState AccessHeatMap::GetLastAccess (
    HeatSpace          space,
    bool               isWrite,
    Word               address,
    HeatLastAccess   & outAccess) const
{
    HeatLastAccess  access;



    outAccess = HeatLastAccess();

    if (!HasSpace (space))
    {
        return HeatAccessState::None;
    }

    access = m_last[GetLastIndex (space, isWrite, address)];

    if (access.IsForgotten())
    {
        return HeatAccessState::Unknown;
    }

    if (access.IsNone() || access.GetPosition() < m_lastFrom)
    {
        return HeatAccessState::None;
    }

    if (m_position != nullptr && access.GetPosition() >= *m_position)
    {
        return HeatAccessState::Unknown;
    }

    outAccess = access;
    return HeatAccessState::Found;
}





////////////////////////////////////////////////////////////////////////////////
//
//  AccessHeatMap::ForgetAccessesFrom
//
////////////////////////////////////////////////////////////////////////////////

void AccessHeatMap::ForgetAccessesFrom (uint64_t position)
{
    //  History cut one keyframe at a time cuts the map once per keyframe, at
    //  or after the last cut, with no access stored between. No entry is at
    //  or past the cut then, so the walk of every entry is skipped.
    if (position >= m_forgottenFrom)
    {
        return;
    }

    for (HeatLastAccess & access : m_last)
    {
        if (!access.IsNone() && !access.IsForgotten() && access.GetPosition() >= position)
        {
            access.stamp = HeatLastAccess::kForgotten;
        }
    }

    m_forgottenFrom = position;
}





////////////////////////////////////////////////////////////////////////////////
//
//  AccessHeatMap::ClearHeat
//
//  After a move through history: the counts the move's replay made are the
//  totals' to keep, while the heat starts over as of cycle, to be rebuilt.
//
////////////////////////////////////////////////////////////////////////////////

void AccessHeatMap::ClearHeat (uint64_t cycle)
{
    if (!IsOn())
    {
        return;
    }

    for (uint32_t i : m_listed)
    {
        m_totals[i] += m_counts[i];
        m_counts[i]  = 0;
        m_heat[i]    = 0.0f;
    }

    ClearListed();

    m_foldedAt = cycle;

    FindMostTotal();
}





////////////////////////////////////////////////////////////////////////////////
//
//  AccessHeatMap::MergeHeat
//
//  Heat built as of cycle, faded by the frames from there to the last fold,
//  joins what the map has gathered since; fading is linear, so the sum is
//  what one map would hold. Heat from a cycle after the last fold is added
//  as it is.
//
////////////////////////////////////////////////////////////////////////////////

void AccessHeatMap::MergeHeat (
    const std::vector<float>  & heat,
    uint64_t                    cycle)
{
    bool    isSameSize = heat.size() == m_heat.size();
    double  frames     = 0.0;
    float   fade       = 1.0f;
    float   merged     = 0.0f;



    if (!IsOn() || !isSameSize)
    {
        return;
    }

    if (m_foldedAt > cycle)
    {
        frames = (double) (m_foldedAt - cycle) / (double) kCyclesPerFrame;
    }

    fade = (float) std::pow (m_fadePerFrame, frames);

    for (size_t i = 0; i < m_heat.size(); i++)
    {
        merged    = m_heat[i] + heat[i] * fade;
        m_heat[i] = (merged < kColdHeat) ? 0.0f : merged;

        if (m_heat[i] != 0.0f && m_isListed[i] == 0)
        {
            m_isListed[i] = 1;
            m_listed.push_back ((uint32_t) i);
        }
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  AccessHeatMap::FindMostTotal
//
////////////////////////////////////////////////////////////////////////////////

void AccessHeatMap::FindMostTotal()
{
    FillBytes (m_mostTotal, 0);

    for (size_t i = 0; i < m_totals.size(); i++)
    {
        RaiseMostTotal (i);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  AccessHeatMap::RaiseMostTotal
//
//  A Premium SoftCard IIe's text page is in the Rom space and isn't ROM.
//
////////////////////////////////////////////////////////////////////////////////

void AccessHeatMap::RaiseMostTotal (size_t entry)
{
    size_t  space        = entry / kSpaceEntryCount;
    bool    isCardMemory = space == (size_t) HeatSpace::Rom && entry % kAddressCount < HeatBankMap::kRomFirst;



    if (!isCardMemory)
    {
        m_mostTotal[space] = std::max (m_mostTotal[space], (uint64_t) std::max<int64_t> (m_totals[entry], 0));
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  AccessHeatMap::SetFadeSeconds
//
////////////////////////////////////////////////////////////////////////////////

void AccessHeatMap::SetFadeSeconds (double seconds)
{
    m_fadeSeconds  = seconds;
    m_fadePerFrame = MakeFadePerFrame (seconds);
}





////////////////////////////////////////////////////////////////////////////////
//
//  AccessHeatMap::MakeFadePerFrame
//
//  What one frame leaves of the heat, such that a single access, a heat of
//  1, falls below kColdHeat after `seconds` of frames.
//
////////////////////////////////////////////////////////////////////////////////

double AccessHeatMap::MakeFadePerFrame (double seconds)
{
    constexpr double  kShortest = 0.1;
    double            frames    = std::max (seconds, kShortest) * kCyclesPerSecond / (double) kCyclesPerFrame;



    return std::pow ((double) kColdHeat, 1.0 / frames);
}





////////////////////////////////////////////////////////////////////////////////
//
//  AccessHeatMap::GetRate
//
//  An address touched n times every frame settles at a heat of n over what
//  each frame lets fade, so that much of the heat stands for n a frame.
//
////////////////////////////////////////////////////////////////////////////////

double AccessHeatMap::GetRate (HeatSpace space, HeatKind kind, Word address) const
{
    return (double) GetHeat (space, kind, address) * GetRatePerHeat();
}





////////////////////////////////////////////////////////////////////////////////
//
//  AccessHeatMap::GetHeat
//
////////////////////////////////////////////////////////////////////////////////

float AccessHeatMap::GetHeat (HeatSpace space, HeatKind kind, Word address) const
{
    return HasSpace (space) ? m_heat[GetIndex (space, kind, address)] : 0.0f;
}





////////////////////////////////////////////////////////////////////////////////
//
//  AccessHeatMap::GetTotal
//
////////////////////////////////////////////////////////////////////////////////

uint64_t AccessHeatMap::GetTotal (HeatSpace space, HeatKind kind, Word address) const
{
    return HasSpace (space) ? (uint64_t) std::max<int64_t> (m_totals[GetIndex (space, kind, address)], 0) : 0;
}





////////////////////////////////////////////////////////////////////////////////
//
//  AccessHeatMap::CopyTotals
//
//  The totals GetTotal returns for a run of addresses in one space, each no
//  higher than UINT32_MAX.
//
////////////////////////////////////////////////////////////////////////////////

void AccessHeatMap::CopyTotals (HeatSpace space, HeatKind kind, Word first, std::span<uint32_t> totals) const
{
    const int64_t  * from  = nullptr;
    uint32_t       * to    = totals.data();
    size_t           count = std::min<size_t> (totals.size(), (size_t) kAddressCount - first);



    std::ranges::fill (totals, 0u);

    if (!HasSpace (space))
    {
        return;
    }

    from = m_totals.data() + GetIndex (space, kind, first);

    for (size_t at = 0; at < count; at++)
    {
        to[at] = (from[at] <= 0) ? 0u : (from[at] >= (int64_t) UINT32_MAX) ? UINT32_MAX : (uint32_t) from[at];
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  AccessHeatMap::GetLevels
//
//  One level per address for one kind, of the rate its heat stands for;
//  empty while the map is off.
//
////////////////////////////////////////////////////////////////////////////////

void AccessHeatMap::GetLevels (HeatSpace space, HeatKind kind, std::vector<Byte> & levels) const
{
    size_t  first   = GetIndex (space, kind, 0);
    double  perHeat = GetRatePerHeat();



    levels.clear();

    if (!HasSpace (space))
    {
        return;
    }

    levels.assign (kAddressCount, 0);

    //  Only a listed entry has heat.
    for (uint32_t i : m_listed)
    {
        if (i >= first && i < first + kAddressCount)
        {
            levels[i - first] = ToLevel ((double) m_heat[i] * perHeat, kHottestPerSecond);
        }
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  AccessHeatMap::GetTotalLevels
//
////////////////////////////////////////////////////////////////////////////////

void AccessHeatMap::GetTotalLevels (HeatSpace space, HeatKind kind, std::vector<Byte> & levels) const
{
    size_t  first = GetIndex (space, kind, 0);
    double  top   = (double) GetMostTotal (space);



    levels.clear();

    if (!HasSpace (space))
    {
        return;
    }

    levels.resize (kAddressCount);

    for (size_t address = 0; address < kAddressCount; address++)
    {
        levels[address] = ToLevel ((double) std::max<int64_t> (m_totals[first + address], 0), top);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  AccessHeatMap::ToLevel
//
//  Logarithmic, so one touch and a tight loop's millions both show, and a
//  few busy loops do not wash out everything else: any value above zero is
//  at least 1, and `top` or more is 255.
//
////////////////////////////////////////////////////////////////////////////////

Byte AccessHeatMap::ToLevel (double value, double top)
{
    constexpr double  kTop   = 255.0;
    double            scaled = kTop;



    if (value <= 0.0)
    {
        return 0;
    }

    if (top > value)
    {
        scaled = kTop * std::log1p (value) / std::log1p (top);
    }

    return (Byte) std::clamp (std::lround (scaled), 1L, (long) kTop);
}





////////////////////////////////////////////////////////////////////////////////
//
//  AccessHeatMap::Count
//
//  One access of a kind, at the address the CPU used and where the bank map
//  says it landed.
//
////////////////////////////////////////////////////////////////////////////////

AccessHeatMap::Landing AccessHeatMap::Count (
    HeatKind  kind,
    Word      address,
    bool      isWrite)
{
    Landing       landing;
    HeatLocation  location;



    landing.cpu = GetIndex (kind, address);
    Bump (landing.cpu);

    landing.hasBank = m_bankMap.TryResolve (address, isWrite, location);

    if (landing.hasBank)
    {
        SetBank (kind, location, landing);
    }

    return landing;
}





////////////////////////////////////////////////////////////////////////////////
//
//  AccessHeatMap::SetBank
//
////////////////////////////////////////////////////////////////////////////////

void AccessHeatMap::SetBank (HeatKind kind, const HeatLocation & location, Landing & landing)
{
    landing.hasBank = true;
    landing.space   = location.space;
    landing.index   = location.index;
    landing.bank    = GetIndex (location.space, kind, location.index);

    Bump (landing.bank);
}





////////////////////////////////////////////////////////////////////////////////
//
//  AccessHeatMap::CountZ80
//
////////////////////////////////////////////////////////////////////////////////

AccessHeatMap::Landing AccessHeatMap::CountZ80 (HeatKind kind, const HeatLocation & location, bool isWrite)
{
    Landing  landing;



    if (location.space == HeatSpace::Cpu)
    {
        return Count (kind, location.index, isWrite);
    }

    landing.hasCpu = false;
    SetBank (kind, location, landing);

    return landing;
}





////////////////////////////////////////////////////////////////////////////////
//
//  AccessHeatMap::RecordLast
//
//  The instruction running as the last to write or read the address, where
//  the CPU addressed it and where it landed, unless a record there is from
//  later on, as when the past is replayed. Nothing before the first fetch is
//  known to be any instruction's.
//
////////////////////////////////////////////////////////////////////////////////

void AccessHeatMap::RecordLast (
    bool                                    isWrite,
    Word                                    address,
    const Landing                         & landing,
    const std::optional<HeatLastAccess>   & instruction)
{
    if (!instruction.has_value())
    {
        return;
    }

    m_forgottenFrom = kNoneForgotten;

    if (landing.hasCpu)
    {
        SetLast (m_last[GetLastIndex (HeatSpace::Cpu, isWrite, address)], *instruction);
    }

    if (landing.hasBank)
    {
        SetLast (m_last[GetLastIndex (landing.space, isWrite, landing.index)], *instruction);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  AccessHeatMap::SetLast
//
////////////////////////////////////////////////////////////////////////////////

void AccessHeatMap::SetLast (HeatLastAccess & last, const HeatLastAccess & instruction)
{
    if (last.stamp <= instruction.stamp || last.IsForgotten())
    {
        last = instruction;
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  AccessHeatMap::MarkOpcode
//
//  An opcode fetched, where the CPU addressed it and where it landed.
//
////////////////////////////////////////////////////////////////////////////////

void AccessHeatMap::MarkOpcode (
    Word              pc,
    const Landing   & landing)
{
    size_t  bank = (size_t) landing.space * kAddressCount + landing.index;



    if (m_opcodes[pc] == 0 || (landing.hasBank && m_opcodes[bank] == 0))
    {
        m_isKeptChanged = true;
    }

    m_opcodes[pc] = 1;

    if (landing.hasBank)
    {
        m_opcodes[bank] = 1;
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  AccessHeatMap::GetOpcodeMarks
//
////////////////////////////////////////////////////////////////////////////////

void AccessHeatMap::GetOpcodeMarks (HeatSpace space, std::vector<Byte> & marks) const
{
    size_t  first = (size_t) space * kAddressCount;



    marks.clear();

    if (!IsOn() || m_opcodes.size() < first + kAddressCount)
    {
        return;
    }

    marks.assign (m_opcodes.begin() + (ptrdiff_t) first, m_opcodes.begin() + (ptrdiff_t) (first + kAddressCount));
}





////////////////////////////////////////////////////////////////////////////////
//
//  AccessHeatMap::OnWatchedAccess
//
//  The operand bytes the last fetch is still owed are executed, not read; any
//  other read ends them, since the CPU fetches them before anything else.
//  A read may be the next opcode's, which its fetch then takes back, so the
//  last reads it replaces are kept until then.
//
////////////////////////////////////////////////////////////////////////////////

void AccessHeatMap::OnWatchedAccess (Word address, Byte value, BusAccess access, std::optional<Byte> previous)
{
    (void) previous;

    if (!IsOn() || !IsCounting())
    {
        return;
    }

    //  CHRGET's LDA has TXTPTR as its operand, so the operand bytes count.
    NoteTextPointer (address, value);

    if (access == BusAccess::Write)
    {
        OnWrite (address, value);
        return;
    }

    if (m_operandsLeft > 0 && address == m_nextOperand)
    {
        m_nextOperand++;
        m_operandsLeft--;
        return;
    }

    OnRead (address, value);
}





////////////////////////////////////////////////////////////////////////////////
//
//  AccessHeatMap::OnWrite
//
//  A write, a change too when the byte it replaced, read just before, held
//  something else or could not be read. The byte it lands on is written
//  from here on. A store reads its target before it writes it, except at an
//  absolute address; that read is the bus's, not the program's, so it is
//  taken back when the store writes the address.
//
////////////////////////////////////////////////////////////////////////////////

void AccessHeatMap::OnWrite (Word address, Byte value)
{
    Landing  landing;
    bool     isChange = true;



    if (m_isStore && m_lastRead == address)
    {
        TakeBackLastRead (address);
    }

    m_lastRead.reset();

    m_operandsLeft = 0;
    landing        = Count (HeatKind::Write, address, true);
    isChange       = !m_previous.has_value() || m_previousAt != address || *m_previous != value;

    m_previous.reset();

    if (isChange)
    {
        CountAlso (HeatKind::ChangedWrite, address, landing);
    }

    SetWritten (landing);
    RecordLast (true, address, landing, m_instruction);
}





////////////////////////////////////////////////////////////////////////////////
//
//  AccessHeatMap::OnRead
//
//  A read as data, unless the fetch that follows takes it back as the
//  opcode. One of RAM nothing has written, and the debugger has not edited,
//  is a read before written too, and,
//  with the break armed and no stop held, outside the ranges left out, the
//  stop.
//
////////////////////////////////////////////////////////////////////////////////

void AccessHeatMap::OnRead (Word address, Byte value)
{
    m_operandsLeft        = 0;
    m_lastRead            = address;
    m_lastReadLanding     = Count (HeatKind::Read, address, false);
    m_lastReadWasCpu      = m_last[GetLastIndex (HeatSpace::Cpu, false, address)];
    m_isLastReadUnwritten = IsUnwritten (m_lastReadLanding);
    m_isLastReadStop      = false;

    if (m_lastReadLanding.hasBank)
    {
        m_lastReadWasBank = m_last[GetLastIndex (m_lastReadLanding.space, false, m_lastReadLanding.index)];
    }

    if (address == m_txtPtr)
    {
        m_tokenRead    = address;
        m_tokenLanding = m_lastReadLanding;
    }

    if (m_isLastReadUnwritten)
    {
        CountAlso (HeatKind::UnwrittenRead, address, m_lastReadLanding);
    }

    if (m_isLastReadUnwritten && m_isBreakArmed && !m_unwrittenStop.has_value() && !IsUnwrittenIgnored (address))
    {
        m_unwrittenStop  = HeatUnwrittenRead { address, value, m_instruction.has_value() ? m_instruction->GetPc() : (Word) 0 };
        m_isLastReadStop = true;
    }

    RecordLast (false, address, m_lastReadLanding, m_instruction);
}





////////////////////////////////////////////////////////////////////////////////
//
//  AccessHeatMap::IsUnwritten
//
//  Whether an access landed in RAM that neither a processor nor the debugger
//  has written.
//
////////////////////////////////////////////////////////////////////////////////

bool AccessHeatMap::IsUnwritten (const Landing & landing) const
{
    size_t  bit    = 0;
    size_t  edited = 0;



    return TryGetWrittenBit (landing, bit) && !IsBitSet (m_written, bit) &&
           TryGetEditedBit (landing.space, landing.index, edited) && !IsBitSet (m_edited, edited);
}





////////////////////////////////////////////////////////////////////////////////
//
//  AccessHeatMap::SetWritten
//
////////////////////////////////////////////////////////////////////////////////

void AccessHeatMap::SetWritten (const Landing & landing)
{
    size_t  bit = 0;



    if (TryGetWrittenBit (landing, bit) && !IsBitSet (m_written, bit))
    {
        SetBit (m_written, bit);

        m_isKeptChanged = true;
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  AccessHeatMap::OnBeforeWrite
//
////////////////////////////////////////////////////////////////////////////////

void AccessHeatMap::OnBeforeWrite (Word address)
{
    const Byte  * cell = nullptr;



    m_previous.reset();

    if (!IsOn() || !IsCounting())
    {
        return;
    }

    cell = m_bankMap.GetCell (address, true);

    if (cell != nullptr)
    {
        m_previous   = *cell;
        m_previousAt = address;
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  AccessHeatMap::OnPowerCycle
//
//  RAM holds the power-on pattern again, which nothing wrote and the
//  debugger edited none of, so every bit clears and from here the map knows which bytes are written. Before the
//  map counts, as in a replay of the past, a power cycle is no more its
//  business than any access.
//
////////////////////////////////////////////////////////////////////////////////

void AccessHeatMap::OnPowerCycle()
{
    if (!IsOn() || !IsCounting())
    {
        return;
    }

    m_written.assign (kWrittenWords, 0);
    m_edited.assign  (kEditedWords, 0);

    m_isTracking    = true;
    m_isKeptChanged = true;
}





////////////////////////////////////////////////////////////////////////////////
//
//  AccessHeatMap::NoteTextPointer
//
//  Every read through TXTPTR reads TXTPTR first, and every change to it is
//  a write, so the last bytes read from it or written to it are its value.
//
////////////////////////////////////////////////////////////////////////////////

void AccessHeatMap::NoteTextPointer (Word address, Byte value)
{
    if (address == kTxtPtr)
    {
        m_txtPtr = (Word) ((m_txtPtr & 0xFF00) | value);
    }
    else if (address == kTxtPtr + 1)
    {
        m_txtPtr = (Word) ((m_txtPtr & 0x00FF) | (value << 8));
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  AccessHeatMap::CountAlso
//
//  A second kind for an access already counted, where the CPU addressed it
//  and where it landed.
//
////////////////////////////////////////////////////////////////////////////////

void AccessHeatMap::CountAlso (
    HeatKind          kind,
    Word              address,
    const Landing   & landing)
{
    if (landing.hasCpu)
    {
        Bump (GetIndex (kind, address));
    }

    if (landing.hasBank)
    {
        Bump (GetIndex (landing.space, kind, landing.index));
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  AccessHeatMap::UncountAlso
//
////////////////////////////////////////////////////////////////////////////////

void AccessHeatMap::UncountAlso (
    HeatKind          kind,
    Word              address,
    const Landing   & landing)
{
    size_t  cpu  = GetIndex (kind, address);
    size_t  bank = landing.hasBank ? GetIndex (landing.space, kind, landing.index) : 0;



    if (m_counts[cpu] > 0)
    {
        m_counts[cpu]--;
    }

    if (landing.hasBank && m_counts[bank] > 0)
    {
        m_counts[bank]--;
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  AccessHeatMap::TryGetWrittenBit
//
//  Main RAM's bits come first, then aux RAM's; anything else has none.
//
////////////////////////////////////////////////////////////////////////////////

bool AccessHeatMap::TryGetWrittenBit (
    const Landing   & landing,
    size_t          & outBit)
{
    if (!landing.hasBank || (landing.space != HeatSpace::Main && landing.space != HeatSpace::Aux))
    {
        return false;
    }

    outBit = ((landing.space == HeatSpace::Aux) ? kAddressCount : 0) + landing.index;
    return true;
}





////////////////////////////////////////////////////////////////////////////////
//
//  AccessHeatMap::IsWritten
//
//  Anything but RAM, and anything while the map is off, counts as written.
//
////////////////////////////////////////////////////////////////////////////////

bool AccessHeatMap::IsWritten (HeatSpace space, Word index) const
{
    Landing  landing;
    size_t   bit     = 0;



    landing.hasBank = true;
    landing.space   = space;
    landing.index   = index;

    if (!IsOn() || !TryGetWrittenBit (landing, bit))
    {
        return true;
    }

    return IsBitSet (m_written, bit);
}





////////////////////////////////////////////////////////////////////////////////
//
//  AccessHeatMap::NoteHostWrite
//
//  The debugger put a value there on purpose: no guest wrote it, so nothing
//  is counted or written, but a read of it is no read of whatever power-on
//  left, and the tip can say who put it there.
//
////////////////////////////////////////////////////////////////////////////////

void AccessHeatMap::NoteHostWrite (Word address)
{
    HeatLocation  location;
    size_t        bit      = 0;



    if (!IsOn())
    {
        return;
    }

    if (TryGetEditedBit (HeatSpace::Cpu, address, bit) && !IsBitSet (m_edited, bit))
    {
        SetBit (m_edited, bit);

        m_isKeptChanged = true;
    }

    if (m_bankMap.TryResolve (address, true, location) && TryGetEditedBit (location.space, location.index, bit) && !IsBitSet (m_edited, bit))
    {
        SetBit (m_edited, bit);

        m_isKeptChanged = true;
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  AccessHeatMap::TryGetEditedBit
//
//  The CPU's space first, then main RAM's, then aux RAM's; ROM has none.
//
////////////////////////////////////////////////////////////////////////////////

bool AccessHeatMap::TryGetEditedBit (
    HeatSpace   space,
    Word        index,
    size_t    & outBit)
{
    switch (space)
    {
    case HeatSpace::Cpu:  outBit = index;                     return true;
    case HeatSpace::Main: outBit = kAddressCount + index;     return true;
    case HeatSpace::Aux:  outBit = 2 * kAddressCount + index; return true;
    default:                                                  return false;
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  AccessHeatMap::IsEdited
//
////////////////////////////////////////////////////////////////////////////////

bool AccessHeatMap::IsEdited (HeatSpace space, Word index) const
{
    size_t  bit = 0;



    return IsOn() && TryGetEditedBit (space, index, bit) && IsBitSet (m_edited, bit);
}





////////////////////////////////////////////////////////////////////////////////
//
//  AccessHeatMap::GetZ80OpcodeMarks
//
////////////////////////////////////////////////////////////////////////////////

void AccessHeatMap::GetZ80OpcodeMarks (std::vector<Byte> & marks) const
{
    marks.clear();

    if (IsOn())
    {
        marks.assign (m_opcodes.begin() + (ptrdiff_t) (m_spaceCount * kAddressCount), m_opcodes.end());
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  AccessHeatMap::GetEditedMarks
//
////////////////////////////////////////////////////////////////////////////////

void AccessHeatMap::GetEditedMarks (HeatSpace space, std::vector<Byte> & marks) const
{
    size_t  bit = 0;



    marks.clear();

    if (!IsOn())
    {
        return;
    }

    marks.assign (kAddressCount, 0);

    for (size_t address = 0; address < kAddressCount; address++)
    {
        if (TryGetEditedBit (space, (Word) address, bit) && IsBitSet (m_edited, bit))
        {
            marks[address] = 1;
        }
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  AccessHeatMap::GetKeptBits
//
//  The written bits, the edited bits, then a bit for each opcode mark.
//
////////////////////////////////////////////////////////////////////////////////

void AccessHeatMap::GetKeptBits (std::vector<uint64_t> & outBits) const
{
    outBits.assign (GetKeptWordCount(), 0);

    if (!IsOn())
    {
        return;
    }

    std::ranges::copy (m_written, outBits.begin());
    std::ranges::copy (m_edited,  outBits.begin() + (ptrdiff_t) kWrittenWords);

    for (size_t mark = 0; mark < m_opcodes.size(); mark++)
    {
        if (m_opcodes[mark] != 0)
        {
            SetBit (outBits, (kWrittenWords + kEditedWords) * kBitsPerWord + mark);
        }
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  AccessHeatMap::SetKeptBits
//
//  As history kept them at a keyframe now loaded. The map knows what was
//  written from here, unless every written bit is set, which says only that
//  nothing was known.
//
////////////////////////////////////////////////////////////////////////////////

void AccessHeatMap::SetKeptBits (const std::vector<uint64_t> & bits)
{
    std::vector<uint64_t>  kept;
    bool                   isSameSize = bits.size() == GetKeptWordCount();



    if (!IsOn())
    {
        return;
    }

    if (isSameSize)
    {
        kept = bits;
    }
    else
    {
        MakeKeptBits (true, kept);
    }

    m_written.assign (kept.begin(),                                   kept.begin() + (ptrdiff_t) kWrittenWords);
    m_edited.assign  (kept.begin() + (ptrdiff_t) kWrittenWords,       kept.begin() + (ptrdiff_t) (kWrittenWords + kEditedWords));

    for (size_t mark = 0; mark < m_opcodes.size(); mark++)
    {
        m_opcodes[mark] = IsBitSet (kept, (kWrittenWords + kEditedWords) * kBitsPerWord + mark) ? 1 : 0;
    }

    m_isTracking    = std::ranges::any_of (m_written, [] (uint64_t word) { return word != UINT64_MAX; });
    m_isKeptChanged = true;
}





////////////////////////////////////////////////////////////////////////////////
//
//  AccessHeatMap::TakeKeptChange
//
//  Whether the bits changed since this was last asked; asking clears it.
//
////////////////////////////////////////////////////////////////////////////////

bool AccessHeatMap::TakeKeptChange()
{
    bool  isChanged = m_isKeptChanged;



    m_isKeptChanged = false;
    return isChanged;
}





////////////////////////////////////////////////////////////////////////////////
//
//  AccessHeatMap::MakeKeptBits
//
////////////////////////////////////////////////////////////////////////////////

void AccessHeatMap::MakeKeptBits (
    bool                     isWritten,
    std::vector<uint64_t>  & outBits) const
{
    outBits.assign (GetKeptWordCount(), 0);

    std::fill (outBits.begin(), outBits.begin() + (ptrdiff_t) kWrittenWords, isWritten ? UINT64_MAX : 0);
}





////////////////////////////////////////////////////////////////////////////////
//
//  AccessHeatMap::TryGetUnwrittenStop
//
////////////////////////////////////////////////////////////////////////////////

bool AccessHeatMap::TryGetUnwrittenStop (HeatUnwrittenRead & outRead) const
{
    if (!m_unwrittenStop.has_value())
    {
        return false;
    }

    outRead = *m_unwrittenStop;
    return true;
}





////////////////////////////////////////////////////////////////////////////////
//
//  AccessHeatMap::SetUnwrittenIgnore
//
////////////////////////////////////////////////////////////////////////////////

void AccessHeatMap::SetUnwrittenIgnore (const std::vector<std::pair<Word, Word>> & spans)
{
    std::ranges::fill (m_ignored, 0ull);

    for (const auto & [first, last] : spans)
    {
        for (size_t address = first; address <= last; address++)
        {
            SetBit (m_ignored, address);
        }
    }

    m_ignoredSpans = spans.size();
}





////////////////////////////////////////////////////////////////////////////////
//
//  AccessHeatMap::IsUnwrittenIgnored
//
////////////////////////////////////////////////////////////////////////////////

bool AccessHeatMap::IsUnwrittenIgnored (Word address) const
{
    return IsBitSet (m_ignored, address);
}





////////////////////////////////////////////////////////////////////////////////
//
//  AccessHeatMap::GetUnwrittenStatus
//
//  The totals and the counts not yet folded, in the CPU's space, of every
//  address not left out.
//
////////////////////////////////////////////////////////////////////////////////

HeatUnwrittenStatus AccessHeatMap::GetUnwrittenStatus() const
{
    HeatUnwrittenStatus  status;
    size_t               first  = GetIndex (HeatKind::UnwrittenRead, 0);
    int64_t              reads  = 0;



    status.isOn         = IsOn();
    status.isTracking   = IsTrackingWrites();
    status.ignoredSpans = m_ignoredSpans;

    if (!IsOn())
    {
        return status;
    }

    for (size_t address = 0; address < kAddressCount; address++)
    {
        reads = m_totals[first + address] + m_counts[first + address];

        if (reads <= 0 || IsUnwrittenIgnored ((Word) address))
        {
            continue;
        }

        status.reads += (uint64_t) reads;
        status.addresses++;
    }

    return status;
}





////////////////////////////////////////////////////////////////////////////////
//
//  AccessHeatMap::OnFetch
//
//  The bus reported the opcode as a read just before; it becomes an execute,
//  as do the operand bytes the instruction takes, which the bus reports next.
//  The read gives back the last reads it took, and the instruction fetched
//  is the one running from here.
//
////////////////////////////////////////////////////////////////////////////////

void AccessHeatMap::OnFetch (Word pc, Byte opcode)
{
    int  length = 1;



    if (!IsOn() || !IsCounting())
    {
        return;
    }

    if (m_instructionSet != nullptr && m_instructionSet[opcode].isLegal)
    {
        length = 1 + (int) OpcodeTable::GetOperandSize (m_instructionSet[opcode].globalAddressingMode);
    }

    if (m_lastRead == pc)
    {
        TakeBackLastRead (pc);
    }

    m_isLastReadUnwritten = false;
    m_isLastReadStop      = false;
    m_isStore             = m_instructionSet != nullptr && IsStore (m_instructionSet[opcode].operation);

    if (pc == kStatementStart && opcode == kJsr && m_tokenRead == m_txtPtr)
    {
        CountAlso (HeatKind::Statement, *m_tokenRead, m_tokenLanding);
    }

    MarkOpcode (pc, Count (HeatKind::Execute, pc, false));

    for (int i = 1; i < length; i++)
    {
        (void) Count (HeatKind::Execute, (Word) (pc + i), false);
    }

    m_instruction  = MakeInstruction (pc, false);
    m_nextOperand  = (Word) (pc + 1);
    m_operandsLeft = length - 1;

    m_lastRead.reset();
}





////////////////////////////////////////////////////////////////////////////////
//
//  AccessHeatMap::MakeInstruction
//
////////////////////////////////////////////////////////////////////////////////

HeatLastAccess AccessHeatMap::MakeInstruction (Word pc, bool isZ80) const
{
    uint64_t  position = (m_position != nullptr) ? *m_position : 0;
    uint64_t  cycle    = ((m_cycles != nullptr) ? *m_cycles : 0) + ((m_cycleBase != nullptr) ? *m_cycleBase : 0);



    return HeatLastAccess::Make (pc, position, cycle, isZ80);
}





////////////////////////////////////////////////////////////////////////////////
//
//  AccessHeatMap::OnZ80Instruction
//
////////////////////////////////////////////////////////////////////////////////

void AccessHeatMap::OnZ80Instruction (Word pc)
{
    size_t  mark = m_spaceCount * kAddressCount + pc;



    if (!IsOn() || !IsCounting())
    {
        return;
    }

    m_z80Instruction = MakeInstruction (pc, true);

    if (m_opcodes[mark] == 0)
    {
        m_opcodes[mark] = 1;
        m_isKeptChanged = true;
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  AccessHeatMap::OnZ80Fetch
//
////////////////////////////////////////////////////////////////////////////////

void AccessHeatMap::OnZ80Fetch (Word address, bool isPremium)
{
    if (IsOn() && IsCounting())
    {
        (void) CountZ80 (HeatKind::Execute, HeatBankMap::GetZ80Location (address, isPremium), false);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  AccessHeatMap::OnZ80Read
//
////////////////////////////////////////////////////////////////////////////////

void AccessHeatMap::OnZ80Read (Word address, bool isPremium)
{
    HeatLocation  location = HeatBankMap::GetZ80Location (address, isPremium);
    Landing       landing;



    if (!IsOn() || !IsCounting())
    {
        return;
    }

    landing = CountZ80 (HeatKind::Read, location, false);

    if (IsUnwritten (landing))
    {
        CountAlso (HeatKind::UnwrittenRead, location.index, landing);
    }

    RecordLast (false, location.index, landing, m_z80Instruction);
}





////////////////////////////////////////////////////////////////////////////////
//
//  AccessHeatMap::OnZ80Write
//
//  On the bus, the byte that a write replaces can be in another bank than the
//  byte that a read returns, so it is read here.
//
////////////////////////////////////////////////////////////////////////////////

void AccessHeatMap::OnZ80Write (Word address, Byte previous, Byte value, bool isPremium)
{
    HeatLocation   location = HeatBankMap::GetZ80Location (address, isPremium);
    const Byte   * cell     = nullptr;
    Landing        landing;



    if (!IsOn() || !IsCounting())
    {
        return;
    }

    cell    = isPremium ? &previous : m_bankMap.GetCell (location.index, true);
    landing = CountZ80 (HeatKind::Write, location, true);

    if (cell == nullptr || *cell != value)
    {
        CountAlso (HeatKind::ChangedWrite, location.index, landing);
    }

    SetWritten (landing);
    RecordLast (true, location.index, landing, m_z80Instruction);
}





////////////////////////////////////////////////////////////////////////////////
//
//  AccessHeatMap::TakeBackLastRead
//
//  The last read was not data: its counts are removed, the instruction that
//  read the address before is its last reader again, and the read before
//  written counted for it, and the stop for that, are removed too.
//
////////////////////////////////////////////////////////////////////////////////

void AccessHeatMap::TakeBackLastRead (Word address)
{
    if (m_counts[m_lastReadLanding.cpu] > 0)
    {
        m_counts[m_lastReadLanding.cpu]--;
        m_last[GetLastIndex (HeatSpace::Cpu, false, address)] = m_lastReadWasCpu;
        m_forgottenFrom = kNoneForgotten;

        if (m_lastReadLanding.hasBank && m_counts[m_lastReadLanding.bank] > 0)
        {
            m_counts[m_lastReadLanding.bank]--;
            m_last[GetLastIndex (m_lastReadLanding.space, false, m_lastReadLanding.index)] = m_lastReadWasBank;
        }

        if (m_isLastReadUnwritten)
        {
            UncountAlso (HeatKind::UnwrittenRead, address, m_lastReadLanding);
        }

        if (m_isLastReadStop)
        {
            m_unwrittenStop.reset();
        }
    }

    m_isLastReadUnwritten = false;
    m_isLastReadStop      = false;
}





////////////////////////////////////////////////////////////////////////////////
//
//  AccessHeatMap::IsStore
//
////////////////////////////////////////////////////////////////////////////////

bool AccessHeatMap::IsStore (Microcode::Operation operation)
{
    return operation == Microcode::Store                ||
           operation == Microcode::StoreZero            ||
           operation == Microcode::StoreAccumulatorAndX ||
           operation == Microcode::StoreAXAndHighByte   ||
           operation == Microcode::StoreXAndHighByte    ||
           operation == Microcode::StoreYAndHighByte    ||
           operation == Microcode::SetSpAndStore;
}





