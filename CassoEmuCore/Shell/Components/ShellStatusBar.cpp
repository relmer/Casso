#include "Pch.h"

#include "ShellStatusBar.h"

#include "resource.h"
#include "Core/TextEncoding.h"
#include "Shell/AutoStatePolicy.h"
#include "Shell/EmulatorShell.h"
#include "Shell/WindowCommandManager.h"
#include "Shell/Components/ShellRenderer.h"
#include "Shell/Components/ShellSettings.h"
#include "Ui/Chrome/EmulatorCommands.h"
#include "Ui/Chrome/VolumeFlyout.h"
#include "Config/GlobalUserPrefs.h"





////////////////////////////////////////////////////////////////////////////////
//
//  ShellStatusBar::ShellStatusBar
//
////////////////////////////////////////////////////////////////////////////////

ShellStatusBar::ShellStatusBar (EmulatorShell & shell) :
    m_shell (shell)
{
}





////////////////////////////////////////////////////////////////////////////////
//
//  ShellStatusBar::Initialize
//
//  A machine pick goes through the Settings catalog's switch, which fetches
//  the machine's ROMs first when they are missing. When the switch would lose
//  history, the switch machine warning comes before it, as in Settings. A
//  pick of the running machine does nothing. A zoom pick sizes the window as
//  Ctrl++ and Ctrl+- do.
//
////////////////////////////////////////////////////////////////////////////////

void ShellStatusBar::Initialize (EmulatorCommands & commands, VolumeFlyout & volume)
{
    m_commands = &commands;

    m_catalog.Bind (&m_shell,
                    m_shell.m_settings->GetConfigStore(),
                    &m_shell.m_settings->GetPrefs(),
                    &m_shell.m_settings->GetFileSystem(),
                    m_shell.m_settings->GetThemeManager(),
                    nullptr,
                    nullptr,
                    nullptr);

    commands.SetMachinePickedFn ([this] (size_t index)
    {
        bool  isSwitch = index < m_machineIds.size() &&
                         !AutoStatePolicy::IsRebuild (m_shell.GetCurrentMachineName(), TextEncoding::NarrowToWide (m_machineIds[index]));

        if (isSwitch && m_shell.ConfirmSwitchMachine (m_machineLabels[index]))
        {
            m_catalog.DoMachineSelect (m_machineIds[index]);
        }
    });

    commands.SetZoomQuery     ([this] () { return (m_zoomPercent > 0) ? m_zoomPercent : EmulatorCommands::kDefaultZoomPercent; });
    commands.SetZoomPickedFn  ([this] (int percent) { m_shell.m_windowCommandManager->SetZoomPercent (percent); });
    commands.SetTurboQuery    ([this] () { return m_shell.m_cpuManager.GetShownTurboReason(); });
    commands.SetCpuClockQuery ([this] () { return m_shell.m_machine.GetConfig().GetCpuClockHz(); });

    commands.SetMachineClockQuery ([this] () { return m_shell.m_machine.GetConfig().clockSpeed; });
    commands.SetSlowdownQuery     ([this] () { return m_shell.m_cpuManager.GetSlowdownReason(); });

    commands.SetAcceleratorOffQuery ([this] ()
    {
        return m_shell.m_machine.GetAccelerator() != nullptr && !m_shell.m_machine.GetConfig().accelerator;
    });

    commands.BuildStatusBar (m_bar, volume);
    RefreshMachineList();
}





////////////////////////////////////////////////////////////////////////////////
//
//  ShellStatusBar::IsDocked
//
////////////////////////////////////////////////////////////////////////////////

bool ShellStatusBar::IsDocked() const
{
    return m_shell.m_settings->GetPrefs().showStatusBar && !m_shell.m_renderer->GetD3D().IsFullscreen();
}





////////////////////////////////////////////////////////////////////////////////
//
//  ShellStatusBar::RefreshMachineList
//
////////////////////////////////////////////////////////////////////////////////

