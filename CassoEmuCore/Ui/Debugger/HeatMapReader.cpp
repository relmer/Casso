#include "Pch.h"

#include "Ui/Debugger/HeatMapReader.h"
#include "Ui/Debugger/InstructionLookup.h"
#include "Ui/Debugger/Panes/HeatMapCellText.h"
#include "Ui/Debugger/MemoryRegionKeys.h"

#include "Debugger/AccessHeatMap.h"
#include "Debugger/DebugSession.h"
#include "Debugger/HeatMapSymbols.h"
#include "Disassembler.h"
#include "Debugger/HeatAccessJump.h"
#include "Debugger/Pascal/PascalAddress.h"
#include "Debugger/Pascal/PascalDebugger.h"
#include "Debugger/Pascal/PascalSegmentTable.h"





//  An address in each of the two banks that an extension byte selects.
static constexpr Word  s_kLowerBank = 0x4000;
static constexpr Word  s_kUpperBank = 0xA000;





////////////////////////////////////////////////////////////////////////////////
//
//  HeatMapReader::BuildHeatMap
//
//  The map is on only while its pane or a heat column is shown: a build with
//  them all hidden turns it off, and a build with one shown turns it on and
//  puts the counts in the snapshot (ReadHeatMap, ReadHeatColumns). The map
//  stays on while BRKUNINIT is, pane or no pane, since a read before written
//  is counted by the map alone.
//
//  A running machine's map is read every kHeatIntervalMs, and the snapshots
//  between hold that reading; reading all 64K addresses at every snapshot
//  took the thread that runs the machine several milliseconds a frame in a
//  debug build. A stopped machine's is read at every build, as is the map
//  after a change of its options or anything the window did. With the mouse
//  over a cell, the cell's last writer and reader go with every snapshot.
//
////////////////////////////////////////////////////////////////////////////////

