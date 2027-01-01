#include "Pch.h"

#include "Ui/Debugger/Panes/PCodeGroup.h"

#include "Ui/Debugger/DebuggerIcons.h"
#include "Ui/Debugger/IDebuggerWindowHost.h"
#include "Ui/Debugger/LatestSnapshot.h"
#include "Ui/Debugger/Panes/PCodePane.h"
#include "Ui/Debugger/SourceRows.h"





////////////////////////////////////////////////////////////////////////////////
//
//  PCodeGroup::PCodeGroup
//
////////////////////////////////////////////////////////////////////////////////

PCodeGroup::PCodeGroup (const DebuggerPaneParts & parts) :
    m_parts  (parts),
    m_arrows (parts, *this)
{
}





////////////////////////////////////////////////////////////////////////////////
//
//  PCodeGroup::~PCodeGroup
//
////////////////////////////////////////////////////////////////////////////////

PCodeGroup::~PCodeGroup() = default;





////////////////////////////////////////////////////////////////////////////////
//
//  PCodeGroup::CreateViews
//
//  The window owns the views, as it does every pane.
//
////////////////////////////////////////////////////////////////////////////////

std::vector<std::unique_ptr<IDebuggerPane>> PCodeGroup::CreateViews()
{
    std::vector<std::unique_ptr<IDebuggerPane>>  views;



    for (int view = 0; view < DebuggerLayout::kMaxPCodeViews; view++)
    {
        std::unique_ptr<PCodePane>  pane = std::make_unique<PCodePane> (m_parts, *this, view);

        m_views[(size_t) view] = pane.get();
        views.push_back (std::move (pane));
    }

    return views;
}





////////////////////////////////////////////////////////////////////////////////
//
//  PCodeGroup::GetActive
//
////////////////////////////////////////////////////////////////////////////////

int PCodeGroup::GetActive() const
{
    return m_parts.places.IsPaneOpen (DebuggerLayout::GetPCodePaneId (m_active)) ? m_active : 0;
}





////////////////////////////////////////////////////////////////////////////////
//
//  PCodeGroup::ReadOptions
//
////////////////////////////////////////////////////////////////////////////////

void PCodeGroup::ReadOptions()
{
    m_options = PCodeOptions::FromText ((m_parts.windowHost != nullptr) ? m_parts.windowHost->GetDebuggerPCodeOptions() : std::string());
}





////////////////////////////////////////////////////////////////////////////////
//
//  PCodeGroup::BuildBarEntries
//
//  In the order of the columns: the heat, the source rows, then the comments.
//
////////////////////////////////////////////////////////////////////////////////

std::vector<DxuiToolbar::Entry> PCodeGroup::BuildBarEntries()
{
    static constexpr PCodeOptions::Option  s_kOrder[] = { PCodeOptions::Option::Heat, PCodeOptions::Option::Source, PCodeOptions::Option::Comments };
    std::vector<DxuiToolbar::Entry>        entries;



    for (PCodeOptions::Option option : s_kOrder)
    {
        std::shared_ptr<DxuiCommand>  command = std::make_shared<DxuiCommand>();
        DxuiToolbar::Entry            entry;

        command->id        = (int) option + 1;
        command->label     = PCodeOptions::GetLabel (option);
        command->tip       = command->label;
        command->dispatch  = [this, option] { ToggleOption (option); };
        command->isChecked = [this, option] { return m_options.IsOn (option); };

        entry.command  = command;
        entry.kind     = DxuiToolbar::Kind::Toggle;
        entry.iconOnly = true;

        switch (option)
        {
            case PCodeOptions::Option::Heat:    entry.vectorIcon = &DebuggerIcons::s_kHeat;        break;
            case PCodeOptions::Option::Source:  entry.vectorIcon = &DebuggerIcons::s_kGoToSource;  break;
            default:                            entry.faceText   = L"{ }";                         break;
        }

        entries.push_back (std::move (entry));
    }

    return entries;
}





////////////////////////////////////////////////////////////////////////////////
//
//  PCodeGroup::ToggleOption
//
////////////////////////////////////////////////////////////////////////////////

void PCodeGroup::ToggleOption (PCodeOptions::Option option)
{
    m_options.Toggle (option);

    if (m_parts.windowHost != nullptr)
    {
        m_parts.windowHost->SetDebuggerPCodeOptions (m_options.ToText());
    }

    m_parts.views.SyncHeatRecording();

    for (PCodePane * view : m_views)
    {
        view->ApplyOptions();
    }

    m_parts.layout.Repaint();
}





////////////////////////////////////////////////////////////////////////////////
//
//  PCodeGroup::IsHeatOn
//
////////////////////////////////////////////////////////////////////////////////

bool PCodeGroup::IsHeatOn() const
{
    return m_options.IsOn (PCodeOptions::Option::Heat) && m_views.front() != nullptr && m_views.front()->HasProgram();
}





////////////////////////////////////////////////////////////////////////////////
//
//  PCodeGroup::IsDragging
//
////////////////////////////////////////////////////////////////////////////////

bool PCodeGroup::IsDragging() const
{
    return std::ranges::any_of (m_views, [] (const PCodePane * view) { return view != nullptr && view->IsDragging(); });
}





////////////////////////////////////////////////////////////////////////////////
//
//  PCodeGroup::ShowPosition
//
////////////////////////////////////////////////////////////////////////////////

std::wstring PCodeGroup::ShowPosition (const PascalPosition & position)
{
    int  view = GetActive();



    GetView (view).ShowPosition (position);
    return DebuggerLayout::GetPCodePaneId (view);
}





////////////////////////////////////////////////////////////////////////////////
//
//  PCodeGroup::GetFocusAddress
//
////////////////////////////////////////////////////////////////////////////////

std::optional<DebugAddress> PCodeGroup::GetFocusAddress (const IDxuiControl * focused) const
{
    for (const PCodePane * view : m_views)
    {
        if (view != nullptr && focused == view->GetList())
        {
            return view->GetFocusAddress (focused);
        }
    }

    return std::nullopt;
}





////////////////////////////////////////////////////////////////////////////////
//
//  PCodeGroup::TryGetSourceLine
//
//  Each file is split into lines once for each set of texts.
//
////////////////////////////////////////////////////////////////////////////////

bool PCodeGroup::TryGetSourceLine (int fileId, int line, std::wstring & text)
{
    const DebuggerViewSnapshot  * snapshot = m_parts.latest.Get();
    bool                          hasTexts = snapshot != nullptr && snapshot->source.has_value() && snapshot->source->pascalText != nullptr;



    if (!hasTexts || !snapshot->source->pascalText->contains (fileId))
    {
        return false;
    }

    if (m_texts != snapshot->source->pascalText)
    {
        m_texts = snapshot->source->pascalText;
        m_lines.clear();
    }

    if (!m_lines.contains (fileId))
    {
        m_lines[fileId] = SourceRows::SplitLines (m_texts->at (fileId));
    }

    if (line < 1 || line > (int) m_lines[fileId].size())
    {
        return false;
    }

    text = m_lines[fileId][(size_t) line - 1];
    return true;
}
