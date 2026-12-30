#include "Pch.h"

#include "Shell/MachineOutputMute.h"
#include "Audio/IDriveAudioSink.h"
#include "Devices/ISerialChannel.h"
#include "Machines/Apple2/Common/AppleSpeaker.h"
#include "Machines/Apple2/Common/Disk2Controller.h"
#include "Machines/Apple2/Common/PrinterCard.h"
#include "Shell/MachineConnectors.h"
#include "Shell/MachineParts.h"





////////////////////////////////////////////////////////////////////////////////
//
//  MachineOutputMute::MachineOutputMute
//
////////////////////////////////////////////////////////////////////////////////

MachineOutputMute::MachineOutputMute (MachineParts & parts, MachineConnectors & connectors) :
    m_parts      (parts),
    m_connectors (connectors)
{
}





////////////////////////////////////////////////////////////////////////////////
//
//  MachineOutputMute::SetMuted
//
//  The speaker and the printer cards have a flag each. Each Disk II's drive
//  sounds go out through its audio sink, which is stored here and detached
//  while muted. The serial chips are muted with the printer, since what they
//  send goes to a file or another machine. Muting twice, or unmuting twice,
//  changes nothing.
//
////////////////////////////////////////////////////////////////////////////////

void MachineOutputMute::SetMuted (bool isSoundMuted, bool isPrinterMuted)
{
    MachineRefs  & refs = m_parts.refs;



    for (PrinterCard * card : m_connectors.GetParallelCards())
    {
        if (card != nullptr)
        {
            card->SetMuted (isPrinterMuted);
        }
    }

    m_isPrinterMuted = isPrinterMuted;

    for (ISerialChannel * port : refs.serialChips)
    {
        port->SetOutputMuted (isPrinterMuted);
    }

    if (isSoundMuted == m_isSoundMuted)
    {
        return;
    }

    m_isSoundMuted = isSoundMuted;

    if (refs.speaker != nullptr)
    {
        refs.speaker->SetMuted (isSoundMuted);
    }

    if (isSoundMuted)
    {
        MuteDisks();
    }
    else
    {
        UnmuteDisks();
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  MachineOutputMute::MuteDisks
//
////////////////////////////////////////////////////////////////////////////////

void MachineOutputMute::MuteDisks()
{
    m_mutedDisks.clear();

    for (Disk2Controller * controller : m_parts.refs.diskControllers)
    {
        m_mutedDisks.push_back ({ controller, controller->GetSignals().GetAudioSink(), controller->GetLines().IsMotorOn() });
        controller->GetSignals().SetAudioSink (nullptr);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  MachineOutputMute::UnmuteDisks
//
//  The motor's hum follows the drive, so a motor that started or stopped
//  while muted goes to the sink now. A controller a machine switch replaced
//  is skipped, since the build gave the new one its sink.
//
////////////////////////////////////////////////////////////////////////////////

void MachineOutputMute::UnmuteDisks()
{
    const std::vector<Disk2Controller *>  & controllers = m_parts.refs.diskControllers;
    bool                                    isMotorOn   = false;



    for (const MutedDisk & muted : m_mutedDisks)
    {
        if (std::find (controllers.begin(), controllers.end(), muted.controller) == controllers.end())
        {
            continue;
        }

        muted.controller->GetSignals().SetAudioSink (muted.audio);

        isMotorOn = muted.controller->GetLines().IsMotorOn();

        if (muted.audio == nullptr || isMotorOn == muted.wasMotorOn)
        {
            continue;
        }

        if (muted.wasMotorOn)
        {
            muted.audio->OnMotorDisengaged();
        }
        else
        {
            muted.audio->OnMotorEngaged();
        }
    }

    m_mutedDisks.clear();
}
