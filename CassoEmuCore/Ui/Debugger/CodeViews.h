#pragma once

#include "Debugger/DebugMemoryImage.h"
#include "Debugger/DisassemblyLineList.h"
#include "Ui/Debugger/DebuggerViewSnapshot.h"

class CDebugInfo;
class DebugSession;
class Disassembler;





////////////////////////////////////////////////////////////////////////////////
//
//  CodeViews
//
//  The disassembly views: where each starts, which one follows the PC, how
//  far each has scrolled, and the disassembly of the whole address space
//  they scroll through while the machine is paused.
//
////////////////////////////////////////////////////////////////////////////////

class CodeViews
{
public:
    static constexpr int  kCodeLines = 20;

    //  While a C program is loaded, a stopped view following the PC puts the
    //  PC in the middle once it is this near the top or bottom line, or
    //  nearer.
    static constexpr int  kEdgeLines = 2;

    //  Up to four disassembly views; the first is always open. Each call
    //  takes a view, the first when it is left out.
    static constexpr int  kMaxCodeViews = 4;

    //  How long a view following a running machine's PC is left where it was
    //  scrolled after the last wheel turn, arrow key or scroll bar move,
    //  before it follows the PC again.
    static constexpr uint64_t  kScrollHoldMs = 5000;

    //  A code view's find searches every line's text, which takes a long time
    //  to make, so it is made only after a find request: the next build
    //  of a paused machine's views makes it. A step does not make it again
    //  until the next request.
    void  RequestFindText     ()       { m_isFindAsked = true; m_isSpaceFindAsked = true; }
    bool  IsFindTextRequested () const { return m_isFindAsked; }

    //  How many lines' text the last find text made again, rather than reused.
    size_t  GetFindLinesMade () const { return m_findLinesMade; }

    using Clock = uint64_t (*)();
    void  SetClock (Clock clock) { m_clock = clock; }

    //  Where a code view starts. The one following the PC follows it unless
    //  the user moved it.
    void  SetCodeAddress   (std::optional<Word> address, int view = 0) { CodeView & v = m_code[(size_t) view]; v.address = address; v.centerOn.reset(); v.scrollLines = 0; }

    //  Moves a view into a memory space, such as BANK2, with `address` on its
    //  middle line, or on its top line with isTop set. An empty space is the
    //  current view.
    void         SetCodeSpace  (const std::string & space, Word address, bool isTop, int view = 0);
    std::string  GetCodeSpace  (int view = 0) const { return m_code[(size_t) view].space; }
    bool         HasCodeSpace  () const;

    //  Moves a code view so `address` is on its middle line, or as near the
    //  middle as the top of memory allows. Every navigation goes through
    //  here, so what was asked for is never on an edge.
    void  CenterCodeOn     (Word address, int view = 0) { SetCodeSpace (std::string(), address, false, view); }

    //  The same with the instruction there selected; with isInSpace, the
    //  view's memory space doesn't change, for a find's match.
    void  SelectCodeAt     (Word address, int view = 0, bool isInSpace = false) { SetCodeSpace (isInSpace ? GetCodeSpace (view) : std::string(), address, false, view); m_code[(size_t) view].selectOn = address; m_code[(size_t) view].selectSerial++; }

    //  The line list's known starts besides the debug file's and the fetch
    //  bits: the PC, and each call frame's JSR where memory has it.
    static std::vector<Word>  GetKnownStarts   (const CallStackData & calls, Word pc, const DebugMemoryImage & image);
    static std::vector<Word>  GetCodeLabels    (const DebugSession & session);
    static std::vector<Word>  GetBranchTargets (const Disassembler & disassembler, const DebugMemoryImage & image);

    //  Scrolls a code view by instructions, down when positive, up when
    //  negative, through the whole address space.
    void  ScrollCode       (int lines, int view = 0)    { m_code[(size_t) view].scrollLines += lines; m_code[(size_t) view].scrolledAtMs = m_clock(); }

    //  While a view's menu is open, a running machine doesn't move it; once
    //  the menu closes, it stays for kScrollHoldMs, as after a scroll.
    void  HoldCode         (bool isHeld, int view = 0);

