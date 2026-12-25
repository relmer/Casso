#include "Pch.h"

#include "FileTypes/CodeWalk6502.h"





//  The branches, which go to the address their operand refers to: the
//  6502's, the 65C02's BRA, and the Rockwell and WDC bit branches.
static constexpr const char *  s_kBranches[] =
{
    "BPL", "BMI", "BVC", "BVS", "BCC", "BCS", "BNE", "BEQ", "BRA",
};

static constexpr const char *  s_kBitBranchPrefixes[] =
{
    "BBR", "BBS",
};

//  The instructions after which execution doesn't go on to the next byte.
static constexpr const char *  s_kEnds[] =
{
    "RTS", "RTI", "JMP", "BRA", "BRK", "JAM",
};





////////////////////////////////////////////////////////////////////////////////
//
//  CodeWalk6502::CodeWalk6502
//
////////////////////////////////////////////////////////////////////////////////

CodeWalk6502::CodeWalk6502 (
    std::span<const Byte>       bytes,
    Word                        origin,
    const Microcode           * instructionSet,
    const DisassemblyContext  & options,
    const CodeWalkHints       & hints) :
    m_bytes          (bytes),
    m_origin         (origin),
    m_instructionSet (instructionSet),
    m_options        (options),
    m_hints          (hints)
{
}





////////////////////////////////////////////////////////////////////////////////
//
//  CodeWalk6502::FindCode
//
//  Code is followed from each entry point, then from each instruction in the
//  trace, then from the program's start. With triesGaps, each run of bytes on
//  no path is then decoded on trial, from each address in it that the code
//  refers to as well. The first path to include a byte determines the
//  instruction it is part of, which is why the start comes last: a program can
//  begin with data, and a path from there can run into the middle of an
//  instruction at an entry point.
//
////////////////////////////////////////////////////////////////////////////////

