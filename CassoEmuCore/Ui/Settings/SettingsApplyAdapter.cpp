#include "Pch.h"

#include "SettingsApplyAdapter.h"

#include "Shell/EmulatorShell.h"
#include "Shell/Components/ShellAudio.h"
#include "Shell/Components/ShellDeskScene.h"
#include "Shell/Components/ShellDisks.h"
#include "Shell/Components/ShellPrinter.h"
#include "Shell/Components/ShellRenderer.h"
#include "Shell/Components/ShellTapeDeck.h"
#include "Core/JsonWriter.h"
#include "Shell/DiskDriveCommands.h"
#include "Shell/MachineHost.h"
#include "Shell/TextInterlaceSwitch.h"
#include "resource.h"





////////////////////////////////////////////////////////////////////////////////
//
//  SettingsApplyAdapter  -- ISettingsApplySink over the EmulatorShell queue
//
////////////////////////////////////////////////////////////////////////////////

void SettingsApplyAdapter::ApplySpeedMode (SettingsSpeedMode mode)
{
    WORD  id = IDM_MACHINE_SPEED_1X;



    switch (mode)
    {
        case SettingsSpeedMode::Authentic: id = IDM_MACHINE_SPEED_1X;  break;
        case SettingsSpeedMode::Double:    id = IDM_MACHINE_SPEED_2X;  break;
        case SettingsSpeedMode::Maximum:   id = IDM_MACHINE_SPEED_MAX; break;
    }

    PostMessageW (m_shell.GetHwnd(), WM_COMMAND, MAKEWPARAM (id, 0), 0);
}





////////////////////////////////////////////////////////////////////////////////
//
//  ApplyColorMode
//
////////////////////////////////////////////////////////////////////////////////

void SettingsApplyAdapter::ApplyColorMode (SettingsColorMode mode)
{
    WORD  id = IDM_VIEW_COLOR;



    switch (mode)
    {
        case SettingsColorMode::Color: id = IDM_VIEW_COLOR; break;
        case SettingsColorMode::Green: id = IDM_VIEW_GREEN; break;
        case SettingsColorMode::Amber: id = IDM_VIEW_AMBER; break;
        case SettingsColorMode::White: id = IDM_VIEW_WHITE; break;
    }

    PostMessageW (m_shell.GetHwnd(), WM_COMMAND, MAKEWPARAM (id, 0), 0);
}





////////////////////////////////////////////////////////////////////////////////
//
//  ApplyFloppySound
//
////////////////////////////////////////////////////////////////////////////////

void SettingsApplyAdapter::ApplyFloppySound (bool enabled)
{
    m_shell.PostCommand (enabled ? IDM_AUDIO_DRIVE_ENABLE
                                 : IDM_AUDIO_DRIVE_DISABLE);
}





////////////////////////////////////////////////////////////////////////////////
//
//  ApplyFastTapeLoading
//
//  A flag the CPU thread reads each slice, so it needs no command.
//
////////////////////////////////////////////////////////////////////////////////

void SettingsApplyAdapter::ApplyFastTapeLoading (bool enabled)
{
    m_shell.GetTapeDeck().SetFastTapeLoading (enabled);
}





////////////////////////////////////////////////////////////////////////////////
//
//  ApplyFastFloppyLoading
//
//  The CPU thread reads the flag each slice, so no command is posted.
//
////////////////////////////////////////////////////////////////////////////////

void SettingsApplyAdapter::ApplyFastFloppyLoading (bool enabled)
{
    m_shell.GetDisks().SetFastFloppyLoading (enabled);
}





////////////////////////////////////////////////////////////////////////////////
//
//  ApplyTapeVolume
//
////////////////////////////////////////////////////////////////////////////////

void SettingsApplyAdapter::ApplyTapeVolume (float gain)
{
    m_shell.GetAudio().SetTapeVolume (gain);
}





////////////////////////////////////////////////////////////////////////////////
//
//  ApplyTapeAutoStop
//
////////////////////////////////////////////////////////////////////////////////

