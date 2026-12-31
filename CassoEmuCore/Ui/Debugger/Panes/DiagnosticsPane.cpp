#include "Pch.h"

#include "Ui/Debugger/Panes/DiagnosticsPane.h"

#include "Core/TextEncoding.h"
#include "Ui/Debugger/PaneBarSlot.h"
#include "Ui/Debugger/Panes/CharacterSetView.h"
#include "Ui/Debugger/Panes/DacMeterView.h"
#include "Ui/Debugger/Panes/DebuggerPaneFrame.h"
#include "Ui/Debugger/Panes/MemoryMapBar.h"
#include "Ui/Debugger/Panes/MeterBar.h"
#include "Ui/Debugger/Panes/SoundBoardView.h"





////////////////////////////////////////////////////////////////////////////////
//
//  DiagnosticsPane::DiagnosticsPane
//
//  Each graphic is a part of the frame shown only while the payload is of
//  its kind, and the list takes the height that is left. A sound board has
//  all the pane's height and the list is hidden. The info button sits in the
//  pane's title bar.
//
////////////////////////////////////////////////////////////////////////////////

DiagnosticsPane::DiagnosticsPane (
    std::string        id,
    std::wstring       title,
    DxuiListView     * list,
    MemoryMapBar     * map,
    DiskHeadView     * head,
    MeterBar         * meters,
    SoundBoardView   * board,
    IDxuiControl     * driveBar,
    CharacterSetView * charset,
    DacMeterView     * dac) :
    m_id      (std::move (id)),
    m_title   (std::move (title)),
    m_list    (list),
    m_map     (map),
    m_head    (head),
    m_meters  (meters),
    m_board   (board),
    m_charset (charset),
    m_dac     (dac),
    m_frame   (std::make_unique<DebuggerPaneFrame> (m_title))
{
    if (driveBar != nullptr)
    {
        m_frame->AddPart (driveBar, PaneBarSlot::GetHeightPx, [this] { return m_visual == Visual::DiskHead; });
    }

    //  The memory map's strips run down the pane beside the list.
    m_frame->AddPart (m_map, nullptr, [this] { return m_visual == Visual::MemoryMap; });
    m_frame->AddPart (m_head,
                      [this] (int width, const DxuiDpiScaler & scaler) { return m_head->GetPreferredHeightPx (width, scaler); },
                      [this] { return m_visual == Visual::DiskHead; });
    m_frame->AddPart (m_meters,
                      [this] (int, const DxuiDpiScaler & scaler) { return m_meters->GetPreferredHeightPx (scaler); },
                      [this] { return m_visual == Visual::Meters; });
    m_frame->AddPart (m_board, nullptr, [this] { return m_visual == Visual::SoundBoard; });

    if (m_charset != nullptr)
    {
        m_frame->AddPart (m_charset,
                          [this] (int width, const DxuiDpiScaler & scaler) { return m_charset->GetPreferredHeightPx (width, scaler); },
                          [this] { return m_visual == Visual::CharacterSet; });
        m_frame->SetPartInsetDip    (m_charset, kGraphicInsetDip);
        m_frame->SetPartTextAligned (m_charset);

        m_charset->SetVisible (false);
    }

    if (m_dac != nullptr)
    {
        m_frame->AddPart (m_dac,
                          [this] (int, const DxuiDpiScaler & scaler) { return m_dac->GetPreferredHeightPx (scaler); },
                          [this] { return m_visual == Visual::DacMeter; });
        m_frame->SetPartInsetDip    (m_dac, kGraphicInsetDip);
        m_frame->SetPartTextAligned (m_dac);

        m_dac->SetVisible (false);
    }

    m_frame->AddPart (m_list,  nullptr, [this] { return m_visual != Visual::SoundBoard; });
    m_frame->SetPartBeside (m_map, m_list, [] (int, const DxuiDpiScaler & scaler) { return MemoryMapBar::GetPreferredWidthPx (scaler); });

    m_frame->SetPartInsetDip (m_map,    kGraphicInsetDip);
    m_frame->SetPartInsetDip (m_head,   kGraphicInsetDip);
    m_frame->SetPartInsetDip (m_meters, kGraphicInsetDip);

    //  Each graphic's labels start where the pane's title does; the top
    //  inset still keeps the graphic off the pane's top.
    m_frame->SetPartTextAligned (m_map);
    m_frame->SetPartTextAligned (m_head);
    m_frame->SetPartTextAligned (m_meters);

    m_map->SetVisible    (false);
    m_head->SetVisible   (false);
    m_meters->SetVisible (false);
    m_board->SetVisible  (false);
}