void CodeWalk6502::FindCode()
{
    bool  retrace = true;



    while (retrace)
    {
        TraceTarget  target { *this };
        CodeTracer   tracer { target, m_origin, m_origin + (uint32_t) m_bytes.size() };

        for (const auto & [first, last] : m_hints.dataRanges)
        {
            tracer.MarkData (first, (last >= first) ? (uint32_t) (last - first) + 1 : 0);
        }

        for (const auto & [start, end] : m_skipped)
        {
            tracer.MarkData (start, end - start);
        }

        for (Word entry : m_hints.entryPoints)
        {
            FollowPath (tracer, entry);
        }

        for (Word address : m_hints.executed)
        {
            FollowPath (tracer, address);
        }

        FollowPath (tracer, m_origin);

        m_code = tracer.GetInstructions();
        m_mliCalls.clear();

        if (m_hints.triesGaps)
        {
            tracer.FollowGaps (GetReferences());
            m_code = tracer.GetInstructions();
        }

        for (const auto & [address, length] : tracer.GetInlineData())
        {
            m_mliCalls.insert (address);
        }

        retrace = AddSkips();
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  CodeWalk6502::FollowPath
//
//  Follows code from `start`, unless a path already includes an instruction
//  there.
//
////////////////////////////////////////////////////////////////////////////////

void CodeWalk6502::FollowPath (CodeTracer & ioTracer, uint32_t start) const
{
    if (IsInProgram (start) && !ioTracer.GetInstructions().contains (start))
    {
        ioTracer.Follow (start);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  CodeWalk6502::AddSkips
//
//  Each branch, JSR or JMP into the middle of an instruction. The bytes it
//  goes past start after the branch when it is a few bytes ahead, as when a
//  IIgs check skips one 65816 instruction, or else at the instruction it lands
//  in. They are only the opcode of a BIT that it lands just after, which is
//  there to turn the next instruction into its operand. Bytes the caller marked as an entry point are never skipped. Returns
//  whether any are new.
//
////////////////////////////////////////////////////////////////////////////////

bool CodeWalk6502::AddSkips()
{
    bool  added = false;



    for (const auto & [address, widths] : m_code)
    {
        DisassembledInstruction  line;
        std::optional<Word>      operand;
        auto                     before  = m_code.end();
        uint32_t                 next    = 0;
        uint32_t                 start   = 0;
        bool                     isEntry = false;
        bool                     isBit   = false;

        if (!TryDecode (address, line))
        {
            continue;
        }

        operand = Disassembler::GetOperandAddress (m_instructionSet, line);
        next    = address + (uint32_t) line.bytes.size();

        if (!operand.has_value() || !IsInProgram (*operand) || m_code.contains (*operand) ||
            (!IsBranch (line) && line.bytes[0] != kJsr && line.bytes[0] != kJmp))
        {
            continue;
        }

        before = m_code.upper_bound (*operand);

        if (before == m_code.begin())
        {
            continue;
        }

        --before;

        if (!TryDecode (before->first, line) || *operand >= before->first + line.bytes.size())
        {
            continue;
        }

        isBit   = (line.bytes[0] == kBit || line.bytes[0] == kBitZeroPage) && *operand == before->first + 1;
        start   = (!isBit && next <= before->first && *operand - next <= kMaxSkip) ? next : before->first;
        isEntry = std::ranges::any_of (m_hints.entryPoints, [&] (Word entry) { return entry >= start && entry < *operand; });

        if (!isEntry && !m_skipped.contains (start))
        {
            m_skipped.emplace (start, *operand);
            added = true;
        }
    }

    return added;
}





////////////////////////////////////////////////////////////////////////////////
//
//  CodeWalk6502::GetReferences
//
////////////////////////////////////////////////////////////////////////////////

std::set<uint32_t> CodeWalk6502::GetReferences() const
{
    std::set<uint32_t>  references;



    for (const auto & [address, widths] : m_code)
    {
        DisassembledInstruction  line;
        std::optional<Word>      operand;

        if (!TryDecode (address, line))
        {
            continue;
        }

        operand = Disassembler::GetOperandAddress (m_instructionSet, line);

        if (operand.has_value() && IsInProgram (*operand))
        {
            references.insert (*operand);
        }
    }

    for (uint32_t call : m_mliCalls)
    {
        uint32_t  at = call - m_origin;

        if (at + kMliBytes <= m_bytes.size())
        {
            Word  list = (Word) (m_bytes[at + 1] | (m_bytes[at + 2] << 8));

            if (IsInProgram (list))
            {
                references.insert (list);
            }
        }
    }

    return references;
}





////////////////////////////////////////////////////////////////////////////////
//
//  CodeWalk6502::CanStartLine
//
////////////////////////////////////////////////////////////////////////////////

bool CodeWalk6502::CanStartLine (uint32_t address) const
{
    auto                     before = m_code.upper_bound (address);
    DisassembledInstruction  line;
    bool                     inside = false;



    if (!m_code.contains (address) && before != m_code.begin())
    {
        --before;
        inside = TryDecode (before->first, line) && address < before->first + line.bytes.size();
    }

    for (uint32_t call : m_mliCalls)
    {
        inside |= address > call && address < call + kMliBytes;
    }

    return !inside;
}





////////////////////////////////////////////////////////////////////////////////
//
//  CodeWalk6502::GetUnfollowedJumps
//
//  In address order. A PHA just before an RTS is the usual way to jump to an
//  address from a table: the RTS takes the two bytes the program pushed.
//
////////////////////////////////////////////////////////////////////////////////

std::vector<UnfollowedJump> CodeWalk6502::GetUnfollowedJumps() const
{
    std::vector<UnfollowedJump>  jumps;



    for (const auto & [address, widths] : m_code)
    {
        DisassembledInstruction  line;
        std::optional<Word>      operand;
        Byte                     opcode        = 0;
        bool                     isPointer     = false;
        bool                     isAfterPush   = false;
        bool                     isDestination = false;

        if (!TryDecode (address, line))
        {
            continue;
        }

        opcode        = line.bytes[0];
        operand       = Disassembler::GetOperandAddress (m_instructionSet, line);
        isPointer     = line.mnemonic == "JMP" && (opcode == kJmpIndirect || opcode == kJmpIndexed);
        isAfterPush   = opcode == kRts && m_code.contains (address - 1) && m_bytes[address - 1 - m_origin] == kPha;
        isDestination = (IsBranch (line) || opcode == kJsr || opcode == kJmp) && operand.has_value() && IsInProgram (*operand);

        if (isPointer)
        {
            jumps.push_back (UnfollowedJump { (Word) address, UnfollowedJump::Reason::Pointer, operand.value_or ((Word) 0) });
        }
        else if (isAfterPush)
        {
            jumps.push_back (UnfollowedJump { (Word) address, UnfollowedJump::Reason::PushedAddress, 0 });
        }
        else if (isDestination && !m_code.contains (*operand))
        {
            jumps.push_back (UnfollowedJump { (Word) address, UnfollowedJump::Reason::NoInstruction, *operand });
        }
    }

    return jumps;
}





////////////////////////////////////////////////////////////////////////////////
//
//  CodeWalk6502::IsBranch
//
////////////////////////////////////////////////////////////////////////////////

bool CodeWalk6502::IsBranch (const DisassembledInstruction & line)
{
    return std::ranges::any_of (s_kBranches,          [&] (const char * name)   { return line.mnemonic == name; }) ||
           std::ranges::any_of (s_kBitBranchPrefixes, [&] (const char * prefix) { return line.mnemonic.starts_with (prefix); });
}





////////////////////////////////////////////////////////////////////////////////
//
//  CodeWalk6502::EndsPath
//
////////////////////////////////////////////////////////////////////////////////

bool CodeWalk6502::EndsPath (const DisassembledInstruction & line)
{
    return std::ranges::any_of (s_kEnds, [&] (const char * name) { return line.mnemonic == name; });
}





////////////////////////////////////////////////////////////////////////////////
//
//  CodeWalk6502::TryDecode
//
////////////////////////////////////////////////////////////////////////////////

bool CodeWalk6502::TryDecode (uint32_t address, DisassembledInstruction & outLine) const
{
    return Disassembler::TryDecodeOne (m_bytes, address - m_origin, m_origin, m_instructionSet, m_options, outLine);
}





////////////////////////////////////////////////////////////////////////////////
//
//  CodeWalk6502::TraceTarget::TryRead
//
////////////////////////////////////////////////////////////////////////////////

bool CodeWalk6502::TraceTarget::TryRead (uint32_t address, Byte & outValue) const
{
    if (!m_walk.IsInProgram (address))
    {
        return false;
    }

    outValue = m_walk.m_bytes[address - m_walk.m_origin];
    return true;
}





////////////////////////////////////////////////////////////////////////////////
//
//  CodeWalk6502::TraceTarget::TryStep
//
//  An opcode the processor doesn't have is not code, and neither is a BRK
//  unless the hints allow it.
//
////////////////////////////////////////////////////////////////////////////////

bool CodeWalk6502::TraceTarget::TryStep (uint32_t address, CodeWidths & ioWidths, CodeStep & outStep) const
{
    DisassembledInstruction  line;
    std::optional<Word>      operand;
    Byte                     opcode  = 0;
    bool                     isBrk   = false;



    (void) ioWidths;

    if (!m_walk.IsInProgram (address) || !m_walk.TryDecode (address, line))
    {
        return false;
    }

    opcode = line.bytes[0];
    isBrk  = opcode == kBrk;

    if (isBrk && !m_walk.m_hints.brkIsCode)
    {
        return false;
    }

    operand               = Disassembler::GetOperandAddress (m_walk.m_instructionSet, line);
    outStep.length        = (uint32_t) line.bytes.size();
    outStep.looksLikeData = isBrk || Disassembler::IsUndocumented (m_walk.m_instructionSet, opcode);
    outStep.stops         = EndsPath (line);

    if (IsBranch (line) && operand.has_value())
    {
        outStep.targets.push_back (*operand);
        outStep.looksLikeData |= !m_walk.IsInProgram (*operand);
    }

    if ((opcode == kJsr || opcode == kJmp) && operand.has_value())
    {
        outStep.targets.push_back (*operand);
        outStep.looksLikeData |= !m_walk.IsInProgram (*operand) && !IsOutsideCall (*operand);

        if (opcode == kJsr && m_walk.m_options.mliEntry.has_value() && *operand == *m_walk.m_options.mliEntry)
        {
            outStep.inlineData = kMliBytes;
        }
    }

    return true;
}





////////////////////////////////////////////////////////////////////////////////
//
//  CodeWalk6502::TraceTarget::IsOutsideCall
//
//  Whether a JSR or JMP outside the program goes somewhere code is: the ROM
//  and I/O, page 3's vectors, the ProDOS global page and BASIC.SYSTEM's, or an
//  address with a name.
//
////////////////////////////////////////////////////////////////////////////////

bool CodeWalk6502::TraceTarget::IsOutsideCall (Word target) const
{
    const std::map<Word, std::string>  * symbols = m_walk.m_options.symbols;



    return target >= kGlobals || (target >= kPage3 && target < kPage4) || (symbols != nullptr && symbols->contains (target));
}
