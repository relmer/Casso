#include "Pch.h"

#include "Ui/Settings/SettingsConnectors.h"
#include "Ui/Settings/SettingsPanelState.h"
#include "Ui/Settings/SettingsJson.h"
#include "Config/MonitorCatalog.h"
#include "Controllers/ControllerTokens.h"
#include "Core/JsonParser.h"
#include "Core/JsonWriter.h"
#include "Machines/MachineDefinitions.h"





////////////////////////////////////////////////////////////////////////////////
//
//  SettingsConnectors::SettingsConnectors
//
////////////////////////////////////////////////////////////////////////////////

SettingsConnectors::SettingsConnectors (SettingsPanelState & owner)
    : m_owner (owner)
{
}





////////////////////////////////////////////////////////////////////////////////
//
//  AreSerialPortsChanged
//
//  A serial port's device is a staged edit like any other: a change makes
//  the state dirty, and Apply connects the new device.
//
////////////////////////////////////////////////////////////////////////////////

bool SettingsConnectors::AreSerialPortsChanged() const
{
    bool  changed = false;



    for (int port = 1; !changed && port <= (int) std::size (SettingsPanelState::kpszSerialPortNames); ++port)
    {
        changed = GetSerialPortDevice (port) != SettingsJson::GetPortDevice (m_owner.m_original.machinePorts, SettingsPanelState::GetSerialPortName (m_owner.m_original.machinePorts, port));
    }

    return changed;
}





////////////////////////////////////////////////////////////////////////////////
//
//  GetSerialPortCount
//
//  Two on the //c, one on the Apple ///, and none on a machine whose serial
//  ports are on cards.
//
////////////////////////////////////////////////////////////////////////////////

int SettingsConnectors::GetSerialPortCount() const
{
    int  count = 0;



    for (const SettingsMachinePort & entry : m_owner.m_current.machinePorts)
    {
        if (entry.name == SettingsPanelState::kpszSerialPortNames[0])
        {
            count = (int) std::size (SettingsPanelState::kpszSerialPortNames);
        }
        else if (entry.name == SettingsPanelState::kpszSerialPortName && count == 0)
        {
            count = 1;
        }
    }

    return count;
}





////////////////////////////////////////////////////////////////////////////////
//
//  HasSerialPorts
//
////////////////////////////////////////////////////////////////////////////////

bool SettingsConnectors::HasSerialPorts() const
{
    for (const SettingsMachinePort & entry : m_owner.m_current.machinePorts)
    {
        if (entry.name == SettingsPanelState::kpszSerialPortNames[0])
        {
            return true;
        }
    }

    return false;
}





////////////////////////////////////////////////////////////////////////////////
//
//  GetSerialPortDevice
//
////////////////////////////////////////////////////////////////////////////////

std::string SettingsConnectors::GetSerialPortDevice (int port) const
{
    bool  valid = port >= 1 && port <= (int) std::size (SettingsPanelState::kpszSerialPortNames);



    return valid ? SettingsJson::GetPortDevice (m_owner.m_current.machinePorts, SettingsPanelState::GetSerialPortName (m_owner.m_current.machinePorts, port)) : std::string();
}





////////////////////////////////////////////////////////////////////////////////
//
//  SetSerialPortDevice
//
//  Only a machine with that back-panel port has one to set; the port list is
//  never extended, as the disk port's is not.
//
////////////////////////////////////////////////////////////////////////////////

