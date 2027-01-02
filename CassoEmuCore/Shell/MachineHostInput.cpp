#include "Pch.h"

#include "Shell/MachineHostInput.h"
#include "Core/IMachineState.h"
#include "Core/StateReader.h"
#include "Core/StateWriter.h"
#include "Debugger/Reverse/DiskLoad.h"
#include "Debugger/Reverse/HeldInputWatch.h"
#include "Devices/ISerialChannel.h"
#include "Machines/Apple2/Apple2c/ZRam.h"
#include "Machines/Apple2/Apple2e/Apple2eSoftSwitchBank.h"
#include "Machines/Apple2/Common/AppleGamePort.h"
#include "Machines/Apple2/Common/AppleKeyboard.h"
#include "Machines/Apple2/Common/AppleMouse.h"
#include "Machines/Apple2/Common/CassettePort.h"
#include "Machines/Apple2/Common/NoSlotClock.h"
#include "Machines/Apple2/Common/PrinterCard.h"
#include "Machines/Apple2/Common/SiriusJoyport.h"
#include "Machines/Apple2/Common/SuperSerialCard.h"
#include "Machines/Apple2/Common/ThunderClockCard.h"
#include "Machines/Apple2/Common/UthernetCard.h"
#include "Machines/Apple3/Apple3System.h"
#include "Shell/MachineParts.h"





////////////////////////////////////////////////////////////////////////////////
//
//  MachineHostInput::MachineHostInput
//
////////////////////////////////////////////////////////////////////////////////

MachineHostInput::MachineHostInput (MachineParts & parts, const uint64_t * position) :
    m_parts    (parts),
    m_position (position)
{
}





////////////////////////////////////////////////////////////////////////////////
//
//  MachineHostInput::Record
//
//  Called on the CPU thread at an instruction boundary, before or in the
//  same breath as the input is applied, so the stamp is the point the guest
//  first reads it. A machine with no CPU yet stamps zero.
//
////////////////////////////////////////////////////////////////////////////////

void MachineHostInput::Record (
    InputKind         kind,
    Byte              value,
    uint16_t          detail,
    std::string_view  payload)
{
    uint64_t  cycle = 0;



    if (!m_journal.IsOn())
    {
        return;
    }

    if (m_parts.cpu != nullptr)
    {
        cycle = m_parts.cpu->GetTotalCycles();
    }

    m_journal.Record (cycle, kind, value, detail, payload);
}





////////////////////////////////////////////////////////////////////////////////
//
//  MachineHostInput::RecordDiskLoad
//
////////////////////////////////////////////////////////////////////////////////

void MachineHostInput::RecordDiskLoad (const DiskLoad & load)
{
    Record (InputKind::DiskLoaded, static_cast<Byte> (load.drive), load.GetDetail(), load.path);
}





////////////////////////////////////////////////////////////////////////////////
//
//  MachineHostInput::RecordDiskFileChange
//
////////////////////////////////////////////////////////////////////////////////

void MachineHostInput::RecordDiskFileChange (const DiskFileChange & change)
{
    InputRecord  record;



    if (m_isDeferring)
    {
        m_deferredChanges.push_back (change);
        return;
    }

    change.Write (record);

    Record (record.kind, record.value, record.detail, record.payload);
}





////////////////////////////////////////////////////////////////////////////////
//
//  MachineHostInput::RecordDeferredFileChanges
//
////////////////////////////////////////////////////////////////////////////////