////////////////////////////////////////////////////////////////////////////////
//
//  DiagnosticsPane::GetControls
//
////////////////////////////////////////////////////////////////////////////////

std::vector<IDxuiControl *> DiagnosticsPane::GetControls() const
{
    std::vector<IDxuiControl *>  controls = { m_map, m_head, m_meters, m_board };



    for (IDxuiControl * control : { (IDxuiControl *) m_charset, (IDxuiControl *) m_dac })
    {
        if (control != nullptr)
        {
            controls.push_back (control);
        }
    }

    controls.push_back (m_list);
    return controls;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DiagnosticsPane::GetColorKey
//
//  A memory map's sources and a disk head's states are colors; the meters,
//  the character set, the DAC and the list are not.
//
////////////////////////////////////////////////////////////////////////////////

std::optional<ColorLegend::Pane> DiagnosticsPane::GetColorKey() const
{
    switch (m_visual)
    {
    case Visual::MemoryMap: return m_map->GetMap().isBanked ? ColorLegend::Pane::BankedMemoryMap : ColorLegend::Pane::MemoryMap;
    case Visual::DiskHead:  return ColorLegend::Pane::DiskHead;
    default:                return std::nullopt;
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  DiagnosticsPane::Configure
//
////////////////////////////////////////////////////////////////////////////////

void DiagnosticsPane::Configure()
{
    m_list->SetColumns ({ { m_title,  0, false, DxuiTextHAlign::Left },
                          { L"Value", 0, false, DxuiTextHAlign::Left } });
}





////////////////////////////////////////////////////////////////////////////////
//
//  DiagnosticsPane::Apply
//
//  The graphic takes its payload whatever kind it is; only a change of kind
//  moves anything.
//
////////////////////////////////////////////////////////////////////////////////

bool DiagnosticsPane::Apply (const DiagnosticsSnapshot & snapshot)
{
    Visual  visual  = Visual::None;
    bool    resized = false;



    m_groups = snapshot.groups;
    m_list->SetRows (MakeRows (snapshot, m_closed, &m_rowGroups));

    if (const DiagnosticsMemoryMap * map = std::get_if<DiagnosticsMemoryMap> (&snapshot.visual))
    {
        m_map->SetMap (*map);
        visual = Visual::MemoryMap;
    }
    else if (const DiagnosticsDiskHead * head = std::get_if<DiagnosticsDiskHead> (&snapshot.visual))
    {
        m_head->SetHead (*head);
        visual = Visual::DiskHead;
    }
    else if (const DiagnosticsMeters * meters = std::get_if<DiagnosticsMeters> (&snapshot.visual))
    {
        //  A change in the number of meters changes the height the frame gives
        //  them, so it lays out again as for a change of kind.
        resized = m_meters->GetMeters().levels.size() != meters->levels.size();
        m_meters->SetMeters (*meters);
        visual  = Visual::Meters;
    }
    else if (const DiagnosticsSoundBoard * board = std::get_if<DiagnosticsSoundBoard> (&snapshot.visual))
    {
        m_board->SetBoard (*board);
        visual = Visual::SoundBoard;
    }
    else if (const DiagnosticsCharacterSet * set = std::get_if<DiagnosticsCharacterSet> (&snapshot.visual))
    {
        if (m_charset != nullptr)
        {
            m_charset->SetCharacterSet (*set);
            visual = Visual::CharacterSet;
        }
    }
    else if (const DiagnosticsDacTrace * trace = std::get_if<DiagnosticsDacTrace> (&snapshot.visual))
    {
        if (m_dac != nullptr)
        {
            m_dac->SetTrace (*trace);
            visual = Visual::DacMeter;
        }
    }

    if (visual == m_visual && !resized)
    {
        return false;
    }

    m_visual = visual;
    return true;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DiagnosticsPane::ToggleGroup
//
////////////////////////////////////////////////////////////////////////////////

bool DiagnosticsPane::ToggleGroup (int row)
{
    DiagnosticsSnapshot  snapshot;
    std::string          key;



    if (row < 0 || row >= (int) m_rowGroups.size() || m_rowGroups[(size_t) row].empty())
    {
        return false;
    }

    key = m_rowGroups[(size_t) row];

    if (m_closed.erase (key) == 0)
    {
        m_closed.insert (key);
    }

    snapshot.groups = m_groups;
    m_list->SetRows (MakeRows (snapshot, m_closed, &m_rowGroups));
    return true;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DiagnosticsPane::MakeRows
//
//  A group's title is alone on its row, and its rows and the groups in it are
//  under it, each row with its tip over its label and its value. A key is the
//  titles down to the group's, so two cards' drives open and close apart.
//
////////////////////////////////////////////////////////////////////////////////

std::vector<std::vector<DxuiListView::Cell>> DiagnosticsPane::MakeRows (const DiagnosticsSnapshot & snapshot, const std::set<std::string> & closed, std::vector<std::string> * outGroups)
{
    using Twisty = DxuiListView::Cell::Twisty;

    std::vector<std::vector<DxuiListView::Cell>>  rows;
    std::vector<std::string>                      groups;
    std::string                                   parent;



    for (size_t i = 0; i < snapshot.groups.size(); i++)
    {
        const DiagnosticsGroup  & group    = snapshot.groups[i];
        std::string               key      = (group.level == 0) ? group.title : parent + "\n" + group.title;
        bool                      isClosed = closed.contains (key);
        bool                      hasParts = i + 1 < snapshot.groups.size() && snapshot.groups[i + 1].level > group.level;



        if (group.level == 0)
        {
            parent = key;
        }
        else if (closed.contains (parent))
        {
            continue;
        }

        rows.push_back   ({ { TextEncoding::NarrowToWide (group.title) }, { L"" } });
        groups.push_back (key);

        rows.back()[0].isStrong  = true;
        rows.back()[0].spansRow  = true;
        rows.back()[0].treeDepth = group.level;
        rows.back()[0].twisty    = (group.rows.empty() && !hasParts) ? Twisty::None : (isClosed ? Twisty::Collapsed : Twisty::Expanded);

        if (isClosed)
        {
            continue;
        }

        for (const DiagnosticsRow & row : group.rows)
        {
            rows.push_back   ({ { TextEncoding::NarrowToWide (row.label) }, MakeValueCell (row) });
            groups.push_back (std::string());

            rows.back()[0].treeDepth = group.level + 1;
            rows.back()[0].tip       = TextEncoding::NarrowToWide (row.tip);
            rows.back()[1].tip       = rows.back()[0].tip;

            //  A switch's name is as bright or as dim as its value.
            rows.back()[0].dim = rows.back()[1].dim;
        }
    }

    if (outGroups != nullptr)
    {
        *outGroups = std::move (groups);
    }

    return rows;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DiagnosticsPane::MakeValueCell
//
//  A set bit is in bold capitals and a clear one in dimmed lowercase, as a
//  switch is ON or off. The face is fixed-width, so no name moves when a bit
//  changes. The gap is wider when a name is more than one word.
//
////////////////////////////////////////////////////////////////////////////////

DxuiListView::Cell DiagnosticsPane::MakeValueCell (const DiagnosticsRow & row)
{
    constexpr const wchar_t  * kValueGap = L"  ";
    const wchar_t            * bitGap    = row.HasPhraseBits() ? L"  " : L" ";
    DxuiListView::Cell         cell;
    bool                       isOn      = row.value == "on";



    cell.face = DxuiTheme::kMonoFace;

    if (row.isSwitch)
    {
        cell.text   = isOn ? L"ON" : L"off";
        cell.dim    = !isOn;
        cell.weight = isOn ? DxuiFontWeight::Bold : DxuiFontWeight::Normal;

        return cell;
    }

    cell.text = TextEncoding::NarrowToWide (row.value);

    for (size_t i = 0; i < row.bits.size(); i++)
    {
        std::wstring  name  = TextEncoding::NarrowToWide (row.bits[i].name);
        bool          isSet = row.bits[i].set;
        int           first = 0;



        std::ranges::transform (name, name.begin(), [isSet] (wchar_t ch) { return (wchar_t) (isSet ? towupper (ch) : towlower (ch)); });

        cell.text += (i == 0) ? kValueGap : bitGap;
        first      = (int) cell.text.size();
        cell.text += name;

        (isSet ? cell.boldRanges : cell.dimRanges).emplace_back (first, (int) cell.text.size());
    }

    return cell;
}
