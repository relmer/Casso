#pragma once

#include "Ui/Debugger/PaneBarSlot.h"
#include "Ui/Debugger/Panes/IDebuggerPane.h"
#include "Ui/Debugger/Panes/SourceDocuments.h"

class CDebugInfo;
class DebuggerPaneFrame;
class SourceDocumentGroup;
class SourcePane;





////////////////////////////////////////////////////////////////////////////////
//
//  SourceDocumentPane
//
//  One source document (FR-054): its toolbar and banner over its text, its
//  tab titled with its file's name. It is visible only while it has a file,
//  which the group assigns.
//
////////////////////////////////////////////////////////////////////////////////

class SourceDocumentPane : public IDebuggerPane
{
public:
    SourceDocumentPane (const DebuggerPaneParts & parts, SourceDocumentGroup & group, int slot);
    ~SourceDocumentPane() override;

    SourcePane         & GetModel      () const { return *m_model; }
    DxuiTextView       * GetView       () const { return m_view; }
    DxuiToolbar        * GetBar        () const { return m_bar.GetBar(); }
    DxuiInfoBar        * GetBanner     () const { return m_banner; }
    DebuggerPaneFrame  * GetFrame      () const { return m_frame.get(); }
    bool                 IsShown       () const { return m_isShown; }
    bool                 IsBannerShown () const { return m_isBannerShown; }

    //  Takes the snapshot with the file, the macro level and the heat the
    //  group has now, and updates the tab; true when the document or its
    //  banner came or went, which the dock lays out again for.
    bool                             ApplyDocument  (const DebuggerViewSnapshot & snapshot, int fileId, int macroLevel, const std::wstring & title);

    //  Whether the text or the banner is under a point while visible.
    bool                             Contains       (POINT atDip) const;

    const std::wstring               & GetId           () const override;
    std::wstring                       GetTitle        () const override { return m_title; }
    void                               CreateControls  () override;
    void                               Configure       () override;
    bool                               TryGetOpened    (bool & isOpened) const override { isOpened = m_isShown; return true; }
    bool                               IsFixed         () const override { return false; }
    std::optional<int>                 GetViewMenuRank (const DebuggerViewSnapshot * snapshot) const override;
    void                               AddToDock       (DxuiDockSite & dock) override;
    IDxuiControl                     * GetContent      () const override;
    std::vector<IDxuiControl *>        GetControls     () const override;
    DxuiTextView                     * GetFindView     () const override { return m_view; }
    DebuggerPaneFrame                * GetFindFrame    () const override { return m_frame.get(); }
    std::vector<DxuiToolbar *>         GetBars         () const override { return { m_bar.GetBar() }; }
    std::optional<PaneColorKeySpec>    GetColorKey     () const override;
    void                               SetTextZoom     (float zoom) override;
    void                               PlaceBar        () override { m_bar.Place(); }
    bool                               RouteBarMouse   (const DxuiMouseEvent & ev) override { return m_bar.RouteMouse (ev); }
    bool                               TryGetHeatTip   (POINT clientPx, DxuiTip & tip) const;

    //  Whether the tab has the PC's marker: at a stop, whether the PC is in
    //  the file; while running, as at the last stop, so a running machine
    //  doesn't change the tab's width or move the tabs after it.
    static bool  HasPcMark           (bool hadMark, bool isPaused, bool isPcInFile) { return isPaused ? isPcInFile : hadMark; }
    void         AddContentMenuItems (POINT clientPx, PaneMenuItems & items) override;
    bool         OnMappedAction      (DebuggerKeySchemes::Action action, IDxuiControl * focused) override;

    //  The toolbar's command ids.
    static constexpr int  kLineNumbersEntry = 101;
    static constexpr int  kHeatEntry        = 102;
    static constexpr int  kGoToCodeEntry    = 103;
    static constexpr int  kMacroBodyEntry   = 104;

private:
    void  AddPascalMenuItems (POINT clientPx, PaneMenuItems & items);

    IDebuggerWindowHost * const         & m_windowHost;
    DxuiWindow                          & m_paneWindow;
    IPaneViews                          & m_paneViews;
    IPaneBars                           & m_paneBars;
    IPaneRouting                        & m_paneRouting;
    IPaneTabs                           & m_paneTabs;
    IPaneNavigator                      & m_paneNavigator;
    IPaneCommands                       & m_paneCommands;
    IPaneDialogs                        & m_paneDialogs;
    const LatestSnapshot                & m_latest;
    const DebuggerPaneLook              & m_look;
    SourceDocumentGroup                 & m_group;
    int                                   m_slot          = 0;
    std::wstring                          m_id;
    PaneBarSlot                           m_bar;
    DxuiTextView                        * m_view          = nullptr;
    DxuiInfoBar                         * m_banner        = nullptr;
    std::unique_ptr<SourcePane>           m_model;
    std::unique_ptr<DebuggerPaneFrame>    m_frame;
    bool                                  m_isShown       = false;
    bool                                  m_isBannerShown = false;
    bool                                  m_hasPcMark     = false;
    std::wstring                          m_bannerKey;
    std::wstring                          m_title         = L"Source";
    uint32_t                              m_pcArrowArgb   = 0;
    std::shared_ptr<const DxuiIconImage>  m_pcArrow;
};





////////////////////////////////////////////////////////////////////////////////
//
//  SourceDocumentGroup
//
//  What the source documents share: which file each has, the file the PC
//  is in and the macro body level every document follows, the files opened
//  with no debug file record, the documents saved open that wait for their
//  debug file, and the document last used. The group routes the mouse
//  across every document, since a drag in one has the mouse until it ends.
//  Its documents are in the pane list; the group itself is not.
//
////////////////////////////////////////////////////////////////////////////////