void SettingsConnectors::SetSerialPortDevice (int port, const std::string & device)
{
    if (port < 1 || port > (int) std::size (SettingsPanelState::kpszSerialPortNames))
    {
        return;
    }

    for (SettingsMachinePort & entry : m_owner.m_current.machinePorts)
    {
        if (entry.name == SettingsPanelState::GetSerialPortName (m_owner.m_current.machinePorts, port))
        {
            entry.device = device;
            break;
        }
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  HasJoystickPorts
//
////////////////////////////////////////////////////////////////////////////////

bool SettingsConnectors::HasJoystickPorts() const
{
    for (const SettingsMachinePort & entry : m_owner.m_current.machinePorts)
    {
        if (entry.name == kpszJoystickPortNames[0])
        {
            return true;
        }
    }

    return false;
}





////////////////////////////////////////////////////////////////////////////////
//
//  GetJoystickPortDevice
//
////////////////////////////////////////////////////////////////////////////////

std::string SettingsConnectors::GetJoystickPortDevice (int port) const
{
    bool  valid = port >= 0 && port < (int) std::size (kpszJoystickPortNames);



    return valid ? SettingsJson::GetPortDevice (m_owner.m_current.machinePorts, kpszJoystickPortNames[port]) : std::string();
}





////////////////////////////////////////////////////////////////////////////////
//
//  SetJoystickPortDevice
//
////////////////////////////////////////////////////////////////////////////////

void SettingsConnectors::SetJoystickPortDevice (int port, const std::string & device)
{
    if (port < 0 || port >= (int) std::size (kpszJoystickPortNames))
    {
        return;
    }

    for (SettingsMachinePort & entry : m_owner.m_current.machinePorts)
    {
        if (entry.name == kpszJoystickPortNames[port])
        {
            entry.device = device;
            break;
        }
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  AreJoystickPortsChanged
//
////////////////////////////////////////////////////////////////////////////////

bool SettingsConnectors::AreJoystickPortsChanged() const
{
    bool  changed = false;



    for (int port = 0; !changed && port < (int) std::size (kpszJoystickPortNames); ++port)
    {
        changed = GetJoystickPortDevice (port) != SettingsJson::GetPortDevice (m_owner.m_original.machinePorts, kpszJoystickPortNames[port]);
    }

    return changed;
}





////////////////////////////////////////////////////////////////////////////////
//
//  GetPrinterConnections
//
////////////////////////////////////////////////////////////////////////////////

std::vector<PrinterConnection> SettingsConnectors::GetPrinterConnections() const
{
    return GetPrinterConnections (m_owner.m_current.hardware, m_owner.m_current.machinePorts);
}





////////////////////////////////////////////////////////////////////////////////
//
//  HasParallelPrinter
//
//  A turned-on parallel card whose connector lists the printer, or lists
//  nothing.
//
////////////////////////////////////////////////////////////////////////////////

bool SettingsConnectors::HasParallelPrinter (int slot) const
{
    PrinterConnection               wanted = { PrinterConnection::Kind::ParallelCard, slot };
    std::vector<PrinterConnection>  all    = GetPrinterConnections();



    return std::find (all.begin(), all.end(), wanted) != all.end();
}





////////////////////////////////////////////////////////////////////////////////
//
//  SetParallelPrinter
//
//  A card whose connector was read listing nothing lists nothing again when
//  the printer is attached, so attaching it again is no change.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT SettingsConnectors::SetParallelPrinter (int slot, bool attached)
{
    HRESULT          hr      = S_OK;
    HardwareEntry  * entry   = FindSlotEntry (slot, kpszParallelPrinterDevice);
    bool             hasCard = entry != nullptr;



    CBR (hasCard);

    if (attached)
    {
        entry->ports = WasReadBare (*entry) ? std::vector<std::string>() : std::vector<std::string> { kpszImageWriterDevice };
    }
    else
    {
        entry->ports = { std::string() };
    }

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  WasReadBare
//
//  Whether the card in the entry's slot was read with no connector list.
//
////////////////////////////////////////////////////////////////////////////////

bool SettingsConnectors::WasReadBare (const HardwareEntry & entry) const
{
    bool  bare = false;



    for (const HardwareEntry & read : m_owner.m_original.hardware)
    {
        bare = bare || (read.kind == entry.kind && read.slot == entry.slot && read.type == entry.type && read.ports.empty());
    }

    return bare;
}





////////////////////////////////////////////////////////////////////////////////
//
//  ReadSwitches
//
////////////////////////////////////////////////////////////////////////////////

SscSwitches SettingsConnectors::ReadSwitches (const HardwareEntry & entry)
{
    SscSwitches  switches = SscSwitches::MakeDefault();
    bool         parsed   = false;



    parsed = switches.TryParseBankText (SscBank::Sw1, entry.switchesSw1);
    IGNORE_RETURN_VALUE (parsed, false);
    parsed = switches.TryParseBankText (SscBank::Sw2, entry.switchesSw2);
    IGNORE_RETURN_VALUE (parsed, false);

    return switches;
}





////////////////////////////////////////////////////////////////////////////////
//
//  WriteSwitches
//
////////////////////////////////////////////////////////////////////////////////

void SettingsConnectors::WriteSwitches (HardwareEntry & entry, const SscSwitches & switches)
{
    entry.switchesSw1 = switches.GetBankText (SscBank::Sw1);
    entry.switchesSw2 = switches.GetBankText (SscBank::Sw2);
}





////////////////////////////////////////////////////////////////////////////////
//
//  FindSlotEntry
//
////////////////////////////////////////////////////////////////////////////////

HardwareEntry * SettingsConnectors::FindSlotEntry (int slot, const char * type)
{
    HardwareEntry  * found = nullptr;



    for (HardwareEntry & entry : m_owner.m_current.hardware)
    {
        if (found == nullptr && entry.kind == HardwareEntryKind::Slot && entry.slot == slot && entry.type == type)
        {
            found = &entry;
        }
    }

    return found;
}





////////////////////////////////////////////////////////////////////////////////
//
//  SetCardPrinterMode
//
//  The card's SW1 bank is saved first, so the mode can be restored.
//
////////////////////////////////////////////////////////////////////////////////

void SettingsConnectors::SetCardPrinterMode (HardwareEntry & entry)
{
    SscSwitches  switches = ReadSwitches (entry);



    if (switches.GetMode() != SscMode::Printer)
    {
        entry.switchesSw1BeforePrinter = switches.GetBankText (SscBank::Sw1);

        switches.SetOn (SscBank::Sw1, 5, false);
        switches.SetOn (SscBank::Sw1, 6, true);
        WriteSwitches (entry, switches);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  RestoreCardMode
//
//  Only a card in printer mode gets its saved mode back. A mode the user
//  chose since then is left as it is. Switches restored to what was
//  read are staged as they were read, so the round trip is no change.
//
////////////////////////////////////////////////////////////////////////////////

void SettingsConnectors::RestoreCardMode (HardwareEntry & entry)
{
    bool         saved    = !entry.switchesSw1BeforePrinter.empty();
    SscSwitches  switches = ReadSwitches (entry);
    SscSwitches  before   = SscSwitches::MakeDefault();
    bool         parsed   = saved && before.TryParseBankText (SscBank::Sw1, entry.switchesSw1BeforePrinter);



    if (parsed && switches.GetMode() == SscMode::Printer)
    {
        switches.SetOn (SscBank::Sw1, 5, before.IsOn (SscBank::Sw1, 5));
        switches.SetOn (SscBank::Sw1, 6, before.IsOn (SscBank::Sw1, 6));
        WriteSwitches (entry, switches);

        for (const HardwareEntry & read : m_owner.m_original.hardware)
        {
            if (read.kind == entry.kind && read.slot == entry.slot && read.type == entry.type && ReadSwitches (read) == switches)
            {
                entry.switchesSw1 = read.switchesSw1;
                entry.switchesSw2 = read.switchesSw2;
            }
        }
    }

    entry.switchesSw1BeforePrinter.clear();
}





////////////////////////////////////////////////////////////////////////////////
//
//  GetPrinterConnections
//
//  The cards by slot, lowest first, then the //c's ports or
//  the Apple ///'s serial port.
//
////////////////////////////////////////////////////////////////////////////////

std::vector<PrinterConnection> SettingsConnectors::GetPrinterConnections (const std::vector<HardwareEntry> & hardware, const std::vector<SettingsMachinePort> & machinePorts)
{
    std::vector<PrinterConnection>  found;



    for (const HardwareEntry & entry : hardware)
    {
        bool  slot     = entry.kind == HardwareEntryKind::Slot && entry.enabled;
        bool  has      = !entry.ports.empty() && entry.ports.front() == kpszImageWriterDevice;
        bool  parallel = slot && entry.type == kpszParallelPrinterDevice && (has || entry.ports.empty());
        bool  serial   = slot && entry.type == kpszSuperSerialCardDevice && has;

        if (parallel || serial)
        {
            found.push_back ({ parallel ? PrinterConnection::Kind::ParallelCard : PrinterConnection::Kind::SerialCard, entry.slot });
        }
    }

    std::stable_sort (found.begin(), found.end(), [] (const PrinterConnection & a, const PrinterConnection & b) { return a.number < b.number; });

    for (int port = 1; port <= (int) std::size (SettingsPanelState::kpszSerialPortNames); port++)
    {
        if (SettingsJson::GetPortDevice (machinePorts, SettingsPanelState::GetSerialPortName (machinePorts, port)) == kpszImageWriterDevice)
        {
            found.push_back ({ PrinterConnection::Kind::SerialPort, port });
        }
    }

    return found;
}





////////////////////////////////////////////////////////////////////////////////
//
//  FindSerialCard
//
//  The first Super Serial Card, or the one in a slot.
//
////////////////////////////////////////////////////////////////////////////////

int SettingsConnectors::FindSerialCard() const
{
    int  index = -1;



    for (size_t i = 0; index < 0 && i < m_owner.m_current.hardware.size(); ++i)
    {
        if (m_owner.m_current.hardware[i].kind == HardwareEntryKind::Slot &&
            m_owner.m_current.hardware[i].type == kpszSuperSerialCardDevice)
        {
            index = static_cast<int> (i);
        }
    }

    return index;
}





////////////////////////////////////////////////////////////////////////////////
//
//  SettingsConnectors::FindSerialCard
//
//  The enabled or disabled Super Serial Card in a slot, or -1.
//
////////////////////////////////////////////////////////////////////////////////

int SettingsConnectors::FindSerialCard (int slot) const
{
    int  index = -1;



    for (size_t i = 0; index < 0 && i < m_owner.m_current.hardware.size(); ++i)
    {
        if (m_owner.m_current.hardware[i].kind == HardwareEntryKind::Slot &&
            m_owner.m_current.hardware[i].slot == slot &&
            m_owner.m_current.hardware[i].type == kpszSuperSerialCardDevice)
        {
            index = static_cast<int> (i);
        }
    }

    return index;
}





////////////////////////////////////////////////////////////////////////////////
//
//  HasEnabledSerialCard
//
////////////////////////////////////////////////////////////////////////////////

bool SettingsConnectors::HasEnabledSerialCard() const
{
    bool  found = false;



    for (const HardwareEntry & entry : m_owner.m_current.hardware)
    {
        found = found || (entry.kind == HardwareEntryKind::Slot && entry.enabled && entry.type == kpszSuperSerialCardDevice);
    }

    return found;
}





////////////////////////////////////////////////////////////////////////////////
//
//  SetSerialCardSwitches
//
//  A mode other than printer mode on a card with the ImageWriter II empties
//  the card's connector, since the printer requires printer mode.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT SettingsConnectors::SetSerialCardSwitches (int slot, const std::string & sw1, const std::string & sw2)
{
    HRESULT          hr         = S_OK;
    HardwareEntry  * entry      = FindSlotEntry (slot, kpszSuperSerialCardDevice);
    bool             hasCard    = entry != nullptr;
    bool             hasPrinter = false;



    CBR (hasCard);

    entry->switchesSw1 = sw1;
    entry->switchesSw2 = sw2;

    hasPrinter = !entry->ports.empty() && entry->ports.front() == kpszImageWriterDevice;

    if (hasPrinter && ReadSwitches (*entry).GetMode() != SscMode::Printer)
    {
        entry->ports = WasReadBare (*entry) ? std::vector<std::string>() : std::vector<std::string> { std::string() };
        entry->switchesSw1BeforePrinter.clear();
    }

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  SetSerialCardAttachment
//
//  The card has one connector, so the staged port list is that one entry;
//  an empty device stages an empty connector, or no list on a card read
//  with none, so emptying it again is no change. The ImageWriter II sets the
//  card to printer mode, and another device in its place restores the mode
//  the card had before.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT SettingsConnectors::SetSerialCardAttachment (int slot, const std::string & device, const std::string & path)
{
    HRESULT          hr         = S_OK;
    HardwareEntry  * entry      = FindSlotEntry (slot, kpszSuperSerialCardDevice);
    bool             hasCard    = entry != nullptr;
    bool             hadPrinter = false;
    bool             isPrinter  = device == kpszImageWriterDevice;



    CBR (hasCard);

    hadPrinter      = !entry->ports.empty() && entry->ports.front() == kpszImageWriterDevice;
    entry->ports    = (device.empty() && WasReadBare (*entry)) ? std::vector<std::string>() : std::vector<std::string> { device };
    entry->portPath = isPrinter ? std::string() : path;

    if (isPrinter && !hadPrinter)
    {
        SetCardPrinterMode (*entry);
    }
    else if (!isPrinter && hadPrinter)
    {
        RestoreCardMode (*entry);
    }

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  ApplyConnectors
//
//  The built-in serial ports, each Super Serial Card's connector and each
//  parallel card's printer, where its device changed. Every serial change is
//  made live, with no reset.
//
////////////////////////////////////////////////////////////////////////////////

void SettingsConnectors::ApplyConnectors (ISettingsApplySink & sink) const
{
    std::vector<PrinterConnection>  before = GetPrinterConnections (m_owner.m_original.hardware, m_owner.m_original.machinePorts);
    std::vector<PrinterConnection>  after  = GetPrinterConnections (m_owner.m_current.hardware, m_owner.m_current.machinePorts);



    for (int port = 1; port <= (int) std::size (SettingsPanelState::kpszSerialPortNames); ++port)
    {
        const char                 * name    = SettingsPanelState::GetSerialPortName (m_owner.m_original.machinePorts, port);
        const SettingsMachinePort  * now     = SettingsPanelState::FindMachinePort (m_owner.m_current.machinePorts,  name);
        const SettingsMachinePort  * then    = SettingsPanelState::FindMachinePort (m_owner.m_original.machinePorts, name);
        std::string                  device  = GetSerialPortDevice (port);
        std::string                  was     = SettingsJson::GetPortDevice (m_owner.m_original.machinePorts, name);
        std::string                  path    = (now != nullptr) ? now->path : std::string();
        bool                         changed = device != was || (then != nullptr && path != then->path);

        if (changed)
        {
            sink.ApplySerialPortDevice (port, device, path);
        }
    }

    for (size_t i = 0; i < m_owner.m_current.hardware.size() && i < m_owner.m_original.hardware.size(); ++i)
    {
        const HardwareEntry &  now      = m_owner.m_current.hardware[i];
        const HardwareEntry &  was      = m_owner.m_original.hardware[i];
        bool                   slot     = now.kind == HardwareEntryKind::Slot && now.enabled;
        bool                   serial   = slot && now.type == kpszSuperSerialCardDevice;
        bool                   parallel = slot && now.type == kpszParallelPrinterDevice;
        std::string            device   = now.ports.empty() ? std::string() : now.ports.front();
        std::string            wasOn    = was.ports.empty() ? std::string() : was.ports.front();
        PrinterConnection      card     = { PrinterConnection::Kind::ParallelCard, now.slot };
        bool                   had      = std::find (before.begin(), before.end(), card) != before.end();
        bool                   has      = std::find (after.begin(),  after.end(),  card) != after.end();

        if (serial && (device != wasOn || now.portPath != was.portPath))
        {
            sink.ApplySerialPortDevice (now.slot, device, now.portPath);
        }

        if (parallel && had != has)
        {
            sink.ApplyParallelPrinter (now.slot, has);
        }
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  FindNetworkCard
//
////////////////////////////////////////////////////////////////////////////////

int SettingsConnectors::FindNetworkCard() const
{
    size_t  i     = 0;
    int     found = -1;



    // The first one turned on, or else the first one: a machine can ship
    // with a card turned off in one slot while another slot has one on.
    for (i = 0; i < m_owner.m_current.hardware.size(); ++i)
    {
        const HardwareEntry  & entry = m_owner.m_current.hardware[i];

        if (entry.kind == HardwareEntryKind::Slot && entry.type == SettingsPanelState::kpszNetworkCardDevice)
        {
            if (entry.enabled)
            {
                return (int) i;
            }

            found = (found < 0) ? (int) i : found;
        }
    }

    return found;
}





////////////////////////////////////////////////////////////////////////////////
//
//  GetNetworkCard
//
////////////////////////////////////////////////////////////////////////////////

const HardwareEntry * SettingsConnectors::GetNetworkCard() const
{
    int  index = FindNetworkCard();



    return (index < 0) ? nullptr : &m_owner.m_current.hardware[(size_t) index];
}





////////////////////////////////////////////////////////////////////////////////
//
//  HasEnabledNetworkCard
//
//  The Network tab is present only while this is true, as the Storage tab
//  follows the disk controller.
//
////////////////////////////////////////////////////////////////////////////////

bool SettingsConnectors::HasEnabledNetworkCard() const
{
    const HardwareEntry *  card = GetNetworkCard();



    return card != nullptr && card->enabled;
}





////////////////////////////////////////////////////////////////////////////////
//
//  SetNetworkCardMac
//
//  On bad text, `outError` gets the error in the fixed two-part format and
//  the stored address stays in effect.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT SettingsConnectors::SetNetworkCardMac (
    const std::string  & text,
    std::string        & outError)
{
    HRESULT     hr       = S_OK;
    int         index    = FindNetworkCard();
    MacAddress  parsed;
    bool        valid    = false;
    bool        unicast  = false;



    outError.clear();

    CBR (index >= 0);

    valid = MacAddress::TryParse (text, parsed);
    CBRFEx (valid, HRESULT_FROM_WIN32 (ERROR_INVALID_DATA), outError = "Invalid MAC address");

    unicast = parsed.IsUnicast();
    CBRFEx (unicast,
            HRESULT_FROM_WIN32 (ERROR_INVALID_DATA),
            outError = "Multicast MAC address: the first byte must be even, such as 02");

    m_owner.m_current.hardware[(size_t) index].network.mac = parsed;

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  SetNetworkLanAccess
//
////////////////////////////////////////////////////////////////////////////////

void SettingsConnectors::SetNetworkLanAccess (bool lanAccess)
{
    int  index = FindNetworkCard();



    if (index >= 0)
    {
        m_owner.m_current.hardware[(size_t) index].network.lanAccess = lanAccess;
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  AddPortForward
//
////////////////////////////////////////////////////////////////////////////////

HRESULT SettingsConnectors::AddPortForward (
    const PortForward  & forward,
    std::string        & outError)
{
    HRESULT        hr      = S_OK;
    int            index   = FindNetworkCard();
    std::string    problem;
    bool           valid   = false;



    outError.clear();

    CBR (index >= 0);

    problem = NetworkCardSettings::ValidatePortForward (forward, m_owner.m_current.hardware[(size_t) index].network.portForwards);
    valid   = problem.empty();

    CBRFEx (valid,
            HRESULT_FROM_WIN32 (ERROR_INVALID_DATA),
            outError = "Error: invalid port forward\n" + problem);

    m_owner.m_current.hardware[(size_t) index].network.portForwards.push_back (forward);

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  RemovePortForward
//
////////////////////////////////////////////////////////////////////////////////

HRESULT SettingsConnectors::RemovePortForward (size_t forwardIndex)
{
    HRESULT                     hr       = S_OK;
    int                         index    = FindNetworkCard();
    std::vector<PortForward>  * forwards = nullptr;
    size_t                      count    = 0;



    CBR (index >= 0);

    forwards = &m_owner.m_current.hardware[(size_t) index].network.portForwards;
    count    = forwards->size();
    CBR (forwardIndex < count);

    forwards->erase (forwards->begin() + (ptrdiff_t) forwardIndex);

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  MakeRandomMac
//
////////////////////////////////////////////////////////////////////////////////

MacAddress SettingsConnectors::MakeRandomMac()
{
    std::random_device   source;
    MacAddress::Octets   octets = {};



    for (Byte & octet : octets)
    {
        octet = (Byte) (source() & 0xFF);
    }

    return MacAddress::MakeRandomLocal (octets);
}