void ShellStatusBar::RefreshMachineList()
{
    int  activeIndex = -1;



    if (m_commands == nullptr)
    {
        return;
    }

    m_catalog.GetMachineList (m_machineIds, m_machineLabels, activeIndex);
    m_commands->SetMachineList (m_machineLabels, activeIndex);
    m_bar.SetDropDownItems (EmulatorCommands::kIdMachine, m_commands->GetMachineItems());

    m_machineName = m_shell.GetCurrentMachineName();
}





////////////////////////////////////////////////////////////////////////////////
//
//  ShellStatusBar::Sync
//
//  The zoom is measured again only when the client size changed, since the
//  measure docks every band. The machine list is rescanned only after a
//  switch. A cell that changed its value can have changed its width, so the
//  bar is laid out again, except while a menu is open.
//
////////////////////////////////////////////////////////////////////////////////

void ShellStatusBar::Sync (const RECT & client)
{
    SIZE          clientSize = { client.right - client.left, client.bottom - client.top };
    std::wstring  faceKey;



    if (m_commands == nullptr)
    {
        return;
    }

    m_bar.SetHostClientRect (client);

    if (clientSize.cx != m_zoomClient.cx || clientSize.cy != m_zoomClient.cy)
    {
        m_zoomClient  = clientSize;
        m_zoomPercent = m_shell.m_windowCommandManager->GetZoomPercent();
    }

    if (m_shell.GetCurrentMachineName() != m_machineName && !m_bar.IsMenuOpen())
    {
        RefreshMachineList();
    }

    faceKey = m_commands->GetStatusFaceKey();

    if (m_bar.IsMenuOpen())
    {
        return;
    }

    bool  isLabelChanged    = m_bar.SetLabelPriority    (EmulatorCommands::kIdPaddle, m_commands->GetPickerLabelPriority());
    bool  isOverflowChanged = m_bar.SetOverflowPriority (EmulatorCommands::kIdPaddle, m_commands->GetPickerOverflowPriority());

    if (isLabelChanged || isOverflowChanged || faceKey != m_faceKey)
    {
        m_faceKey = std::move (faceKey);
        Relayout();
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  ShellStatusBar::Relayout
//
////////////////////////////////////////////////////////////////////////////////

void ShellStatusBar::Relayout()
{
    RECT  bounds = m_bar.GetBounds();



    if (bounds.right > bounds.left)
    {
        m_bar.Layout (bounds, m_shell.m_scaler);
        m_shell.m_renderer->GetD3D().MarkRedrawNeeded();
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  ShellStatusBar::PlaceFullscreen
//
////////////////////////////////////////////////////////////////////////////////

void ShellStatusBar::PlaceFullscreen (const RECT & client, float progress)
{
    int   heightPx = m_shell.m_scaler.ToPx (m_bar.GetBandDp());
    int   bottom   = client.bottom + heightPx - (int) (progress * (float) heightPx);



    if (!m_shell.m_settings->GetPrefs().showStatusBar || progress <= 0.0f)
    {
        HideFullscreen();
        return;
    }

    m_bar.Layout     (RECT { client.left, bottom - heightPx, client.right, bottom }, m_shell.m_scaler);
    m_bar.SetVisible (true);
}





////////////////////////////////////////////////////////////////////////////////
//
//  ShellStatusBar::HideFullscreen
//
////////////////////////////////////////////////////////////////////////////////

void ShellStatusBar::HideFullscreen()
{
    if (m_bar.IsVisible())
    {
        m_bar.SetVisible (false);
        m_shell.m_renderer->GetD3D().MarkRedrawNeeded();
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  ShellStatusBar::IsHolding
//
////////////////////////////////////////////////////////////////////////////////

bool ShellStatusBar::IsHolding (POINT clientPt) const
{
    return m_bar.IsVisible() && (m_bar.IsMenuOpen() || m_bar.IsFlyoutOpen (EmulatorCommands::kIdVolume) || m_bar.HitTest (clientPt.x, clientPt.y));
}