class SourceDocumentGroup
{
public:
    explicit SourceDocumentGroup (const DebuggerPaneParts & parts);
    ~SourceDocumentGroup();

    SourceDocumentGroup (const SourceDocumentGroup &)             = delete;
    SourceDocumentGroup & operator= (const SourceDocumentGroup &) = delete;

    //  The documents, for the pane list.
    std::vector<std::unique_ptr<IDebuggerPane>>  CreateDocuments ();

    SourceDocumentPane             & GetDocument    (int slot) const { return *m_documents[(size_t) slot]; }
    bool                             IsOpen         (int slot) const { return m_files.IsOpen (slot); }
    void                             SetActive      (int slot) { m_activeSlot = slot; }
    int                              GetActive      () const   { return m_activeSlot; }

    //  The documents take the snapshot, and the dock lays out again when a
    //  document or its banner comes or goes, or a banner's text or actions
    //  change: a new action has no place until it is laid out. Another debug
    //  file closes every document, since a file's id is valid only in the
    //  debug file it came from.
    void                             Apply          ();

    //  The file's document, opened if it is not, brought to the front of its
    //  group with `activate`, and scrolled so `line` is at its top when one
    //  is given; and a document closed.
    //  A file that isn't open and isn't found is not opened. With `activate`,
    //  a message box offers to browse for it.
    void                             Open           (int fileId, int line, bool activate);
    void                             Activate       (int slot);
    void                             ActivateFile   (int fileId);
    bool                             IsFocusKept    (int slot) const;
    void                             Close          (int slot);

    //  A disassembly line was selected: its source line is selected in its
    //  file's document, opened behind the others if it is not open (FR-054).
    void                             ShowLine       (int fileId, int line);

    //  The PC's file brought forward, opened if it is not open, at the PC's
    //  line; false when the PC has no source line, or its file isn't found.
    //  isReported puts a missing file in a message box.
    bool                             ShowPc         (bool isReported = true);

    //  The banner's actions, then the text, of the document under the
    //  pointer or the one a drag began in.
    bool                             RouteMouse     (const DxuiMouseEvent & ev);

    //  Scrolls each document to its marked line once it is laid out.
    void                             FollowMarkedLines ();

    //  The documents open, in the open views' text, with those waiting for
    //  their debug file; and the waiting ones read back from it.
    std::string                      FormatOpen     (const std::function<std::string (int fileId)> & nameOf);
    void                             SetSaved       (std::vector<SourceDocuments::Saved> saved) { m_saved = std::move (saved); }

    //  SYM LOAD of a file the user picks, a source given then matched against
    //  it once it loads.
    void                             OpenSymbolFile  (const std::wstring & thenShow = std::wstring());

    //  A debug file the user loads: its document opens and comes to the front
    //  as soon as it loads, running or paused.
    void                             ShowNextLoad    ();

    //  A source file the user opens; a file with no debug file record; a
    //  dropped source matched against the loaded debug file; and a loose
    //  document's Load symbols button.
    void                             OpenSourcePath (const std::wstring & path);
    void                             OpenLooseFile  (const std::wstring & path, const std::string & text, bool isSource);
    void                             ShowDropped    (const std::wstring & path);
    void                             LoadSymbolsFor (int slot);
    void                             BrowseForSource();
    void                             FollowFocus    ();
    bool                             IsLoose        (int slot) const;

    //  One choice for every document: the body's file comes forward, or the
    //  invocation's again.
    void                             ToggleMacroBody ();

private:
    static constexpr int  kFirstLooseFileId = 1 << 20;

    void                             FollowPc       (const DebuggerViewSnapshot & snapshot);
    bool                             IsAvailable    (int fileId) const;
    void                             ReportMissing  (int fileId);
    void                             OpenDocument   (int fileId, int line, bool activate);
    void                             ShowLoad       (const DebuggerViewSnapshot & snapshot);
    void                             Restore        (const DebuggerViewSnapshot & snapshot);
    int                              GetSlotAt      (POINT atDip) const;
    void                             HoverGutters   (POINT atDip, int dragSlot);

    //  The document of a file open on its own, given to the record it matched.
    void                             TakeOverLoose  (const std::wstring & path, int fileId);

    IDebuggerWindowHost * const          & m_windowHost;
    IPaneViews                           & m_paneViews;
    IPaneLayout                          & m_paneLayout;
    IPaneRouting                         & m_paneRouting;
    IPaneFocus                           & m_paneFocus;
    IPaneTabs                            & m_paneTabs;
    IPanePlaces                          & m_panePlaces;
    IPaneDialogs                         & m_paneDialogs;
    IPaneCommands                        & m_paneCommands;
    const LatestSnapshot                 & m_latest;
    const DebuggerPaneParts              & m_parts;
    std::vector<SourceDocumentPane *>      m_documents;
    SourceDocuments                        m_files;
    std::vector<SourceDocuments::Saved>    m_saved;
    std::wstring                           m_loadedFor;
    std::pair<int, int>                    m_pcPlace       = { -1, 0 };
    bool                                   m_isPcFileOpen  = false;   // the last stop's file has a document
    bool                                   m_hasFollowedPc = false;   // the PC's file has come forward at a stop
    int                                    m_macroLevel    = 0;
    int                                    m_activeSlot    = 0;
    std::map<int, std::wstring>            m_looseFiles;
    int                                    m_nextLooseId   = kFirstLooseFileId;
    std::wstring                           m_pendingLoose;
    bool                                   m_isShowingLoad = false;   // the next debug file to load opens its document
    bool                                   m_hasApplied    = false;   // a snapshot has come, so the next C program loaded is a load
    std::shared_ptr<const CDebugInfo>      m_cInfo;
    uint64_t                               m_clickMs       = 0;
    POINT                                  m_clickAt       = {};
};
