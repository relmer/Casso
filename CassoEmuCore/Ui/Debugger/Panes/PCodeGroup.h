#pragma once

#include "Ui/Debugger/DebuggerLayout.h"
#include "Ui/Debugger/PCodeOptions.h"
#include "Ui/Debugger/Panes/DebuggerPaneParts.h"
#include "Ui/Debugger/Panes/PCodeArrows.h"

class  IDebuggerPane;
class  PCodePane;
struct PascalPosition;





////////////////////////////////////////////////////////////////////////////////
//
//  PCodeGroup
//
//  The P-code views and what they share: the options on their toolbars, the view that
//  was last used, the text of the source rows, and the arrows of jumps. The first
//  view has the procedure of the selected frame, and each other one has a procedure
//  of its choice.
//
////////////////////////////////////////////////////////////////////////////////

class PCodeGroup
{
public:
    explicit PCodeGroup (const DebuggerPaneParts & parts);
    ~PCodeGroup();

    std::vector<std::unique_ptr<IDebuggerPane>>  CreateViews ();

    PCodePane          & GetView   (int view) const { return *m_views[(size_t) view]; }
    PCodeArrows        & GetArrows ()               { return m_arrows; }

    //  The view that was last clicked or opened, or the first when that is closed.
    int                  GetActive () const;
    void                 SetActive (int view)       { m_active = view; }

    const PCodeOptions               & GetOptions      () const { return m_options; }
    void                               ReadOptions     ();
    void                               ToggleOption    (PCodeOptions::Option option);
    std::vector<DxuiToolbar::Entry>    BuildBarEntries ();

    //  Whether the machine must record the heat map's accesses for the views.
    bool  IsHeatOn   () const;
    bool  IsDragging () const;

    //  The active view at an instruction. Returns that view's pane id.
    std::wstring                 ShowPosition    (const PascalPosition & position);

    //  The selected instruction of the view with the focus.
    std::optional<DebugAddress>  GetFocusAddress (const IDxuiControl * focused) const;

    //  A line of a Pascal source. False for a line it doesn't have.
    bool  TryGetSourceLine (int fileId, int line, std::wstring & text);

private:
    const DebuggerPaneParts                                  & m_parts;
    PCodeArrows                                                m_arrows;
    std::array<PCodePane *, DebuggerLayout::kMaxPCodeViews>    m_views  = {};
    int                                                        m_active = 0;
    PCodeOptions                                               m_options;

    //  The lines read from m_texts, by file.
    std::shared_ptr<const std::map<int, std::string>>          m_texts;
    std::map<int, std::vector<std::wstring>>                   m_lines;
};
