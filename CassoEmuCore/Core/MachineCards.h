#pragma once

#include "Pch.h"

#include "Core/JsonValue.h"

struct MachineConfig;
struct PortConfig;
struct SlotConfig;





////////////////////////////////////////////////////////////////////////////////
//
//  MachineCardChange
//
//  One slot or machine port whose card differs between two sets of cards:
//  where it is ("Slot 4", "Port disk") and what each set has there, as text
//  for the user ("Mockingboard A (sound)", "Empty").
//
////////////////////////////////////////////////////////////////////////////////

struct MachineCardChange
{
    std::string  place;
    std::string  saved;
    std::string  current;

    bool operator== (const MachineCardChange &) const = default;
};





////////////////////////////////////////////////////////////////////////////////
//
//  MachineCards
//
//  The cards a machine is built with, as the JSON a machine config lists them
//  in: the languageCard key, each slot's entry, and the machine's ports. A
//  saved state contains them. A load compares them with the running
//  machine's cards, and a machine can be rebuilt with them.
//
//  A slot's capabilityFlag and lockReason are left out: they are rules of the
//  stock machine about what the user may change, not part of the hardware.
//
////////////////////////////////////////////////////////////////////////////////

class MachineCards
{
public:
    static constexpr const char *  kpszSlotsKey = "slots";
    static constexpr const char *  kpszPortsKey = "ports";

    //  The cards in config, as compact JSON. The same cards always produce the
    //  same text.
    static std::string  Write (const MachineConfig & config);

    //  A machine config's JSON with its cards replaced by the ones in cards,
    //  which Write produced. Each slot in the result has the capabilityFlag and
    //  lockReason of the same slot in ioRoot.
    static HRESULT  Splice (const std::string & cards, JsonValue & ioRoot);

    //  Each slot (0 for the language card) and each machine port whose card
    //  differs between saved and current, both from Write, in slot order and
    //  then port order. Empty when the cards are the same.
    static HRESULT  Compare (const std::string & saved, const std::string & current, std::vector<MachineCardChange> & outChanges);

    //  The changes a state load made to the machine's cards, as sentences for
    //  a notice: "The cards were changed to the ones the state was saved
    //  with. Slot 4: Mockingboard A (sound), was Empty."
    static std::string  DescribeChanges (const std::vector<MachineCardChange> & changes);

private:
    //  One slot or machine port in a set of cards: where it sorts, a key that
    //  matches it in another set, its label, and its entry, which is null for
    //  an empty one.
    struct Place
    {
        int          order = 0;
        std::string  key;
        std::string  label;
        JsonValue    entry;
    };

    static constexpr int  kFirstPortOrder = 100;

    static HRESULT        GetPlaces     (const std::string & cards, std::vector<Place> & outPlaces);
    static const Place  * FindPlace     (const std::vector<Place> & places, const std::string & key);
    static std::string    Describe      (const JsonValue & entry);
    static void           AddDevices    (const JsonValue & ports, std::vector<std::string> & ioNames);
    static std::string    GetDeviceName (const std::string & device);
    static JsonValue      WriteSlot     (const SlotConfig & slot);
    static JsonValue      WritePorts    (const std::vector<PortConfig> & ports);
    static JsonValue      WritePort     (const PortConfig & port);
    static void           CopySlotRules (const JsonValue & oldSlots, JsonValue & ioSlots);
};
