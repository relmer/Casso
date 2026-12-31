#pragma once

#include "Debugger/Source/SourceService.h"
#include "Ui/Debugger/BranchArrow.h"
#include "Ui/Debugger/DebuggerViewState.h"
#include "Ui/Debugger/HeatStrip.h"
#include "Ui/Debugger/SourceRowStyle.h"
#include "Ui/Debugger/Panes/HeatMapView.h"
#include "Ui/Debugger/SourceSyntax.h"
#include "Ui/Debugger/DebuggerActions.h"





////////////////////////////////////////////////////////////////////////////////
//
//  SourcePane
//
//  One source document (FR-054 to FR-059, FR-113): the file the window gives
//  it, the PC's line marked when the PC is in that file, breakpoints marked on
//  their lines, and a banner for what this document needs said.
//
//  THE PC IS AT THE OUTERMOST LINE. Inside a macro expansion that is the
//  invocation, and the invocation's document says the machine is inside a
//  macro and offers the body line. Showing the body is the user's choice,
//  kept by the window for every document, and lasts until the PC leaves the
//  expansion; the body's document then marks the body line.
//
//  A file is found once, through the host, when the document is given it. A
//  dropped file replaces the text until the document is given another file.
//
//  Rows are rebuilt only when the file, the marked line or the breakpoints
//  change, so the user's scroll and selection survive the snapshots between.
//
//  The window owns the view and the banner as child controls; the pane holds
//  pointers to them.
//
////////////////////////////////////////////////////////////////////////////////

class SourcePane
{
public:
    using FindFn = std::function<SourceLookup (const DebugSourceFile & record, const std::wstring & debugFilePath,
                                               const std::string & programKey)>;
    using RunFn  = std::function<void (const DebuggerActionBuilder & build)>;

    //  A line's breakpoint: its id and whether it is enabled.
    struct LineBreakpoint
    {
        int   id        = 0;
        bool  isEnabled = true;
    };

    SourcePane (DxuiTextView * view, DxuiInfoBar * banner, FindFn find, RunFn run);

    SourcePane (const SourcePane &)             = delete;
    SourcePane & operator= (const SourcePane &) = delete;

    DxuiTextView    * GetView   () const { return m_view; }
    DxuiInfoBar     * GetBanner () const { return m_banner; }

    //  Whether a debug file is loaded and the document has a file, which is
    //  when it is shown.
    bool  IsActive      () const { return (m_state.has_value() || m_isLoose) && m_docFileId >= 0; }
    bool  HasBanner     () const { return !m_banner->GetText().empty(); }

    //  The path of the document's file, empty while none was found.
    const std::wstring &  GetFoundPath () const { return m_foundPath; }

    void  Configure     (HWND hwnd);

    //  Rows are rebuilt with the next Apply when the style changes.
    void  SetStyle      (const SourceRowStyle & style);

    //  The heat map's colors while the heat option is on, none while it is
    //  off: each line has the heat strip of the first range of bytes the
    //  line produced in the gutter, after the glyph margin.
    void  SetHeat       (const std::optional<HeatMapView::Palette> & palette);

    //  Whether the line number cell is drawn; rows are rebuilt when it
    //  changes.
    void  SetLineNumbersShown (bool shown);

    //  The outline drawn in the glyph margin of a line a bookmark is on,
    //  around the line's breakpoint when it has one.
    void  SetBookmarkMark (std::shared_ptr<const DxuiIconImage> mark) { m_bookmarkMark = std::move (mark); }

    //  Whose grammar colors the text: Any goes by what the file shows. Rows
    //  are rebuilt with the next Apply when it changes.

    void                     SetAssembler       (SourceSyntax::Assembler assembler);
    SourceSyntax::Assembler  GetAssemblerChoice () const { return m_assemblerChoice; }
    SourceSyntax::Assembler  GetAssembler       () const;
    void                     Apply              (const DebuggerViewSnapshot & snapshot);

    //  The file this document shows, or -1 for none; a new file is found
    //  through the host the next time the document is applied.
    void  SetFile       (int fileId);
    int   GetFile       () const { return m_docFileId; }

    //  Whether the PC's place is the macro body rather than the invocation.
    void  SetShowBody   (bool showBody) { m_macroLevel = showBody ? -1 : 0; }

    //  Which of the lines at PC is its place: 0 the invocation outside every
    //  macro, each level one macro further in, -1 the body line itself.
    void  SetMacroLevel (int level) { m_macroLevel = level; }

    //  The banner's Show body button asks the window, which keeps the choice
    //  for every document.
    void  SetOnToggleBody (std::function<void ()> fn) { m_onToggleBody = std::move (fn); }

    //  Called by the banner's Browse... for a file not found.
    void  SetOnBrowse     (std::function<void ()> fn) { m_onBrowse = std::move (fn); }

    //  The 1-based line at the top of the view, and a line to put there, for
    //  a document saved and reopened, or in the middle, for a line the user
    //  goes to.
    int   GetTopSourceLine () const;
    void  SetTopSourceLine (int line, bool isCentered = false);

