#include "Pch.h"

#include "Ui/Debugger/CodeViews.h"
#include "Ui/Debugger/CodeAnnotations.h"
#include "Ui/Debugger/DebuggerCommandLines.h"
#include "Ui/Debugger/InstructionLookup.h"
#include "Ui/Debugger/Z80CodeAnnotations.h"

#include "Debugger/DebugAddress.h"
#include "Debugger/DebugSession.h"
#include "Debugger/Handlers/DataDirectiveHandlers.h"
#include "Disassembler.h"





////////////////////////////////////////////////////////////////////////////////
//
//  CodeViews::BuildCodeViews
//
//  Each disassembly view open, the first always; one of them follows the
//  PC and the rest stay where they were put. One job for every view, since
//  where a view starts depends on where the others are.
//
////////////////////////////////////////////////////////////////////////////////

void CodeViews::BuildCodeViews (DebugSession & session, DebuggerViewSnapshot & snapshot) const
{
    for (int view = 0; view < kMaxCodeViews; view++)
    {
        if (view == 0 || m_code[(size_t) view].open)
        {
            snapshot.codeViews[(size_t) view]  = BuildCode (session, snapshot, view);
            snapshot.codeOpen[(size_t) view]   = true;
            snapshot.codeSpace[(size_t) view]  = m_code[(size_t) view].space;
            snapshot.codeSelect[(size_t) view]       = m_code[(size_t) view].selectOn;
            snapshot.codeSelectSerial[(size_t) view] = m_code[(size_t) view].selectSerial;

            if (snapshot.isPaused && !snapshot.codeSpace[(size_t) view].empty())
            {
                snapshot.codeSpaceFind[(size_t) view] = BuildSpaceFindLines (session, snapshot.codeSpace[(size_t) view]);
            }
        }
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  CodeViews::SetCodeSpace
//
//  A view moved by its top line stays where it is when the space has its
//  addresses, so the same rows change to another bank's bytes.
//
////////////////////////////////////////////////////////////////////////////////

void CodeViews::SetCodeSpace (const std::string & space, Word address, bool isTop, int view)
{
    CodeView  & v = m_code[(size_t) view];



    v.space        = space;
    v.scrollLines  = 0;
    v.scrolledAtMs = (isTop || !space.empty()) ? std::optional<uint64_t> (m_clock()) : v.scrolledAtMs;

    if (isTop)
    {
        v.address    = address;
        v.centerOnPc = false;
        v.centerOn.reset();
        v.navigatedTo.reset();
        v.pinnedAtPc.reset();
        return;
    }

    v.centerOn    = address;
    v.navigatedTo = address;
}





////////////////////////////////////////////////////////////////////////////////
//
//  CodeViews::HasCodeSpace
//
////////////////////////////////////////////////////////////////////////////////

bool CodeViews::HasCodeSpace() const
{
    return std::ranges::any_of (m_code, [] (const CodeView & view) { return !view.space.empty(); });
}





////////////////////////////////////////////////////////////////////////////////
//
//  CodeViews::TrySelectSpace
//
//  Selects a view's space on the target, or returns it to the current view
//  for an empty one. False for a space the machine doesn't have.
//
////////////////////////////////////////////////////////////////////////////////

bool CodeViews::TrySelectSpace (DebugSession & session, const std::string & space)
{
    return session.GetTarget().TrySelectMemorySpace (space) && !space.empty();
}





////////////////////////////////////////////////////////////////////////////////
//
//  CodeViews::BuildSpaceFindLines
//
//  The space's lines from the start of each of its ranges, each range
//  decoded forward with its symbols as the view decodes it. The key is a
//  hash of the bytes and of the symbol, debug file and data revisions.
//
////////////////////////////////////////////////////////////////////////////////

CodeViews::FindLinesPtr CodeViews::BuildSpaceFindLines (DebugSession & session, const std::string & space) const
{
    static constexpr uint64_t      kFnvOffset = 1469598103934665603ull;
    static constexpr uint64_t      kFnvPrime  = 1099511628211ull;
    std::vector<DebugMemorySpace>  spaces;
    auto                           made       = std::make_shared<std::vector<DebuggerViewSnapshot::CodeLine>>();
    uint64_t                       key        = kFnvOffset;



    if ((!m_isSpaceFindAsked && (m_spaceFindLines == nullptr || m_spaceFindWord != space)) || !TrySelectSpace (session, space))
    {
        return nullptr;
    }

    session.GetTarget().GetMemorySpaces (spaces);
    std::erase_if (spaces, [&space] (const DebugMemorySpace & each) { return each.word != space; });

    for (const DebugMemorySpace & range : spaces)
    {
        for (uint32_t at = range.first; at <= range.last; at++)
        {
            Byte  value = 0;

            (void) session.GetTarget().TryPeek ((Word) at, value);
            key = (key ^ value) * kFnvPrime;
        }
    }

    key = (key ^ session.GetSymbols().GetRevision()) * kFnvPrime;
    key = (key ^ session.GetFiles().GetFilesRevision()) * kFnvPrime;
    key = (key ^ session.GetDataBlocks().GetAll().size()) * kFnvPrime;

    if (m_spaceFindLines != nullptr && m_spaceFindWord == space && m_spaceFindKey == key)
    {
        (void) TrySelectSpace (session, std::string());
        return m_spaceFindLines;
    }

    for (const DebugMemorySpace & range : spaces)
    {
        for (uint32_t at = range.first; m_isSpaceFindAsked && at <= range.last; )
        {
            DisassemblyLineList::Line       line;
            DebuggerViewSnapshot::CodeLine  row;

            line.address = (Word) at;
            line.length  = (decltype (line.length)) std::max<Word> (1, InstructionLookup::GetInstructionLength (session, (Word) at));

            if (MakeFindLine (session, line, row))
            {
                made->push_back (std::move (row));
            }

            at += line.length;
        }
    }

    (void) TrySelectSpace (session, std::string());

    if (!m_isSpaceFindAsked)
    {
        return nullptr;
    }

    m_isSpaceFindAsked = false;
    m_spaceFindWord    = space;
    m_spaceFindKey     = key;
    m_spaceFindLines   = std::move (made);
    return m_spaceFindLines;
}





////////////////////////////////////////////////////////////////////////////////
//
//  CodeViews::SelectProcessor
//
//  Each processor has its place in every view, so a change to the other one and
//  back returns to the same lines. Whether a view is open and how many lines it
//  has are the same for both.
//
////////////////////////////////////////////////////////////////////////////////

void CodeViews::SelectProcessor (DebugProcessor processor) const
{
    if (processor == m_processor)
    {
        return;
    }

    for (size_t view = 0; view < kMaxCodeViews; view++)
    {
        CodeView  other = m_otherCode[view];



        other.visible    = m_code[view].visible;
        other.lines      = m_code[view].lines;
        other.open       = m_code[view].open;
        other.isMenuHeld = m_code[view].isMenuHeld;

        m_otherCode[view] = std::exchange (m_code[view], std::move (other));
    }

    m_processor = processor;
}





////////////////////////////////////////////////////////////////////////////////
//
//  CodeViews::TakeImage
//
//  The 64 KB at the current processor's addresses.
//
////////////////////////////////////////////////////////////////////////////////

void CodeViews::TakeImage (DebugSession & session, DebugMemoryImage & image)
{
    Byte  value = 0;



    if (session.GetProcessor() != DebugProcessor::Z80)
    {
        session.GetTarget().TakeMemoryImage (image);
        return;
    }

    for (size_t address = 0; address < DebugMemoryImage::kBytes; address++)
    {
        image.readable[address] = session.GetTarget().TryPeekZ80 ((Word) address, value);
        image.bytes[address]    = value;
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  CodeViews::IsRom
//
//  A Premium SoftCard IIe's memory has no ROM and no 6502 address.
//
////////////////////////////////////////////////////////////////////////////////

bool CodeViews::IsRom (DebugSession & session, Word address)
{
    Word          apple  = address;
    bool          isZ80  = session.GetProcessor() == DebugProcessor::Z80;
    bool          isBus  = !isZ80 || session.GetTarget().TryGet6502Address (address, apple);
    MemoryRegion  region = session.GetTarget().GetRegion (apple);



    return isBus && (region == MemoryRegion::Rom || region == MemoryRegion::SlotRom);
}





////////////////////////////////////////////////////////////////////////////////
//
//  CodeViews::FindMemory
//
//  The 6502 address of the memory at a Z80 address, if it has one.
//
////////////////////////////////////////////////////////////////////////////////

std::optional<Word> CodeViews::FindMemory (DebugSession & session, Word address)
{
    Word  apple = 0;



    return session.GetTarget().TryGet6502Address (address, apple) ? std::optional<Word> (apple) : std::nullopt;
}





////////////////////////////////////////////////////////////////////////////////
//
//  CodeViews::GetFindLines
//
//  Only a paused machine's, and only once they were made from the line list
//  as it is now.
//
////////////////////////////////////////////////////////////////////////////////

std::shared_ptr<const std::vector<DebuggerViewSnapshot::CodeLine>> CodeViews::GetFindLines (bool isPaused) const
{
    std::lock_guard<std::mutex>  held (m_lineListMutex);



    return (isPaused && m_findLinesVersion == m_lineList.GetVersion()) ? m_findLines : nullptr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  CodeViews::BuildCode
//
//  One disassembly view's lines, from where ChooseCodeStart puts it. A view
//  of a memory space is disassembled with the target reading that space, and
//  a space the machine doesn't have, such as one set before the machine
//  changed, is dropped. The PC's marker, the breakpoints and the values are
//  the CPU's, so a line has them only where the CPU accesses the line's
//  memory.
//
////////////////////////////////////////////////////////////////////////////////

std::vector<DebuggerViewSnapshot::CodeLine> CodeViews::BuildCode (DebugSession & session, const DebuggerViewSnapshot & snapshot, int view) const
{
    CodeView                                     & v         = m_code[(size_t) view];
    std::vector<DebuggerViewSnapshot::CodeLine>    lines;
    DisassemblyData                                code;
    std::vector<DisassemblyLine>                 & listed    = code.lines;
    IDebugTarget                                 & target    = session.GetTarget();
    DebugAddress                                   space;
    Word                                           start     = 0;
    MemoryRegion                                   region    = MemoryRegion::MainRam;
    bool                                           isPcShown = false;
    bool                                           isZ80     = session.GetProcessor() == DebugProcessor::Z80;
    HRESULT                                        hr        = S_OK;



    if (!v.space.empty())
    {
        hr = DebugAddress::Parse (v.space + DebugAddress::kColon + '0', DebugAddress::kColon, space);
    }

    if (!v.space.empty() && (FAILED (hr) || !TrySelectSpace (session, v.space)))
    {
        v.space.clear();
    }

    start     = ChooseCodeStart (session, snapshot.pc, view, !snapshot.isPaused);
    space     = v.space.empty() ? DebugAddress() : space;
    isPcShown = snapshot.isPaused && (space.IsCurrentView() || !target.TryGetRegion (DebugAddress::MakeInSpace (space, snapshot.pc), region) ||
                                      space.IsSameSpace (target.ResolveCurrentView (snapshot.pc)));

    //  As many lines as the pane has room for, stopping at $FFFF rather than
    //  wrapping below the start.
    (void) DataDirectiveHandlers::DisassembleCurrent (session, start, std::nullopt, v.lines, code,
                                                      isPcShown ? std::optional<Word> (snapshot.pc) : std::nullopt, v.navigatedTo);

    if (!space.IsCurrentView())
    {
        (void) TrySelectSpace (session, std::string());
    }

    v.shown.clear();

    for (const DisassemblyLine & line : listed)
    {
        DebuggerViewSnapshot::CodeLine  row;
        std::string                     bytes;



        for (Byte b : line.instruction.bytes)
        {
            bytes += std::format ("{:02X} ", b);
        }

        row.address       = line.instruction.address;
        row.bytes         = bytes.empty() ? bytes : bytes.substr (0, bytes.size() - 1);
        row.instruction   = line.instruction.operand.empty() ? line.instruction.mnemonic
                                                             : line.instruction.mnemonic + " " + line.GetShownOperand();
        row.label         = line.label;
        row.dataOrigin    = line.dataOrigin;
        row.space         = target.ResolveCurrentView (row.address);

        //  A fixed space has the line's address, or the line is outside it
        //  and in the current view.
        if (!space.IsCurrentView() && target.TryGetRegion (DebugAddress::MakeInSpace (space, row.address), region))
        {
            row.isMapped     = row.space == DebugAddress::MakeInSpace (space, row.address);
            row.space        = DebugAddress::MakeInSpace (space, row.address);
            row.commandSpace = v.space;
            row.isRom        = region == MemoryRegion::Rom || region == MemoryRegion::SlotRom;
        }
        else
        {
            row.isRom = IsRom (session, row.address);
        }

        row.isCurrent      = row.isMapped && row.address == snapshot.pc;
        row.isBranchedFrom = row.isMapped && snapshot.branchedFrom == row.address;
        row.target        = line.instruction.hasTarget ? std::optional<Word> (line.instruction.target) : std::nullopt;
        //  Only while the machine is paused (FR-110): a running machine
        //  is somewhere else by the time these are drawn. A data line isn't
        //  an instruction, so it doesn't have them.
        //
        //  ONE RUN ANSWERS BOTH COLUMNS. What the instruction reads is
        //  the left annotation and what it leaves is the right one, and
        //  both come from the same trip through the core.
        if (snapshot.isPaused && isZ80 && line.dataOrigin == DataOrigin::None)
        {
            AnnotateZ80 (session, line, row);
        }
        else if (snapshot.isPaused && row.isMapped && line.dataOrigin == DataOrigin::None)
        {
            const Cpu6502Registers    & now     = session.GetTarget().GetRegisters();
            InstructionTouches::Result  touches = InstructionTouches::FindInSession (session, now, line.instruction.address,
                                                                                     (Word) line.instruction.bytes.size());

            row.annotationParts = CodeAnnotations::GetAnnotationParts (session, line, now, touches);
            row.annotation      = CodeAnnotations::ComposeAnnotation (row.annotationParts, true, false);

            row.effect     = row.isCurrent ? CodeAnnotations::GetEffect (session, now, touches,
                                                                         (Word) (line.instruction.address + line.instruction.bytes.size()))
                                           : std::string();

            if (row.isCurrent && row.target.has_value() && touches.isKnown)
            {
                row.isTargetTaken = touches.after.pc == *row.target;
            }
        }

        if (isZ80)
        {
            row.memory        = FindMemory (session, row.address);
            row.isZ80         = true;
            row.z80Operand    = line.instruction.hasOperandAddress ? std::optional<Word> (line.instruction.operandAddress) : std::nullopt;
            row.operandMemory = row.z80Operand.has_value() ? FindMemory (session, *row.z80Operand) : std::nullopt;
            row.z80OperandSymbol = line.operandSymbol;
        }

        if (line.instruction.hasOperandAddress || (!isZ80 && line.instruction.operand.starts_with ("(")))
        {
            row.memoryOperand = line.instruction.operand;
            row.shownOperand  = line.GetShownOperand();
        }

        for (const DebuggerViewSnapshot::BreakpointLine & bp : snapshot.breakpoints)
        {
            if ((DebuggerCommandLines::IsCodeBreakpointAt (bp, row.address, snapshot.processor) && IsBreakpointInLine (bp, row)) ||
                (!isZ80 && row.isMapped && DebuggerCommandLines::IsDiskRoutineAt (bp, row.address)))
            {
                row.isEnabled     = row.hasBreakpoint ? (row.isEnabled || bp.enabled) : bp.enabled;
                row.hasBreakpoint = true;
            }
        }

        lines.push_back (row);

        v.shown.push_back (row.address);

        if ((int) lines.size() >= v.lines)
        {
            break;
        }
    }


    return lines;
}





////////////////////////////////////////////////////////////////////////////////
//
//  CodeViews::IsBreakpointInLine
//
//  Whether a breakpoint at a line's address stops in the line's memory: one
//  set for every bank stops wherever the address is mapped, so it is marked
//  in every bank's view.
//
////////////////////////////////////////////////////////////////////////////////

bool CodeViews::IsBreakpointInLine (const DebuggerViewSnapshot::BreakpointLine & breakpoint, const DebuggerViewSnapshot::CodeLine & line)
{
    return breakpoint.info.space.IsInScope (line.space);
}





////////////////////////////////////////////////////////////////////////////////
//
//  CodeViews::AnnotateZ80
//
//  What a line of Z80 code reads, and on the PC's line, what it changes.
//
////////////////////////////////////////////////////////////////////////////////

void CodeViews::AnnotateZ80 (DebugSession & session, const DisassemblyLine & line, DebuggerViewSnapshot::CodeLine & row)
{
    const Z80Registers             now     = session.GetTarget().GetZ80Registers();
    Z80InstructionTouches::Result  touches = Z80InstructionTouches::Find (session.GetContext (DebugProcessor::Z80), now, row.address);



    row.annotationParts = Z80CodeAnnotations::GetAnnotationParts (session, line, now, touches);
    row.annotation      = CodeAnnotations::ComposeAnnotation (row.annotationParts, true, false);

    if (!row.isCurrent)
    {
        return;
    }

    row.effect = Z80CodeAnnotations::GetEffect (session, now, touches, (Word) (row.address + line.instruction.bytes.size()));

    if (row.target.has_value() && touches.isKnown)
    {
        row.isTargetTaken = touches.after.pc == *row.target;
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  CodeViews::OpenCodeView
//
////////////////////////////////////////////////////////////////////////////////

void CodeViews::OpenCodeView (int view, Word address)
{
    if (view < 1 || view >= kMaxCodeViews)
    {
        return;
    }

    m_code[(size_t) view].open = true;
    SetCodeAddress (std::nullopt, view);
    CenterCodeOn   (address, view);
}





////////////////////////////////////////////////////////////////////////////////
//
//  CodeViews::OpenCodeViewAt
//
////////////////////////////////////////////////////////////////////////////////

void CodeViews::OpenCodeViewAt (int view, Word top)
{
    if (view < 1 || view >= kMaxCodeViews)
    {
        return;
    }

    m_code[(size_t) view].open = true;
    m_code[(size_t) view].space.clear();
    SetCodeAddress (top, view);
}





////////////////////////////////////////////////////////////////////////////////
//
//  CodeViews::CloseCodeView
//
////////////////////////////////////////////////////////////////////////////////

void CodeViews::CloseCodeView (int view)
{
    if (view < 1 || view >= kMaxCodeViews)
    {
        return;
    }

    m_code[(size_t) view].open = false;
    m_code[(size_t) view].space.clear();

    if (m_follow == view)
    {
        SetFollowView (0);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  CodeViews::SetFollowView
//
//  The view giving up the PC is pinned where it stands, so it does not jump;
//  the one taking it follows from where it is, re-anchoring only once the PC
//  is off its lines.
//
////////////////////////////////////////////////////////////////////////////////

void CodeViews::SetFollowView (int view)
{
    CodeView  & from = m_code[(size_t) m_follow];



    if (view < 0 || view >= kMaxCodeViews || !IsCodeViewOpen (view) || view == m_follow)
    {
        return;
    }

    if (!from.address.has_value())
    {
        from.address = from.shown.empty() ? from.followAnchor : from.shown.front();
    }

    m_follow = view;
    SetCodeAddress (std::nullopt, view);
}





////////////////////////////////////////////////////////////////////////////////
//
//  CodeViews::SetCodeLines
//
////////////////////////////////////////////////////////////////////////////////

void CodeViews::SetCodeLines (int lines, int view)
{
    //  A pane too short to hold anything still gets a line; the ceiling keeps
    //  a dragged-tall pane from disassembling half the address space.
    m_code[(size_t) view].lines = (std::clamp) (lines, 1, 200);
}





////////////////////////////////////////////////////////////////////////////////
//
//  CodeViews::HoldCode
//
//  The top line of a view following the PC is pinned, and ChooseCodeStart
//  returns it until the menu closes and the scroll pause runs out.
//
////////////////////////////////////////////////////////////////////////////////

void CodeViews::HoldCode (bool isHeld, int view)
{
    CodeView  & v = m_code[(size_t) view];



    v.isMenuHeld   = isHeld;
    v.scrolledAtMs = m_clock();

    if (isHeld && !v.address.has_value())
    {
        v.address = v.followAnchor;
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  CodeViews::CenterOnLoad
//
//  The first build after another C program loads moves the PC to the middle
//  of the view that follows it, as Follow PC does.
//
////////////////////////////////////////////////////////////////////////////////

void CodeViews::CenterOnLoad (const std::shared_ptr<const CDebugInfo> & info) const
{
    bool  isNewProgram = info != nullptr && info != m_loadedInfo;



    m_loadedInfo = info;

    if (isNewProgram)
    {
        ShowPcIn (m_follow);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  CodeViews::ChooseCodeStart
//
//  A pinned pane stays where it was put. A following pane MOVES ONLY WHEN IT
//  HAS TO: while the PC is among the lines already shown, the anchor is left
//  alone and the marker moves down the rows the user is reading. Anchoring on
//  the PC itself, which is what this replaces, re-disassembled from a new
//  address on every snapshot -- a window that never holds still, and one that
//  always showed the PC on its top line with nothing above it.
//
//  When the PC does leave, it comes back in the MIDDLE, so what led there is
//  on screen with it. With source rows, only some of the lines fit in the
//  view, and the window reports how many: the PC on a line past those has
//  left, and the middle is theirs. In a C program, a stopped machine's PC
//  within kEdgeLines of the top or bottom of the view has left too.
//
//  While the machine runs, a view the user scrolled isn't moved until
//  kScrollHoldMs pass with no more scrolling, so the code near the PC can
//  be read while the PC moves, nor while its menu is open. Once the pause
//  ends, the PC is put in the view's middle: following from where the user
//  scrolled to put the PC on the view's top or bottom row.
//
////////////////////////////////////////////////////////////////////////////////

Word CodeViews::ChooseCodeStart (DebugSession & session, Word pc, int view, bool isRunning) const
{
    CodeView  & v       = m_code[(size_t) view];
    size_t      inView  = (v.visible > 0) ? (std::min) ((size_t) v.visible, v.shown.size()) : v.shown.size();
    int         half    = ((v.visible > 0) ? (std::min) (v.visible, v.lines) : v.lines) / 2;
    auto        pcAt    = std::find (v.shown.begin(), v.shown.begin() + (std::ptrdiff_t) inView, pc);
    bool        shown   = pcAt != v.shown.begin() + (std::ptrdiff_t) inView;
    size_t      index   = (size_t) (pcAt - v.shown.begin());
    bool        isNear  = false;
    bool        isC     = session.GetFiles().GetCDebugInfo() != nullptr;
    bool        isHeld  = isRunning && (v.isMenuHeld || (v.scrolledAtMs.has_value() && m_clock() - *v.scrolledAtMs < kScrollHoldMs));
    bool        hasHold = isRunning && v.scrolledAtMs.has_value();
    Word        top     = 0;



    isNear = shown && !isRunning && view == m_follow && inView > (size_t) (2 * kEdgeLines + 1) &&
             (index < (size_t) kEdgeLines || index >= inView - (size_t) kEdgeLines) && isC;
    shown  = shown && !isNear;

    if (v.centerOnPc)
    {
        v.centerOn   = pc;
        v.centerOnPc = false;
    }

    //  The following view put somewhere -- scrolled, or navigated to -- is
    //  pinned only until the PC moves. It then follows again from its place,
    //  so a PC on its lines moves the marker, not the view. A scroll pause
    //  that runs out while the machine runs puts the PC in the middle.
    if (view == m_follow && v.address.has_value() && v.pinnedAtPc.has_value() && (*v.pinnedAtPc != pc || hasHold) && !isHeld)
    {
        //  The PC is followed in the current view.
        if (!v.space.empty())
        {
            v.space.clear();
            (void) TrySelectSpace (session, std::string());
            shown   = false;
            hasHold = true;
        }

        v.followAnchor = hasHold ? FindStartAbove (session, pc, half, false) : *v.address;
        v.address.reset();
        v.pinnedAtPc.reset();
        v.scrolledAtMs.reset();
    }

    //  A view that does not follow the PC and has not been put anywhere
    //  starts with the PC in its middle, and stays there after.
    if (view != m_follow && !v.address.has_value() && !v.centerOn.has_value())
    {
        v.centerOn = pc;
    }

    //  A navigation: the address in the middle, or as far down as there are
    //  instructions above it to fill the lines over it.
    if (v.centerOn.has_value())
    {
        top = *v.centerOn;

        for (int above = half; above > 0 && top == *v.centerOn; above--)
        {
            top = FindStartAbove (session, *v.centerOn, above, !v.space.empty());
        }

        v.address = top;
        v.centerOn.reset();
    }

    if (v.scrollLines != 0)
    {
        top = v.address.value_or (shown ? v.followAnchor : FindStartAbove (session, pc, half, !v.space.empty()));

        v.address     = ScrollCodeTop (session, top, v.lines, v.scrollLines, !v.space.empty());
        v.scrollLines = 0;
    }

    if (v.address.has_value())
    {
        if (!v.pinnedAtPc.has_value())
        {
            v.pinnedAtPc = pc;
        }

        return *v.address;
    }

    v.pinnedAtPc.reset();

    if (!shown)
    {
        v.followAnchor = FindStartAbove (session, pc, half, !v.space.empty());
    }

    return v.followAnchor;
}





////////////////////////////////////////////////////////////////////////////////
//
//  CodeViews::ScrollCodeTop
//
//  The top line of a pane of `lines` lines moved `count` instructions from
//  `top`, down when positive. Down goes no further than the page whose last
//  line holds $FFFF, as up stops at $0000, so the pane always fills.
//
////////////////////////////////////////////////////////////////////////////////

Word CodeViews::ScrollCodeTop (DebugSession & session, Word top, int lines, int count, bool isFixed) const
{
    Word            from   = top;
    Word            last   = 0;
    int             shown  = 1;
    DataBlockEntry  block;
    DataOrigin      origin = DataOrigin::None;



    //  While the line list is built, a scroll is its lines after the top
    //  line or before it, with the pane's lines filled at the end of memory.
    if (StepLineList (top, count, isFixed).has_value())
    {
        Word  lowest = *StepLineList (0xFFFF, -(std::max) (0, lines - 1), isFixed);



        return (std::min) (*StepLineList (top, count, isFixed), lowest);
    }

    for (int i = 0; i < count && top < 0xFFFF; i++)
    {
        Word  next = (Word) (top + InstructionLookup::GetInstructionLength (session, top));

        top = (next > top) ? next : top;
    }

    if (count > 0)
    {
        last = top;

        while (shown < lines)
        {
            Word  next = (Word) (last + InstructionLookup::GetInstructionLength (session, last));

            if (next <= last)
            {
                break;
            }

            last = next;
            shown++;
        }

        if (shown < lines)
        {
            top = FindStartAbove (session, last, lines - 1, isFixed);
        }
    }

    //  Up: a data block's lines are known, so those step back one line at a
    //  time. Above code, the alignment that lands on the top line, from as
    //  many lines above as can be found; a byte at a time where none can.
    if (count < 0)
    {
        while (count < 0 && top > 0 && session.TryFindData ((Word) (top - 1), block, origin))
        {
            top = InstructionLookup::GetPreviousInstruction (session, top);
            count++;
        }

        from = top;

        for (int above = -count; above > 0 && top == from; above--)
        {
            top = FindStartAbove (session, from, above, isFixed);
        }

        if (top == from && from > 0 && count < 0)
        {
            top = (Word) (from - (Word) (std::min) ((int) from, -count));
        }
    }

    return top;
}





////////////////////////////////////////////////////////////////////////////////
//
//  CodeViews::GetCodeLabels
//
//  The addresses of the symbols that could label code, as the views'
//  decode tests each address.
//
////////////////////////////////////////////////////////////////////////////////

std::vector<Word> CodeViews::GetCodeLabels (const DebugSession & session)
{
    std::vector<Word>        labels;
    std::vector<SymbolInfo>  symbols;



    for (int table = 0; table <= (int) SymbolTableId::ProDos; table++)
    {
        if (!session.GetSymbols().IsEnabled ((SymbolTableId) table))
        {
            continue;
        }

        symbols.clear();
        session.GetSymbols().GetAll ((SymbolTableId) table, symbols);

        for (const SymbolInfo & symbol : symbols)
        {
            bool  isLabel = (session.GetProcessor() == DebugProcessor::Z80) ? DataDirectiveHandlers::IsZ80CodeLabel (session.GetSymbols(), symbol.address)
                                                                           : DataDirectiveHandlers::IsCodeLabel (session, symbol.address);



            if (isLabel)
            {
                labels.push_back (symbol.address);
            }
        }
    }

    std::ranges::sort (labels);
    labels.erase (std::unique (labels.begin(), labels.end()), labels.end());

    return labels;
}





////////////////////////////////////////////////////////////////////////////////
//
//  CodeViews::GetBranchTargets
//
//  Where each executed relative branch, JMP and JSR goes, outside the I/O
//  page, sorted. Only an instruction the machine fetched is read, so data
//  that decodes as a branch adds nothing. An indirect jump's operand is a
//  pointer and is left out.
//
////////////////////////////////////////////////////////////////////////////////

std::vector<Word> CodeViews::GetBranchTargets (const Disassembler & disassembler, const DebugMemoryImage & image)
{
    static constexpr Byte    kJmp     = 0x4C;
    static constexpr Byte    kJsr     = 0x20;
    static constexpr Word    kIoFirst = 0xC000;
    static constexpr Word    kIoLast  = 0xC0FF;
    static constexpr size_t  kBranch  = 2;
    std::vector<Word>        targets;



    for (size_t at = 0; at + Disassembler::kMaxInstructionBytes <= DebugMemoryImage::kBytes; at++)
    {
        DisassembledInstruction  instruction;
        Byte                     opcode      = image.bytes[at];
        HRESULT                  hr          = S_OK;
        bool                     isCandidate = image.fetched[at] && (opcode == kJmp || opcode == kJsr || disassembler.GetLength (opcode) == kBranch);



        if (!isCandidate)
        {
            continue;
        }

        hr = disassembler.DisassembleOne ((Word) at, std::span<const Byte> (&image.bytes[at], Disassembler::kMaxInstructionBytes), instruction);
        IGNORE_RETURN_VALUE (hr, S_OK);

        if (instruction.hasTarget && (instruction.target < kIoFirst || instruction.target > kIoLast))
        {
            targets.push_back (instruction.target);
        }
    }

    std::ranges::sort (targets);
    targets.erase (std::unique (targets.begin(), targets.end()), targets.end());

    return targets;
}





////////////////////////////////////////////////////////////////////////////////
//
//  CodeViews::RefreshLineList
//
//  While the machine runs, nothing builds the list and the views decode as
//  they did. Paused, the list is built again only when what it is built
//  from changed: memory, the fetch bits, the known starts, the marks, the
//  debug file or the symbols, which a step, an edit, Load file, a symbol
//  edit and a seek all change.
//
////////////////////////////////////////////////////////////////////////////////

void CodeViews::RefreshLineList (DebugSession & session, bool isPaused, const CallStackData & calls) const
{
    static constexpr uint64_t    kFnvOffset   = 1469598103934665603ull;
    static constexpr uint64_t    kFnvPrime    = 1099511628211ull;
    auto                         image        = std::make_unique<DebugMemoryImage>();
    Disassembler                 disassembler (session.GetTarget().GetInstructionSet());
    DisassemblyLineList::Inputs  inputs;
    std::vector<Word>            targets;
    uint64_t                     hash         = kFnvOffset;
    Word                         pc           = session.GetProcessorPc();
    DebugAddress                 mapped;
    auto                         mix          = [&hash] (uint64_t value) { hash = (hash ^ value) * kFnvPrime; };
    bool                         isZ80        = session.GetProcessor() == DebugProcessor::Z80;
    std::unique_lock<std::mutex> held (m_lineListMutex);



    m_isLineListLive = isPaused;

    if (!isPaused)
    {
        return;
    }

    TakeImage (session, *image);

    for (size_t at = 0; at < DebugMemoryImage::kBytes; at += 8)
    {
        uint64_t  word = 0;

        std::memcpy (&word, &image->bytes[at], sizeof (word));
        mix (word);
    }

    mix (std::hash<std::bitset<DebugMemoryImage::kBytes>> {} (image->fetched));
    inputs.starts  = isZ80 ? std::vector<Word> { pc } : GetKnownStarts (calls, pc, *image);
    inputs.labels  = GetCodeLabels (session);
    inputs.pc      = pc;
    inputs.machine = session.GetTarget().GetDisassemblyMachine (false, session.GetSeparator());
    inputs.isZ80   = isZ80;
    mix ((uint64_t) isZ80);

    //  An address a view was sent to starts a line, so it has its row even
    //  inside an instruction decoded from the bytes before it.
    for (int view = 0; view < kMaxCodeViews; view++)
    {
        const std::optional<Word> & navigatedTo = m_code[(size_t) view].navigatedTo;

        if (IsCodeViewOpen (view) && m_code[(size_t) view].space.empty() && navigatedTo.has_value() && !std::ranges::contains (inputs.starts, *navigatedTo))
        {
            inputs.starts.push_back (*navigatedTo);
        }
    }

    for (Word start : inputs.starts)
    {
        mix (start);
    }

    for (Word label : inputs.labels)
    {
        mix (label);
    }

    mix (session.GetDataBlocks().GetAll().size());

    for (const DataBlockEntry & block : session.GetDataBlocks().GetAll())
    {
        mix (((uint64_t) block.first << 16) | block.last);
        mix (((uint64_t) block.space.GetSpace() << 8) | block.space.GetBank());
    }

    //  The bank mapped in the switched region selects its symbols and data
    //  blocks.
    mapped = session.GetTarget().ResolveSelectedView (DebugAddress::kFirstBanked);
    mix (((uint64_t) mapped.GetSpace() << 8) | mapped.GetBank());
    mix (inputs.machine != nullptr);

    mix (session.GetFiles().GetDebugFileLines().size());
    mix (session.GetFiles().GetFilesRevision());
    mix (session.GetSymbols().GetRevision());

    if (m_lineList.IsBuilt() && hash == m_lineListInputs)
    {
        MakeFindTextIfRequested (session, *image, held);
        return;
    }

    for (int opcode = 0; opcode < 256; opcode++)
    {
        inputs.lengths[(size_t) opcode] = (uint8_t) disassembler.GetLength ((Byte) opcode);
    }

    if (isZ80)
    {
        inputs.image = image.get();
        m_lineList.Build (inputs);
        m_lineListInputs = hash;
        MakeFindTextIfRequested (session, *image, held);
        return;
    }

    //  The targets are found from the bytes and the fetch marks, which the
    //  hash above has, so they are found only when the list is built.
    targets = GetBranchTargets (disassembler, *image);
    session.SetBranchTargets (targets);

    inputs.labels.insert (inputs.labels.end(), targets.begin(), targets.end());
    std::ranges::sort (inputs.labels);
    inputs.labels.erase (std::unique (inputs.labels.begin(), inputs.labels.end()), inputs.labels.end());

    inputs.image      = image.get();
    inputs.debugLines = session.GetFiles().GetDebugFileLines();
    inputs.dataLine   = [&session] (Word address, bool & isMarked) -> int
    {
        DataBlockEntry   block;
        DataOrigin       origin = DataOrigin::None;
        DisassemblyData  data;



        if (!session.TryFindData (address, block, origin))
        {
            return 0;
        }

        isMarked = origin != DataOrigin::DebugFile;
        return (int) (DataDirectiveHandlers::DisassembleCurrent (session, address, std::nullopt, 1, data) - address);
    };

    m_lineList.Build (inputs);
    m_lineListInputs = hash;
    MakeFindTextIfRequested (session, *image, held);
}





////////////////////////////////////////////////////////////////////////////////
//
//  CodeViews::MakeFindTextIfRequested
//
//  The find text for the list as it is, after a find request. A line's
//  text is made again only where the line is new or its bytes, its kind or
//  the symbols and debug files changed since its text was made; every other
//  line's text is reused, so a step makes the text of the few lines it
//  changed, and only after a find request.
//
//  The caller has locked m_lineListMutex. The lock is released while the
//  text is made, so a call that takes it does not wait, and the text is stored
//  only if the list did not change meanwhile. The cache is used only by the
//  thread that builds the views.
//
////////////////////////////////////////////////////////////////////////////////

void CodeViews::MakeFindTextIfRequested (DebugSession & session, const DebugMemoryImage & image, std::unique_lock<std::mutex> & held) const
{
    std::vector<DisassemblyLineList::Line>  lines;
    DebugAddress                            mapped   = session.GetTarget().ResolveSelectedView (DebugAddress::kFirstBanked);
    uint64_t                                version  = m_lineList.GetVersion();
    uint64_t                                revision = ((uint64_t) session.GetSymbols().GetRevision() << 32) ^ session.GetFiles().GetFilesRevision() ^
                                                       ((uint64_t) session.GetDataBlocks().GetAll().size() << 48) ^
                                                       ((uint64_t) mapped.GetSpace() << 24) ^ ((uint64_t) mapped.GetBank() << 16) ^
                                                       ((uint64_t) (session.GetProcessor() == DebugProcessor::Z80) << 63);
    auto                                    made     = std::make_shared<std::vector<DebuggerViewSnapshot::CodeLine>>();



    if (!m_isFindAsked)
    {
        return;
    }

    //  The text is current; a later step doesn't make it without a find.
    if (m_findLinesVersion == version)
    {
        m_isFindAsked = false;
        return;
    }

    lines = m_lineList.GetLines();
    held.unlock();

    //  A symbol, a debug file, a data block or the bank mapped can change any
    //  line's text, so a change makes every line's text again.
    if (revision != m_findRevision)
    {
        m_findCache.clear();
        m_findRevision = revision;
    }

    m_findLinesMade = 0;
    made->reserve (lines.size());

    for (const DisassemblyLineList::Line & each : lines)
    {
        FindCacheEntry  & entry = m_findCache[each.address];
        uint64_t          key   = GetFindKey (each, image);



        if (!entry.isMade || entry.key != key)
        {
            entry.isMade = MakeFindLine (session, each, entry.line);
            entry.key    = key;
            m_findLinesMade++;
        }

        if (entry.isMade)
        {
            made->push_back (entry.line);
        }
    }

    held.lock();

    if (m_lineList.GetVersion() == version)
    {
        m_findLines        = std::move (made);
        m_findLinesVersion = version;
        m_isFindAsked      = false;
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  CodeViews::GetFindKey
//
//  A line's length, kind and bytes as one value: a line whose value matches
//  the one its text was made from has the same text.
//
////////////////////////////////////////////////////////////////////////////////

uint64_t CodeViews::GetFindKey (const DisassemblyLineList::Line & line, const DebugMemoryImage & image)
{
    static constexpr uint64_t  kFnvOffset = 1469598103934665603ull;
    static constexpr uint64_t  kFnvPrime  = 1099511628211ull;
    uint64_t                   key        = kFnvOffset;



    key = (key ^ line.length) * kFnvPrime;
    key = (key ^ (uint64_t) line.isData) * kFnvPrime;
    key = (key ^ (uint64_t) line.source) * kFnvPrime;

    for (size_t at = 0; at < line.length && line.address + at < DebugMemoryImage::kBytes; at++)
    {
        key = (key ^ image.bytes[line.address + at]) * kFnvPrime;
    }

    return key;
}





////////////////////////////////////////////////////////////////////////////////
//
//  CodeViews::MakeFindLine
//
//  A line of the list as a code line with what a find searches: its
//  address, bytes, label and instruction with its symbols, as a view's line
//  has them, and the source line it comes from. The annotation is left
//  out; it is worked out for the lines on screen alone, and its values
//  change with the registers. False where the address disassembles to no
//  line.
//
////////////////////////////////////////////////////////////////////////////////

bool CodeViews::MakeFindLine (DebugSession & session, const DisassemblyLineList::Line & each, DebuggerViewSnapshot::CodeLine & row)
{
    static constexpr char  kHex[] = "0123456789ABCDEF";
    DisassemblyData        data;



    row = DebuggerViewSnapshot::CodeLine();

    (void) DataDirectiveHandlers::DisassembleCurrent (session, each.address, std::nullopt, 1, data);

    if (data.lines.empty())
    {
        return false;
    }

    DisassemblyLine                    & line      = data.lines.front();
    size_t                               count     = std::min<size_t> (each.length, line.instruction.bytes.size());
    const std::vector<SourcePosition>  & positions = session.GetFiles().GetLineTable().GetPositionsAt (each.address);

    //  Written a character at a time; std::format per byte made the bytes
    //  the slowest part of the text.
    row.bytes.reserve (count * 3);

    for (size_t at = 0; at < count; at++)
    {
        Byte  value = line.instruction.bytes[at];

        if (at > 0)
        {
            row.bytes += ' ';
        }

        row.bytes += kHex[value >> 4];
        row.bytes += kHex[value & 0x0F];
    }

    row.address    = each.address;
    row.label      = std::move (line.label);
    row.dataOrigin = line.dataOrigin;

    if (line.instruction.operand.empty())
    {
        row.instruction = line.instruction.mnemonic;
    }
    else
    {
        std::string  shown = line.GetShownOperand();

        row.instruction.reserve (line.instruction.mnemonic.size() + 1 + shown.size());
        row.instruction  = line.instruction.mnemonic;
        row.instruction += ' ';
        row.instruction += shown;

        if (line.instruction.hasOperandAddress || (session.GetProcessor() == DebugProcessor::M6502 && line.instruction.operand.starts_with ("(")))
        {
            row.memoryOperand = line.instruction.operand;
            row.shownOperand  = std::move (shown);
        }
    }

    if (!positions.empty() && session.GetProcessor() == DebugProcessor::M6502 && session.GetFiles().IsInDebugFileBank (each.address))
    {
        row.sourceFileId = positions.front().file;
        row.sourceLine   = positions.front().line;
    }

    return true;
}





////////////////////////////////////////////////////////////////////////////////
//
//  CodeViews::GetKnownStarts
//
//  A call frame's call site is a start only where its call is in memory and
//  memory has a JSR there, so an interrupt's frame, a JSR overwritten since
//  or one switched out isn't one.
//
////////////////////////////////////////////////////////////////////////////////

std::vector<Word> CodeViews::GetKnownStarts (const CallStackData & calls, Word pc, const DebugMemoryImage & image)
{
    static constexpr Byte  kJsr   = 0x20;
    std::vector<Word>      starts = { pc };



    for (const CallStackRow & row : calls.rows)
    {
        bool  isJsr = row.frame.has_value() && row.frame->kind == CallFrameKind::Call && row.frame->site == CallSiteState::Present && image.bytes[row.frame->callSite] == kJsr;

        if (isJsr && !std::ranges::contains (starts, row.frame->callSite))
        {
            starts.push_back (row.frame->callSite);
        }
    }

    return starts;
}





////////////////////////////////////////////////////////////////////////////////
//
//  CodeViews::StepLineList
//
//  The address `count` lines from the line holding an address, while the
//  machine is paused and the list is built; none otherwise, nor for a view
//  of a fixed memory space.
//
////////////////////////////////////////////////////////////////////////////////

std::optional<Word> CodeViews::StepLineList (Word address, int count, bool isFixed) const
{
    std::lock_guard<std::mutex>  held (m_lineListMutex);



    if (isFixed || !m_isLineListLive || !m_lineList.IsBuilt())
    {
        return std::nullopt;
    }

    return m_lineList.StepLines (address, count);
}





////////////////////////////////////////////////////////////////////////////////
//
//  CodeViews::FindStartAbove
//
//  The 6502 cannot be disassembled backwards: an instruction begins where the
//  one before it ended, and reading the bytes above an address says nothing
//  about where they start. So this walks FORWARD from as far back as `before`
//  instructions could reach -- three bytes each -- and keeps the first
//  alignment that arrives exactly at `pc`, which is the one the machine was
//  executing. Where none does, the PC anchors the pane itself, which is what
//  the pane did before and is right for a PC in data.
//
////////////////////////////////////////////////////////////////////////////////

Word CodeViews::FindStartAbove (DebugSession & session, Word pc, int before, bool isFixed) const
{
    int              longest = (session.GetProcessor() == DebugProcessor::Z80) ? 4 : 3;
    Word             first   = 0;
    DisassemblyData  data;
    int              index   = 0;



    //  The line list's lines above, where it is built: no guessed alignment.
    if (StepLineList (pc, -before, isFixed).has_value())
    {
        return *StepLineList (pc, -before, isFixed);
    }

    if (before <= 0 || pc < (Word) (before * longest))
    {
        return pc;
    }

    first = (Word) (pc - (Word) (before * longest));
    (void) DataDirectiveHandlers::DisassembleCurrent (session, first, pc, before * longest + 1, data);

    for (index = 0; index < (int) data.lines.size(); index++)
    {
        if (data.lines[(size_t) index].instruction.address == pc)
        {
            //  `before` lines above the PC, or as many as were found.
            return data.lines[(size_t) (std::max) (0, index - before)].instruction.address;
        }
    }

    return pc;
}





////////////////////////////////////////////////////////////////////////////////
//
//  CodeViews::MoveCodePane
//
//  Where the code pane is pinned, by name: "." lets it follow the PC again,
//  RET and -> bring an address to its middle line as any navigation does,
//  and the rest move its top line. A following pane moves from the lines it
//  shows, which have the PC in their middle, not from the PC.
//
////////////////////////////////////////////////////////////////////////////////

void CodeViews::MoveCodePane (DebugSession & session, const std::string & name, Reply & reply)
{
    CodeView             & v      = m_code[(size_t) m_follow];
    Word                   pc     = session.GetProcessorPc();
    Word                   start  = v.address.value_or (v.shown.empty() ? pc : v.shown.front());
    std::optional<Word>    target = start;
    int                    count  = 0;



    if (name == ".")
    {
        //  Through SetCodeAddress, so a scroll or navigation queued ahead of
        //  the line is dropped and does not land on top of it, then centered
        //  on the PC as the Follow PC control does.
        SetCodeAddress (std::nullopt, m_follow);
        ShowPcIn (m_follow);
        reply.data = MessageData { { "The code pane follows the PC." } };
        return;
    }

    if (name == "RET" || name == "->")
    {
        //  -> reads the pinned top line's operand, or the PC's.
        start  = v.address.value_or (pc);
        target = (name == "RET") ? InstructionLookup::GetReturnAddress (session) : InstructionLookup::GetOperandAddress (session, start);

        if (!target.has_value())
        {
            reply.SetError (CommandStatus::Error, "no address",
                            (name == "RET") ? std::string ("The stack cannot be read, so there is no return address.")
                                            : std::format ("The instruction at ${:04X} has no address operand.", start));
            return;
        }

        CenterCodeOn (*target, m_follow);
        reply.data = MessageData { { std::format ("The code pane shows ${:04X}.", *target) } };
        return;
    }

    if (name == "^" || name == "V" || name == "PAGEUP" || name == "PAGEDN")
    {
        count   = (name == "^" || name == "V") ? 1 : v.lines;
        count   = (name == "^" || name == "PAGEUP") ? -count : count;
        (void) TrySelectSpace (session, v.space);
        *target = ScrollCodeTop (session, start, v.lines, count, !v.space.empty());
        (void) TrySelectSpace (session, std::string());
    }
    else if (name == "PAGEUP256")   { *target = (Word) (start - 0x0100); }
    else if (name == "PAGEUP4K")    { *target = (Word) (start - 0x1000); }
    else if (name == "PAGEDOWN256") { *target = (Word) (start + 0x0100); }
    else if (name == "PAGEDOWN4K")  { *target = (Word) (start + 0x1000); }

    SetCodeAddress (target, m_follow);
    reply.data    = MessageData { { std::format ("The code pane is at ${:04X}.", *target) } };
}