    //  Show next statement: the view follows the PC again AND brings it to
    //  the middle, where following alone would leave a PC already on screen
    //  wherever it sat.
    void  ShowPcIn         (int view) const             { CodeView & v = m_code[(size_t) view]; v.space.clear(); v.address.reset(); v.pinnedAtPc.reset(); v.navigatedTo.reset(); v.scrollLines = 0; v.scrolledAtMs.reset(); v.centerOnPc = true; }

    //  A C program loaded since the last build puts the PC in the middle of
    //  the view that follows it.
    void  CenterOnLoad     (const std::shared_ptr<const CDebugInfo> & info) const;

    //  How many lines a code view has room for. The window measures it and
    //  sets it; the default is what fits the smallest pane worth having.
    void  SetCodeLines     (int lines, int view = 0);

    //  How many of a view's lines the window has in view, which with source
    //  rows is fewer than its lines: a PC on a line past them isn't in view,
    //  and the middle is the middle of these. Zero until the window has sent it.
    void  SetCodeShown     (int lines, int view = 0)    { m_code[(size_t) view].visible = (std::max) (0, lines); }
    int   GetCodeLines     (int view = 0) const { return m_code[(size_t) view].lines; }

    std::optional<Word>  GetCodeAddress   (int view = 0) const { return m_code[(size_t) view].address; }

    //  Views 2 to 4 (indexes 1 to 3) open centered on an address, and close;
    //  a view closing while it follows the PC passes following to the first.
    void  OpenCodeView     (int view, Word address);

    //  A view reopened as it was left: `top` on its first line, where
    //  OpenCodeView would put the address in the middle.
    void  OpenCodeViewAt   (int view, Word top);
    void  CloseCodeView    (int view);
    bool  IsCodeViewOpen   (int view) const { return view == 0 || m_code[(size_t) view].open; }

    //  Which open view follows the PC; exactly one does. The one giving it up
    //  stays where it was.
    void  SetFollowView    (int view);
    int   GetFollowView    () const { return m_follow; }

    //  The disassembly's lines for the whole address space, built while the
    //  machine is paused and again when what it is built from changes; the
    //  views scroll through it while it is. A build after a find request makes
    //  the lines a code view's find searches, which a paused snapshot has once
    //  they match the list.
    void  RefreshLineList (DebugSession & session, bool isPaused, const CallStackData & calls) const;

    //  The processor whose code the views have, for the builds after it.
    void  SelectProcessor (DebugProcessor processor) const;
    void  BuildCodeViews  (DebugSession & session, DebuggerViewSnapshot & snapshot) const;

    std::shared_ptr<const std::vector<DebuggerViewSnapshot::CodeLine>>  GetFindLines (bool isPaused) const;

    //  CODE with a place to move a view to: an address, PC, the operand's
    //  address, the return address, or a scroll.
    void  MoveCodePane (DebugSession & session, const std::string & name, Reply & reply);

private:
    //  One disassembly view. `address` pins it; `centerOn` and `scrollLines`
    //  are moves the next build makes. `followAnchor` and `shown` are where a
    //  view following the PC is anchored and the addresses it last showed: it
    //  re-anchors only when the PC walks out of those, since anchoring on the
    //  PC itself re-disassembled from a new address every snapshot, a window
    //  that never stays still. Mutable because a build is const and these are
    //  what it learned while running.
    struct CodeView
    {
        std::string              space;         // the memory space's word, empty for the current view
        std::optional<Word>      address;
        std::optional<Word>      pinnedAtPc;
        bool                     centerOnPc   = false;
        std::optional<Word>      centerOn;
        std::optional<Word>      selectOn;
        std::optional<Word>      navigatedTo;   // the last address the view was sent to, a line's start
        uint32_t                 selectSerial = 0;
        int                      scrollLines  = 0;
        std::optional<uint64_t>  scrolledAtMs;
        bool                     isMenuHeld   = false;
        int                      visible      = 0;
        Word                     followAnchor = 0;
        std::vector<Word>        shown;
        int                      lines        = kCodeLines;
        bool                     open         = false;
    };