void SettingsApplyAdapter::ApplyTapeAutoStop (bool enabled)
{
    m_shell.GetTapeDeck().SetTapeAutoStop (enabled);
}





////////////////////////////////////////////////////////////////////////////////
//
//  ApplyTapeIdleStop
//
////////////////////////////////////////////////////////////////////////////////

void SettingsApplyAdapter::ApplyTapeIdleStop (bool enabled)
{
    m_shell.GetTapeDeck().SetTapeIdleStop (enabled);
}





////////////////////////////////////////////////////////////////////////////////
//
//  ApplyTapeEightBit
//
////////////////////////////////////////////////////////////////////////////////

void SettingsApplyAdapter::ApplyTapeEightBit (bool enabled)
{
    m_shell.GetTapeDeck().SetTapeEightBit (enabled);
}





////////////////////////////////////////////////////////////////////////////////
//
//  ApplyMechanism
//
////////////////////////////////////////////////////////////////////////////////

void SettingsApplyAdapter::ApplyMechanism (const std::string & mechanism)
{
    m_shell.PostCommand (IDM_AUDIO_DRIVE_MECHANISM, mechanism);
}





////////////////////////////////////////////////////////////////////////////////
//
//  ApplyDriveVolumes
//
////////////////////////////////////////////////////////////////////////////////

void SettingsApplyAdapter::ApplyDriveVolumes (float motor, float head, float door)
{
    char  payload[32] = {};



    sprintf_s (payload, "%d,%d,%d",
               (int) std::lround (motor * 100.0f),
               (int) std::lround (head  * 100.0f),
               (int) std::lround (door  * 100.0f));
    m_shell.PostCommand (IDM_AUDIO_DRIVE_VOLUMES, payload);
}





////////////////////////////////////////////////////////////////////////////////
//
//  ApplyDrivePan
//
////////////////////////////////////////////////////////////////////////////////

void SettingsApplyAdapter::ApplyDrivePan (float driveOnePan, float driveTwoPan)
{
    char  payload[32] = {};



    sprintf_s (payload, "%d,%d",
               (int) std::lround (driveOnePan * 100.0f),
               (int) std::lround (driveTwoPan * 100.0f));
    m_shell.PostCommand (IDM_AUDIO_DRIVE_PAN, payload);
}





////////////////////////////////////////////////////////////////////////////////
//
//  ApplyWriteProtect
//
////////////////////////////////////////////////////////////////////////////////

