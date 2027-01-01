#include "Pch.h"

#include "Ui/Debugger/Panes/SourceDocumentPanes.h"
#include "Ui/Debugger/BreakpointActions.h"
#include "Ui/Debugger/RunActions.h"
#include "Ui/Debugger/SymbolActions.h"

#include "Core/TextEncoding.h"
#include "Core/UnicodeSymbols.h"
#include "Debugger/CDebug/CDebugInfo.h"
#include "Ui/Debugger/DebuggerFilePicker.h"
#include "Ui/Debugger/DebuggerIcons.h"
#include "Ui/Debugger/DebuggerLayout.h"
#include "Ui/Debugger/DisassemblyCells.h"
#include "Ui/Debugger/DroppedFiles.h"
#include "Ui/Debugger/GutterGlyph.h"
#include "Ui/Debugger/Panes/DebuggerPaneFrame.h"
#include "Ui/Debugger/Panes/PaneMenuRows.h"
#include "Ui/Debugger/Panes/PascalLabelMenu.h"
#include "Ui/Debugger/Panes/SourcePane.h"
#include "Ui/Debugger/PascalSourcePlaces.h"
#include "Ui/Debugger/SourceMacroPlaces.h"
#include "Debugger/Source/SourcePathList.h"

namespace fs = std::filesystem;





////////////////////////////////////////////////////////////////////////////////
//
//  SourceDocumentPane::SourceDocumentPane
//
////////////////////////////////////////////////////////////////////////////////

SourceDocumentPane::SourceDocumentPane (const DebuggerPaneParts & parts, SourceDocumentGroup & group, int slot) :
    m_windowHost    (parts.windowHost),
    m_paneWindow    (parts.window),
    m_paneViews     (parts.views),
    m_paneBars      (parts.bars),
    m_paneRouting   (parts.routing),
    m_paneTabs      (parts.tabs),
    m_paneNavigator (parts.navigator),
    m_paneCommands  (parts.commands),
    m_paneDialogs   (parts.dialogs),
    m_latest        (parts.latest),
    m_look          (parts.look),
    m_group         (group),
    m_slot          (slot),
    m_id            (DebuggerLayout::GetSourcePaneId (slot)),
    m_bar           (parts, m_id, L"Source commands")
{
}





////////////////////////////////////////////////////////////////////////////////
//
//  SourceDocumentPane::~SourceDocumentPane
//
////////////////////////////////////////////////////////////////////////////////

SourceDocumentPane::~SourceDocumentPane() = default;





////////////////////////////////////////////////////////////////////////////////
//
//  SourceDocumentPane::GetId
//
////////////////////////////////////////////////////////////////////////////////

const std::wstring & SourceDocumentPane::GetId() const
{
    return m_id;
}





////////////////////////////////////////////////////////////////////////////////
//
//  SourceDocumentPane::CreateControls
//
//  The text and the banner over it. The model configures the text's glyph
//  margin for the breakpoints and the PC's arrow, as a disassembly view has.
//
////////////////////////////////////////////////////////////////////////////////

void SourceDocumentPane::CreateControls()
{
    constexpr float kBannerPadDip = 5.0f;
    DxuiPanel     & parent        = m_paneWindow;



    m_view   = parent.CreateChild<DxuiTextView>();
    m_banner = parent.CreateChild<DxuiInfoBar>();
    m_bar.Create();

    m_model = std::make_unique<SourcePane> (
        m_view, m_banner,
        [this] (const DebugSourceFile & record, const std::wstring & path, const std::string & key)
        {
            IDebuggerWindowHost  * host = m_windowHost;

            return (host != nullptr) ? host->FindDebuggerSource (record, path, key) : SourceLookup();
        },
        [this] (const DebuggerActionBuilder & build) { m_paneCommands.RunAction (build (m_latest.GetMode())); });

    m_model->SetOnToggleBody   ([this] { m_group.ToggleMacroBody(); });
    m_model->SetOnLoadSymbols  ([this] { m_group.LoadSymbolsFor (m_slot); });
    m_model->SetOnBrowse       ([this] { m_group.BrowseForSource(); });
    m_view->SetVisible         (false);
    m_banner->SetVisible       (false);
    m_banner->SetVerticalPaddingDip (kBannerPadDip);
}





////////////////////////////////////////////////////////////////////////////////
//
//  SourceDocumentPane::Configure
//
//  The toolbar has toggles for heat and line numbers, in the order of their
//  columns, Go to disassembly for
//  the focused line, the macro body switch, and the search button.
//
////////////////////////////////////////////////////////////////////////////////

void SourceDocumentPane::Configure()
{
    std::vector<DxuiToolbar::Entry>  entries;
    auto                             AddEntry = [&entries] (std::shared_ptr<DxuiCommand> command, DxuiToolbar::Kind kind, const wchar_t * face, const DxuiVectorIcon * icon)
    {
        DxuiToolbar::Entry  entry;

        command->tip     = command->label;
        entry.command    = std::move (command);
        entry.kind       = kind;
        entry.iconOnly   = true;
        entry.faceText   = face;
        entry.vectorIcon = icon;
        entries.push_back (std::move (entry));
    };
    auto                             lines    = std::make_shared<DxuiCommand>();
    auto                             heat     = std::make_shared<DxuiCommand>();
    auto                             toCode   = std::make_shared<DxuiCommand>();
    auto                             body     = std::make_shared<DxuiCommand>();



    m_model->Configure (m_paneRouting.GetOwnerHwnd());

    lines->id         = kLineNumbersEntry;
    lines->label      = L"Show line numbers";
    lines->dispatch   = [this] { m_paneViews.ToggleSourceLineNumbers(); };
    lines->isChecked  = [this] { return m_paneViews.IsSourceLineNumbersOn(); };

    heat->id          = kHeatEntry;
    heat->label       = L"Show heat";
    heat->dispatch    = [this] { m_paneViews.ToggleSourceHeat(); };
    heat->isChecked   = [this] { return m_paneViews.IsSourceHeatOn(); };

    toCode->id        = kGoToCodeEntry;
    toCode->label     = L"Go to disassembly";
    toCode->dispatch  = [this] { m_paneNavigator.GoToCode (m_model->GetFocusAddress().value_or (0), DebugProcessor::M6502); };
    toCode->isEnabled = [this] { return m_model->GetFocusAddress().has_value(); };

    body->id          = kMacroBodyEntry;
    body->label       = L"Show macro body";
    body->dispatch    = [this] { m_model->ToggleBody(); };
    body->isEnabled   = [this] { return m_model->CanToggleBody(); };

    AddEntry (heat,   DxuiToolbar::Kind::Toggle,  nullptr, &DebuggerIcons::s_kHeat);
    AddEntry (lines,  DxuiToolbar::Kind::Toggle,  L"#",   nullptr);
    AddEntry (toCode, DxuiToolbar::Kind::Command, nullptr, &DebuggerIcons::s_kGoToCode);
    AddEntry (body,   DxuiToolbar::Kind::Command, L"{ }", nullptr);
    entries.push_back (m_paneBars.GetFindEntry (GetId()));

    m_bar.Configure();
    m_bar.GetBar()->SetEntries (std::move (entries));
}





