#include "Pch.h"

#include "Core/MachineCards.h"

#include "Core/DeviceDisplayNames.h"
#include "Core/JsonParser.h"
#include "Core/JsonWriter.h"
#include "Core/MachineConfig.h"
#include "Core/TextEncoding.h"
#include "Devices/BlockDevice/BlockDeviceCatalog.h"
#include "Machines/Apple2/Apple2e/RamWorksCard.h"





//  The Z-RAM models' device types, by the numbers in the machine document.
static constexpr const char  * s_kZRamDevices[] = { "", "zram-ultra-1", "zram-ultra-2", "zram-ultra-3", "zram-2" };

//  The key of a //e's auxiliary slot among a machine's places.
static constexpr const char  * s_kpszAuxSlotPlace = "auxSlot";





////////////////////////////////////////////////////////////////////////////////
//
//  MachineCards::Write
//
////////////////////////////////////////////////////////////////////////////////

std::string MachineCards::Write (const MachineConfig & config)
{
    std::vector<std::pair<std::string, JsonValue>>  root;
    std::vector<JsonValue>                          slots;
    JsonWriter::Options                             options;
    std::string                                     text;
    HRESULT                                         hr = S_OK;



    for (const SlotConfig & slot : config.slots)
    {
        slots.push_back (WriteSlot (slot));
    }

    root.emplace_back (kpszLanguageCardKey, JsonValue (config.languageCard));
    root.emplace_back (kpszSlotsKey,        JsonValue (std::move (slots)));
    root.emplace_back (kpszPortsKey,        WritePorts (config.ports));

    if (!config.auxCard.empty())
    {
        root.emplace_back (kpszAuxCardKey, JsonValue (config.auxCard));
    }

    if (config.auxCard == kpszRamWorksDevice)
    {
        root.emplace_back (kpszAuxMemoryKBKey, JsonValue (static_cast<double> (RamWorksCard::GetNearestSizeKB (config.auxMemoryKB))));
    }

    if (config.zramModel != 0)
    {
        root.emplace_back (kpszZRamModelKey, JsonValue (static_cast<double> (config.zramModel)));
        root.emplace_back (kpszZRamKBKey,    JsonValue (static_cast<double> (config.zramKB)));
    }

    options.fPretty = false;

    // Every value written is a string, a bool or a small integer, all of
    // which JSON can contain.
    hr = JsonWriter::Write (JsonValue (std::move (root)), options, text);
    IGNORE_RETURN_VALUE (hr, S_OK);

    return text;
}





////////////////////////////////////////////////////////////////////////////////
//
//  MachineCards::Splice
//
////////////////////////////////////////////////////////////////////////////////

