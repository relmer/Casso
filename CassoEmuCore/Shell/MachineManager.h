#pragma once

#include "Pch.h"


class EmulatorShell;
class JsonValue;
struct MachineConfig;
struct MachineCardChange;





////////////////////////////////////////////////////////////////////////////////
//
//  MachineManager
//
//  Switching the emulator from one machine to another, and the reset and
//  power-cycle entry points the user reaches from the menu.
//
//  Constructing a machine is MachineBuilder's job. What is left here is
//  everything a switch does AROUND that: saving the outgoing machine's
//  disks and pending printout, merging the incoming machine's user
//  config, re-pointing the debug panels at the new CPU, re-titling the
//  window, and remembering the choice. None of it is construction, and
//  all of it needs the shell.
//
//  Holds a back-reference to EmulatorShell and is declared a friend of
//  that class so it can reach the parts of the emulator a switch has to
//  touch. No new global state is added; the back-reference is the only
//  coupling.
//
////////////////////////////////////////////////////////////////////////////////

class MachineManager
{
public:
    explicit MachineManager (EmulatorShell & shell);

    void     ShowMachinePicker    ();

    //  With cards from MachineCards::Write, the machine is built with them in
    //  place of the ones in settings, and settings don't change.
    HRESULT  SwitchMachine        (const std::wstring & machineName, const std::string & cards = std::string());

    //  The machine's cards in settings, and whether it can be built with
    //  cards in place of them. No machine or setting changes; outError has
    //  the reason when it can't. outConfig has the machine's config with the
    //  cards.
    HRESULT  CheckCards           (const std::wstring & machineName, const std::string & cards, std::string & outCurrentCards, std::string & outError, MachineConfig * outConfig = nullptr);

    //  UI thread, before a switch to another machine: CardReconciler's dialog
    //  for its cards.
    HRESULT  ReconcileCards       (const std::wstring & machineName);

    //  Each slot or port whose running card differs from the one in
    //  settings, as MachineCards::Compare lists them with the running cards
    //  as saved.
    HRESULT  GetRunningCardChanges (std::vector<MachineCardChange> & outChanges);

    void     SoftReset            ();
    void     PowerCycle           ();
    void     Reboot               ();

    //  What a machine's saved config has connected to it. `uiPrefs` points into
    //  the config it was read from.
    struct PeripheralSettings
    {
        bool               isRead           = false;
        bool               hasExternalDrive = false;
        bool               hasMouse         = true;
        bool               hasRecorder      = false;
        WORD               colorCommand     = 0;
        const JsonValue  * uiPrefs          = nullptr;
    };

    static PeripheralSettings  ReadPeripheralSettings (const JsonValue & mergedJson);

private:
    void                          ApplyPeripheralSettings    (const PeripheralSettings & settings);
    static WORD                   ResolveMachineSpeedCommand (const JsonValue & mergedJson);
    static std::vector<fs::path>  GetRomSearchPaths          (const fs::path & configPath, const std::vector<fs::path> & searchPaths);

    EmulatorShell &  m_shell;
};