    //  Where the code pane starts this build: the pinned address, the anchor
    //  it already had while the PC is among the lines it produced, or a new
    //  anchor that puts the PC in the middle.
    Word                                         ChooseCodeStart    (DebugSession & session, Word pc, int view, bool isRunning) const;
    std::vector<DebuggerViewSnapshot::CodeLine>  BuildCode          (DebugSession & session, const DebuggerViewSnapshot & snapshot, int view) const;
    static bool                                  TrySelectSpace     (DebugSession & session, const std::string & space);
    static bool                                  IsBreakpointInLine (const DebuggerViewSnapshot::BreakpointLine & breakpoint, const DebuggerViewSnapshot::CodeLine & line);

    using FindLinesPtr = std::shared_ptr<const std::vector<DebuggerViewSnapshot::CodeLine>>;

    //  The lines of the whole of a view's space for a find, made after a
    //  find request on a paused machine, and again only when the space, its
    //  bytes or the symbols change.
    FindLinesPtr  BuildSpaceFindLines (DebugSession & session, const std::string & space) const;

    //  An address to disassemble from so that `pc` lands `before` lines in,
    //  or `pc` itself when no such address is found. The 6502 cannot be
    //  disassembled backwards -- an instruction is only where the one before
    //  it ended -- so this walks forward from far enough back and takes the
    //  alignment that reaches `pc` exactly.
    //  The line list is the current view's, so a view of a memory space
    //  walks its lines with isFixed set.
    Word  FindStartAbove (DebugSession & session, Word pc, int before, bool isFixed) const;

    //  The top line of a pane of `lines` lines moved `count` instructions,
    //  kept within the ends of memory so the pane fills.
    Word  ScrollCodeTop  (DebugSession & session, Word top, int lines, int count, bool isFixed) const;

    std::optional<Word>                                                        StepLineList            (Word address, int count, bool isFixed) const;
    void                                                                       MakeFindTextIfRequested (DebugSession & session, const DebugMemoryImage & image, std::unique_lock<std::mutex> & held) const;
    static void                                                                TakeImage               (DebugSession & session, DebugMemoryImage & image);
    static bool                                                                IsRom                   (DebugSession & session, Word address);
    static std::optional<Word>                                                 FindMemory              (DebugSession & session, Word address);
    static void                                                                AnnotateZ80             (DebugSession & session, const DisassemblyLine & line, DebuggerViewSnapshot::CodeLine & row);
    static uint64_t                                                            GetFindKey              (const DisassemblyLineList::Line & line, const DebugMemoryImage & image);
    static bool                                                                MakeFindLine            (DebugSession & session, const DisassemblyLineList::Line & each, DebuggerViewSnapshot::CodeLine & row);

    //  A line's find text and the key of what it was made from.
    struct FindCacheEntry
    {
        uint64_t                        key    = 0;
        bool                            isMade = false;
        DebuggerViewSnapshot::CodeLine  line;
    };

    mutable std::array<CodeView, kMaxCodeViews>                                 m_code;
    mutable std::array<CodeView, kMaxCodeViews>                                 m_otherCode;                           // the views' places in the other processor's code
    mutable DebugProcessor                                                      m_processor        = DebugProcessor::M6502;
    mutable std::shared_ptr<const CDebugInfo>                                   m_loadedInfo;
    int                                                                         m_follow           = 0;
    mutable std::mutex                                                          m_lineListMutex;
    mutable DisassemblyLineList                                                 m_lineList;
    mutable uint64_t                                                            m_lineListInputs   = 0;
    mutable bool                                                                m_isLineListLive   = false;
    mutable std::shared_ptr<const std::vector<DebuggerViewSnapshot::CodeLine>>  m_findLines;
    mutable uint64_t                                                            m_findLinesVersion = UINT64_MAX;  // the list's version m_findLines was made from
    mutable std::atomic<bool>                                                   m_isFindAsked      = false;
    mutable std::atomic<bool>                                                   m_isSpaceFindAsked = false;
    mutable std::string                                                         m_spaceFindWord;            // the space m_spaceFindLines are in
    mutable uint64_t                                                            m_spaceFindKey     = 0;     // what they were made from
    mutable FindLinesPtr                                                        m_spaceFindLines;
    mutable std::unordered_map<Word, FindCacheEntry>                            m_findCache;
    mutable uint64_t                                                            m_findRevision     = UINT64_MAX;
    mutable size_t                                                              m_findLinesMade    = 0;
    Clock                                                                       m_clock            = [] () -> uint64_t { return GetTickCount64(); };
};
