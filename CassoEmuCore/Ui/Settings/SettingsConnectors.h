#pragma once

#include "Pch.h"

#include "Config/NetworkCardSettings.h"
#include "Core/MachineConfig.h"
#include "Machines/Apple2/Common/SscSwitches.h"

class ISettingsApplySink;
class SettingsPanelState;
struct HardwareEntry;
struct SettingsMachinePort;





////////////////////////////////////////////////////////////////////////////////
//
//  SettingsConnectors
//
//  The staged machine's connectors: what a //c serial port connects to,
//  where the ImageWriter II is attached, each Super Serial Card's switches
//  and attachment, and the Uthernet II's address, LAN access and port
//  forwards. Each change is staged on the panel state's current snapshot.
//
////////////////////////////////////////////////////////////////////////////////

class SettingsConnectors
{
public:
    explicit SettingsConnectors (SettingsPanelState & owner);

    // What a //c serial port, 1 or 2, or the Apple ///'s serial port 1,
    // connects to: its back-panel port's device (see SerialPortDevice). A
    // change is applied to the running machine, with no reset.
    // HasSerialPorts is true on the //c only.
    bool         HasSerialPorts      () const;
    int          GetSerialPortCount  () const;
    std::string  GetSerialPortDevice (int port) const;
    void         SetSerialPortDevice (int port, const std::string & device);

    // The Apple ///'s joystick ports, 0 for A and 1 for B: what each port's
    // device specifies (see MachineConfig::GetJoystickPortPlayer). A change
    // takes a reset.
    bool         HasJoystickPorts        () const;
    std::string  GetJoystickPortDevice   (int port) const;
    void         SetJoystickPortDevice   (int port, const std::string & device);
    bool         AreJoystickPortsChanged () const;

    // The staged connectors the ImageWriter II is attached to: each
    // turned-on parallel card and Super Serial Card that has it, by slot,
    // then a //c's ports 1 and 2 or the Apple ///'s serial port. The connectors are independent, so
    // attaching the printer to one doesn't change another. A change is
    // applied to the running machine, with no reset.
    std::vector<PrinterConnection>  GetPrinterConnections () const;

    // Whether the parallel card in a slot has the printer, and attaching
    // or detaching it.
    bool     HasParallelPrinter (int slot) const;
    HRESULT  SetParallelPrinter (int slot, bool attached);

    // A staged Super Serial Card: its index in GetHardware(), or -1. With
    // no slot, the first card the machine lists. HasEnabledSerialCard is
    // whether any is turned on.
    int     FindSerialCard        () const;
    int     FindSerialCard        (int slot) const;
    bool    HasEnabledSerialCard  () const;

    // Stage the switches of the card in a slot, or what is attached to its
    // connector ("" for nothing, or one of the serial attachment devices)
    // with the host file the file attachments use.
    //
    // A card the printer is staged on is set to printer mode, and its
    // previous mode is saved. When another device is staged in the
    // printer's place, the saved mode is restored if the card is in printer
    // mode then. A mode change away from printer mode on a card with the
    // printer empties the card's connector.
    HRESULT                SetSerialCardSwitches   (int slot, const std::string & sw1, const std::string & sw2);
    HRESULT                SetSerialCardAttachment (int slot, const std::string & device, const std::string & path);
    const HardwareEntry  * GetNetworkCard          () const;
    bool                   HasEnabledNetworkCard   () const;
    HRESULT                SetNetworkCardMac       (const std::string & text, std::string & outError);
    void                   SetNetworkLanAccess     (bool lanAccess);
    HRESULT                AddPortForward          (const PortForward & forward, std::string & outError);
    HRESULT                RemovePortForward       (size_t index);

    bool                AreSerialPortsChanged () const;


private:
    friend class SettingsPanelState;

    // The rule MachineConfig::GetPrinterConnections applies, to staged state.
    static std::vector<PrinterConnection>  GetPrinterConnections (const std::vector<HardwareEntry> & hardware, const std::vector<SettingsMachinePort> & machinePorts);

    void  ApplyConnectors (ISettingsApplySink & sink) const;

    // The staged card's switches, or the card's defaults where a bank is
    // unset or does not parse, and the switches staged back as text.
    static SscSwitches  ReadSwitches  (const HardwareEntry & entry);
    static void         WriteSwitches (HardwareEntry & entry, const SscSwitches & switches);

    HardwareEntry  * FindSlotEntry      (int slot, const char * type);
    bool             WasReadBare        (const HardwareEntry & entry) const;
    void             SetCardPrinterMode (HardwareEntry & entry);
    void             RestoreCardMode    (HardwareEntry & entry);
    int              FindNetworkCard    () const;

    static MacAddress  MakeRandomMac ();

    SettingsPanelState  & m_owner;
};