////////////////////////////////////////////////////////////////////////////////
//
//  SourceDocumentPane::GetViewMenuRank
//
//  A document has a row only while it has a file.
//
////////////////////////////////////////////////////////////////////////////////

std::optional<int> SourceDocumentPane::GetViewMenuRank (const DebuggerViewSnapshot * snapshot) const
{
    (void) snapshot;

    return m_group.IsOpen (m_slot) ? DebuggerLayout::GetViewMenuRank (GetId()) : std::nullopt;
}





////////////////////////////////////////////////////////////////////////////////
//
//  SourceDocumentPane::AddToDock
//
//  The toolbar, a place PlaceBar fills, and the banner over the text. Its
//  find widget floats over the text.
//
////////////////////////////////////////////////////////////////////////////////

void SourceDocumentPane::AddToDock (DxuiDockSite & dock)
{
    m_frame = std::make_unique<DebuggerPaneFrame> (L"Source");
    m_frame->AddPart (m_bar.GetSlot(), PaneBarSlot::GetHeightPx);
    m_frame->AddPart (m_banner,
                      [this] (int width, const DxuiDpiScaler & scaler)
                      {
                          IDxuiTextRenderer  * text = m_paneWindow.GetTextRenderer();

                          //  Measured where a renderer exists: the estimate is from an
                          //  average glyph width, and a long path in a wide face ran
                          //  past it, so the banner's last line was cut off.
                          return (text != nullptr) ? (int) std::ceil (m_banner->GetMeasuredHeightPx (*text, (float) width, scaler))
                                                   : (int) m_banner->GetPreferredHeightPx ((float) width, scaler);
                      },
                      [this] { return m_isBannerShown; });
    m_frame->AddPart (m_view);

    dock.AddPane (GetId(), L"Source", m_frame.get());
}





////////////////////////////////////////////////////////////////////////////////
//
//  SourceDocumentPane::GetContent
//
////////////////////////////////////////////////////////////////////////////////

IDxuiControl * SourceDocumentPane::GetContent() const
{
    return m_frame.get();
}





////////////////////////////////////////////////////////////////////////////////
//
//  SourceDocumentPane::GetControls
//
////////////////////////////////////////////////////////////////////////////////

std::vector<IDxuiControl *> SourceDocumentPane::GetControls() const
{
    return { m_bar.GetSlot(), m_bar.GetBar(), m_banner, m_view };
}





////////////////////////////////////////////////////////////////////////////////
//
//  SourceDocumentPane::GetColorKey
//
////////////////////////////////////////////////////////////////////////////////

std::optional<PaneColorKeySpec> SourceDocumentPane::GetColorKey() const
{
    return PaneColorKeySpec { m_bar.GetSlot(), ColorLegend::Pane::Source, nullptr };
}





////////////////////////////////////////////////////////////////////////////////
//
//  SourceDocumentPane::SetTextZoom
//
////////////////////////////////////////////////////////////////////////////////

void SourceDocumentPane::SetTextZoom (float zoom)
{
    m_view->SetZoom (zoom);
}





////////////////////////////////////////////////////////////////////////////////
//
//  SourceDocumentPane::Contains
//
////////////////////////////////////////////////////////////////////////////////

bool SourceDocumentPane::Contains (POINT atDip) const
{
    return m_isShown && m_view->IsVisible() &&
           (DxuiDockSite::Contains (m_view->GetBounds(), atDip) || DxuiDockSite::Contains (m_banner->GetBounds(), atDip));
}





////////////////////////////////////////////////////////////////////////////////
//
//  SourceDocumentPane::TryGetHeatTip
//
//  Over a line's heat strip, its bytes' counts and the scale of its color.
//
////////////////////////////////////////////////////////////////////////////////

bool SourceDocumentPane::TryGetHeatTip (POINT clientPx, DxuiTip & tip) const
{
    HeatStrip::Tip  heat;



    if (!m_isShown || !m_view->IsVisible() || !DxuiDockSite::Contains (m_view->GetBounds(), clientPx) || !m_model->TryGetHeatTip (clientPx, heat, tip.anchor))
    {
        return false;
    }

    tip.placement = DxuiTip::Placement::AtPointer;
    tip.text      = std::move (heat.text);
    tip.bars      = std::move (heat.bars);
    return true;
}





////////////////////////////////////////////////////////////////////////////////
//
//  SourceDocumentPane::AddContentMenuItems
//
//  Copy, with text selected; Go to disassembly, which brings the address of
//  the line, or of the next line with code, to the middle of the disassembly,
//  and Add bookmark there; then the line's breakpoint rows, as the
//  disassembly's row menu has them.
//
////////////////////////////////////////////////////////////////////////////////

void SourceDocumentPane::AddContentMenuItems (POINT clientPx, PaneMenuItems & items)
{
    std::optional<Word>                        address;
    std::optional<SourcePane::LineBreakpoint>  breakpoint;
    int                                        line       = 0;



    if (!m_isShown || !m_view->IsVisible() || !DxuiDockSite::Contains (m_view->GetBounds(), clientPx))
    {
        return;
    }

    if (m_view->HasSelection())
    {
        items.push_back ({ L"Copy", [this] { m_view->CopySelection(); } });
    }

    address = m_model->GetAddressAtOrBelow (clientPx);

    if (address.has_value())
    {
        items.push_back ({ L"Go to disassembly", [this, at = *address] { m_paneNavigator.GoToCode (at, DebugProcessor::M6502); } });
        PaneMenuRows::AddBookmark (m_latest, m_paneCommands, *address, items);
    }

    AddPascalMenuItems (clientPx, items);

    if (!m_model->TryGetLineBreakpoint (clientPx, line, breakpoint))
    {
        return;
    }

    items.push_back (PaneMenu::MakeSeparator());

    if (!breakpoint.has_value())
    {
        PaneMenu::AddBreakpointRows (items, std::nullopt, [this, line]
        {
            std::optional<DebuggerAction>  action = m_model->GetSetBreakpointAction (line, m_latest.GetMode());

            if (action.has_value())
            {
                m_paneCommands.RunAction (*action);
            }
        }, nullptr, nullptr);
        return;
    }

    PaneMenu::AddBreakpointRows (items, breakpoint->isEnabled, nullptr,
                                 [this, id = breakpoint->id] (bool enable) { m_paneCommands.RunAction (BreakpointActions::GetEnableBreakpoint (id, enable, m_latest.GetMode())); },
                                 [this, id = breakpoint->id] { m_paneCommands.RunAction (BreakpointActions::GetClearBreakpoint (id, m_latest.GetMode())); });
}





