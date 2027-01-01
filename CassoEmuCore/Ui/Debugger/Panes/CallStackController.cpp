#include "Pch.h"

#include "Ui/Debugger/Panes/CallStackController.h"
#include "Ui/Debugger/Panes/PaneMenuRows.h"

#include "Ui/Debugger/DebuggerLayout.h"
#include "Ui/Debugger/Panes/BasicPanes.h"
#include "Ui/Debugger/Panes/CallStackPane.h"
#include "Ui/Debugger/Panes/DebuggerPaneFrame.h"
#include "Ui/Debugger/Panes/PascalLabelMenu.h"
#include "Ui/Debugger/Panes/MemoryWindows.h"





////////////////////////////////////////////////////////////////////////////////
//
//  CallStackController::CallStackController
//
////////////////////////////////////////////////////////////////////////////////

CallStackController::CallStackController (const DebuggerPaneParts & parts, MemoryWindowGroup & memory) :
    m_paneWindow (parts.window),
    m_windowHost (parts.windowHost),
    m_paneReplies (parts.replies),
    m_paneRouting (parts.routing),
    m_paneNavigator (parts.navigator),
    m_panePlaces (parts.places),
    m_paneCommands (parts.commands),
    m_paneDialogs (parts.dialogs),
    m_latest (parts.latest),
    m_look (parts.look),
    m_memory (memory)
{
}





////////////////////////////////////////////////////////////////////////////////
//
//  CallStackController::~CallStackController
//
////////////////////////////////////////////////////////////////////////////////

CallStackController::~CallStackController() = default;





////////////////////////////////////////////////////////////////////////////////
//
//  CallStackController::GetId
//
////////////////////////////////////////////////////////////////////////////////

const std::wstring & CallStackController::GetId() const
{
    static const std::wstring  s_kId = DebuggerLayout::kCallStack;



    return s_kId;
}





////////////////////////////////////////////////////////////////////////////////
//
//  CallStackController::CreateControls
//
////////////////////////////////////////////////////////////////////////////////

void CallStackController::CreateControls()
{
    DxuiPanel  & parent = m_paneWindow;



    m_list   = parent.CreateChild<DxuiListView>();
    m_button = parent.CreateChild<DxuiButton> (L"Hybrid");

    m_model = std::make_unique<CallStackPane> (
        m_list, m_button,
        [this] (const DebuggerActionBuilder & build) { m_paneCommands.RunAction (build (m_latest.GetMode())); },
        [this] (const DebugAddress & at, DebugProcessor processor) { m_paneNavigator.GoToCodeInBank (at, processor); },
        [this] (Word line) { m_paneNavigator.ShowBasicLine (line); });

    m_model->SetPascalFrameAction ([this] (size_t frame)
    {
        if (m_windowHost != nullptr)
        {
            m_windowHost->SetDebuggerCFrame (frame);
        }

        m_panePlaces.OpenPane (DebuggerLayout::kPCode, false);
    });

    m_model->SetCFrameActions (
        [this] (size_t frame)
        {
            if (m_windowHost != nullptr)
            {
                m_windowHost->SetDebuggerCFrame (frame);
            }
        },
        [this] (int file, int line) { m_paneNavigator.OpenSource (file, line); });
}





////////////////////////////////////////////////////////////////////////////////
//
//  CallStackController::Configure
//
////////////////////////////////////////////////////////////////////////////////

void CallStackController::Configure()
{
    m_model->Configure();
}





////////////////////////////////////////////////////////////////////////////////
//
//  CallStackController::AddToDock
//
//  The call stack has no toolbar and no color key: its Found by column has
//  what each dimmed row is, and the row's tip has why.
//
////////////////////////////////////////////////////////////////////////////////

void CallStackController::AddToDock (DxuiDockSite & dock)
{
    m_frame = std::make_unique<DebuggerPaneFrame> (L"Call stack");
    m_button->SetVisible (false);
    m_frame->AddPart (m_list);

    dock.AddPane (DebuggerLayout::kCallStack, L"Call stack", m_frame.get());
}





