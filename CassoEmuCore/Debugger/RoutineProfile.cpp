#include "Pch.h"

#include "Debugger/RoutineProfile.h"

#include "Debugger/CallStack.h"
#include "Debugger/Reply.h"
#include "Debugger/HeatAccessJump.h"
#include "Debugger/Pascal/PascalPosition.h"
#include "Debugger/ProfileTable.h"





////////////////////////////////////////////////////////////////////////////////
//
//  RoutineProfile::RoutineProfile
//
////////////////////////////////////////////////////////////////////////////////

RoutineProfile::RoutineProfile()
{
    Reset();
}





////////////////////////////////////////////////////////////////////////////////
//
//  RoutineProfile::Reset
//
//  Top level is routine 0 and node 0, the root every call hangs under.
//
////////////////////////////////////////////////////////////////////////////////

void RoutineProfile::Reset()
{
    m_routines.clear();
    m_routineIndex.clear();
    m_procedureIndex.clear();
    m_nodes.clear();
    m_children.clear();
    m_stack.clear();
    m_frames.clear();
    m_topCycles.clear();
    m_pending.reset();
    m_lastSp     = 0xFF;
    m_lastPc     = 0;
    m_lastOpcode = 0;
    m_depth      = 0;
    m_bucket     = 1;

    (void) FindRoutine (0, RoutineKind::Top);
    m_nodes.push_back (Node());
}





////////////////////////////////////////////////////////////////////////////////
//
//  RoutineProfile::Record
//
//  A call the last instruction made starts here; the cycles go to the node
//  running; then the frames the stack pointer has risen past end, and after
//  a JSR or a BRK the next instruction starts a call.
//
////////////////////////////////////////////////////////////////////////////////

void RoutineProfile::Record (const DebugAddress & pc, Byte opcode, uint64_t cycles, Byte spAfter, uint64_t startCycle, uint64_t cyclesPerFrame)
{
    int  node = 0;



    if (CallStackRecorder::IsDiskBoot (m_lastPc, m_lastOpcode, pc.GetAddress()))
    {
        m_stack.clear();
    }

    if (m_pending.has_value())
    {
        Begin (pc);
    }

    node = m_stack.empty() ? 0 : m_stack.back().node;

    AddCycles (node, pc, cycles, startCycle, cyclesPerFrame);

    //  A TXS can move the stack pointer any distance, so its change is not
    //  read as a signed byte: Applesoft's LDX #$F8, TXS from a deep stack
    //  is a rise, and ends every frame open below it.
    m_depth += (opcode == kTxs) ? (int64_t) m_lastSp - (int64_t) spAfter : GetSpDrop (m_lastSp, spAfter);
    EndReturned();

    if (opcode == kJsr)
    {
        m_pending = Pending { RoutineKind::Call, (Byte) (spAfter + 2) };
    }
    else if (opcode == kBrk)
    {
        m_pending = Pending { RoutineKind::Brk, (Byte) (spAfter + 3) };
    }

    m_lastSp     = spAfter;
    m_lastPc     = pc.GetAddress();
    m_lastOpcode = opcode;
}





////////////////////////////////////////////////////////////////////////////////
//
//  RoutineProfile::Enter
//
//  With the tree full, the call runs in its caller's node.
//
////////////////////////////////////////////////////////////////////////////////

int RoutineProfile::Enter (int caller, const PascalPosition & procedure, bool isCall)
{
    int  node = FindChild (caller, FindProcedure (procedure));



    if (isCall && node != caller)
    {
        m_nodes[(size_t) node].calls++;
    }

    return node;
}





////////////////////////////////////////////////////////////////////////////////
//
//  RoutineProfile::AddCycles
//
////////////////////////////////////////////////////////////////////////////////