    //  A code row was selected: its line is scrolled to and selected when it
    //  is in this file.
    void  ShowLine         (int fileId, int line);
    void  FollowMarkedLine ();

    //  Scrolls to the line the PC's branch goes to, or with isBranchedFrom,
    //  the line of the branch the last step took to the PC, and returns false
    //  when that address is on no line of this file. ShowMarkedLine scrolls
    //  back to the PC's line.
    bool  ShowArrowTarget (bool isBranchedFrom);
    void  ShowMarkedLine  ();

    //  The address of the line under a point, for Go to disassembly; a
    //  double click toggles a breakpoint on the line.
    std::optional<Word>  GetAddressAt    (POINT atDip) const;

    //  The address of the line under a point, or of the next line with code
    //  below it, as a label, comment or blank line comes ahead of its code.
    std::optional<Word>  GetAddressAtOrBelow (POINT atDip) const;

    //  The address of the line the keyboard is on, when it has code.
    std::optional<Word>  GetFocusAddress () const;

    //  The line the keyboard is on, 0 for none.
    int                  GetFocusLine    () const;
    void                 OnDoubleClick   (POINT atDip);

    //  Sets or clears the breakpoint on the line the keyboard is on, or on
    //  the next line with code; false when no line from there on has code.
    bool                 ToggleFocusBreakpoint ();

    //  The glyph margin, as the disassembly's gutter: the pointer over it
    //  puts the gray breakpoint on a line with code, or the next one, true
    //  when that line changed; and a press on it sets or clears that line's
    //  breakpoint, true when the press was on the margin.
    bool  SetGutterHover (POINT atDip);
    bool  ClickGutter    (POINT atDip);

    //  The line under a point when it has code, and its breakpoint, if it has
    //  one; false off every line with code. The breakpoint is set, switched
    //  on or off, or cleared by the actions that follow.
    bool                           TryGetLineBreakpoint   (POINT atDip, int & line, std::optional<LineBreakpoint> & breakpoint) const;
    std::optional<DebuggerAction>  GetSetBreakpointAction (int line, CommandMode mode) const;

    //  The tip of the heat strip under a point, and where to put it: by the
    //  start of the strip on its row. False off a strip, or while heat is off.
    bool  TryGetHeatTip (POINT atDip, HeatStrip::Tip & tip, RECT & anchor) const;

    //  A file the user dropped, as the host matched it.
    void  ShowDropped   (const SourceLookup & lookup, int recordIndex);

    //  A file with no debug file record, shown as text with no line mapping,
    //  with or without a debug file loaded. A source says it has no symbols
    //  and offers Load symbols, which goes to the window.
    void  ShowLoose        (const std::wstring & path, const std::string & text, bool isSource);
    bool  IsLoose          () const { return m_isLoose; }
    void  SetOnLoadSymbols (std::function<void ()> fn) { m_onLoadSymbols = std::move (fn); }

    //  What a source with no debug file record says, and its button.
    static constexpr const wchar_t * kpszNoSymbolsText  = L"No symbols are loaded for this file.";
    static constexpr const wchar_t * kpszLoadSymbols    = L"Load symbols";

    //  Between the invocation and the body line, inside a macro: the window's
    //  to switch, through SetOnToggleBody.
    void  ToggleBody    ();
    bool  CanToggleBody () const { return m_state.has_value() && m_state->depth > 0 && m_onToggleBody != nullptr; }

    //  The file and line the PC is at, the body's when it is shown.
    int   GetShownFileId () const;
    int   GetShownLine   () const;

    //  A walkthrough card's line: the first in view with a breakpoint, or
    //  else the line at the PC. False when neither is in view.
    bool  TryGetCardLineRect (RECT & rect) const;

    //  The file line and 1-based column of the focused row, the column at
    //  the caret when the caret is on that row; false with no row focused.
    bool  TryGetCursor   (int & line, int & column) const;

    //  The PC's branch, jump or call arrow, as the disassembly pane draws it,
    //  from the marked line to the line its target starts, in pixels; false
    //  when the PC is not on a marked line here or has no branch. With
    //  isBranchedFrom, the arrow of the branch the last step took, from its
    //  line to the marked one.
    bool  GetBranchArrow (BranchArrow::Input & input, Word & goesTo, bool & isTaken, bool isBranchedFrom = false) const;

    //  Whether a point is on a line, in the lanes left of the source text
    //  where the branch arrow runs.
    bool  IsOverArrowLanes (POINT atDip) const;

    //  Over a word of the source text, the symbol it is, and whether it is
    //  the symbol its line's operand is written with.
    bool                TryGetSymbolTip   (POINT atDip, const std::vector<SymbolInfo> & symbols, std::wstring & text, RECT & anchor,
                                           const SymbolInfo ** found = nullptr) const;
    const SymbolInfo  * FindSymbolAt      (POINT atDip, const std::vector<SymbolInfo> & symbols) const;

    //  The word of the source text under a point; and the number of the line
    //  that defines a macro of that name in the pane's file, none if no line
    //  does.
    std::wstring        GetWordAt         (POINT atDip) const;

