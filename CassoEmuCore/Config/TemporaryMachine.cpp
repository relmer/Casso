#include "Pch.h"

#include "Config/TemporaryMachine.h"

#include "Core/JsonValue.h"
#include "Core/JsonWriter.h"
#include "Core/MachineCards.h"
#include "Core/MachineConfig.h"





////////////////////////////////////////////////////////////////////////////////
//
//  TemporaryMachine::MakeCopy
//
//  Two running machines must not write to one hard disk file, so the copy has
//  the saved machine's cards and drives and no image in them.
//
////////////////////////////////////////////////////////////////////////////////

MachineConfig TemporaryMachine::MakeCopy (const MachineConfig & saved)
{
    MachineConfig  copy = saved;



    copy.isTemporary = true;
    copy.savedCards  = MachineCards::Write (saved);

    RemoveImages (copy.ports);

    for (SlotConfig & slot : copy.slots)
    {
        RemoveImages (slot.ports);
    }

    return copy;
}





////////////////////////////////////////////////////////////////////////////////
//
//  TemporaryMachine::ChooseCards
//
//  A place that both the copy and settings changed takes the card in
//  settings, since the user chose that one last.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT TemporaryMachine::ChooseCards (
    const MachineConfig  & running,
    const std::string    & settingsCards,
    std::string          & outCards)
{
    HRESULT                           hr           = S_OK;
    std::string                       runningCards = MachineCards::Write (running);
    std::vector<MachineCardConflict>  conflicts;
    std::vector<bool>                 takeSettings;



    hr = MachineCards::Merge (running.savedCards, settingsCards, runningCards, takeSettings, outCards, conflicts);
    CHR (hr);

    if (!conflicts.empty())
    {
        takeSettings.assign (conflicts.size(), true);

        hr = MachineCards::Merge (running.savedCards, settingsCards, runningCards, takeSettings, outCards, conflicts);
        CHR (hr);
    }

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  TemporaryMachine::CompleteRebuild
//
//  A slot with the running copy's card takes its whole entry, since a card
//  added for the image can be one the model's catalog doesn't list, whose
//  firmware the config loader doesn't find.
//
////////////////////////////////////////////////////////////////////////////////

void TemporaryMachine::CompleteRebuild (
    const MachineConfig  & running,
    const std::string    & settingsCards,
    MachineConfig        & ioConfig)
{
    std::string  runningCards = MachineCards::Write (running);



    ioConfig.isTemporary = true;
    ioConfig.bootSlot    = running.bootSlot;
    ioConfig.savedCards  = settingsCards;

    RemoveImages (settingsCards, runningCards, ioConfig.ports);

    for (SlotConfig & slot : ioConfig.slots)
    {
        RemoveImages (settingsCards, runningCards, slot.ports);

        for (const SlotConfig & entry : running.slots)
        {
            if (entry.slot == slot.slot && WriteSlot (entry) == WriteSlot (slot))
            {
                slot = entry;
            }
        }
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  TemporaryMachine::RemoveImages
//
////////////////////////////////////////////////////////////////////////////////

void TemporaryMachine::RemoveImages (std::vector<PortConfig> & ports)
{
    for (PortConfig & port : ports)
    {
        port.image.clear();
        RemoveImages (port.chain);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  TemporaryMachine::RemoveImages
//
//  Removes each image that is in the saved cards and not in the running ones.
//
////////////////////////////////////////////////////////////////////////////////

void TemporaryMachine::RemoveImages (
    const std::string        & savedCards,
    const std::string        & runningCards,
    std::vector<PortConfig>  & ports)
{
    for (PortConfig & port : ports)
    {
        std::string  text      = JsonWriter::Write (JsonValue (port.image));
        bool         isSaved   = savedCards.find   (text) != std::string::npos;
        bool         isRunning = runningCards.find (text) != std::string::npos;



        if (isSaved && !isRunning)
        {
            port.image.clear();
        }

        RemoveImages (savedCards, runningCards, port.chain);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  TemporaryMachine::WriteSlot
//
//  One slot's card as text, to compare it with another's.
//
////////////////////////////////////////////////////////////////////////////////

std::string TemporaryMachine::WriteSlot (const SlotConfig & slot)
{
    MachineConfig  config;



    config.slots = { slot };

    return MachineCards::Write (config);
}