////////////////////////////////////////////////////////////////////////////////
//
//  SourceDocumentPane::AddPascalMenuItems
//
//  A line of Pascal has the p-code it was compiled to, and with a listing, the Pascal
//  Casso makes from that p-code.
//
////////////////////////////////////////////////////////////////////////////////

void SourceDocumentPane::AddPascalMenuItems (POINT clientPx, PaneMenuItems & items)
{
    const DebuggerViewSnapshot               * snapshot = m_latest.Get();
    std::optional<int>                         line     = m_model->GetLineAt (clientPx);
    std::optional<DebugAddress>                address;
    std::optional<PascalPosition>              position;
    std::optional<PascalSourcePlaces::Line>    other;



    if (snapshot == nullptr || !line.has_value())
    {
        return;
    }

    address  = PascalSourcePlaces::FindAddress   (*snapshot, m_model->GetFileId(), *line);
    position = PascalSourcePlaces::FindCode      (*snapshot, m_model->GetFileId(), *line);
    other    = PascalSourcePlaces::FindOtherView (*snapshot, m_model->GetFileId(), *line);

    if (position.has_value())
    {
        items.push_back ({ L"Go to p-code", [this, at = *position] { m_paneNavigator.ShowPCode (at); } });
    }

    if (other.has_value())
    {
        items.push_back ({ other->isDecompiled ? L"Show decompiled Pascal" : L"Show listing", [this, at = *other] { m_paneNavigator.OpenSource (at.file, at.line); } });
    }

    if (address.has_value())
    {
        PaneMenuRows::AddBookmark (m_latest, m_paneCommands, address->GetAddress(), items, address->GetWord());
    }

    PascalLabelMenu::AddItem (items, m_paneDialogs, m_paneCommands, m_latest, PascalLabelChoices::FindInLine (*snapshot, m_model->GetFileId(), *line, m_model->GetColumnAt (clientPx)));
}





////////////////////////////////////////////////////////////////////////////////
//
//  SourceDocumentPane::OnMappedAction
//
////////////////////////////////////////////////////////////////////////////////

bool SourceDocumentPane::OnMappedAction (DebuggerKeySchemes::Action action, IDxuiControl * focused)
{
    std::optional<PascalPosition>  position;



    if (focused != m_view || !m_isShown || m_latest.Get() == nullptr)
    {
        return false;
    }

    if (action == DebuggerKeySchemes::Action::LabelPascal)
    {
        PascalLabelMenu::Run (m_paneDialogs, m_paneCommands, m_latest,
                              PascalLabelChoices::FindInLine (*m_latest.Get(), m_model->GetFileId(), m_model->GetFocusLine(), m_model->GetFocusColumn()));
        return true;
    }

    if (action != DebuggerKeySchemes::Action::SwitchPascalView)
    {
        return false;
    }

    position = PascalSourcePlaces::FindCode (*m_latest.Get(), m_model->GetFileId(), m_model->GetFocusLine());

    if (position.has_value())
    {
        m_paneNavigator.ShowPCode (*position);
    }

    return true;
}





////////////////////////////////////////////////////////////////////////////////
//
//  SourceDocumentPane::ApplyDocument
//
//  The document the PC is in has the PC's own marker ahead of its title, as
//  the following disassembly view's tab does (FR-113), set at each stop and
//  left as it is while the machine runs.
//
////////////////////////////////////////////////////////////////////////////////

bool SourceDocumentPane::ApplyDocument (const DebuggerViewSnapshot & snapshot, int fileId, int macroLevel, const std::wstring & title)
{
    const std::optional<DebuggerViewSnapshot::SourceState>  & source        = snapshot.source;
    bool                                                      isShown       = false;
    bool                                                      isBannerShown = false;
    bool                                                      hasPc         = false;
    bool                                                      relayout      = false;
    std::wstring                                              bannerKey;
    std::wstring                                              tip;
    DxuiTabGroup::LeadingMark                                 mark;



    //  The model puts the arrow beside the line's dot, so it takes the arrow
    //  alone, made again only when its color changes.
    if (m_pcArrow == nullptr || m_pcArrowArgb != m_look.GetPcMarkerArgb())
    {
        m_pcArrowArgb = m_look.GetPcMarkerArgb();
        m_pcArrow     = GutterGlyph::MakeArrow (m_pcArrowArgb);
    }

    m_model->SetStyle      ({ m_look.GetPcMarkerArgb(), m_look.GetTextColors().pcRow, m_look.GetBreakpointIcon (true), m_look.GetBreakpointIcon (false),
                              m_look.GetTextColors().syntax, m_look.GetTextColors().result, m_look.GetTextColors().annotation, m_pcArrow,
                              m_look.GetHoverBreakpointIcon() });
    m_model->SetFile       (fileId);
    m_model->SetMacroLevel (macroLevel);
    m_model->SetHeat       (m_paneViews.IsSourceHeatOn() ? std::optional<HeatMapView::Palette> (m_look.GetHeatPalette()) : std::nullopt);
    m_model->SetLineNumbersShown (m_paneViews.IsSourceLineNumbersOn());

    m_model->SetBookmarkMark (m_look.GetBookmarkMark (nullptr));

    m_model->Apply (snapshot);

    if (title != m_title)
    {
        m_title = title;
        m_paneTabs.SetPaneTitle (GetId(), title);
    }

    bannerKey     = m_banner->GetText() + (m_banner->GetAction (0) != nullptr ? m_banner->GetAction (0)->GetAccessibleName() : L"");
    isShown       = m_model->IsActive();
    isBannerShown = isShown && m_model->HasBanner();

    if (isShown != m_isShown)
    {
        m_isShown       = isShown;
        m_isBannerShown = isBannerShown;
        m_bannerKey     = bannerKey;
        relayout        = true;
    }
    else if (isBannerShown != m_isBannerShown || bannerKey != m_bannerKey)
    {
        m_isBannerShown = isBannerShown;
        m_bannerKey     = bannerKey;
        m_frame->Relayout();
    }

    hasPc       = HasPcMark (m_hasPcMark, snapshot.isPaused, isShown && source.has_value() && fileId == source->fileId);
    m_hasPcMark = hasPc;

    if (hasPc)
    {
        mark = DxuiTabGroup::LeadingMark { s_kpszTriangleRight, DxuiTheme::kMonoFace, m_look.GetPcTabMarkArgb() };
    }

    //  The tab's tip is the file's full path, which differs for two files of
    //  one name.
    tip = m_model->GetFoundPath();

    if (hasPc)
    {
        tip += (tip.empty() ? L"" : L"\n") + std::wstring (L"The PC is in this file");
    }

    m_paneTabs.SetPaneTabMark (GetId(), mark, tip);
    return relayout;
}