void HeatMapReader::BuildHeatMap (DebugSession & session, DebuggerViewSnapshot & snapshot, bool isPaused) const
{
    IDebugTarget                                         & target = session.GetTarget();
    const AccessHeatMap                                  * map    = nullptr;
    DebuggerViewSnapshot::HeatMapState                   & state  = snapshot.heatMap;
    uint64_t                                               now    = m_clock();
    std::shared_ptr<DebuggerViewSnapshot::HeatMapState>    read;
    HeatLocation                                           hovered;
    bool                                                   isZ80  = session.GetProcessor() == DebugProcessor::Z80;
    bool                                                   isDue  = isPaused || m_isHeatReadDue || now - m_heatReadAt >= kHeatIntervalMs;



    target.SetHeatMapOn         (m_isHeatMapShown || m_isHeatColumnsShown || session.GetStops().HasUnwrittenBreak());
    target.SetHeatMapFade       ((double) m_heatMapOptions.fadeSeconds);
    target.SetHeatMapCumulative (m_heatMapOptions.cumulative);
    map = target.FoldHeatMap();

    if (map == nullptr || (!m_isHeatMapShown && !m_isHeatColumnsShown))
    {
        m_isHeatReadDue = true;
        return;
    }

    if (m_isHeatColumnsShown && (m_heatColumnsRead == nullptr || isDue))
    {
        m_heatColumnsRead = ReadHeatColumns (*map, HeatMapOptions::Bank::Cpu, false);
    }

    if (!isZ80)
    {
        m_heatColumnsReadZ80 = nullptr;
    }
    else if (m_isHeatColumnsShown && (m_heatColumnsReadZ80 == nullptr || isDue))
    {
        m_heatColumnsReadZ80 = ReadHeatColumns (*map, HeatMapOptions::Bank::Z80, target.HasPremiumZ80());
    }

    if (m_isHeatColumnsShown)
    {
        ReadPascalColumns (session, *map, isPaused, isDue);
        snapshot.heatColumnsPascal = m_heatColumnsReadPascal;
    }

    if (m_isHeatMapShown && (m_heatRead == nullptr || isDue))
    {
        read = std::make_shared<DebuggerViewSnapshot::HeatMapState>();
        ReadHeatMap (session, *map, *read);

        read->serial = ++m_heatSerial;
        m_heatRead   = read;
    }

    if (isDue)
    {
        m_heatReadAt    = now;
        m_isHeatReadDue = false;
    }

    snapshot.heatColumns    = m_isHeatColumnsShown ? m_heatColumnsRead    : nullptr;
    snapshot.heatColumnsZ80 = m_isHeatColumnsShown ? m_heatColumnsReadZ80 : nullptr;

    if (!m_isHeatMapShown)
    {
        return;
    }

    state = *m_heatRead;

    if (!m_heatMapOptions.cumulative)
    {
        state.isRebuilding = target.IsHeatMapRebuilding();
    }

    if (m_heatMapHover.has_value() && HeatMapOptions::IsShown (state.bank, *m_heatMapHover))
    {
        hovered     = HeatMapOptions::GetLocation (state.bank, *m_heatMapHover, state.isPremiumZ80);
        state.hover = std::make_shared<const HeatAccessHover> (HeatAccessHover { *m_heatMapHover,
                                                                                 state.bank,
                                                                                 GetHeatAccess (session, hovered, true),
                                                                                 GetHeatAccess (session, hovered, false) });
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  HeatMapReader::GetPascalBank
//
////////////////////////////////////////////////////////////////////////////////

HeatMapOptions::Bank HeatMapReader::GetPascalBank (const PascalInterpreterInfo & interpreter, const DebugAddress & address)
{
    if (address.GetSpace() == DebugAddressSpace::Bank)
    {
        return HeatMapOptions::MakeNumberedBank (address.GetBank());
    }

    return interpreter.is128K ? HeatMapOptions::Bank::Aux : HeatMapOptions::Bank::Cpu;
}





////////////////////////////////////////////////////////////////////////////////
//
//  HeatMapReader::ReadPascalColumns
//
//  The banks are the ones with segments at the last stop, since the segments aren't
//  looked up while the machine runs. On the Apple ///, an extension byte selects
//  two banks, and a segment can go from one into the other.
//
////////////////////////////////////////////////////////////////////////////////

void HeatMapReader::ReadPascalColumns (DebugSession & session, const AccessHeatMap & map, bool isPaused, bool isDue) const
{
    PascalMachine                  & machine = session.GetPascal().GetMachine();
    std::set<HeatMapOptions::Bank>   banks;



    if (!machine.HasInterpreter())
    {
        m_heatColumnsReadPascal.clear();
        return;
    }

    if (isPaused)
    {
        for (int number = 0; number < machine.GetInterpreter().GetSegmentCount(); number++)
        {
            PCodeAddress  last      = 0;
            bool          isLoaded  = PascalSegmentTable::TryGetAddress (machine, number, last);
            Byte          extension = PascalAddress::GetExtension (last);

            for (Word address : { s_kLowerBank, s_kUpperBank })
            {
                if (isLoaded)
                {
                    banks.insert (GetPascalBank (machine.GetInterpreter(), PascalAddress::GetDebugAddress (PascalAddress::Make (extension, address))));
                }
            }
        }

        std::erase_if (m_heatColumnsReadPascal, [&banks] (const auto & entry) { return !banks.contains (entry.first); });

        for (HeatMapOptions::Bank bank : banks)
        {
            m_heatColumnsReadPascal.try_emplace (bank, nullptr);
        }
    }

    for (auto & [bank, levels] : m_heatColumnsReadPascal)
    {
        if (bank == HeatMapOptions::Bank::Cpu)
        {
            levels = m_heatColumnsRead;
        }
        else if (levels == nullptr || isDue)
        {
            levels = ReadHeatColumns (map, bank, false);
        }
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  HeatMapReader::ReadHeatColumns
//
//  The levels for a bank's addresses, as fading heat or as totals as the
//  heat map's options choose, with same-value writes left out under Skip
//  unchanged writes.
//
////////////////////////////////////////////////////////////////////////////////

std::shared_ptr<const DebuggerViewSnapshot::HeatColumnLevels> HeatMapReader::ReadHeatColumns (const AccessHeatMap & map, HeatMapOptions::Bank bank, bool isPremiumZ80) const
{
    auto          levels   = std::make_shared<DebuggerViewSnapshot::HeatColumnLevels>();
    HeatKind      write    = m_heatMapOptions.ignoreSameWrites ? HeatKind::ChangedWrite : HeatKind::Write;
    HeatLocation  location;



    ReadLevels (map, bank, isPremiumZ80, HeatKind::Execute,   levels->execute);
    ReadLevels (map, bank, isPremiumZ80, HeatKind::Read,      levels->read);
    ReadLevels (map, bank, isPremiumZ80, write,               levels->write);
    ReadLevels (map, bank, isPremiumZ80, HeatKind::Statement, levels->statement);

    levels->executeCount.resize   (0x10000);
    levels->readCount.resize      (0x10000);
    levels->writeCount.resize     (0x10000);
    levels->statementCount.resize (0x10000);

    for (size_t address = 0; address < 0x10000; address++)
    {
        auto  clamp = [] (uint64_t count) { return (uint32_t) std::min<uint64_t> (count, UINT32_MAX); };



        location = HeatMapOptions::GetLocation (bank, (Word) address, isPremiumZ80);

        levels->executeCount[address]   = clamp (map.GetTotal (location.space, HeatKind::Execute,   location.index));
        levels->readCount[address]      = clamp (map.GetTotal (location.space, HeatKind::Read,      location.index));
        levels->writeCount[address]     = clamp (map.GetTotal (location.space, write,               location.index));
        levels->statementCount[address] = clamp (map.GetTotal (location.space, HeatKind::Statement, location.index));
    }

    return levels;
}





////////////////////////////////////////////////////////////////////////////////
//
//  HeatMapReader::GetMostTotal
//
////////////////////////////////////////////////////////////////////////////////

uint64_t HeatMapReader::GetMostTotal (const AccessHeatMap & map, HeatMapOptions::Bank bank, bool isPremiumZ80)
{
    return map.GetMostTotal (HeatMapOptions::GetLocation (bank, 0, isPremiumZ80).space);
}





////////////////////////////////////////////////////////////////////////////////
//
//  HeatMapReader::ReadLevels
//
//  The levels of a kind of access for each address of a bank. The Z80 bank has
//  the levels of the memory that each of its pages is at. A page in
//  another space than the rest is on the same scale.
//
////////////////////////////////////////////////////////////////////////////////

void HeatMapReader::ReadLevels (
    const AccessHeatMap   & map,
    HeatMapOptions::Bank    bank,
    bool                    isPremiumZ80,
    HeatKind                kind,
    std::vector<Byte>     & levels) const
{
    constexpr size_t    kPageSize = 0x100;
    HeatSpace           space     = HeatMapOptions::GetLocation (bank, 0, isPremiumZ80).space;
    double              top       = (double) GetMostTotal (map, bank, isPremiumZ80);
    std::vector<Byte>   stored;
    HeatLocation        location;



    if (m_heatMapOptions.cumulative)
    {
        map.GetTotalLevels (space, kind, stored);
    }
    else
    {
        map.GetLevels (space, kind, stored);
    }

    if (bank != HeatMapOptions::Bank::Z80 || stored.size() != AccessHeatMap::kAddressCount)
    {
        levels.swap (stored);
        return;
    }

    levels.resize (stored.size());

    for (size_t page = 0; page < stored.size(); page += kPageSize)
    {
        location = HeatMapOptions::GetLocation (bank, (Word) page, isPremiumZ80);

        for (size_t at = 0; at < kPageSize; at++)
        {
            Word    index = (Word) (location.index + at);
            double  value = 0.0;



            if (location.space == space)
            {
                levels[page + at] = stored[index];
                continue;
            }

            value             = m_heatMapOptions.cumulative ? (double) map.GetTotal (location.space, kind, index) : map.GetRate (location.space, kind, index);
            levels[page + at] = AccessHeatMap::ToLevel (value, m_heatMapOptions.cumulative ? top : AccessHeatMap::kHottestPerSecond);
        }
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  HeatMapReader::ReadHeatMap
//
//  What the map has counted, as fading heat or as totals, in the bank chosen
//  when the machine has it and in the CPU's otherwise. A language card's
//  view shows its 16 KB alone. With them go the bank's bytes, the opcodes
//  fetched, and where the PC and stack pointer are, for the overlays. Reads
//  before written in the ranges left out are dropped, and with
//  same-value writes left out the writes given are the changes alone.
//
////////////////////////////////////////////////////////////////////////////////

void HeatMapReader::ReadHeatMap (
    DebugSession                          & session,
    const AccessHeatMap                   & map,
    DebuggerViewSnapshot::HeatMapState    & state) const
{
    IDebugTarget  & target = session.GetTarget();
    HeatLocation    location;



    for (size_t bank = 0; bank < HeatMapOptions::kBankCount + HeatMapOptions::kNumberedBankCount; bank++)
    {
        if (HeatMapOptions::IsAvailable ((HeatMapOptions::Bank) bank, map.GetBankMap()))
        {
            state.banks.push_back ((HeatMapOptions::Bank) bank);
        }
    }

    state.hasAux = map.GetBankMap().HasSpace (HeatSpace::Aux);
    state.bank   = (std::ranges::find (state.banks, m_heatMapOptions.bank) != state.banks.end()) ? m_heatMapOptions.bank : HeatMapOptions::Bank::Cpu;

    state.isPremiumZ80 = target.HasPremiumZ80();
    state.top          = m_heatMapOptions.cumulative ? (double) GetMostTotal (map, state.bank, state.isPremiumZ80) : AccessHeatMap::kHottestPerSecond;

    ReadLevels (map, state.bank, state.isPremiumZ80, HeatKind::Execute,       state.execute);
    ReadLevels (map, state.bank, state.isPremiumZ80, HeatKind::Read,          state.read);
    ReadLevels (map, state.bank, state.isPremiumZ80, HeatKind::Write,         state.write);
    ReadLevels (map, state.bank, state.isPremiumZ80, HeatKind::UnwrittenRead, state.unwritten);
    ReadLevels (map, state.bank, state.isPremiumZ80, HeatKind::ChangedWrite,  state.changed);

    if (m_heatMapOptions.ignoreSameWrites)
    {
        state.write = state.changed;
    }

    if (state.bank == HeatMapOptions::Bank::Z80)
    {
        ReadZ80Marks (map, state);
    }
    else
    {
        ReadMarks (map, state);
    }

    for (std::vector<Byte> * levels : { &state.execute, &state.read, &state.write, &state.unwritten, &state.changed, &state.opcodes, &state.edited })
    {
        UnpackNumberedBank (state.bank, *levels);
    }

    for (size_t address = 0; address < state.execute.size(); address++)
    {
        if (!HeatMapOptions::IsShown (state.bank, (Word) address))
        {
            state.execute[address]   = 0;
            state.read[address]      = 0;
            state.write[address]     = 0;
            state.unwritten[address] = 0;
            state.changed[address]   = 0;
            state.edited[address]    = 0;
        }

        location = HeatMapOptions::GetLocation (state.bank, (Word) address, state.isPremiumZ80);

        //  A Premium SoftCard IIe's Z80 addresses are not the CPU's.
        if ((state.bank != HeatMapOptions::Bank::Z80 && map.IsUnwrittenIgnored (HeatMapOptions::GetCpuAddress (state.bank, (Word) address))) ||
            (state.bank == HeatMapOptions::Bank::Z80 && location.space == HeatSpace::Cpu && map.IsUnwrittenIgnored (location.index)))
        {
            state.unwritten[address] = 0;
        }
    }

    ReadHeatValues (target, map, state.bank, state.values, state.regions);
    FindHeatMarks  (target, map, state);

    state.opcodeForms = GetOpcodeForms (target);
}





////////////////////////////////////////////////////////////////////////////////
//
//  HeatMapReader::ReadMarks
//
//  The marks of a bank other than the Z80's. An opcode the Z80 fetched is not
//  an operand, and is not one of the 6502's instructions.
//
////////////////////////////////////////////////////////////////////////////////

void HeatMapReader::ReadMarks (const AccessHeatMap & map, DebuggerViewSnapshot::HeatMapState & state)
{
    HeatSpace          space    = HeatMapOptions::GetSpace (state.bank);
    std::vector<Byte>  z80;
    HeatLocation       location;
    bool               isFound  = false;



    map.GetOpcodeMarks (space, state.opcodes);
    state.instructions = GetInstructionMarks (map, space, state.opcodes);
    map.GetEditedMarks (space, state.edited);

    if (!map.GetBankMap().HasZ80())
    {
        return;
    }

    map.GetZ80OpcodeMarks (z80);

    for (size_t address = 0; address < z80.size(); address++)
    {
        if (z80[address] == 0)
        {
            continue;
        }

        location = HeatBankMap::GetZ80Location ((Word) address, state.isPremiumZ80);
        isFound  = location.space == space || (location.space == HeatSpace::Cpu && map.GetBankMap().TryResolve (location.index, false, location) && location.space == space);

        if (isFound)
        {
            state.opcodes[location.index] = 1;
        }
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  HeatMapReader::ReadZ80Marks
//
//  The instructions are the Z80's. An opcode the 6502 fetched is not an operand.
//
////////////////////////////////////////////////////////////////////////////////

void HeatMapReader::ReadZ80Marks (const AccessHeatMap & map, DebuggerViewSnapshot::HeatMapState & state)
{
    std::map<HeatSpace, std::vector<Byte>>  marks;
    HeatLocation                            location;



    map.GetZ80OpcodeMarks (state.instructions);

    state.opcodes = state.instructions;
    state.edited.assign (state.instructions.size(), 0);

    for (size_t address = 0; address < state.instructions.size(); address++)
    {
        location = HeatBankMap::GetZ80Location ((Word) address, state.isPremiumZ80);

        if (!marks.contains (location.space))
        {
            map.GetOpcodeMarks (location.space, marks[location.space]);
        }

        state.edited[address]   = map.IsEdited (location.space, location.index) ? 1 : 0;
        state.opcodes[address] |= marks[location.space][location.index];
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  HeatMapReader::GetInstructionMarks
//
//  The opcodes fetched from the memory the map's bytes are read from. In the
//  CPU's bank an address can have been run in one bank, such as the language
//  card's, while a read of it now lands in another, such as ROM, whose byte
//  there is a different one.
//
////////////////////////////////////////////////////////////////////////////////

std::vector<Byte> HeatMapReader::GetInstructionMarks (const AccessHeatMap & map, HeatSpace space, const std::vector<Byte> & opcodes)
{
    std::map<HeatSpace, std::vector<Byte>>  marks;
    std::vector<Byte>                       instructions = opcodes;
    HeatLocation                            location;



    if (space != HeatSpace::Cpu)
    {
        return instructions;
    }

    for (size_t index = 0; index < instructions.size(); index++)
    {
        //  I/O is in no bank, so its marks are the CPU's.
        if (instructions[index] == 0 || !map.GetBankMap().TryResolve ((Word) index, false, location))
        {
            continue;
        }

        if (!marks.contains (location.space))
        {
            map.GetOpcodeMarks (location.space, marks[location.space]);
        }

        if (marks[location.space].size() > location.index)
        {
            instructions[index] = marks[location.space][location.index];
        }
    }

    return instructions;
}





////////////////////////////////////////////////////////////////////////////////
//
//  HeatMapReader::ReadHeatValues
//
//  The bank's bytes as they stand, for the cells large enough to show them.
//  The CPU's are what it would read, I/O as its devices' side-effect-free
//  peeks work it out; ROM's only where a read returns ROM now; a RAM bank's
//  straight from its buffer, whatever is banked in. In the CPU's bank, each
//  address's region, read a page at a time.
//
////////////////////////////////////////////////////////////////////////////////

void HeatMapReader::ReadHeatValues (
    IDebugTarget              & target,
    const AccessHeatMap       & map,
    HeatMapOptions::Bank        bank,
    std::vector<int16_t>      & values,
    std::vector<uint16_t>     & regions)
{
    constexpr int16_t     kUnknown  = -1;
    constexpr size_t      kPageSize = 0x100;
    HeatSpace             space     = HeatMapOptions::GetSpace (bank);
    const HeatBankMap   & bankMap   = map.GetBankMap();
    HeatLocation          location;
    MemoryRegion          region    = MemoryRegion::MainRam;
    Byte                  value     = 0;
    bool                  isRead    = false;



    values.assign (AccessHeatMap::kAddressCount, kUnknown);
    regions.clear();

    if (bank == HeatMapOptions::Bank::Cpu)
    {
        regions.assign (AccessHeatMap::kAddressCount, 0);
    }

    for (size_t index = 0; index < AccessHeatMap::kAddressCount; index++)
    {
        Word  address = (Word) index;



        if (bank == HeatMapOptions::Bank::Cpu && index % kPageSize == 0)
        {
            region = target.GetRegion (address);
        }

        if (!HeatMapOptions::IsShown (bank, address))
        {
            continue;
        }

        if (bank == HeatMapOptions::Bank::Z80)
        {
            values[index] = target.TryPeekZ80 (address, value) ? (int16_t) value : kUnknown;
            continue;
        }

        switch (space)
        {
        case HeatSpace::Cpu:
            regions[index] = MemoryRegionKeys::GetKey (region, address);
            isRead         = (region == MemoryRegion::Io) ? target.TryPeekIo (address, value) : target.TryPeek (address, value);
            break;

        case HeatSpace::Rom:
            isRead = bankMap.TryResolve (address, false, location) && location.space == HeatSpace::Rom && target.TryPeek (address, value);
            break;

        default:
            location = HeatMapOptions::GetLocation (bank, address);
            isRead   = bankMap.TryPeek (location.space, location.index, value);
            break;
        }

        if (isRead)
        {
            values[index] = (int16_t) value;
        }
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  HeatMapReader::FindHeatMarks
//
//  The PC and the stack pointer's byte on page 1, where in the bank shown a
//  read of each lands now: the CPU's own addresses in its view, and in a
//  bank's only when that bank holds them, so aux RAM's view marks the stack
//  only while the zero page and stack are switched to aux.
//
////////////////////////////////////////////////////////////////////////////////

void HeatMapReader::FindHeatMarks (
    IDebugTarget                          & target,
    const AccessHeatMap                   & map,
    DebuggerViewSnapshot::HeatMapState    & state)
{
    constexpr Word     kStackPage = 0x0100;
    Cpu6502Registers   registers  = target.GetRegisters();
    HeatSpace          space      = HeatMapOptions::GetSpace (state.bank);
    Word               stack      = (Word) (kStackPage | registers.sp);
    HeatLocation       location;
    Word               shown      = 0;



    if (state.bank == HeatMapOptions::Bank::Z80)
    {
        state.pc    = target.GetZ80Registers().pc;
        state.stack = target.GetZ80Registers().sp;
        return;
    }

    if (space == HeatSpace::Cpu)
    {
        state.pc    = registers.pc;
        state.stack = stack;
        return;
    }

    if (map.GetBankMap().TryResolve (registers.pc, false, location) && HeatMapOptions::TryGetShownAddress (state.bank, location, shown))
    {
        state.pc = shown;
    }

    if (map.GetBankMap().TryResolve (stack, false, location) && HeatMapOptions::TryGetShownAddress (state.bank, location, shown))
    {
        state.stack = shown;
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  HeatMapReader::UnpackNumberedBank
//
//  A numbered bank's levels, read from the space it shares with another
//  bank, put at the addresses the bank covers; zero elsewhere. Any other
//  bank's levels are at their addresses already.
//
////////////////////////////////////////////////////////////////////////////////

void HeatMapReader::UnpackNumberedBank (
    HeatMapOptions::Bank    bank,
    std::vector<Byte>     & levels)
{
    std::vector<Byte>  shown;
    HeatLocation       location;
    Byte               number   = 0;



    if (!HeatMapOptions::TryGetBankNumber (bank, number) || levels.size() != AccessHeatMap::kAddressCount)
    {
        return;
    }

    shown.assign (AccessHeatMap::kAddressCount, 0);

    for (size_t address = HeatBankMap::kBankFirst; address <= HeatBankMap::kBankLast; address++)
    {
        location       = HeatBankMap::GetBankLocation (number, (Word) address);
        shown[address] = levels[location.index];
    }

    levels.swap (shown);
}





////////////////////////////////////////////////////////////////////////////////
//
//  HeatMapReader::GetOpcodeForm
//
//  The instruction the opcode starts, decoded over zero operand bytes, with
//  each run of hex digits after a $ put down as that many dots: the form
//  reads the same whatever the operand holds.
//
////////////////////////////////////////////////////////////////////////////////

std::string HeatMapReader::GetOpcodeForm (const Microcode * instructionSet, Byte opcode)
{
    HRESULT                                                hr      = S_OK;
    std::array<Byte, Disassembler::kMaxInstructionBytes>   bytes   = { opcode };
    DisassembledInstruction                                instruction;
    std::string                                            form;



    CBRAEx (instructionSet != nullptr, E_INVALIDARG);

    hr = Disassembler (instructionSet).DisassembleOne (0, bytes, instruction);
    CHRA (hr);

    BAIL_OUT_IF (!instruction.isDefined, S_OK);

    form = HeatMapCellText::MakeForm (instruction);

Error:
    return form;
}





////////////////////////////////////////////////////////////////////////////////
//
//  HeatMapReader::GetOpcodeForms
//
////////////////////////////////////////////////////////////////////////////////

std::shared_ptr<const DebuggerViewSnapshot::OpcodeForms> HeatMapReader::GetOpcodeForms (const IDebugTarget & target) const
{
    constexpr size_t                                    kOpcodeCount   = 256;
    const Microcode                                   * instructionSet = target.GetInstructionSet();
    std::shared_ptr<DebuggerViewSnapshot::OpcodeForms>  forms;



    if (m_opcodeForms != nullptr && m_opcodeFormsSet == instructionSet)
    {
        return m_opcodeForms;
    }

    forms = std::make_shared<DebuggerViewSnapshot::OpcodeForms> (kOpcodeCount);

    for (size_t opcode = 0; opcode < kOpcodeCount && instructionSet != nullptr; opcode++)
    {
        (*forms)[opcode] = GetOpcodeForm (instructionSet, (Byte) opcode);
    }

    m_opcodeForms      = forms;
    m_opcodeFormsSet   = instructionSet;
    m_opcodeFormsTable = target.GetInstructionTable();
    return m_opcodeForms;
}





////////////////////////////////////////////////////////////////////////////////
//
//  HeatMapReader::GetHeatAccess
//
//  The instruction that last wrote or read an address, looked up in history
//  where the map does not hold it, and disassembled from the code at its PC
//  as it stands now.
//
////////////////////////////////////////////////////////////////////////////////

HeatAccessInfo HeatMapReader::GetHeatAccess (
    DebugSession         & session,
    const HeatLocation   & location,
    bool                   isWrite)
{
    HeatAccessInfo                   info;
    HeatLastAccess                   access;
    HeatAccessState                  state = HeatAccessState::None;
    std::optional<DisassemblyLine>   line;
    std::optional<DebugProcessor>    outer;



    state         = session.GetTarget().LookUpHeatMapAccess (location.space, isWrite, location.index, access);
    info.has      = state == HeatAccessState::Found;
    info.isTooOld = state == HeatAccessState::Unknown;

    if (!info.has)
    {
        return info;
    }

    info.isZ80 = access.IsZ80();
    info.pc    = access.GetPc();
    info.cycle = access.cycle;

    outer = session.SetLineProcessor (info.isZ80 ? DebugProcessor::Z80 : DebugProcessor::M6502);
    line  = InstructionLookup::GetInstructionAt (session, info.pc);
    session.SetLineProcessor (outer);

    if (line.has_value())
    {
        info.label       = line->label;
        info.instruction = line->instruction.mnemonic;

        if (!line->instruction.operand.empty())
        {
            info.instruction += " " + line->GetShownOperand();
        }
    }

    return info;
}





////////////////////////////////////////////////////////////////////////////////
//
//  HeatMapReader::GetHeatMapSymbols
//
//  Every snapshot carries the copy, but it is taken only when the tables'
//  revision moves, so a running machine copies nothing frame to frame.
//
////////////////////////////////////////////////////////////////////////////////

std::shared_ptr<const HeatMapSymbols> HeatMapReader::GetHeatMapSymbols (const DebugSession & session, DebugProcessor processor) const
{
    const SymbolTable  & symbols = session.GetSymbols (processor);
    ReadSymbols        & read    = processor == DebugProcessor::Z80 ? m_heatMapSymbolsZ80 : m_heatMapSymbols;



    if (read.symbols == nullptr || read.revision != symbols.GetRevision())
    {
        read.symbols  = HeatMapSymbols::Build (symbols);
        read.revision = symbols.GetRevision();
    }

    return read.symbols;
}
