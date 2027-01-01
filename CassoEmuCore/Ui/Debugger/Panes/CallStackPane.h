#pragma once

#include "Debugger/Basic/ApplesoftProgram.h"
#include "Debugger/CFrameUnwinder.h"
#include "Debugger/Pascal/PascalView.h"
#include "Debugger/Reply.h"
#include "Ui/Debugger/DebuggerActions.h"
#include "Ui/Debugger/DebuggerTextColors.h"





////////////////////////////////////////////////////////////////////////////////
//
//  CallStackPane
//
//  The chain of calls to PC (FR-067), separate from the raw stack pane: a row
//  a frame, innermost first, with the call site, the routine and which
//  mechanism found it, and a break as a separator row where the chain cannot
//  be trusted (FR-069). The window hides the button that cycles the
//  mechanism: the pane shows hybrid, and CALLS MODE picks another (FR-068).
//
//  While the machine is stopped in a running Applesoft program, the active
//  GOSUB returns and FOR loops come first, newest first, each with its line
//  (FR-177). With llvm-mos debug info, the C frames come first, innermost
//  first, each inlined call its own frame and marked as one. In an Apple
//  Pascal program, the active procedures come first, innermost first.
//
//  Activating a row -- a double-click or Enter -- moves the disassembly to
//  the frame's call site, or to the instruction that broke the chain, and a
//  BASIC frame's line into view in the BASIC program pane. A C frame's
//  becomes the frame Watches shows the locals of, and its line is shown in
//  the source view.
//
//  The window owns the list and the button as child controls; the pane holds
//  pointers to them. The rows come from the snapshot's CALLS reply, and the
//  button sends CALLS MODE, so the pane shows nothing CALLS would not.
//
////////////////////////////////////////////////////////////////////////////////

class CallStackPane
{
public:
    using RunFn         = std::function<void (const DebuggerActionBuilder & build)>;
    using ShowFn        = std::function<void (Word address)>;
    using ShowCodeFn    = std::function<void (const DebugAddress & at, DebugProcessor processor)>;
    using SelectFrameFn = std::function<void (size_t frame)>;
    using ShowSourceFn  = std::function<void (int file, int line)>;

    //  One row as the list shows it. address is where activating it moves
    //  the disassembly, and basicLine the BASIC frame's line instead. A note
    //  is a sentence across the whole row, its text in routine, rather than
    //  values in the columns.
    struct Row
    {
        std::wstring         site;
        std::wstring         routine;
        std::wstring         foundBy;
        bool                 isBreak   = false;
        bool                 isDim     = false;
        bool                 isNote    = false;
        bool                 isReturn  = false;
        Word                 address   = 0;
        DebugAddress         space;                // the bank address is in; the current view on a machine without banks
        DebugProcessor       processor = DebugProcessor::M6502;   // the one whose code address is in
        std::optional<Word>  basicLine;
        std::optional<Word>  routineAddress;
        std::optional<Word>  returnMemory;   // where the return address is, as the 6502 addresses it
        std::string          routineSymbol;

        //  An unverified frame's: why the call may already be over.
        std::wstring         tip;

        //  A C frame's index among the C frames, and its source line.
        std::optional<size_t>  cFrame;
        int                    sourceFile = -1;
        int                    sourceLine = 0;

        //  A Pascal procedure's index among the Pascal frames.
        std::optional<size_t>  pascalFrame;
    };

    CallStackPane (DxuiListView * list, DxuiButton * modeButton, RunFn run, ShowCodeFn showCode, ShowFn showBasicLine);

    DxuiListView *  GetList       () const { return m_list; }

    //  The rows in the list, the BASIC frames first.
    const std::vector<Row>  & GetShownRows  () const { return m_rows; }
    DxuiButton              * GetModeButton () const { return m_modeButton; }

    void  Configure ();
    void  Apply     (const CallStackData & data, const std::vector<BasicFrame> & basicFrames, const std::vector<CFrame> & cFrames = {},
                    bool isPaused = true, const std::vector<PascalFrameView> & pascalFrames = {});

    void  SetColors (const DebuggerTextColors::Set & colors) { m_colors = colors; }

    //  What activating a C frame's row does: select the frame, and show its
    //  line.
    void  SetCFrameActions (SelectFrameFn selectFrame, ShowSourceFn showSource);

    //  The same for a Pascal procedure's row.
    void  SetPascalFrameAction (SelectFrameFn selectFrame) { m_selectPascalFrame = std::move (selectFrame); }

    //  A row activated, by a double-click or Enter.
    void  ActivateRow      (int row);

    //  A row's cells, colored as the disassembly is unless dimmed or a break,
    //  a dimmed row's tip saying why it is dimmed.
    static std::vector<DxuiListView::Cell>  GetCells (const Row & row, const DebuggerTextColors::Set & colors);

    static std::vector<Row>  GetRows             (const CallStackData & data);
    static Row               GetFrameRow         (const CallStackFrame & frame, DebugProcessor processor);
    static std::vector<Row>  GetBasicRows        (const std::vector<BasicFrame> & frames);
    static std::vector<Row>  GetCRows            (const std::vector<CFrame> & frames);
    static std::vector<Row>  GetPascalRows       (const std::vector<PascalFrameView> & frames);
    static std::wstring      GetUnrecordedNote   (Word pc);
    static std::wstring      GetRebuildingNote   (float progress);
    static std::wstring      GetHistoryStartNote (Word pc);
    static std::wstring      GetUnavailableNote  (Word pc);
    static std::wstring      GetUnverifiedTip    (const std::optional<CallStackBreak> & above);
    static std::string       GetNextModeLine     (CallStackMechanism current);
    static std::string       GetNextMechanism    (CallStackMechanism current);
    static std::wstring      GetModeLabel        (CallStackMechanism mechanism);

private:
    static bool  IsSameText (const std::vector<Row> & a, const std::vector<Row> & b);

    DxuiListView             * m_list       = nullptr;
    DxuiButton               * m_modeButton = nullptr;
    RunFn                      m_run;
    ShowCodeFn                 m_showCode;
    ShowFn                     m_showBasicLine;
    SelectFrameFn              m_selectCFrame;
    SelectFrameFn              m_selectPascalFrame;
    ShowSourceFn               m_showSource;
    std::vector<Row>           m_rows;
    CallStackMechanism         m_mechanism  = CallStackMechanism::Hybrid;
    DebuggerTextColors::Set    m_colors;
    std::wstring               m_fittedText;
};