////////////////////////////////////////////////////////////////////////////////
//
//  SourceDocumentGroup::SourceDocumentGroup
//
////////////////////////////////////////////////////////////////////////////////

SourceDocumentGroup::SourceDocumentGroup (const DebuggerPaneParts & parts) :
    m_windowHost (parts.windowHost),
    m_paneViews (parts.views),
    m_paneLayout (parts.layout),
    m_paneRouting (parts.routing),
    m_paneFocus (parts.focus),
    m_paneTabs (parts.tabs),
    m_panePlaces (parts.places),
    m_paneDialogs (parts.dialogs),
    m_paneCommands (parts.commands),
    m_latest (parts.latest),
    m_parts (parts)
{
}





////////////////////////////////////////////////////////////////////////////////
//
//  SourceDocumentGroup::~SourceDocumentGroup
//
////////////////////////////////////////////////////////////////////////////////

SourceDocumentGroup::~SourceDocumentGroup() = default;





////////////////////////////////////////////////////////////////////////////////
//
//  SourceDocumentGroup::CreateDocuments
//
//  A document per source file, each visible only while it has one.
//
////////////////////////////////////////////////////////////////////////////////

std::vector<std::unique_ptr<IDebuggerPane>> SourceDocumentGroup::CreateDocuments()
{
    std::vector<std::unique_ptr<IDebuggerPane>>  documents;



    for (int slot = 0; slot < SourceDocuments::kMaxDocuments; slot++)
    {
        std::unique_ptr<SourceDocumentPane>  document = std::make_unique<SourceDocumentPane> (m_parts, *this, slot);

        m_documents.push_back (document.get());
        documents.push_back (std::move (document));
    }

    return documents;
}





////////////////////////////////////////////////////////////////////////////////
//
//  SourceDocumentGroup::Apply
//
//  Each document's tab is titled with its file's name.
//
////////////////////////////////////////////////////////////////////////////////