    //  The C expression ending at the identifier under a point, `p->x` over
    //  the x of that text.
    std::wstring        GetCExpressionAt  (POINT atDip) const;

    //  A line's text, and the character of it under the pointer.
    bool                TryGetLineTextAt  (POINT atDip, std::wstring & outText, int & outCharacter) const { return TryGetTextAt (atDip, outText, outCharacter); }

    //  The line under a point and the id of the file the pane shows, which a
    //  tip over a variable looks its function up by.
    std::optional<int>  GetLineAt         (POINT atDip) const;

    //  The character of its line's text under a point, and the one the caret is
    //  on; -1 for none.
    int                 GetColumnAt       (POINT atDip) const { return GetColumn (m_view->HitTest (atDip)); }
    int                 GetFocusColumn    () const            { return (m_view->GetCaret().row == m_view->GetFocusRow()) ? GetColumn (m_view->GetCaret()) : -1; }
    int                 GetColumn         (const DxuiTextPosition & at) const;
    int                 GetFileId         () const { return m_fileId; }
    std::optional<int>  FindMacroLine     (const std::wstring & name) const;
    bool                IsOperandSymbolAt (POINT atDip, const std::vector<SymbolInfo> & symbols) const;

private:
    //  A C line this near the top or bottom of the view, or nearer, is put
    //  in the middle by a scroll to it.
    static constexpr int  kEdgeLines = 2;

    bool                TryGetTextAt       (POINT atDip, std::wstring & text, int & ch) const;
    void                LoadFile           (int fileId);
    void                Rebuild            ();
    void                ShowLooseBanner    ();
    void                ScrollTo           (int line);
    int                 GetRowOfLine       (int line) const;
    bool                PlaceArrow         (std::optional<int> sourceLine, std::optional<int> targetLine, bool isBelow, BranchArrow::Input & input) const;
    std::optional<int>  FindBreakpointLine (int row) const;
    bool                HasCode            (int line) const;
    std::string         GetFileName        (int fileId) const;

    DxuiTextView    * m_view   = nullptr;
    DxuiInfoBar     * m_banner = nullptr;
    FindFn            m_find;
    RunFn             m_run;

    std::function<void ()>                            m_onToggleBody;
    std::function<void ()>                            m_onBrowse;
    bool                                              m_isBrowseShown = false;
    std::function<void ()>                            m_onLoadSymbols;

    std::optional<DebuggerViewSnapshot::SourceState>               m_state;
    std::wstring                                                   m_loadedFor;
    int                                                            m_docFileId          = -1;
    int                                                            m_pendingTopLine     = 0;
    bool                                                           m_pendingCentered    = false;
    int                                                            m_fileId             = -1;
    SourceMatch                                                    m_match              = SourceMatch::NotFound;
    bool                                                           m_isDropped          = false;
    int                                                            m_droppedAt          = -1;
    std::wstring                                                   m_foundPath;
    std::vector<std::wstring>                                      m_lines;
    int                                                            m_macroLevel         = 0;
    int                                                            m_rowsLine           = -1;
    bool                                                           m_followPending      = false;
    std::set<int>                                                  m_rowsBreakpoints;
    std::set<int>                                                  m_rowsBookmarks;
    std::set<Word>                                                 m_bookmarkAddresses;
    std::set<std::pair<int, int>>                                  m_pascalBookmarks;       // each file and line
    std::shared_ptr<const DxuiIconImage>                           m_bookmarkMark;
    std::set<int>                                                  m_rowsDisabled;
    std::shared_ptr<const DebuggerViewSnapshot::LineOperands>      m_rowsLineOperands;
    std::vector<int>                                               m_rowLines;
    std::set<int>                                                  m_disabledIds;
    SourceRowStyle                                                 m_style;
    std::optional<HeatMapView::Palette>                            m_heatPalette;
    std::shared_ptr<const DebuggerViewSnapshot::HeatColumnLevels>  m_heatLevels;
    std::shared_ptr<const DebuggerViewSnapshot::HeatColumnLevels>  m_rowsHeatLevels;
    std::set<std::pair<int, int>>                                  m_rowsUnmatched;   // the unmatched lines the rows were built with
    bool                                                           m_isStyleStale       = false;
    bool                                                           m_isLineNumbersShown = true;
    bool                                                           m_isLoose            = false;
    bool                                                           m_isLooseSource      = false;
    SourceSyntax::Assembler                                        m_assemblerChoice    = SourceSyntax::Assembler::Any;
    SourceSyntax::Assembler                                        m_detected           = SourceSyntax::Assembler::As65;
    SourceSyntax::Listing                                          m_listing            = SourceSyntax::Listing::None;
    bool                                                           m_isC                = false;
    bool                                                           m_isPascal           = false;
    int                                                            m_rowsFileId         = -2;
    std::shared_ptr<const std::map<int, std::string>>              m_pascalText;
    bool                                                           m_areLinesNew        = false;
    int                                                            m_hoverLine          = -1;
    int                                                            m_rowsHover          = -1;
};