void MachineHostInput::RecordDeferredFileChanges()
{
    std::vector<DiskFileChange>  changes = std::exchange (m_deferredChanges, {});



    m_isDeferring = false;

    for (const DiskFileChange & change : changes)
    {
        RecordDiskFileChange (change);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  MachineHostInput::SetJournalOn
//
//  The devices point at the journal, or at nothing, so a device whose reads
//  see host input pays one null test while it is off. CPU thread, between
//  instructions.
//
////////////////////////////////////////////////////////////////////////////////

void MachineHostInput::SetJournalOn (bool isOn)
{
    m_journal.SetOn (isOn);
    AttachJournal();
}





////////////////////////////////////////////////////////////////////////////////
//
//  MachineHostInput::AttachJournal
//
//  Points every device whose reads see host input at the journal, or at
//  null when the journal is off. The serial chips and the network
//  card also get the gate, checked before an attachment's bytes are taken,
//  so that behind live they wait. The clocks get it too, and behind live read
//  the journaled host time.
//
////////////////////////////////////////////////////////////////////////////////

void MachineHostInput::AttachJournal()
{
    MachineRefs   & refs    = m_parts.refs;
    InputJournal  * journal = m_journal.IsOn() ? &m_journal : nullptr;
    EmuCpu        * cpu     = m_parts.cpu.get();
    size_t          i       = 0;



    m_journal.SetCycleSource    ((cpu != nullptr) ? cpu->GetCycleCounterPtr() : nullptr);
    m_journal.SetCycleBase      ((cpu != nullptr) ? cpu->GetCycleBasePtr() : nullptr);
    m_journal.SetPositionSource (m_position);

    if (refs.keyboard != nullptr)
    {
        refs.keyboard->SetInputJournal (journal);
    }

    if (refs.gamePort != nullptr)
    {
        refs.gamePort->SetInputJournal (journal);
    }

    if (refs.iieSoftSwitches != nullptr)
    {
        refs.iieSoftSwitches->SetInputJournal (journal);
    }

    if (m_parts.mouse != nullptr)
    {
        m_parts.mouse->SetInputJournal (journal);
    }

    if (m_parts.joyport != nullptr)
    {
        m_parts.joyport->SetInputJournal (journal);
    }

    if (m_parts.apple3 != nullptr)
    {
        m_parts.apple3->GetClock().SetInputJournal (journal, &m_gate);
        m_parts.apple3->GetAnalogInputs().SetInputJournal (journal);
    }

    for (i = 0; i < refs.serialChips.size(); i++)
    {
        refs.serialChips[i]->SetInputJournal  (journal, (uint16_t) i);
        refs.serialChips[i]->SetHostInputGate (&m_gate);
    }

    for (PrinterCard * card : refs.printerCards)
    {
        card->SetInputJournal  (journal);
        card->SetHostInputGate (&m_gate);
    }

    if (refs.uthernet != nullptr)
    {
        refs.uthernet->SetInputJournal  (journal);
        refs.uthernet->SetHostInputGate (&m_gate);
    }

    if (refs.noSlotClock != nullptr)
    {
        refs.noSlotClock->SetInputJournal  (journal);
        refs.noSlotClock->SetHostInputGate (&m_gate);
    }

    for (ThunderClockCard * clock : refs.thunderClocks)
    {
        clock->SetInputJournal  (journal);
        clock->SetHostInputGate (&m_gate);
    }

    if (m_parts.zram != nullptr)
    {
        m_parts.zram->SetInputJournal  (journal);
        m_parts.zram->SetHostInputGate (&m_gate);
    }

    if (refs.cassettePort != nullptr)
    {
        refs.cassettePort->SetInputJournal  (journal);
        refs.cassettePort->SetHostInputGate (&m_gate);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  MachineHostInput::ApplyDeviceInput
//
//  Replay: one journal record a device made at a read goes back to that
//  device, which stores the value so the same read returns the same result.
//  The caller applies each record just before the instruction that begins at
//  its cycle. A reset, power cycle or disk change is no device's, and the
//  replayer dispatches it as a command.
//
////////////////////////////////////////////////////////////////////////////////

bool MachineHostInput::ApplyDeviceInput (const InputRecord & record)
{
    MachineRefs  & refs      = m_parts.refs;
    bool           isApplied = false;
    size_t         i         = 0;



    if (refs.keyboard != nullptr)
    {
        isApplied = refs.keyboard->ApplyInput (record);
    }

    if (!isApplied && refs.iieSoftSwitches != nullptr)
    {
        isApplied = refs.iieSoftSwitches->ApplyInput (record);
    }

    if (!isApplied && refs.gamePort != nullptr)
    {
        isApplied = refs.gamePort->ApplyInput (record);
    }

    if (!isApplied && m_parts.mouse != nullptr)
    {
        isApplied = m_parts.mouse->ApplyInput (record);
    }

    if (!isApplied && m_parts.joyport != nullptr)
    {
        isApplied = m_parts.joyport->ApplyInput (record);
    }

    if (!isApplied && m_parts.apple3 != nullptr)
    {
        isApplied = m_parts.apple3->GetClock().ApplyInput (record) || m_parts.apple3->GetAnalogInputs().ApplyInput (record);
    }

    for (i = 0; !isApplied && i < refs.serialChips.size(); i++)
    {
        isApplied = refs.serialChips[i]->ApplyInput (record);
    }

    for (i = 0; !isApplied && i < refs.printerCards.size(); i++)
    {
        isApplied = refs.printerCards[i]->ApplyInput (record);
    }

    if (!isApplied && refs.uthernet != nullptr)
    {
        isApplied = refs.uthernet->ApplyInput (record);
    }

    if (!isApplied && refs.noSlotClock != nullptr)
    {
        isApplied = refs.noSlotClock->ApplyInput (record);
    }

    for (i = 0; !isApplied && i < refs.thunderClocks.size(); i++)
    {
        isApplied = refs.thunderClocks[i]->ApplyInput (record);
    }

    if (!isApplied && m_parts.zram != nullptr)
    {
        isApplied = m_parts.zram->ApplyInput (record);
    }

    if (!isApplied && refs.cassettePort != nullptr)
    {
        isApplied = refs.cassettePort->ApplyInput (record);
    }

    return isApplied;
}





////////////////////////////////////////////////////////////////////////////////
//
//  MachineHostInput::DropConnections
//
////////////////////////////////////////////////////////////////////////////////

void MachineHostInput::DropConnections()
{
    (void) UseCurrentPlugs();

    if (m_parts.refs.uthernet != nullptr)
    {
        m_parts.refs.uthernet->DropHostConnections();
    }

    for (ISerialChannel * port : m_parts.refs.serialChips)
    {
        port->DropConnection();
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  MachineHostInput::ResyncConnections
//
//  Each serial chip receives again, behind what was restored with the point,
//  the bytes it took after the point, each with its receive errors, and the
//  network card brings its sockets back in step. The connectors and the
//  switches are as they are now. The serial attachments are not called: the
//  6551 applies their CTS, DSR and DCD at its first live tick.
//
////////////////////////////////////////////////////////////////////////////////

bool MachineHostInput::ResyncConnections (size_t cursor)
{
    MachineRefs  & refs      = m_parts.refs;
    size_t         index     = 0;
    bool           isChanged = UseCurrentPlugs();



    for (index = cursor; index < m_journal.GetEndIndex(); index++)
    {
        const InputRecord  & record = m_journal.GetRecord (index);

        if (record.kind == InputKind::AciaByte && record.detail < refs.serialChips.size())
        {
            refs.serialChips[record.detail]->ReceiveFromHostNow (record.value, (Byte) record.data);
        }
    }

    if (refs.uthernet != nullptr)
    {
        refs.uthernet->ResyncHostConnections (&m_journal, cursor);
    }

    return isChanged;
}





////////////////////////////////////////////////////////////////////////////////
//
//  MachineHostInput::UseCurrentPlugs
//
//  What is attached to each connector and each Super Serial Card's switches
//  come from Settings, so a machine loaded from an earlier point takes them as
//  they are now. True when any of them differs from that point.
//
////////////////////////////////////////////////////////////////////////////////

bool MachineHostInput::UseCurrentPlugs()
{
    MachineRefs  & refs      = m_parts.refs;
    bool           isChanged = false;



    for (ISerialChannel * port : refs.serialChips)
    {
        isChanged = port->UseCurrentAttachment() || isChanged;
    }

    for (PrinterCard * card : refs.printerCards)
    {
        isChanged = card->UseCurrentAttachment() || isChanged;
    }

    for (SuperSerialCard * card : refs.superSerialCards)
    {
        isChanged = card->UseCurrentSwitches() || isChanged;
    }

    return isChanged;
}





////////////////////////////////////////////////////////////////////////////////
//
//  MachineHostInput::Sample
//
//  A key pressed or a paddle moved between two guest reads is in the live
//  machine from the moment the host wrote it, but it goes in the journal
//  only at a guest read. Sampling at each slice boundary puts the change in
//  the journal where the CPU thread first had it, as a boundary record, so
//  every position after it replays with it. Within a slice a change waits
//  for the next read or the next sample, whichever comes first.
//
////////////////////////////////////////////////////////////////////////////////

void MachineHostInput::Sample()
{
    MachineRefs  & refs = m_parts.refs;



    if (!m_journal.IsOn())
    {
        return;
    }

    m_journal.SetSampling (true);

    if (refs.keyboard != nullptr)
    {
        refs.keyboard->SampleHostInputs();
    }

    if (refs.gamePort != nullptr)
    {
        refs.gamePort->SampleHostInputs();
    }

    if (refs.iieSoftSwitches != nullptr)
    {
        refs.iieSoftSwitches->SampleHostInputs();
    }

    if (m_parts.mouse != nullptr)
    {
        m_parts.mouse->SampleHostInputs();
    }

    if (m_parts.joyport != nullptr)
    {
        m_parts.joyport->SampleHostInputs();
    }

    if (m_parts.apple3 != nullptr)
    {
        m_parts.apple3->GetAnalogInputs().SampleHostInputs();
    }

    m_journal.SetSampling (false);
}





////////////////////////////////////////////////////////////////////////////////
//
//  MachineHostInput::SetHeldInputWatch
//
//  The devices whose reads see host input, pointed at the watch or at
//  nothing, with the watch given the machine's position.
//
////////////////////////////////////////////////////////////////////////////////

void MachineHostInput::SetHeldInputWatch (HeldInputWatch * watch)
{
    MachineRefs  & refs = m_parts.refs;



    m_heldInputWatch = watch;

    if (watch != nullptr)
    {
        watch->SetPositionSource (m_position);
    }

    if (refs.keyboard != nullptr)
    {
        refs.keyboard->SetHeldInputWatch (watch);
    }

    if (refs.gamePort != nullptr)
    {
        refs.gamePort->SetHeldInputWatch (watch);
    }

    if (refs.iieSoftSwitches != nullptr)
    {
        refs.iieSoftSwitches->SetHeldInputWatch (watch);
    }

    if (m_parts.mouse != nullptr)
    {
        m_parts.mouse->SetHeldInputWatch (watch);
    }

    if (m_parts.joyport != nullptr)
    {
        m_parts.joyport->SetHeldInputWatch (watch);
    }

    if (m_parts.apple3 != nullptr)
    {
        m_parts.apple3->GetAnalogInputs().SetHeldInputWatch (watch);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  MachineHostInput::SaveState
//
//  Each device's section, back to back, in GetParts order.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT MachineHostInput::SaveState (StateWriter & writer) const
{
    HRESULT  hr = S_OK;



    GetParts (m_stateParts);

    for (const IMachineState * part : m_stateParts)
    {
        hr = part->SaveState (writer);
        CHR (hr);
    }

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  MachineHostInput::LoadState
//
//  A blob saved by this machine's devices loads back into the same devices;
//  one from another machine fails on the first section tag that differs.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT MachineHostInput::LoadState (std::string_view blob)
{
    HRESULT      hr     = S_OK;
    StateReader  reader (reinterpret_cast<const Byte *> (blob.data()), blob.size());



    GetParts (m_stateParts);

    for (IMachineState * part : m_stateParts)
    {
        hr = part->LoadState (reader);
        CHR (hr);
    }

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  MachineHostInput::GetParts
//
//  The devices whose state the UI and controller threads write, each once:
//  the keyboard through its most derived type, as the machine's state saves
//  it. Filled into the caller's list, whose capacity is reused from call to
//  call.
//
////////////////////////////////////////////////////////////////////////////////

void MachineHostInput::GetParts (std::vector<IMachineState *> & outParts) const
{
    IMachineState  * candidates[] =
    {
        dynamic_cast<IMachineState *> (m_parts.refs.keyboard),
        m_parts.refs.iieSoftSwitches,
        m_parts.refs.gamePort,
        m_parts.mouse.get(),
        m_parts.joyport.get(),
    };



    outParts.clear();

    for (IMachineState * part : candidates)
    {
        if (part != nullptr)
        {
            outParts.push_back (part);
        }
    }
}