void SourceDocumentGroup::Apply()
{
    const DebuggerViewSnapshot                              & snapshot  = *m_latest.Get();
    const std::optional<DebuggerViewSnapshot::SourceState>  & source    = snapshot.source;
    std::wstring                                              loadedFor;
    bool                                                      relayout  = false;



    if (source.has_value())
    {
        loadedFor = source->debugFilePath + SourcePathList::Utf8ToWide (source->contentKey);
    }

    //  Another debug file closes the last one's documents. A loose file is
    //  no debug file's, so its document stays open.
    if (loadedFor != m_loadedFor)
    {
        m_loadedFor    = loadedFor;
        m_pcPlace      = { -1, 0 };
        m_isPcFileOpen = false;
        m_macroLevel   = 0;

        for (int slot = 0; slot < SourceDocuments::kMaxDocuments; slot++)
        {
            if (m_files.IsOpen (slot) && !m_looseFiles.contains (m_files.GetFileId (slot)))
            {
                m_files.Close (slot);
            }
        }
    }

    for (int slot = 0; slot < SourceDocuments::kMaxDocuments; slot++)
    {
        if (source.has_value() && m_files.IsOpen (slot) && !m_looseFiles.contains (m_files.GetFileId (slot)) && source->IsGone (m_files.GetFileId (slot)))
        {
            m_files.Close (slot);
        }
    }

    //  A C program that loads while the window is open, from the console as
    //  much as from a menu, opens its source.
    if (m_hasApplied && snapshot.cInfo != nullptr && snapshot.cInfo != m_cInfo)
    {
        m_isShowingLoad = true;
    }

    m_cInfo      = snapshot.cInfo;
    m_hasApplied = true;

    if (source.has_value())
    {
        m_macroLevel = SourceMacroPlaces::GetMacroLevel (*source, m_macroLevel);

        Restore  (snapshot);
        ShowLoad (snapshot);
        FollowPc (snapshot);
    }

    for (int slot = 0; slot < SourceDocuments::kMaxDocuments; slot++)
    {
        int           fileId = m_files.GetFileId (slot);
        std::wstring  title  = L"Source";

        if (source.has_value())
        {
            for (const DebugSourceFile & record : source->files)
            {
                title = (record.id == fileId) ? SourcePathList::Utf8ToWide (record.name) : title;
            }
        }

        if (m_looseFiles.contains (fileId))
        {
            title = fs::path (m_looseFiles.at (fileId)).filename().wstring();
        }

        relayout = m_documents[(size_t) slot]->ApplyDocument (snapshot, fileId, m_macroLevel, title) || relayout;
    }

    if (relayout)
    {
        m_paneLayout.RelayoutDock();
    }

    //  A source opened before its debug file loaded, matched against it now.
    if (source.has_value() && !m_pendingLoose.empty())
    {
        std::wstring  pending = std::move (m_pendingLoose);

        m_pendingLoose.clear();
        ShowDropped (pending);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  SourceDocumentGroup::ShowLoad
//
//  A debug file the user loads opens the PC's file, or the file and line of
//  `main` while the PC is in none of them and the program is C, or else its
//  first file that is found, and brings it to the front. In a C program the
//  PC's line, or `main`'s, is put in the middle of the document. Later stops
//  bring the PC's file forward. With no file found, nothing opens.
//
////////////////////////////////////////////////////////////////////////////////

void SourceDocumentGroup::ShowLoad (const DebuggerViewSnapshot & snapshot)
{
    const DebuggerViewSnapshot::SourceState & source = *snapshot.source;
    int                                       fileId = source.fileId;
    int                                       line   = 0;
    int                                       slot   = -1;



    if (!m_isShowingLoad || source.files.empty())
    {
        return;
    }

    m_isShowingLoad = false;
    m_hasFollowedPc = true;
    line            = (fileId >= 0 && snapshot.cInfo != nullptr) ? source.line : 0;

    if (fileId < 0 && snapshot.cInfo != nullptr)
    {
        for (const CFunction & function : snapshot.cInfo->functions)
        {
            if (function.name == "main" && function.file >= 0)
            {
                fileId = function.file;
                line   = (int) function.line;
                break;
            }
        }
    }

    if (fileId < 0 || !IsAvailable (fileId))
    {
        auto  found = std::ranges::find_if (source.files, [this] (const DebugSourceFile & each) { return IsAvailable (each.id); });

        if (found == source.files.end())
        {
            return;
        }

        fileId = found->id;
        line   = 0;
    }

    OpenDocument (fileId, 0, false);

    slot = m_files.Find (fileId);

    if (slot >= 0)
    {
        if (line > 0)
        {
            m_documents[(size_t) slot]->GetModel().SetTopSourceLine (line, true);
        }

        Activate (slot);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  SourceDocumentGroup::FollowPc
//
//  At each stop at a new place, the file the PC is in comes to the front,
//  opened if it is not open yet -- the body's file while the body is on
//  screen. At a stop with no source line, or whose file isn't found, after
//  one with a document, the disassembly view following the PC comes to the front instead, which
//  matters where the two are tabs of one group.
//  A running machine moves nothing, so the documents do not churn under it.
//
//  The first stop after the window opens only opens the file, so the tabs
//  the layout put in front when it was restored stay in front. A step from a
//  pane in the document's tab group other than a source document, such as a
//  disassembly view, doesn't bring the document over that pane.
//
////////////////////////////////////////////////////////////////////////////////

void SourceDocumentGroup::FollowPc (const DebuggerViewSnapshot & snapshot)
{
    const DebuggerViewSnapshot::SourceState & source  = *snapshot.source;
    std::pair<int, int>                       place   = SourceMacroPlaces::GetPlace (source, SourceMacroPlaces::GetMacroLevel (source, m_macroLevel));
    bool                                      wasOpen = m_isPcFileOpen;
    bool                                      isOpen  = (size_t) snapshot.followView < snapshot.codeOpen.size() && snapshot.codeOpen[(size_t) snapshot.followView];
    int                                       slot    = -1;



    if (!snapshot.isPaused || place == m_pcPlace)
    {
        return;
    }

    m_pcPlace      = place;
    m_isPcFileOpen = place.first >= 0 && IsAvailable (place.first);

    if (!m_isPcFileOpen)
    {
        if (wasOpen && m_hasFollowedPc && isOpen)
        {
            m_paneTabs.ActivatePaneTab (DebuggerLayout::GetCodePaneId (snapshot.followView));
            m_paneLayout.RelayoutDock();
        }

        return;
    }

    OpenDocument (place.first, 0, false);

    slot = m_files.Find (place.first);

    if (m_hasFollowedPc && slot >= 0 && !IsFocusKept (slot))
    {
        Activate (slot);
    }

    m_hasFollowedPc = true;
}





////////////////////////////////////////////////////////////////////////////////
//
//  SourceDocumentGroup::Open
//
////////////////////////////////////////////////////////////////////////////////

void SourceDocumentGroup::Open (int fileId, int line, bool activate)
{
    if (IsAvailable (fileId))
    {
        OpenDocument (fileId, line, activate);
    }
    else if (activate)
    {
        ReportMissing (fileId);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  SourceDocumentGroup::IsAvailable
//
//  Whether a file has a document open, or its source is found. A file opened
//  with no debug file record is in no list, and has its text already.
//
////////////////////////////////////////////////////////////////////////////////

bool SourceDocumentGroup::IsAvailable (int fileId) const
{
    const DebuggerViewSnapshot               * snapshot = m_latest.Get();
    const DebuggerViewSnapshot::SourceState  * source   = (snapshot != nullptr && snapshot->source.has_value()) ? &*snapshot->source : nullptr;



    if (m_files.Find (fileId) >= 0 || source == nullptr || m_windowHost == nullptr)
    {
        return true;
    }

    if (source->FindText (fileId) != nullptr)
    {
        return true;
    }

    for (const DebugSourceFile & record : source->files)
    {
        if (record.id == fileId)
        {
            return m_windowHost->FindDebuggerSource (record, source->debugFilePath, source->programKey).match != SourceMatch::NotFound;
        }
    }

    return true;
}





////////////////////////////////////////////////////////////////////////////////
//
//  SourceDocumentGroup::ReportMissing
//
//  A source the user asked for that isn't found, with a button that browses
//  for it. The file picked opens as a dropped one does.
//
////////////////////////////////////////////////////////////////////////////////

void SourceDocumentGroup::ReportMissing (int fileId)
{
    static constexpr int                      kBrowse = 100;
    const DebuggerViewSnapshot::SourceState & source  = *m_latest.Get()->source;
    std::wstring                              name;
    int                                       answer  = IDCANCEL;



    for (const DebugSourceFile & record : source.files)
    {
        if (record.id == fileId)
        {
            name = fs::path (SourcePathList::Utf8ToWide (record.name)).filename().wstring();
        }
    }

    answer = m_paneDialogs.ShowMessageBox (m_paneRouting.GetOwnerHwnd(),
                                           std::format (L"{} was not found. Browse for it, or drop it on the debugger window.", name),
                                           L"Source file not found", MB_ICONINFORMATION,
                                           { { L"Browse...", kBrowse }, { L"Cancel", IDCANCEL } }, kBrowse);

    if (answer == kBrowse)
    {
        BrowseForSource();
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  SourceDocumentGroup::OpenDocument
//
//  The PC's file is never the one closed to make room.
//
////////////////////////////////////////////////////////////////////////////////

void SourceDocumentGroup::OpenDocument (int fileId, int line, bool activate)
{
    const DebuggerViewSnapshot  * snapshot = m_latest.Get();
    int                           keep     = snapshot != nullptr && snapshot->source.has_value() ? snapshot->source->fileId : -1;
    int                           slot     = m_files.Open (fileId, keep);



    if (slot < 0)
    {
        return;
    }

    m_documents[(size_t) slot]->GetModel().SetFile (fileId);

    if (line > 0)
    {
        m_documents[(size_t) slot]->GetModel().SetTopSourceLine (line, activate);
    }

    //  A document opened by the user's choice, such as Go to definition, has
    //  the keyboard too, so its line is marked as the selection is.
    if (activate)
    {
        Activate (slot);
        m_paneFocus.FocusControl (m_documents[(size_t) slot]->GetView());
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  SourceDocumentGroup::Activate
//
////////////////////////////////////////////////////////////////////////////////

void SourceDocumentGroup::Activate (int slot)
{
    m_paneTabs.ActivatePaneTab (DebuggerLayout::GetSourcePaneId (slot));
    m_activeSlot = slot;
    m_paneLayout.RelayoutDock();
}





////////////////////////////////////////////////////////////////////////////////
//
//  SourceDocumentGroup::ActivateFile
//
//  An open file's document, with the keyboard left where it is.
//
////////////////////////////////////////////////////////////////////////////////

void SourceDocumentGroup::ActivateFile (int fileId)
{
    int  slot = m_files.Find (fileId);



    if (slot >= 0)
    {
        Activate (slot);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  SourceDocumentGroup::IsFocusKept
//
//  Whether the pane with the focus stays in front rather than the document
//  in a slot: a pane other than a source document, in the document's group.
//
////////////////////////////////////////////////////////////////////////////////

bool SourceDocumentGroup::IsFocusKept (int slot) const
{
    std::wstring  focus      = m_paneFocus.GetFocusPane();
    bool          isDocument = false;



    for (int each = 0; each < SourceDocuments::kMaxDocuments; each++)
    {
        isDocument = isDocument || focus == DebuggerLayout::GetSourcePaneId (each);
    }

    return !focus.empty() && !isDocument && m_panePlaces.IsSameTabGroup (focus, DebuggerLayout::GetSourcePaneId (slot));
}





////////////////////////////////////////////////////////////////////////////////
//
//  SourceDocumentGroup::Close
//
//  Only that file's document closes (FR-113). The PC's place is not reset,
//  so a document closed while the PC is in it stays closed until the next
//  stop somewhere else in that file opens it again.
//
////////////////////////////////////////////////////////////////////////////////

void SourceDocumentGroup::Close (int slot)
{
    if (!m_files.IsOpen (slot))
    {
        return;
    }

    m_files.Close (slot);
    m_documents[(size_t) slot]->GetModel().SetFile (-1);

    if (m_latest.Get() != nullptr)
    {
        Apply();
        m_paneViews.SaveOpenViews();
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  SourceDocumentGroup::Restore
//
//  The documents open when the debugger last closed, once a debug file that
//  lists their files is loaded; until then they wait. A saved file that
//  is gone reopens with its not-found notice.
//
////////////////////////////////////////////////////////////////////////////////

void SourceDocumentGroup::Restore (const DebuggerViewSnapshot & snapshot)
{
    const DebuggerViewSnapshot::SourceState & source = *snapshot.source;



    if (m_saved.empty() || source.files.empty())
    {
        return;
    }

    for (const SourceDocuments::Saved & saved : m_saved)
    {
        for (const DebugSourceFile & record : source.files)
        {
            if (record.name == saved.name)
            {
                OpenDocument (record.id, saved.line, false);
            }
        }
    }

    m_saved.clear();
}





////////////////////////////////////////////////////////////////////////////////
//
//  SourceDocumentGroup::ToggleMacroBody
//
////////////////////////////////////////////////////////////////////////////////

void SourceDocumentGroup::ToggleMacroBody()
{
    const DebuggerViewSnapshot  * snapshot = m_latest.Get();



    if (snapshot != nullptr && snapshot->source.has_value())
    {
        m_macroLevel = SourceMacroPlaces::GetNextMacroLevel (m_macroLevel, SourceMacroPlaces::GetMacroLevel (*snapshot->source, -1));
    }

    m_pcPlace = { -1, 0 };

    if (snapshot != nullptr && snapshot->source.has_value())
    {
        Apply();
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  SourceDocumentGroup::ShowLine
//
////////////////////////////////////////////////////////////////////////////////

void SourceDocumentGroup::ShowLine (int fileId, int line)
{
    int  slot = m_files.Find (fileId);



    if (fileId < 0 || line <= 0)
    {
        return;
    }

    //  The snapshot's debug file is taken first, since a change of debug file
    //  closes the documents open for the last one, this one among them.
    if (slot < 0)
    {
        Apply();
        Open (fileId, 0, false);
        Apply();
        slot = m_files.Find (fileId);
    }

    if (slot >= 0)
    {
        m_documents[(size_t) slot]->GetModel().ShowLine (fileId, line);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  SourceDocumentGroup::ShowPc
//
////////////////////////////////////////////////////////////////////////////////

bool SourceDocumentGroup::ShowPc (bool isReported)
{
    const DebuggerViewSnapshot  * snapshot = m_latest.Get();
    std::pair<int, int>           place    = { -1, 0 };



    if (snapshot == nullptr || !snapshot->source.has_value())
    {
        return false;
    }

    place = SourceMacroPlaces::GetPlace (*snapshot->source, SourceMacroPlaces::GetMacroLevel (*snapshot->source, m_macroLevel));

    if (place.first < 0)
    {
        return false;
    }

    if (!IsAvailable (place.first))
    {
        if (isReported)
        {
            ReportMissing (place.first);
        }

        return false;
    }

    OpenDocument (place.first, 0, true);
    ShowLine     (place.first, place.second);
    return true;
}





////////////////////////////////////////////////////////////////////////////////
//
//  SourceDocumentGroup::GetSlotAt
//
//  The visible document whose text or banner is under a point, or -1.
//
////////////////////////////////////////////////////////////////////////////////

int SourceDocumentGroup::GetSlotAt (POINT atDip) const
{
    for (int slot = 0; slot < SourceDocuments::kMaxDocuments; slot++)
    {
        if (m_documents[(size_t) slot]->Contains (atDip))
        {
            return slot;
        }
    }

    return -1;
}





////////////////////////////////////////////////////////////////////////////////
//
//  SourceDocumentGroup::RouteMouse
//
//  A click moves the code pane to the line, a second click on the same
//  place within the double-click time toggles the line's breakpoint, and a
//  drag selects text as it does in any text view. A press on the glyph
//  margin sets or clears the line's breakpoint, and the pointer over it
//  draws the gray breakpoint there.
//
////////////////////////////////////////////////////////////////////////////////

bool SourceDocumentGroup::RouteMouse (const DxuiMouseEvent & ev)
{
    POINT                 at       = ev.positionDip;
    int                   slot     = GetSlotAt (at);
    uint64_t              now      = GetTickCount64();
    bool                  isDouble = false;
    bool                  inside   = false;
    bool                  onBanner = false;
    SourceDocumentPane  * document = nullptr;
    DxuiTextView        * view     = nullptr;
    DxuiInfoBar         * banner   = nullptr;



    //  A drag or a press on a scrollbar goes on to the document it began in,
    //  wherever the pointer goes.
    for (int each = 0; each < SourceDocuments::kMaxDocuments; each++)
    {
        if (m_documents[(size_t) each]->GetView()->IsInteracting())
        {
            slot = each;
        }
    }

    if (ev.kind == DxuiMouseEventKind::Move)
    {
        HoverGutters (at, slot);
    }

    if (slot < 0)
    {
        return false;
    }

    document = m_documents[(size_t) slot];
    view     = document->GetView();
    banner   = document->GetBanner();

    inside   = DxuiDockSite::Contains (view->GetBounds(),   at);
    onBanner = DxuiDockSite::Contains (banner->GetBounds(), at);

    //  A drag under way ends with its button's release, even after its
    //  document went behind another tab, so a later move over the text
    //  doesn't select to the pointer.
    if (view->IsInteracting() && ev.kind == DxuiMouseEventKind::Up)
    {
        (void) view->OnMouse (ev);
        return document->IsShown();
    }

    //  A document behind another tab takes no input.
    if (!document->IsShown() || !view->IsVisible() || !m_paneRouting.IsRoutable (view))
    {
        return false;
    }

    if (document->IsBannerShown() && (onBanner || ev.kind == DxuiMouseEventKind::Up || ev.kind == DxuiMouseEventKind::Move))
    {
        (void) banner->OnMouse (ev);

        //  An action changes the pane's text while the machine is paused,
        //  when no snapshot is coming with it.
        if (onBanner && ev.kind == DxuiMouseEventKind::Up && m_latest.Get() != nullptr)
        {
            Apply();
        }

        if (onBanner && ev.kind == DxuiMouseEventKind::Down)
        {
            return true;
        }
    }

    if (view->IsInteracting() && ev.kind != DxuiMouseEventKind::Down)
    {
        (void) view->OnMouse (ev);
        return true;
    }

    if (!inside || (ev.kind != DxuiMouseEventKind::Down && ev.kind != DxuiMouseEventKind::Wheel))
    {
        return false;
    }

    //  A click selects in the text; a double-click on a line toggles its
    //  breakpoint. A press on a scroll bar is the scroll bar's only.
    if (ev.kind == DxuiMouseEventKind::Down && ev.button == DxuiMouseButton::Left)
    {
        isDouble = (now - m_clickMs) <= (uint64_t) DxuiSystemSettings::Instance().GetDoubleClickMs() &&
                   std::abs (at.x - m_clickAt.x) <= DxuiSystemSettings::Instance().GetDoubleClickSizePx().cx &&
                   std::abs (at.y - m_clickAt.y) <= DxuiSystemSettings::Instance().GetDoubleClickSizePx().cy;

        m_clickMs = isDouble ? 0 : now;
        m_clickAt = at;

        m_activeSlot = slot;
        m_paneFocus.FocusControl (view);
        FollowFocus();

        //  A press on the glyph margin sets or clears a breakpoint, as the
        //  disassembly's gutter does, and selects nothing.
        if (document->GetModel().ClickGutter (at))
        {
            m_clickMs = 0;
            return true;
        }

        if (isDouble && !view->IsOverScrollbar (at))
        {
            document->GetModel().OnDoubleClick (at);
        }
    }

    (void) view->OnMouse (ev);
    return true;
}





////////////////////////////////////////////////////////////////////////////////
//
//  SourceDocumentGroup::HoverGutters
//
//  The gray breakpoint is on the line under the pointer in the glyph margin
//  of the document the pointer is over, and on no other document's line;
//  on none while a drag in a document is under way.
//
////////////////////////////////////////////////////////////////////////////////

void SourceDocumentGroup::HoverGutters (POINT atDip, int dragSlot)
{
    constexpr POINT  kNowhere = { -1, -1 };
    bool             changed  = false;



    for (SourceDocumentPane * document : m_documents)
    {
        bool  isOver = dragSlot < 0 && document->IsShown() && document->GetView()->IsVisible() && m_paneRouting.IsRoutable (document->GetView());

        changed = document->GetModel().SetGutterHover (isOver ? atDip : kNowhere) || changed;
    }

    if (changed)
    {
        m_paneLayout.Repaint();
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  SourceDocumentGroup::FollowMarkedLines
//
////////////////////////////////////////////////////////////////////////////////

void SourceDocumentGroup::FollowMarkedLines()
{
    for (SourceDocumentPane * document : m_documents)
    {
        document->GetModel().FollowMarkedLine();
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  SourceDocumentGroup::FormatOpen
//
//  Each document at the line at its top (FR-113); one behind another tab,
//  with no top line, saves its last one. Documents waiting for their debug
//  file are in the text too, so a save before it loads includes them.
//
////////////////////////////////////////////////////////////////////////////////

std::string SourceDocumentGroup::FormatOpen (const std::function<std::string (int fileId)> & nameOf)
{
    for (int slot = 0; slot < SourceDocuments::kMaxDocuments; slot++)
    {
        int  line = m_documents[(size_t) slot]->GetModel().GetTopSourceLine();

        if (line > 0)
        {
            m_files.SetLine (slot, line);
        }
    }

    return m_files.Format (nameOf) + SourceDocuments::FormatSaved (m_saved);
}





////////////////////////////////////////////////////////////////////////////////
//
//  SourceDocumentGroup::OpenSourcePath
//
//  With a debug file loaded, the source opens in the document for the record
//  it matches. With none, a debug or symbol file beside it is loaded first,
//  and the source is on screen meanwhile with no symbols; once that debug
//  file is in, the source is matched against it.
//
////////////////////////////////////////////////////////////////////////////////

void SourceDocumentGroup::OpenSourcePath (const std::wstring & path)
{
    IDebuggerWindowHost         * host     = m_windowHost;
    const DebuggerViewSnapshot  * snapshot = m_latest.Get();
    SourceLookup                  lookup;
    int                           index    = -1;
    bool                          loaded   = snapshot != nullptr && snapshot->source.has_value();



    if (host == nullptr)
    {
        return;
    }

    if (loaded)
    {
        ShowDropped (path);
        return;
    }

    for (const std::wstring & beside : DroppedFiles::GetSymbolFilesBeside (path))
    {
        if (host->DoesDebuggerFileExist (beside))
        {
            m_paneCommands.RunAction (SymbolActions::GetLoadSymbols (SourcePathList::WideToUtf8 (beside), m_latest.GetMode()));
            m_pendingLoose = path;
            break;
        }
    }

    lookup = host->MatchDroppedDebuggerSource ({}, path, std::string(), index);
    OpenLooseFile (path, lookup.text, true);
}





////////////////////////////////////////////////////////////////////////////////
//
//  SourceDocumentGroup::OpenLooseFile
//
//  In a document of its own titled with its name. The same file opened again
//  goes to the document it is in.
//
////////////////////////////////////////////////////////////////////////////////

void SourceDocumentGroup::OpenLooseFile (const std::wstring & path, const std::string & text, bool isSource)
{
    int  fileId = -1;
    int  slot   = -1;



    for (const auto & [id, open] : m_looseFiles)
    {
        fileId = (_wcsicmp (open.c_str(), path.c_str()) == 0) ? id : fileId;
    }

    if (fileId < 0)
    {
        fileId = m_nextLooseId++;
        m_looseFiles[fileId] = path;
    }

    Open (fileId, 0, true);
    slot = m_files.Find (fileId);

    if (slot < 0)
    {
        return;
    }

    m_documents[(size_t) slot]->GetModel().ShowLoose (path, text, isSource);

    if (m_latest.Get() != nullptr)
    {
        Apply();
    }

    m_paneLayout.UpdateWindowMenus();
    m_paneLayout.Repaint();
}





////////////////////////////////////////////////////////////////////////////////
//
//  SourceDocumentGroup::IsLoose
//
////////////////////////////////////////////////////////////////////////////////

bool SourceDocumentGroup::IsLoose (int slot) const
{
    return m_looseFiles.contains (m_files.GetFileId (slot));
}





////////////////////////////////////////////////////////////////////////////////
//
//  SourceDocumentGroup::LoadSymbolsFor
//
//  The user picks the debug or symbol file, and the source is matched
//  against it once it loads.
//
////////////////////////////////////////////////////////////////////////////////

void SourceDocumentGroup::LoadSymbolsFor (int slot)
{
    auto  found = m_looseFiles.find (m_files.GetFileId (slot));



    OpenSymbolFile (found != m_looseFiles.end() ? found->second : std::wstring());
}





////////////////////////////////////////////////////////////////////////////////
//
//  SourceDocumentGroup::BrowseForSource
//
//  A source file the user picks, opened as a file dropped on the window is,
//  for a debug file's source that wasn't found.
//
////////////////////////////////////////////////////////////////////////////////

void SourceDocumentGroup::BrowseForSource()
{
    HRESULT                hr     = S_OK;
    FileDialogSpec         spec;
    std::filesystem::path  chosen;
    bool                   picked = false;



    spec.filters = { { L"Source files", L"*.s;*.a65;*.asm;*.inc;*.a;*.src;*.txt" }, { L"All files", L"*.*" } };

    hr = DebuggerFilePicker::PickToOpen (m_windowHost, m_paneRouting.GetOwnerHwnd(), "source", spec, chosen, picked);
    CHR (hr);

    BAIL_OUT_IF (!picked, S_OK);

    m_paneCommands.OpenFiles ({ chosen.wstring() });

Error:
    return;
}





////////////////////////////////////////////////////////////////////////////////
//
//  SourceDocumentGroup::OpenSymbolFile
//
////////////////////////////////////////////////////////////////////////////////

void SourceDocumentGroup::OpenSymbolFile (const std::wstring & thenShow)
{
    HRESULT                hr     = S_OK;
    FileDialogSpec         spec;
    std::filesystem::path  chosen;
    bool                   picked = false;



    BAIL_OUT_IF (m_windowHost == nullptr, S_OK);

    spec.filters = { { L"Debug and symbol files", L"*.dbg;*.sym;*.elf" }, { L"Pascal listings", L"*.lst;*.txt;*.text" }, { L"All files", L"*.*" } };

    hr = DebuggerFilePicker::PickToOpen (m_windowHost, m_paneRouting.GetOwnerHwnd(), "symbols", spec, chosen, picked);
    CHR (hr);

    BAIL_OUT_IF (!picked, S_OK);

    ShowNextLoad();
    m_paneCommands.RunAction (SymbolActions::GetLoadSymbols (TextEncoding::WideToNarrow (chosen.wstring()), m_latest.GetMode()));
    m_pendingLoose = thenShow;

Error:
    return;
}





////////////////////////////////////////////////////////////////////////////////
//
//  SourceDocumentGroup::ShowNextLoad
//
////////////////////////////////////////////////////////////////////////////////

void SourceDocumentGroup::ShowNextLoad()
{
    m_isShowingLoad = true;
}





////////////////////////////////////////////////////////////////////////////////
//
//  SourceDocumentGroup::FollowFocus
//
//  Steps follow a source document with the focus by source line.
//
////////////////////////////////////////////////////////////////////////////////

void SourceDocumentGroup::FollowFocus()
{
    std::optional<DebuggerAction>  action = RunActions::GetSteppingToFollow (m_latest.Get(), StepUnit::SourceLine);



    if (action.has_value())
    {
        m_paneCommands.RunAction (*action);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  SourceDocumentGroup::ShowDropped
//
//  The document for the record the file matches; a file that matches none
//  opens on its own, with a notice that it has no symbols.
//
////////////////////////////////////////////////////////////////////////////////

void SourceDocumentGroup::ShowDropped (const std::wstring & path)
{
    const DebuggerViewSnapshot::SourceState & source = *m_latest.Get()->source;
    SourceLookup                              lookup;
    int                                       index  = -1;



    lookup = m_windowHost->MatchDroppedDebuggerSource (source.files, path, source.programKey, index);

    if (index < 0 || index >= (int) source.files.size())
    {
        OpenLooseFile (path, lookup.text, true);
        return;
    }

    TakeOverLoose (path, source.files[(size_t) index].id);
    OpenDocument (source.files[(size_t) index].id, 0, true);

    m_documents[(size_t) m_activeSlot]->GetModel().ShowDropped (lookup, index);
    Apply();
}





////////////////////////////////////////////////////////////////////////////////
//
//  SourceDocumentGroup::TakeOverLoose
//
//  A file open on its own, as it is while the debug file beside it loads, is
//  the record's file now: its document shows the record in the same slot,
//  and so in the same place, rather than a second document opening for it.
//  With the record already open elsewhere, the file's own document closes.
//
////////////////////////////////////////////////////////////////////////////////

void SourceDocumentGroup::TakeOverLoose (const std::wstring & path, int fileId)
{
    int  looseId = -1;
    int  slot    = -1;



    for (const auto & [id, open] : m_looseFiles)
    {
        looseId = (_wcsicmp (open.c_str(), path.c_str()) == 0) ? id : looseId;
    }

    slot = (looseId >= 0) ? m_files.Find (looseId) : -1;

    if (looseId < 0)
    {
        return;
    }

    m_looseFiles.erase (looseId);

    if (slot < 0)
    {
        return;
    }

    if (m_files.Find (fileId) >= 0)
    {
        Close (slot);
        return;
    }

    m_files.Replace (slot, fileId);
    m_documents[(size_t) slot]->GetModel().SetFile (fileId);
}