void RoutineProfile::AddCycles (int node, const DebugAddress & pc, uint64_t cycles, uint64_t startCycle, uint64_t cyclesPerFrame)
{
    m_nodes[(size_t) node].self += cycles;
    AddToFrame (m_nodes[(size_t) node].routine, cycles, startCycle, cyclesPerFrame);

    if (node == 0)
    {
        m_topCycles[ProfileTable::GetKey (pc)] += cycles;
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  RoutineProfile::Seed
//
//  A frame's level is the stack pointer before its return address was
//  pushed, so it ends once the stack has risen that far above the stack
//  pointer here. A call already open is not counted as a call again.
//
////////////////////////////////////////////////////////////////////////////////

void RoutineProfile::Seed (const std::vector<CallStackFrame> & frames, Byte sp)
{
    m_stack.clear();
    m_pending.reset();
    m_lastSp = sp;
    m_depth  = 0;

    for (const CallStackFrame & frame : frames)
    {
        RoutineKind  kind    = (frame.kind == CallFrameKind::Call) ? RoutineKind::Call
                             : (frame.kind == CallFrameKind::Brk)  ? RoutineKind::Brk
                                                                   : RoutineKind::Interrupt;
        int          parent  = m_stack.empty() ? 0 : m_stack.back().node;
        int          node    = FindChild (parent, FindRoutine (DebugAddress::MakeInSpace (frame.targetSpace, frame.target), kind));

        if (m_stack.size() >= kMaxDepth)
        {
            break;
        }

        m_stack.push_back (Active { node, (int64_t) sp - (int64_t) frame.stackLevel });
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  RoutineProfile::OnInterrupt
//
//  The interrupt returns to the stack pointer after the last instruction.
//  A call the last instruction made, a JSR or a BRK, enters the routine at
//  pc, which the interrupt was taken in place of: that routine begins first,
//  so the handler runs under it and the routine runs on after the return.
//
////////////////////////////////////////////////////////////////////////////////

void RoutineProfile::OnInterrupt (const DebugAddress & pc)
{
    if (m_pending.has_value())
    {
        Begin (pc);
    }

    m_pending = Pending { RoutineKind::Interrupt, m_lastSp };
}





////////////////////////////////////////////////////////////////////////////////
//
//  RoutineProfile::Begin
//
//  A stack of kMaxDepth frames drops its outermost, which a program that
//  calls and never returns would otherwise grow without end.
//
////////////////////////////////////////////////////////////////////////////////

void RoutineProfile::Begin (const DebugAddress & pc)
{
    int     parent  = m_stack.empty() ? 0 : m_stack.back().node;
    size_t  routine = FindRoutine (pc, m_pending->kind);
    int     node    = FindChild (parent, routine);



    if (m_stack.size() >= kMaxDepth)
    {
        m_stack.erase (m_stack.begin());
    }

    //  With the tree full, the call runs in its caller's node, which it does
    //  not call again.
    if (node != parent)
    {
        m_nodes[(size_t) node].calls++;
    }

    m_stack.push_back (Active { node, m_depth + GetSpDrop (m_lastSp, m_pending->returnSp) });
    m_pending.reset();
}





////////////////////////////////////////////////////////////////////////////////
//
//  RoutineProfile::EndReturned
//
//  The frames whose return point the stack has risen to or past.
//
////////////////////////////////////////////////////////////////////////////////

void RoutineProfile::EndReturned()
{
    while (!m_stack.empty() && m_depth <= m_stack.back().returnDepth)
    {
        m_stack.pop_back();
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  RoutineProfile::GetSpDrop
//
//  How far the stack pointer went down from `from` to `to`, negative when it
//  went up. One instruction moves it a few bytes at most, so the change is
//  read as a signed byte; only a TXS can move it further.
//
////////////////////////////////////////////////////////////////////////////////

int64_t RoutineProfile::GetSpDrop (Byte from, Byte to)
{
    return (int8_t) (Byte) (from - to);
}





////////////////////////////////////////////////////////////////////////////////
//
//  RoutineProfile::Merge
//
//  Each of the later profile's routines is found or added here, then each of
//  its nodes, parents before children, under the node its parent became;
//  then the frames are added, in bars as wide as the wider profile's.
//
////////////////////////////////////////////////////////////////////////////////

void RoutineProfile::Merge (const Packed & later)
{
    std::vector<size_t>  routines (later.routines.size(), 0);
    std::vector<int>     nodes    (later.nodes.size(), 0);
    std::deque<Frame>    frames   (later.frames.begin(), later.frames.end());



    for (size_t i = 0; i < later.routines.size(); i++)
    {
        routines[i] = (later.routines[i].procedure != nullptr) ? FindProcedure (*later.routines[i].procedure)
                                                               : FindRoutine (DebugAddress::MakeInSpace (later.routines[i].space, later.routines[i].address), later.routines[i].kind);
    }

    for (size_t i = 0; i < later.nodes.size(); i++)
    {
        const Node  & node   = later.nodes[i];
        int           parent = (node.parent < 0) ? -1 : nodes[(size_t) node.parent];
        int           index  = (node.parent < 0) ? 0 : FindChild (parent, routines[node.routine]);

        nodes[i]                     = index;
        m_nodes[(size_t) index].self += node.self;

        //  A node the full tree folded into its parent adds its cycles, not
        //  its calls, to the parent.
        if (index != parent)
        {
            m_nodes[(size_t) index].calls += node.calls;
        }
    }

    for (const auto & [key, cycles] : later.topCycles)
    {
        m_topCycles[key] += cycles;
    }

    m_bucket = std::max (m_bucket, later.bucket);
    Rebucket (m_frames, m_bucket);
    Rebucket (frames,   m_bucket);

    for (Frame & frame : frames)
    {
        Frame  mapped { frame.index, {}, 0, frame.count };

        AddShares (mapped, frame, routines);

        if (!m_frames.empty() && m_frames.back().index == mapped.index)
        {
            AddShares (m_frames.back(), mapped, {});
        }
        else
        {
            m_frames.push_back (std::move (mapped));
        }
    }

    while (m_frames.size() > kFrameCount && m_isAllFrames)
    {
        m_bucket *= 2;
        Rebucket (m_frames, m_bucket);
    }

    while (m_frames.size() > kFrameCount)
    {
        m_frames.pop_front();
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  RoutineProfile::GetFrameCyclesFor
//
////////////////////////////////////////////////////////////////////////////////

uint64_t RoutineProfile::GetFrameCyclesFor (uint64_t periodCycles)
{
    uint64_t  cycles = kCyclesPerFrame;



    while (cycles / 2 >= kMinFrameCycles && periodCycles / (cycles / 2) < kFrameCount)
    {
        cycles /= 2;
    }

    return cycles;
}





////////////////////////////////////////////////////////////////////////////////
//
//  RoutineProfile::Pack
//
////////////////////////////////////////////////////////////////////////////////

RoutineProfile::Packed RoutineProfile::Pack() const
{
    Packed  packed;



    packed.routines.assign  (m_routines.begin(),  m_routines.end());
    packed.nodes.assign     (m_nodes.begin(),     m_nodes.end());
    packed.frames.assign    (m_frames.begin(),    m_frames.end());
    packed.topCycles.assign (m_topCycles.begin(), m_topCycles.end());
    packed.bucket = m_bucket;

    for (Frame & frame : packed.frames)
    {
        frame.shares.shrink_to_fit();
    }

    return packed;
}





////////////////////////////////////////////////////////////////////////////////
//
//  RoutineProfile::Packed::GetSize
//
////////////////////////////////////////////////////////////////////////////////

size_t RoutineProfile::Packed::GetSize() const
{
    size_t  size = sizeof (Packed) + routines.size() * sizeof (Routine) + nodes.size() * sizeof (Node) + topCycles.size() * sizeof (topCycles[0]);



    for (const Frame & frame : frames)
    {
        size += sizeof (Frame) + frame.shares.size() * sizeof (Share);
    }

    return size;
}





////////////////////////////////////////////////////////////////////////////////
//
//  RoutineProfile::Rebucket
//
//  Each frame moves into the bar its first frame falls in, bucket frames
//  wide; frames already in that bar are joined.
//
////////////////////////////////////////////////////////////////////////////////

void RoutineProfile::Rebucket (std::deque<Frame> & frames, uint64_t bucket)
{
    std::deque<Frame>  joined;



    for (const Frame & frame : frames)
    {
        uint64_t  index = frame.index - frame.index % bucket;

        if (joined.empty() || joined.back().index != index)
        {
            joined.push_back (Frame { index, {}, 0, bucket });
        }

        AddShares (joined.back(), frame, {});
    }

    frames = std::move (joined);
}





////////////////////////////////////////////////////////////////////////////////
//
//  RoutineProfile::AddShares
//
//  from's cycles by routine added to into's, each routine mapped through
//  routines when it is given; past kSharesPerFrame a routine's cycles are
//  into's other cycles.
//
////////////////////////////////////////////////////////////////////////////////

void RoutineProfile::AddShares (Frame & into, const Frame & from, const std::vector<size_t> & routines)
{
    into.other += from.other;

    for (const Share & share : from.shares)
    {
        size_t  routine = routines.empty() ? share.routine : routines[share.routine];
        auto    found   = std::ranges::find_if (into.shares, [routine] (const Share & each) { return each.routine == routine; });

        if (found != into.shares.end())
        {
            found->cycles += share.cycles;
        }
        else if (into.shares.size() < kSharesPerFrame)
        {
            into.shares.push_back (Share { routine, share.cycles });
        }
        else
        {
            into.other += share.cycles;
        }
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  RoutineProfile::FindRoutine
//
//  Two banks can have a routine at the same address, each a routine of its
//  bank.
//
////////////////////////////////////////////////////////////////////////////////

size_t RoutineProfile::FindRoutine (const DebugAddress & at, RoutineKind kind)
{
    uint64_t  key   = ((uint64_t) kind << 32) | ProfileTable::GetKey (at);
    auto      found = m_routineIndex.find (key);



    if (found != m_routineIndex.end())
    {
        return found->second;
    }

    m_routines.push_back (Routine { at.GetAddress(), kind, at });
    m_routineIndex[key] = m_routines.size() - 1;

    return m_routines.size() - 1;
}





////////////////////////////////////////////////////////////////////////////////
//
//  RoutineProfile::FindProcedure
//
////////////////////////////////////////////////////////////////////////////////

size_t RoutineProfile::FindProcedure (const PascalPosition & procedure)
{
    auto  [found, isNew] = m_procedureIndex.try_emplace ({ procedure.segmentHash, procedure.segment, procedure.procedure }, m_routines.size());



    if (isNew)
    {
        m_routines.push_back (Routine { 0, RoutineKind::Procedure, DebugAddress(), std::make_shared<const PascalPosition> (procedure) });
    }

    return found->second;
}





////////////////////////////////////////////////////////////////////////////////
//
//  RoutineProfile::FindChild
//
//  With the tree full, a new call runs in its caller's node.
//
////////////////////////////////////////////////////////////////////////////////

int RoutineProfile::FindChild (int parent, size_t routine)
{
    uint64_t  key   = ((uint64_t) (uint32_t) parent << 32) | routine;
    auto      found = m_children.find (key);
    Node      node;



    if (found != m_children.end())
    {
        return found->second;
    }

    if (m_nodes.size() >= kMaxNodes)
    {
        return parent;
    }

    node.routine = routine;
    node.parent  = parent;

    m_nodes.push_back (node);
    m_children[key] = (int) m_nodes.size() - 1;

    return (int) m_nodes.size() - 1;
}





////////////////////////////////////////////////////////////////////////////////
//
//  RoutineProfile::AddToFrame
//
//  A frame is a span of cyclesPerFrame cycles. An instruction that runs past
//  the end of the one it starts in has the rest of its cycles in the next.
//
////////////////////////////////////////////////////////////////////////////////

void RoutineProfile::AddToFrame (size_t routine, uint64_t cycles, uint64_t startCycle, uint64_t cyclesPerFrame)
{
    uint64_t  index = (cyclesPerFrame != 0) ? startCycle / cyclesPerFrame : 0;
    uint64_t  room  = (cyclesPerFrame != 0) ? (index + 1) * cyclesPerFrame - startCycle : cycles;



    while (cycles > room)
    {
        AddShare (routine, room, index);

        cycles -= room;
        room    = cyclesPerFrame;
        index++;
    }

    AddShare (routine, cycles, index);
}





////////////////////////////////////////////////////////////////////////////////
//
//  RoutineProfile::AddShare
//
//  A new frame starts when its first cycles are added, and the oldest goes
//  past kFrameCount. The cycles of a routine past kSharesPerFrame are added to
//  the frame's other cycles.
//
////////////////////////////////////////////////////////////////////////////////

void RoutineProfile::AddShare (size_t routine, uint64_t cycles, uint64_t index)
{
    Frame  * frame = nullptr;



    index -= index % m_bucket;

    if (m_frames.empty() || m_frames.back().index != index)
    {
        m_frames.push_back (Frame { index, {}, 0, m_bucket });

        if (m_frames.size() > kFrameCount && !m_isAllFrames)
        {
            m_frames.pop_front();
        }

        while (m_frames.size() > kFrameCount)
        {
            m_bucket *= 2;
            Rebucket (m_frames, m_bucket);
        }
    }

    frame = &m_frames.back();

    for (Share & share : frame->shares)
    {
        if (share.routine == routine)
        {
            share.cycles += cycles;
            return;
        }
    }

    if (frame->shares.size() < kSharesPerFrame)
    {
        frame->shares.push_back (Share { routine, cycles });
        return;
    }

    frame->other += cycles;
}





////////////////////////////////////////////////////////////////////////////////
//
//  RoutineProfile::GetNodeTotals
//
//  A node comes after its parent, so one pass from the last adds each total
//  to its parent's.
//
////////////////////////////////////////////////////////////////////////////////

std::vector<uint64_t> RoutineProfile::GetNodeTotals() const
{
    std::vector<uint64_t>  totals (m_nodes.size());



    for (size_t i = 0; i < m_nodes.size(); i++)
    {
        totals[i] = m_nodes[i].self;
    }

    for (size_t i = m_nodes.size(); i-- > 1;)
    {
        totals[(size_t) m_nodes[i].parent] += totals[i];
    }

    return totals;
}





////////////////////////////////////////////////////////////////////////////////
//
//  RoutineProfile::GetRoutineTotals
//
//  A node's total counts toward its routine unless a node above it runs the
//  same routine, whose total has it already.
//
////////////////////////////////////////////////////////////////////////////////

std::vector<uint64_t> RoutineProfile::GetRoutineTotals() const
{
    std::vector<uint64_t>  nodeTotals = GetNodeTotals();
    std::vector<uint64_t>  totals (m_routines.size());



    for (size_t i = 0; i < m_nodes.size(); i++)
    {
        bool  isNested = false;
        int   above    = m_nodes[i].parent;

        while (above >= 0 && !isNested)
        {
            isNested = m_nodes[(size_t) above].routine == m_nodes[i].routine;
            above    = m_nodes[(size_t) above].parent;
        }

        if (!isNested)
        {
            totals[m_nodes[i].routine] += nodeTotals[i];
        }
    }

    return totals;
}





////////////////////////////////////////////////////////////////////////////////
//
//  ProfileRoutineEntry::GetName
//
////////////////////////////////////////////////////////////////////////////////

std::string ProfileRoutineEntry::GetName() const
{
    std::string  name = symbol.empty() ? GetAt().FormatListed() : symbol;



    switch (kind)
    {
    case RoutineKind::Top:       return "Top level";
    case RoutineKind::Brk:       return "BRK " + name;
    case RoutineKind::Interrupt: return "Interrupt " + name;
    case RoutineKind::Procedure: return !symbol.empty() ? symbol : (procedure != nullptr) ? std::format ("segment {} procedure {}", procedure->segment, procedure->procedure) : std::string();
    default:                     return name;
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  ProfileRoutineEntry::GetKey
//
////////////////////////////////////////////////////////////////////////////////

uint64_t ProfileRoutineEntry::GetKey() const
{
    constexpr uint64_t  kProcedure = 1ull << 63;



    if (procedure != nullptr)
    {
        return kProcedure | std::hash<std::string>() (std::format ("{}:{}:{}", procedure->segmentHash, procedure->segment, procedure->procedure));
    }

    return ((uint64_t) kind << 32) | ProfileTable::GetKey (GetAt());
}





////////////////////////////////////////////////////////////////////////////////
//
//  ProfileRoutineEntry::GetTipHead
//
////////////////////////////////////////////////////////////////////////////////

std::string ProfileRoutineEntry::GetTipHead() const
{
    std::string  head = GetName();



    if (kind == RoutineKind::Procedure && procedure != nullptr)
    {
        head += std::format ("\nSegment {}, procedure {}", procedure->segment, procedure->procedure);
    }
    else if (kind != RoutineKind::Top && !symbol.empty())
    {
        head += " at " + GetAt().FormatListed();
    }

    if (!description.empty())
    {
        head += "\n" + description;
    }

    return head;
}





////////////////////////////////////////////////////////////////////////////////
//
//  ProfileData::SetByProcedure
//
////////////////////////////////////////////////////////////////////////////////

void ProfileData::SetByProcedure (bool isWanted)
{
    if (!others.has_value() || isWanted == isByProcedure)
    {
        return;
    }

    std::swap (routines,     others->routines);
    std::swap (tree,         others->tree);
    std::swap (frames,       others->frames);
    std::swap (topAddresses, others->topAddresses);
    isByProcedure = isWanted;
}





////////////////////////////////////////////////////////////////////////////////
//
//  ProfileData::GetTopLevelTip
//
////////////////////////////////////////////////////////////////////////////////

std::string ProfileData::GetTopLevelTip() const
{
    std::string  tip = "Top level: the cycles in code that wasn't called by a JSR in the period, such as code entered by a jump, "
                       "a reset or an interrupt: the boot ROM, a program's main loop, or BASIC's loop that runs each statement.";



    if (isByProcedure)
    {
        tip = "Top level: the cycles in code outside any Pascal procedure, such as the boot ROM or a program that isn't Pascal's.";
    }



    if (!isByProcedure && historyRange.has_value() && isFromHistoryStart)
    {
        tip += " The period begins where history does, so a routine called before then is counted here, as its JSR is not in history.";
    }

    if (topAddresses.empty())
    {
        return tip;
    }

    tip += "\nIts hottest addresses:";

    for (const ProfileAddressEntry & entry : topAddresses)
    {
        tip += std::format ("\n{} {}: {} cycles", DebugAddress::MakeInSpace (entry.at, entry.address).FormatListed(), entry.symbol.empty() ? std::string ("(no symbol)") : entry.symbol, HeatAccessJump::GroupDigits (entry.cycles));
    }

    return tip;
}