HRESULT MachineCards::Splice (const std::string & cards, JsonValue & ioRoot)
{
    HRESULT                                         hr       = S_OK;
    JsonValue                                       parsed;
    JsonParseError                                  error;
    const JsonValue                               * oldSlots = nullptr;
    std::vector<std::pair<std::string, JsonValue>>  entries;
    bool                                            isObject = false;



    hr = JsonParser::Parse (cards, parsed, error);
    CHR (hr);

    isObject = parsed.GetType() == JsonType::Object && ioRoot.GetType() == JsonType::Object;
    CBREx (isObject, HRESULT_FROM_WIN32 (ERROR_INVALID_DATA));

    for (const auto & [key, value] : ioRoot.GetObjectEntries())
    {
        if (!IsCardKey (key))
        {
            entries.emplace_back (key, value);
        }
    }

    for (const auto & [key, value] : parsed.GetObjectEntries())
    {
        entries.emplace_back (key, value);

        if (key == kpszSlotsKey && ioRoot.HasArray (kpszSlotsKey, oldSlots))
        {
            CopySlotRules (*oldSlots, entries.back().second);
        }
    }

    ioRoot = JsonValue (std::move (entries));

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  MachineCards::IsCardKey
//
////////////////////////////////////////////////////////////////////////////////

bool MachineCards::IsCardKey (const std::string & key)
{
    return key == kpszLanguageCardKey || key == kpszSlotsKey       || key == kpszPortsKey     ||
           key == kpszAuxCardKey      || key == kpszAuxMemoryKBKey || key == kpszZRamModelKey ||
           key == kpszZRamKBKey;
}





////////////////////////////////////////////////////////////////////////////////
//
//  MachineCards::Compare
//
//  A place found in only one set is empty in the other. Entries are compared
//  as the text Write produced, so the same card with other switches, drives or
//  settings differs; when the descriptions match, both say the settings
//  differ.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT MachineCards::Compare (
    const std::string               & saved,
    const std::string               & current,
    std::vector<MachineCardChange>  & outChanges)
{
    HRESULT             hr           = S_OK;
    std::vector<Place>  savedPlaces;
    std::vector<Place>  currentPlaces;
    std::vector<Place>  places;
    const Place       * savedPlace   = nullptr;
    const Place       * currentPlace = nullptr;
    JsonValue           none;
    const JsonValue   * savedEntry   = nullptr;
    const JsonValue   * currentEntry = nullptr;
    MachineCardChange   change;



    outChanges.clear();

    hr = GetPlaces (saved, savedPlaces);
    CHR (hr);

    hr = GetPlaces (current, currentPlaces);
    CHR (hr);

    places = savedPlaces;

    for (const Place & place : currentPlaces)
    {
        if (FindPlace (savedPlaces, place.key) == nullptr)
        {
            places.push_back (place);
        }
    }

    std::stable_sort (places.begin(), places.end(), [] (const Place & a, const Place & b) { return a.order < b.order; });

    for (const Place & place : places)
    {
        savedPlace   = FindPlace (savedPlaces,   place.key);
        currentPlace = FindPlace (currentPlaces, place.key);

        savedEntry   = savedPlace   != nullptr ? &savedPlace->entry   : &none;
        currentEntry = currentPlace != nullptr ? &currentPlace->entry : &none;

        if (GetComparedText (*savedEntry) == GetComparedText (*currentEntry))
        {
            continue;
        }

        change.place   = place.label;
        change.saved   = DescribePlace (place, *savedEntry);
        change.current = DescribePlace (place, *currentEntry);

        if (change.saved == change.current)
        {
            change.saved   += " (different settings)";
            change.current += " (different settings)";
        }

        outChanges.push_back (change);
    }

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  MachineCards::DescribeChanges
//
////////////////////////////////////////////////////////////////////////////////

std::string MachineCards::DescribeChanges (const std::vector<MachineCardChange> & changes)
{
    std::string  text = "The cards were changed to the ones the state was saved with.";



    for (const MachineCardChange & change : changes)
    {
        text += std::format (" {}: {}, was {}.", change.place, change.saved, change.current);
    }

    return text;
}





////////////////////////////////////////////////////////////////////////////////
//
//  MachineCards::Merge
//
//  Entries are compared as text. A place missing from a set is different from
//  an empty port, so a port the update added or removed counts as a change.
//  The merged cards list the language card only when one of the sets has the
//  key, and the ports only when one has a ports array.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT MachineCards::Merge (
    const std::string                 & base,
    const std::string                 & stock,
    const std::string                 & user,
    const std::vector<bool>           & takeStock,
    std::string                       & outMerged,
    std::vector<MachineCardConflict>  & outConflicts)
{
    HRESULT                                         hr              = S_OK;
    std::vector<Place>                              basePlaces;
    std::vector<Place>                              stockPlaces;
    std::vector<Place>                              userPlaces;
    std::vector<Place>                              places;
    std::string                                     baseText;
    std::string                                     stockText;
    std::string                                     userText;
    const Place                                   * stockPlace      = nullptr;
    const Place                                   * userPlace       = nullptr;
    const Place                                   * chosen          = nullptr;
    JsonValue                                       none;
    bool                                            isTakingStock   = false;
    bool                                            languageCard    = false;
    bool                                            hasLanguageCard = false;
    bool                                            hasPorts        = false;
    std::vector<JsonValue>                          slots;
    std::vector<JsonValue>                          ports;
    std::vector<std::pair<std::string, JsonValue>>  boards;
    std::vector<std::pair<std::string, JsonValue>>  root;
    MachineCardConflict                             conflict;



    outMerged.clear();
    outConflicts.clear();

    hr = GetPlaces (base, basePlaces);
    CHR (hr);

    hr = GetPlaces (stock, stockPlaces);
    CHR (hr);

    hr = GetPlaces (user, userPlaces);
    CHR (hr);

    for (const std::string * text : { &base, &stock, &user })
    {
        hasLanguageCard |= text->find (std::format ("\"{}\"", kpszLanguageCardKey)) != std::string::npos;
        hasPorts        |= text->find (std::format ("\"{}\"", kpszPortsKey))        != std::string::npos;
    }

    places = stockPlaces;

    for (const Place & place : userPlaces)
    {
        if (FindPlace (stockPlaces, place.key) == nullptr)
        {
            places.push_back (place);
        }
    }

    std::stable_sort (places.begin(), places.end(), [] (const Place & a, const Place & b) { return a.order < b.order; });

    for (const Place & place : places)
    {
        baseText   = GetEntryText (basePlaces,  place.key);
        stockText  = GetEntryText (stockPlaces, place.key);
        userText   = GetEntryText (userPlaces,  place.key);
        stockPlace = FindPlace (stockPlaces, place.key);
        userPlace  = FindPlace (userPlaces,  place.key);

        isTakingStock = userText == baseText;

        if (userText != baseText && stockText != baseText && stockText != userText)
        {
            conflict.place = place.label;
            conflict.user  = DescribePlace (place, userPlace  != nullptr ? userPlace->entry  : none);
            conflict.stock = DescribePlace (place, stockPlace != nullptr ? stockPlace->entry : none);

            if (conflict.user == conflict.stock)
            {
                conflict.user  += " (different settings)";
                conflict.stock += " (different settings)";
            }

            isTakingStock = outConflicts.size() < takeStock.size() && takeStock[outConflicts.size()];

            outConflicts.push_back (conflict);
        }

        chosen = isTakingStock ? stockPlace : userPlace;

        AddPlace (chosen, languageCard, slots, ports, boards);
    }

    if (hasLanguageCard)
    {
        root.emplace_back (kpszLanguageCardKey, JsonValue (languageCard));
    }

    root.emplace_back (kpszSlotsKey, JsonValue (std::move (slots)));

    if (hasPorts)
    {
        root.emplace_back (kpszPortsKey, JsonValue (std::move (ports)));
    }

    root.insert (root.end(), boards.begin(), boards.end());

    outMerged = JsonWriter::Write (JsonValue (std::move (root)));

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  MachineCards::GetEntryText
//
////////////////////////////////////////////////////////////////////////////////

std::string MachineCards::GetEntryText (const std::vector<Place> & places, const std::string & key)
{
    const Place  * place = FindPlace (places, key);



    return place != nullptr ? JsonWriter::Write (place->listing) + JsonWriter::Write (place->entry) : std::string ("missing");
}





////////////////////////////////////////////////////////////////////////////////
//
//  MachineCards::AddPlace
//
//  Adds a place a merge chose to the language card, the slots, the ports or the
//  boards. A null place adds nothing.
//
////////////////////////////////////////////////////////////////////////////////

void MachineCards::AddPlace (
    const Place                                     * place,
    bool                                            & ioLanguageCard,
    std::vector<JsonValue>                          & ioSlots,
    std::vector<JsonValue>                          & ioPorts,
    std::vector<std::pair<std::string, JsonValue>>  & ioBoards)
{
    if (place == nullptr)
    {
        return;
    }

    if (place->key == "slot0")
    {
        ioLanguageCard = true;
    }
    else if (place->order < kFirstPortOrder)
    {
        ioSlots.push_back (place->listing);
    }
    else if (place->order < kFirstBoardOrder)
    {
        ioPorts.push_back (place->listing);
    }
    else
    {
        ioBoards.insert (ioBoards.end(), place->listing.GetObjectEntries().begin(), place->listing.GetObjectEntries().end());
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  MachineCards::GetPlaces
//
//  Slot 0 is the language card. A machine port is matched by its name, or by
//  its position when it has none. A turned-on language card and a port with
//  a device have entries; the rest are empty.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT MachineCards::GetPlaces (const std::string & cards, std::vector<Place> & outPlaces)
{
    HRESULT            hr           = S_OK;
    JsonValue          root;
    JsonParseError     error;
    bool               isObject     = false;
    bool               languageCard = false;
    bool               hasNumber    = false;
    const JsonValue  * slots        = nullptr;
    const JsonValue  * ports        = nullptr;
    int                number       = 0;
    std::string        name;
    std::string        device;
    const JsonValue  * chain        = nullptr;
    Place              place;
    size_t             i            = 0;



    outPlaces.clear();

    hr = JsonParser::Parse (cards, root, error);
    CHR (hr);

    isObject = root.GetType() == JsonType::Object;
    CBREx (isObject, HRESULT_FROM_WIN32 (ERROR_INVALID_DATA));

    if (root.HasBool (kpszLanguageCardKey, languageCard) && languageCard)
    {
        place       = Place();
        place.key   = "slot0";
        place.label = "Slot 0";
        place.entry = JsonValue (std::vector<std::pair<std::string, JsonValue>> { { "device", JsonValue (std::string (kpszLanguageCardDevice)) } });

        outPlaces.push_back (place);
    }

    if (root.HasArray (kpszSlotsKey, slots))
    {
        for (i = 0; i < slots->GetArraySize(); i++)
        {
            const JsonValue  & entry = slots->GetArrayElement (i);



            hasNumber = entry.HasInt ("slot", number);
            CBREx (hasNumber, HRESULT_FROM_WIN32 (ERROR_INVALID_DATA));

            place       = Place();
            place.order   = number;
            place.key     = std::format ("slot{}", number);
            place.label   = std::format ("Slot {}", number);
            place.entry   = entry;
            place.listing = entry;

            outPlaces.push_back (place);
        }
    }

    if (root.HasArray (kpszPortsKey, ports))
    {
        for (i = 0; i < ports->GetArraySize(); i++)
        {
            const JsonValue  & entry = ports->GetArrayElement (i);



            name.clear();
            device.clear();

            entry.HasString ("name",   name);
            entry.HasString ("device", device);

            place         = Place();
            place.order   = kFirstPortOrder + static_cast<int> (i);
            place.key     = name.empty() ? std::format ("port#{}", i) : "port:" + name;
            place.label   = name.empty() ? std::format ("Port {}", i + 1) : "Port " + name;
            place.listing = entry;

            if (!device.empty() || entry.HasArray ("chain", chain))
            {
                place.entry = entry;
            }

            outPlaces.push_back (place);
        }
    }

    AddBoards (root, outPlaces);

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  MachineCards::AddBoards
//
//  The card in a //e's auxiliary slot, and a //c's Z-RAM. A machine without one
//  has no place for it. A listing is the board's keys in the machine document.
//
////////////////////////////////////////////////////////////////////////////////

void MachineCards::AddBoards (const JsonValue & root, std::vector<Place> & ioPlaces)
{
    using Entries = std::vector<std::pair<std::string, JsonValue>>;

    std::string  auxCard;
    int          auxKB    = 0;
    int          model    = 0;
    int          memoryKB = 0;
    bool         hasAux   = root.HasString (kpszAuxCardKey, auxCard) && !auxCard.empty();
    bool         hasAuxKB = root.HasInt (kpszAuxMemoryKBKey, auxKB);
    bool         hasZRam  = root.HasInt (kpszZRamModelKey, model) && model > 0 && model < (int) std::size (s_kZRamDevices);
    bool         hasSize  = root.HasInt (kpszZRamKBKey, memoryKB);
    Entries      entry;
    Entries      listing;
    Place        place;



    IGNORE_RETURN_VALUE (hasSize, true);

    if (hasAux)
    {
        entry   = { { "device",       JsonValue (auxCard) } };
        listing = { { kpszAuxCardKey, JsonValue (auxCard) } };

        if (hasAuxKB)
        {
            entry.emplace_back   (kpszMemoryKBKey,    JsonValue (static_cast<double> (auxKB)));
            listing.emplace_back (kpszAuxMemoryKBKey, JsonValue (static_cast<double> (auxKB)));
        }

        place.order   = kFirstBoardOrder;
        place.key     = s_kpszAuxSlotPlace;
        place.label   = "Auxiliary slot";
        place.entry   = JsonValue (std::move (entry));
        place.listing = JsonValue (std::move (listing));

        ioPlaces.push_back (place);
    }

    if (hasZRam)
    {
        place.order   = kFirstBoardOrder + 1;
        place.key     = "zram";
        place.label   = "Z-RAM";
        place.entry   = JsonValue (Entries { { "device",         JsonValue (std::string (s_kZRamDevices[model])) },
                                             { "memoryKB",       JsonValue (static_cast<double> (memoryKB)) } });
        place.listing = JsonValue (Entries { { kpszZRamModelKey, JsonValue (static_cast<double> (model)) },
                                             { kpszZRamKBKey,    JsonValue (static_cast<double> (memoryKB)) } });

        ioPlaces.push_back (place);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  MachineCards::FindPlace
//
////////////////////////////////////////////////////////////////////////////////

const MachineCards::Place * MachineCards::FindPlace (const std::vector<Place> & places, const std::string & key)
{
    for (const Place & place : places)
    {
        if (place.key == key)
        {
            return &place;
        }
    }

    return nullptr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  MachineCards::GetComparedText
//
//  An entry's text without the Uthernet II's MAC address. The network object
//  is removed when the MAC address is its only setting.
//
////////////////////////////////////////////////////////////////////////////////

std::string MachineCards::GetComparedText (const JsonValue & entry)
{
    HRESULT                                         hr       = S_OK;
    const JsonValue                               * network  = nullptr;
    NetworkCardSettings                             settings;
    std::vector<std::string>                        warnings;
    std::vector<std::pair<std::string, JsonValue>>  entries;
    std::string                                     text     = JsonWriter::Write (entry);



    BAIL_OUT_IF (entry.GetType() != JsonType::Object, S_OK);
    BAIL_OUT_IF (!entry.HasObject (NetworkCardSettings::kpszJsonKey, network), S_OK);

    hr = NetworkCardSettings::FromJson (*network, settings, warnings);
    CHR (hr);

    settings.mac = MacAddress();

    for (const auto & [key, value] : entry.GetObjectEntries())
    {
        if (key != NetworkCardSettings::kpszJsonKey)
        {
            entries.emplace_back (key, value);
        }
        else if (settings != NetworkCardSettings())
        {
            entries.emplace_back (key, settings.ToJson());
        }
    }

    text = JsonWriter::Write (JsonValue (std::move (entries)));

Error:
    return text;
}





////////////////////////////////////////////////////////////////////////////////
//
//  MachineCards::DescribePlace
//
//  A //e's auxiliary slot with no card in the machine document has Apple's
//  card, so it isn't empty. A RamWorks has its size after its name.
//
////////////////////////////////////////////////////////////////////////////////

std::string MachineCards::DescribePlace (const Place & place, const JsonValue & entry)
{
    constexpr const char *  kpszAppleCard = "extended-80-column";
    std::string             text          = Describe (entry);
    std::string             device;
    int                     memoryKB      = 0;
    bool                    isAuxSlot     = place.key == s_kpszAuxSlotPlace;
    bool                    isCard        = entry.GetType() == JsonType::Object;
    bool                    hasDevice     = isCard && entry.HasString ("device", device);
    bool                    hasSize       = isCard && entry.HasInt (kpszMemoryKBKey, memoryKB);



    if (isAuxSlot && !isCard)
    {
        text = GetDeviceName (kpszAppleCard);
    }
    else if (isAuxSlot && hasDevice && hasSize && device == kpszRamWorksDevice)
    {
        text += std::format (" ({})", TextEncoding::WideToNarrow (RamWorksCard::GetSizeText (memoryKB)));
    }

    return text;
}





////////////////////////////////////////////////////////////////////////////////
//
//  MachineCards::Describe
//
//  "Empty"; or the card's display name, then "(turned off)" for a card that
//  is, then the devices on its ports: "Disk ][: Disk ][ drive, Disk ][ drive".
//
////////////////////////////////////////////////////////////////////////////////

std::string MachineCards::Describe (const JsonValue & entry)
{
    std::string               text;
    std::string               device;
    std::string               rom;
    bool                      enabled = true;
    const JsonValue         * ports   = nullptr;
    std::vector<std::string>  names;



    if (entry.GetType() != JsonType::Object)
    {
        return "Empty";
    }

    if (entry.HasString ("device", device) && !device.empty())
    {
        text = GetDeviceName (device);
    }
    else if (entry.HasString ("rom", rom))
    {
        text = rom;
    }

    if (entry.HasBool ("enabled", enabled) && !enabled)
    {
        text += " (turned off)";
    }

    if (entry.HasArray (kpszPortsKey, ports))
    {
        AddDevices (*ports, names);
    }

    if (entry.HasArray ("chain", ports))
    {
        AddDevices (*ports, names);
    }

    for (size_t i = 0; i < names.size(); i++)
    {
        text += (i == 0) ? ": " : ", ";
        text += names[i];
    }

    return text;
}





////////////////////////////////////////////////////////////////////////////////
//
//  MachineCards::AddDevices
//
//  The display name of each device in a ports or chain array, in order.
//
////////////////////////////////////////////////////////////////////////////////

void MachineCards::AddDevices (const JsonValue & ports, std::vector<std::string> & ioNames)
{
    std::string  device;



    for (size_t i = 0; i < ports.GetArraySize(); i++)
    {
        device.clear();

        if (ports.GetArrayElement (i).HasString ("device", device) && !device.empty())
        {
            ioNames.push_back (GetDeviceName (device));
        }
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  MachineCards::GetDeviceName
//
//  A block card's or block drive's label from its catalog, or the device's
//  display name.
//
////////////////////////////////////////////////////////////////////////////////

std::string MachineCards::GetDeviceName (const std::string & device)
{
    const BlockCardSpec   * card  = BlockDeviceCatalog::FindCard  (device);
    const BlockDriveSpec  * drive = BlockDeviceCatalog::FindDrive (device);



    if (card != nullptr)
    {
        return card->label;
    }

    if (drive != nullptr)
    {
        return drive->label;
    }

    return DeviceDisplayNames::Get (device);
}





////////////////////////////////////////////////////////////////////////////////
//
//  MachineCards::WriteSlot
//
//  The keys MachineConfigLoader::LoadSlots reads. A block card's firmware is
//  written as its rom, where the loader takes it from.
//
////////////////////////////////////////////////////////////////////////////////

JsonValue MachineCards::WriteSlot (const SlotConfig & slot)
{
    std::vector<std::pair<std::string, JsonValue>>  entry;
    std::vector<std::pair<std::string, JsonValue>>  switches;
    bool                                            isBlockCard = BlockDeviceCatalog::FindCard (slot.device) != nullptr;



    entry.emplace_back ("slot", JsonValue (static_cast<double> (slot.slot)));

    if (!slot.device.empty())
    {
        entry.emplace_back ("device", JsonValue (slot.device));
    }

    if (isBlockCard && !slot.firmware.empty())
    {
        entry.emplace_back ("rom", JsonValue (slot.firmware));
    }
    else if (!slot.rom.empty())
    {
        entry.emplace_back ("rom", JsonValue (slot.rom));
    }

    entry.emplace_back ("enabled", JsonValue (slot.enabled));

    if (slot.cassoFirmware)
    {
        entry.emplace_back ("cassoFirmware", JsonValue (true));
    }

    if (!isBlockCard && !slot.firmware.empty())
    {
        entry.emplace_back ("firmware", JsonValue (slot.firmware));
    }

    if (!slot.switchesSw1.empty())
    {
        switches.emplace_back ("sw1", JsonValue (slot.switchesSw1));
    }

    if (!slot.switchesSw2.empty())
    {
        switches.emplace_back ("sw2", JsonValue (slot.switchesSw2));
    }

    if (!switches.empty())
    {
        entry.emplace_back ("switches", JsonValue (std::move (switches)));
    }

    if (slot.network != NetworkCardSettings())
    {
        entry.emplace_back (NetworkCardSettings::kpszJsonKey, slot.network.ToJson());
    }

    if (!slot.ports.empty())
    {
        entry.emplace_back (kpszPortsKey, WritePorts (slot.ports));
    }

    return JsonValue (std::move (entry));
}





////////////////////////////////////////////////////////////////////////////////
//
//  MachineCards::WritePorts
//
////////////////////////////////////////////////////////////////////////////////

JsonValue MachineCards::WritePorts (const std::vector<PortConfig> & ports)
{
    std::vector<JsonValue>  array;



    for (const PortConfig & port : ports)
    {
        array.push_back (WritePort (port));
    }

    return JsonValue (std::move (array));
}





////////////////////////////////////////////////////////////////////////////////
//
//  MachineCards::RemoveImages
//
//  Write's text is compact, so each image is ',"image":"..."' with any quote
//  in the path escaped.
//
////////////////////////////////////////////////////////////////////////////////

std::string MachineCards::RemoveImages (const std::string & cards)
{
    static constexpr std::string_view  kKey = ",\"image\":\"";
    std::string                        text;
    size_t                             at   = 0;
    size_t                             next = cards.find (kKey);



    while (next != std::string::npos)
    {
        text.append (cards, at, next - at);

        at = next + kKey.size();

        while (at < cards.size() && cards[at] != '"')
        {
            at += (cards[at] == '\\') ? 2 : 1;
        }

        at   = std::min (at + 1, cards.size());
        next = cards.find (kKey, at);
    }

    text.append (cards, at, std::string::npos);

    return text;
}





////////////////////////////////////////////////////////////////////////////////
//
//  MachineCards::RemoveLiveSettings
//
//  Text that isn't a set of cards is returned as it is.
//
////////////////////////////////////////////////////////////////////////////////

std::string MachineCards::RemoveLiveSettings (const std::string & cards)
{
    HRESULT                                         hr      = S_OK;
    std::string                                     text    = RemoveImages (cards);
    JsonValue                                       root;
    JsonParseError                                  error;
    std::vector<std::pair<std::string, JsonValue>>  entries;



    hr = JsonParser::Parse (text, root, error);
    CHR (hr);

    for (const auto & [key, value] : root.GetObjectEntries())
    {
        std::vector<JsonValue>  array;
        bool                    isSlots = key == kpszSlotsKey;
        bool                    isPorts = key == kpszPortsKey;



        for (size_t i = 0; (isSlots || isPorts) && i < value.GetArraySize(); i++)
        {
            const JsonValue  & entry  = value.GetArrayElement (i);
            std::string        device;
            std::string        name;
            bool               isLive = false;



            entry.HasString ("device", device);
            entry.HasString ("name",   name);

            isLive = isSlots ? device == kpszSuperSerialCardDevice || device == kpszParallelPrinterDevice || device == DeviceDisplayNames::kpszNetworkCardDevice
                             : name == kpszSerialPort1Name || name == kpszSerialPort2Name || name == kpszApple3SerialPortName;

            if (isLive && isSlots)
            {
                array.push_back (RemoveKeys (entry, { kpszPortsKey, "switches", NetworkCardSettings::kpszJsonKey }));
            }
            else
            {
                array.push_back (isLive ? RemoveKeys (entry, { "device", "path" }) : entry);
            }
        }

        entries.emplace_back (key, (isSlots || isPorts) ? JsonValue (std::move (array)) : value);
    }

    text = JsonWriter::Write (JsonValue (std::move (entries)));

Error:
    return text;
}





////////////////////////////////////////////////////////////////////////////////
//
//  MachineCards::RemoveKeys
//
//  A copy of an object without the listed keys.
//
////////////////////////////////////////////////////////////////////////////////

JsonValue MachineCards::RemoveKeys (const JsonValue & entry, std::initializer_list<const char *> keys)
{
    std::vector<std::pair<std::string, JsonValue>>  kept;



    for (const auto & [key, value] : entry.GetObjectEntries())
    {
        if (std::find (keys.begin(), keys.end(), key) == keys.end())
        {
            kept.emplace_back (key, value);
        }
    }

    return JsonValue (std::move (kept));
}





////////////////////////////////////////////////////////////////////////////////
//
//  MachineCards::WritePort
//
//  The object form MachineConfigLoader::ParsePort reads, which also covers a
//  numbered port.
//
////////////////////////////////////////////////////////////////////////////////

JsonValue MachineCards::WritePort (const PortConfig & port)
{
    std::vector<std::pair<std::string, JsonValue>>  entry;



    if (!port.name.empty())
    {
        entry.emplace_back ("name", JsonValue (port.name));
    }

    entry.emplace_back ("device", JsonValue (port.device));

    if (!port.path.empty())
    {
        entry.emplace_back ("path", JsonValue (port.path));
    }

    if (!port.image.empty())
    {
        entry.emplace_back ("image", JsonValue (port.image));
    }

    if (port.realTiming)
    {
        entry.emplace_back ("realTiming", JsonValue (true));
    }

    if (!port.chain.empty())
    {
        entry.emplace_back ("chain", WritePorts (port.chain));
    }

    return JsonValue (std::move (entry));
}





////////////////////////////////////////////////////////////////////////////////
//
//  MachineCards::CopySlotRules
//
//  Copies capabilityFlag and lockReason from each slot in oldSlots to the
//  entry for the same slot number in ioSlots.
//
////////////////////////////////////////////////////////////////////////////////

void MachineCards::CopySlotRules (const JsonValue & oldSlots, JsonValue & ioSlots)
{
    static constexpr const char *  s_kRuleKeys[] = { "capabilityFlag", "lockReason" };
    std::vector<JsonValue>         slots;
    int                            number        = 0;
    int                            oldNumber     = 0;
    std::string                    rule;



    for (size_t i = 0; i < ioSlots.GetArraySize(); i++)
    {
        std::vector<std::pair<std::string, JsonValue>>  entry = ioSlots.GetArrayElement (i).GetObjectEntries();



        if (ioSlots.GetArrayElement (i).HasInt ("slot", number))
        {
            for (size_t j = 0; j < oldSlots.GetArraySize(); j++)
            {
                const JsonValue  & old = oldSlots.GetArrayElement (j);



                if (!old.HasInt ("slot", oldNumber) || oldNumber != number)
                {
                    continue;
                }

                for (const char * key : s_kRuleKeys)
                {
                    if (old.HasString (key, rule))
                    {
                        entry.emplace_back (key, JsonValue (rule));
                    }
                }
            }
        }

        slots.push_back (JsonValue (std::move (entry)));
    }

    ioSlots = JsonValue (std::move (slots));
}