void SettingsApplyAdapter::ApplyWriteProtect (int drive, bool wp)
{
    // Route through the CPU-thread command queue (like insert /
    // eject) so the mounted DiskImage's write-protect flag -- read
    // by the controller on that thread -- is mutated there. The
    // command id encodes the drive; the payload carries the bool.
    WORD  id = DiskDriveCommands::GetCommand (DiskDriveCommands::Kind::UserWriteProtect, drive);



    if (id != 0)
    {
        m_shell.PostCommand (id, wp ? std::string ("1") : std::string ("0"));
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  ApplyExternalDriveConnected
//
////////////////////////////////////////////////////////////////////////////////

void SettingsApplyAdapter::ApplyExternalDriveConnected (bool connected)
{
    // //c-only live effect: reveal/hide the second drive-mount widget.
    // Non-//c machines ignore the command (their second drive is fixed
    // hardware). Cheap + idempotent, so pushed on every Apply. Routed
    // via PostMessage(WM_COMMAND) -- NOT the CPU command queue -- so it
    // runs on the UI thread: it relays the chrome (menu bar + drive
    // band), which asserts UI-thread affinity. Mirrors ApplyColorMode.
    WORD  id = connected ? IDM_DRIVE_EXTERNAL_CONNECT
                         : IDM_DRIVE_EXTERNAL_DISCONNECT;



    PostMessageW (m_shell.GetHwnd(), WM_COMMAND, MAKEWPARAM (id, 0), 0);
}





////////////////////////////////////////////////////////////////////////////////
//
//  ApplyMouseConnected
//
////////////////////////////////////////////////////////////////////////////////

void SettingsApplyAdapter::ApplyMouseConnected (bool connected)
{
    // //c-only live effect: connect/disconnect the mouse
    // peripheral. UI-thread routed like the external drive.
    WORD  id = connected ? IDM_MOUSE_CONNECT : IDM_MOUSE_DISCONNECT;



    PostMessageW (m_shell.GetHwnd(), WM_COMMAND, MAKEWPARAM (id, 0), 0);
}





////////////////////////////////////////////////////////////////////////////////
//
//  SettingsApplyAdapter::ApplyTextInterlace
//
//  Sets the switch on the UI thread, as a click on the desk's switch does, with
//  the machine locked against a rebuild. A rebuild restores the switch from the
//  saved pref.
//
////////////////////////////////////////////////////////////////////////////////

void SettingsApplyAdapter::ApplyTextInterlace (bool isOn)
{
    std::shared_lock<std::shared_mutex>  lifetime (m_shell.GetMachine().GetLifetimeLock(), std::try_to_lock);



    if (lifetime.owns_lock() && TextInterlaceSwitch::Set (m_shell.GetMachine(), isOn))
    {
        m_shell.GetRenderer().GetD3D().MarkRedrawNeeded();
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  SettingsApplyAdapter::ApplyProFilePlacement
//
////////////////////////////////////////////////////////////////////////////////

void SettingsApplyAdapter::ApplyProFilePlacement (SettingsProFilePlacement placement)
{
    m_shell.GetDeskScene().ApplyProFilePlacement (placement);
}





////////////////////////////////////////////////////////////////////////////////
//
//  ApplySerialPortDevice
//
//  CPU-thread routed: the bridge on the port runs with every instruction,
//  so it is replaced between instructions. The printer's drain is started
//  here, on its ring, before the port is attached to it.
//
////////////////////////////////////////////////////////////////////////////////

void SettingsApplyAdapter::ApplySerialPortDevice (int port, const std::string & device, const std::string & path)
{
    if (device == kpszImageWriterDevice)
    {
        m_shell.GetPrinter().StartDrain();
    }

    m_shell.PostCommand (IDM_SERIAL_CONNECT, path.empty() ? format ("{}:{}", port, device) : format ("{}:{}\t{}", port, device, path));
}





////////////////////////////////////////////////////////////////////////////////
//
//  ApplyParallelPrinter
//
////////////////////////////////////////////////////////////////////////////////

void SettingsApplyAdapter::ApplyParallelPrinter (int slot, bool attached)
{
    if (attached)
    {
        m_shell.GetPrinter().StartDrain();
    }

    m_shell.PostCommand (IDM_PRINTER_PARALLEL, format ("{}:{}", slot, attached ? 1 : 0));
}





////////////////////////////////////////////////////////////////////////////////
//
//  ApplySerialCardSwitches
//
//  Through the CPU-thread command queue, like write-protect: the switches are
//  read by the card on that thread, and SW2-6 connects or disconnects its
//  interrupt there. The payload is the card's slot and the two banks' text,
//  separated by '|'.
//
////////////////////////////////////////////////////////////////////////////////

void SettingsApplyAdapter::ApplySerialCardSwitches (int slot, const std::string & sw1, const std::string & sw2)
{
    m_shell.PostCommand (IDM_SSC_SWITCHES, std::format ("{}|{}|{}", slot, sw1, sw2));
}





////////////////////////////////////////////////////////////////////////////////
//
//  ApplyNetworkCard
//
//  The card's sockets are pumped on the CPU thread, so the settings go
//  through the command queue, as JSON.
//
////////////////////////////////////////////////////////////////////////////////

void SettingsApplyAdapter::ApplyNetworkCard (const NetworkCardSettings & settings)
{
    m_shell.PostCommand (IDM_NETWORK_CONFIGURE, JsonWriter::Write (settings.ToJson()));
}