////////////////////////////////////////////////////////////////////////////////
//
//  CallStackController::GetContent
//
////////////////////////////////////////////////////////////////////////////////

IDxuiControl * CallStackController::GetContent() const
{
    return m_frame.get();
}





////////////////////////////////////////////////////////////////////////////////
//
//  CallStackController::Apply
//
////////////////////////////////////////////////////////////////////////////////

void CallStackController::Apply (const DebuggerViewSnapshot & snapshot)
{
    //  BASIC and Pascal run on the 6502.
    bool  hasPascal = snapshot.callStack.processor == DebugProcessor::M6502 && snapshot.pascalView != nullptr;
    bool  hasBasic  = snapshot.callStack.processor == DebugProcessor::M6502 && BasicWatches::IsStoppedInProgram (snapshot.basic);



    m_model->SetColors (m_look.GetTextColors());
    m_model->Apply     (snapshot.callStack, hasBasic ? snapshot.basic->frames : std::vector<BasicFrame>(), snapshot.cFrames, snapshot.isPaused,
                        hasPascal ? snapshot.pascalView->frames : std::vector<PascalFrameView>());
}





////////////////////////////////////////////////////////////////////////////////
//
//  CallStackController::AddMenuItems
//
//  The pane's own rows: the BASIC frames come before the machine's.
//
////////////////////////////////////////////////////////////////////////////////

bool CallStackController::AddMenuItems (DxuiListView * list, int row, PaneMenuItems & items)
{
    CallStackPane::Row  frame;



    if (list != m_list)
    {
        return false;
    }

    if (row < 0 || row >= (int) m_model->GetShownRows().size())
    {
        return true;
    }

    frame = m_model->GetShownRows()[(size_t) row];

    if (!frame.basicLine.has_value() && !frame.pascalFrame.has_value())
    {
        items.push_back ({ L"Show call site", [this, at = DebugAddress::MakeInSpace (frame.space, frame.address), processor = frame.processor] { m_paneNavigator.GoToCodeInBank (at, processor); } });
        PaneMenuRows::AddBookmark (m_latest, m_paneCommands, frame.address, items, std::string(), frame.processor);
    }

    if (frame.returnMemory.has_value())
    {
        m_memory.AddShowInItems (L"return address", std::format ("{:04X}", *frame.returnMemory), items);
    }

    if (frame.routineAddress.has_value())
    {
        m_paneReplies.AddSkipItem (frame.routineSymbol, *frame.routineAddress, items);
    }

    PascalLabelMenu::AddItem (items, m_paneDialogs, m_paneCommands, m_latest, FindLabels (row));
    items.push_back ({ L"Copy", [this] { DxuiClipboard::SetText (m_paneRouting.GetOwnerHwnd(), m_list->GetSelectionText()); } });
    return true;
}





////////////////////////////////////////////////////////////////////////////////
//
//  CallStackController::FindLabels
//
//  The procedure of a Pascal row.
//
////////////////////////////////////////////////////////////////////////////////

PascalLabelChoices CallStackController::FindLabels (int row) const
{
    const DebuggerViewSnapshot  * snapshot = m_latest.Get();
    std::optional<size_t>         frame    = (row >= 0 && row < (int) m_model->GetShownRows().size()) ? m_model->GetShownRows()[(size_t) row].pascalFrame : std::nullopt;



    if (!frame.has_value() || snapshot == nullptr || snapshot->pascalView == nullptr || *frame >= snapshot->pascalView->frames.size())
    {
        return PascalLabelChoices();
    }

    return PascalLabelChoices::FindProcedure (*snapshot, snapshot->pascalView->frames[*frame].position);
}





////////////////////////////////////////////////////////////////////////////////
//
//  CallStackController::OnMappedAction
//
////////////////////////////////////////////////////////////////////////////////

bool CallStackController::OnMappedAction (DebuggerKeySchemes::Action action, IDxuiControl * focused)
{
    if (focused != m_list || action != DebuggerKeySchemes::Action::LabelPascal)
    {
        return false;
    }

    PascalLabelMenu::Run (m_paneDialogs, m_paneCommands, m_latest, FindLabels (m_list->GetSelectedRow()));
    return true;
}
