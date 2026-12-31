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
//  MachineCardConflict
//
//  One slot or machine port that both an update's stock cards and the user
//  changed, differently: where it is and what each has there, as text for the
//  user.
//
////////////////////////////////////////////////////////////////////////////////

struct MachineCardConflict
{
    std::string  place;
    std::string  user;
    std::string  stock;

    bool operator== (const MachineCardConflict &) const = default;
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

    //  Write's text without any port's "image", so that cards with a
    //  different image in a drive compare the same.
    static std::string  RemoveImages (const std::string & cards);

    //  Write's text without the images and without the settings that change
    //  with no power cycle: a Super Serial Card's connector and switches, a
    //  parallel card's printer, the Uthernet II's settings, and the devices on
    //  a built-in serial port. The same cards produce the same text whatever
    //  those settings are.
    static std::string  RemoveLiveSettings (const std::string & cards);

    //  A machine config's JSON with its cards replaced by the ones in cards,
    //  which Write produced. Each slot in the result has the capabilityFlag and
    //  lockReason of the same slot in ioRoot.
    static HRESULT  Splice (const std::string & cards, JsonValue & ioRoot);

    //  Whether a top-level key of a machine config is one that Write writes.
    static bool     IsCardKey (const std::string & key);

    //  Each slot (0 for the language card) and each machine port whose card
    //  differs between saved and current, both from Write, in slot order and
    //  then port order. Empty when the cards are the same or differ only in
    //  the Uthernet II's MAC address, a label that the chip doesn't read.
    static HRESULT  Compare (const std::string & saved, const std::string & current, std::vector<MachineCardChange> & outChanges);

    //  The changes a state load made to the machine's cards, as sentences for
    //  a notice: "The cards were changed to the ones the state was saved
    //  with. Slot 4: Mockingboard A (sound), was Empty."
    static std::string  DescribeChanges (const std::vector<MachineCardChange> & changes);

    //  A three-way merge, slot by slot and port by port, of the cards in three
    //  machine configs' JSON: base, the stock cards the user's changes were
    //  made from; stock, an update's stock cards; and user. A place only stock
    //  changed takes stock's card, and any other place takes user's. A place
    //  both changed differently is a conflict, which takes stock's card when
    //  takeStock has true at its index. outMerged has the cards as Splice reads
    //  them.
    static HRESULT  Merge (const std::string                 & base,
                           const std::string                 & stock,
                           const std::string                 & user,
                           const std::vector<bool>           & takeStock,
                           std::string                       & outMerged,
                           std::vector<MachineCardConflict>  & outConflicts);

private:
    //  One slot, machine port or board in a set of cards: where it sorts, a key that
    //  matches it in another set, its label, and its entry, which is null for
    //  an empty one. A port's listing is its object in the ports array, empty
    //  or not.
    struct Place
    {
        int          order = 0;
        std::string  key;
        std::string  label;
        JsonValue    entry;
        JsonValue    listing;
    };

    //  The text of a place's entry in a set of cards, or of null when the set
    //  doesn't have the place.
    static std::string    GetEntryText  (const std::vector<Place> & places, const std::string & key);
    static void           AddPlace      (const Place * place, bool & ioLanguageCard, std::vector<JsonValue> & ioSlots, std::vector<JsonValue> & ioPorts,
                                         std::vector<std::pair<std::string, JsonValue>> & ioBoards);
    static void           AddBoards     (const JsonValue & root, std::vector<Place> & ioPlaces);

    static constexpr int  kFirstPortOrder  = 100;
    static constexpr int  kFirstBoardOrder = 200;

    static HRESULT        GetPlaces       (const std::string & cards, std::vector<Place> & outPlaces);
    static const Place  * FindPlace       (const std::vector<Place> & places, const std::string & key);
    static std::string    GetComparedText (const JsonValue & entry);
    static std::string    Describe        (const JsonValue & entry);
    static std::string    DescribePlace   (const Place & place, const JsonValue & entry);
    static void           AddDevices      (const JsonValue & ports, std::vector<std::string> & ioNames);
    static std::string    GetDeviceName   (const std::string & device);
    static JsonValue      WriteSlot       (const SlotConfig & slot);
    static JsonValue      WritePorts      (const std::vector<PortConfig> & ports);
    static JsonValue      WritePort       (const PortConfig & port);
    static void           CopySlotRules   (const JsonValue & oldSlots, JsonValue & ioSlots);
    static JsonValue      RemoveKeys      (const JsonValue & entry, std::initializer_list<const char *> keys);
};
