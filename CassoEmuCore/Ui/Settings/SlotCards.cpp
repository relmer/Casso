#include "Pch.h"

#include "Core/TextEncoding.h"
#include "Devices/BlockDevice/BlockDeviceCatalog.h"
#include "Machines/MachineDefinition.h"
#include "Machines/MachineDefinitions.h"
#include "Machines/Apple2/Common/MemoryExpansionCard.h"
#include "Ui/Settings/SettingsPanelState.h"
#include "Ui/Settings/SlotCards.h"




static constexpr size_t  s_kScsiDefaultId = 6;


//  The slots software looks for a card in, first the one most expect.
struct PreferredSlots
{
    const char *  device;
    int           slots[2];
};

static constexpr PreferredSlots  s_kPreferredSlots[] =
{
    { "disk-ii",           { 6, 5 } },
    { "mockingboard",      { 4, 5 } },
    { "mockingboard-c",    { 4, 5 } },
    { "parallel-printer",  { 1, 0 } },
    { "super-serial-card", { 2, 0 } },
    { "sider-card",        { 7, 0 } },
};


//  The groups the card list is divided into.
enum class CardKind
{
    Communication,
    Memory,
    Sound,
    Storage,
    Other,
};


//  Cards every machine with slots offers, though no machine ships with one.
struct AddOnCard
{
    const char *  device;
    const char *  label;
};

static constexpr AddOnCard  s_kAddOnCards[] =
{
    { kpszMemoryExpansionDevice, "Memory expansion card"     },
    { kpszSoftCardDevice,        "Microsoft Z-80 SoftCard"   },
    { kpszThunderClockDevice,    "ThunderClock card"         },
    { "mockingboard",            "Mockingboard A (sound)"    },
};


//  The //e's 80-column firmware is in slot 3's ROM space.
static constexpr int  s_kTextFirmwareSlot = 3;





////////////////////////////////////////////////////////////////////////////////
//
//  GetCardKind
//
////////////////////////////////////////////////////////////////////////////////

static CardKind GetCardKind (const std::string & device)
{
    CardKind  kind = CardKind::Other;



    if (device == kpszDiskIiDevice || device == kpszApple3ProFileCardDevice || BlockDeviceCatalog::FindCard (device) != nullptr)
    {
        kind = CardKind::Storage;
    }
    else if (device.starts_with ("mockingboard"))
    {
        kind = CardKind::Sound;
    }
    else if (device == kpszSuperSerialCardDevice || device == kpszParallelPrinterDevice || device == SettingsPanelState::kpszNetworkCardDevice)
    {
        kind = CardKind::Communication;
    }
    else if (device == kpszMemoryExpansionDevice)
    {
        kind = CardKind::Memory;
    }

    return kind;
}





////////////////////////////////////////////////////////////////////////////////
//
//  GetCardKindName
//
////////////////////////////////////////////////////////////////////////////////

static std::wstring GetCardKindName (CardKind kind)
{
    switch (kind)
    {
        case CardKind::Communication: return L"Communication";
        case CardKind::Memory:        return L"Memory";
        case CardKind::Sound:         return L"Sound";
        case CardKind::Storage:       return L"Storage";
        default:                      return L"Other";
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  GetCardLabel
//
//  The card's name, without the "Slot N: " its display name starts with.
//
////////////////////////////////////////////////////////////////////////////////

static std::string GetCardLabel (const HardwareEntry & entry)
{
    size_t  colon = entry.displayName.find (": ");



    return (colon != std::string::npos) ? entry.displayName.substr (colon + 2) : entry.displayName;
}





////////////////////////////////////////////////////////////////////////////////
//
//  IsApple3
//
////////////////////////////////////////////////////////////////////////////////

static bool IsApple3 (const std::string & machineId)
{
    const MachineDefinition  * definition = MachineDefinitions::Find (machineId);



    return definition != nullptr && definition->hasBankedMemory;
}





////////////////////////////////////////////////////////////////////////////////
//
//  WithAddOnCards
//
//  The machine's stock cards and each add-on card that isn't one of them. The
//  add-on cards are Apple II cards, so the Apple /// has its stock cards only.
//
////////////////////////////////////////////////////////////////////////////////

static std::vector<HardwareEntry> WithAddOnCards (const std::string & machineId, std::vector<HardwareEntry> cards)
{
    if (IsApple3 (machineId))
    {
        return cards;
    }

    for (const AddOnCard & addOn : s_kAddOnCards)
    {
        HardwareEntry  entry;
        bool           isStock = std::any_of (cards.begin(), cards.end(), [&] (const HardwareEntry & e) { return e.type == addOn.device; });



        if (isStock)
        {
            continue;
        }

        entry.kind        = HardwareEntryKind::Slot;
        entry.type        = addOn.device;
        entry.displayName = addOn.label;
        entry.memoryKB    = (entry.type == kpszMemoryExpansionDevice) ? MemoryExpansionCard::kDefaultMemoryKB : 0;
        cards.push_back (std::move (entry));
    }

    return cards;
}





////////////////////////////////////////////////////////////////////////////////
//
//  GetChoices
//
////////////////////////////////////////////////////////////////////////////////

std::vector<SlotCardChoice> SlotCards::GetChoices (const std::string & machineId, const std::vector<HardwareEntry> & stock)
{
    std::vector<SlotCardChoice>  cards;
    std::vector<SlotCardChoice>  out;
    SlotCardChoice               none;
    bool                         isApple3 = IsApple3 (machineId);



    for (const HardwareEntry & entry : WithAddOnCards (machineId, stock))
    {
        SlotCardChoice  choice;
        bool            isListed = std::any_of (cards.begin(), cards.end(), [&] (const SlotCardChoice & c) { return c.device == entry.type; });



        if (entry.kind != HardwareEntryKind::Slot || entry.type.empty() || isListed ||
            BlockDeviceCatalog::FindCard (entry.type) != nullptr)
        {
            continue;
        }

        choice.device = entry.type;
        choice.label  = TextEncoding::Utf8ToWide (GetCardLabel (entry));
        cards.push_back (std::move (choice));
    }

    // The catalog's cards are Apple II cards, which the Apple /// doesn't
    // take, so they aren't listed for it.
    for (const BlockCardSpec & card : BlockDeviceCatalog::GetCards())
    {
        SlotCardChoice  choice;



        if (isApple3)
        {
            break;
        }

        choice.device  = card.device;
        choice.label   = TextEncoding::Utf8ToWide (card.label);
        choice.allowed = BlockDeviceCatalog::CanHost (card, machineId);

        if (!choice.allowed)
        {
            choice.tip = TextEncoding::Utf8ToWide (std::format ("The {} works in the {}.", card.label, BlockDeviceCatalog::GetHostList (card)));
        }

        cards.push_back (std::move (choice));
    }

    none.label = L"Empty";
    out.push_back (none);

    // The cards under a heading for each kind, in the order each kind
    // appears above.
    for (CardKind kind : { CardKind::Communication, CardKind::Memory, CardKind::Sound, CardKind::Storage, CardKind::Other })
    {
        bool  hasHeading = false;

        for (const SlotCardChoice & card : cards)
        {
            if (GetCardKind (card.device) != kind)
            {
                continue;
            }

            if (!hasHeading)
            {
                SlotCardChoice  heading;

                heading.label     = GetCardKindName (kind);
                heading.isHeading = true;
                heading.allowed   = false;
                out.push_back (std::move (heading));
                hasHeading = true;
            }

            out.push_back (card);
        }
    }

    return out;
}





////////////////////////////////////////////////////////////////////////////////
//
//  GetSlotAdvice
//
//  A card with a ROM in a //e's slot 3 is a warning: the 80-column firmware
//  answers there, so the card's ROM is hidden. Otherwise, a card that
//  software looks for in other slots is a note.
//
////////////////////////////////////////////////////////////////////////////////

SlotAdvice SlotCards::GetSlotAdvice (const std::string & machineId, const HardwareEntry & entry)
{
    SlotAdvice     advice;
    std::wstring   name     = TextEncoding::Utf8ToWide (GetCardLabel (entry));
    bool           isIIe    = machineId == "Apple2e" || machineId == "Apple2eEnhanced";
    bool           hasRom   = !entry.rom.empty() || !entry.firmware.empty() || entry.type == kpszParallelPrinterDevice ||
                              entry.type == kpszThunderClockDevice || entry.type == kpszMemoryExpansionDevice ||
                              BlockDeviceCatalog::FindCard (entry.type) != nullptr;



    if (entry.kind != HardwareEntryKind::Slot || entry.type.empty())
    {
        return advice;
    }

    if (isIIe && hasRom && entry.slot == s_kTextFirmwareSlot)
    {
        advice.level = SlotAdvice::Level::Warning;
        advice.text  = std::format (L"The {} may not work in slot 3. The //e's 80-column firmware uses slot 3's "
                                    L"ROM space, so the card's ROM is hidden. Move the card to another slot.", name);
        return advice;
    }

    for (const PreferredSlots & preferred : s_kPreferredSlots)
    {
        bool  isPreferred = entry.slot == preferred.slots[0] || entry.slot == preferred.slots[1];

        if (entry.type != preferred.device || isPreferred)
        {
            continue;
        }

        advice.text = (preferred.slots[1] != 0)
            ? std::format (L"The {} is in slot {}, but software typically expects it in slot {} or {}.",
                           name, entry.slot, preferred.slots[0], preferred.slots[1])
            : std::format (L"The {} is in slot {}, but software typically expects it in slot {}.",
                           name, entry.slot, preferred.slots[0]);
    }

    return advice;
}





////////////////////////////////////////////////////////////////////////////////
//
//  FindSlot
//
////////////////////////////////////////////////////////////////////////////////

int SlotCards::FindSlot (const std::vector<HardwareEntry> & entries, int slot)
{
    for (size_t i = 0; i < entries.size(); i++)
    {
        if (entries[i].kind == HardwareEntryKind::Slot && entries[i].slot == slot && !entries[i].type.empty())
        {
            return (int) i;
        }
    }

    return -1;
}





////////////////////////////////////////////////////////////////////////////////
//
//  PutEntry
//
//  Replaces the entry at `index`, or adds one when `index` is -1.
//
////////////////////////////////////////////////////////////////////////////////

static void PutEntry (std::vector<HardwareEntry> & entries, int index, HardwareEntry entry)
{
    if (index >= 0)
    {
        entries[(size_t) index] = std::move (entry);
    }
    else
    {
        entries.push_back (std::move (entry));
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  SetMemoryKB
//
////////////////////////////////////////////////////////////////////////////////

HRESULT SlotCards::SetMemoryKB (std::vector<HardwareEntry> & entries, size_t index, int memoryKB)
{
    HRESULT  hr       = S_OK;
    bool     isMemory = index < entries.size() && entries[index].type == kpszMemoryExpansionDevice;



    CBR (isMemory);

    entries[index].memoryKB = MemoryExpansionCard::GetNearestSizeKB (MemoryExpansionCard::Form::SlotCard, memoryKB);

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  SetCard
//
//  A replaced or new card has its default drives and no images.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT SlotCards::SetCard (std::vector<HardwareEntry> & entries, const std::string & machineId,
                            int slot, const std::string & device, const std::vector<HardwareEntry> & stock,
                            std::wstring & outError)
{
    HRESULT                 hr      = S_OK;
    const BlockCardSpec   * card    = BlockDeviceCatalog::FindCard (device);
    int                     index   = FindSlot (entries, slot);
    bool                    canHost = false;
    bool                    isStock = false;
    HardwareEntry           entry;



    if (device.empty())
    {
        if (index >= 0)
        {
            entries[(size_t) index].type.clear();
            entries[(size_t) index].displayName.clear();
            entries[(size_t) index].ports.clear();
            entries[(size_t) index].portImages.clear();
            entries[(size_t) index].portRealTiming.clear();
        }

        BAIL_OUT_IF (true, S_OK);
    }

    if (card == nullptr)
    {
        std::vector<HardwareEntry>  cards = WithAddOnCards (machineId, stock);
        auto                        found = std::find_if (cards.begin(), cards.end(), [&] (const HardwareEntry & e)
                                                          { return e.kind == HardwareEntryKind::Slot && e.type == device; });

        isStock = found != cards.end();
        CBREx (isStock, HRESULT_FROM_WIN32 (ERROR_NOT_FOUND));

        entry             = *found;
        entry.jsonIndex   = (index >= 0) ? entries[(size_t) index].jsonIndex : -1;
        entry.slot        = slot;
        entry.enabled     = true;
        entry.capability  = CapabilityFlag::Optional;
        entry.displayName = MakeDisplayName (slot, GetCardLabel (*found));
        entry.lockReason.clear();

        PutEntry (entries, index, std::move (entry));

        BAIL_OUT_IF (true, S_OK);
    }

    canHost = BlockDeviceCatalog::CanHost (*card, machineId);

    if (!canHost)
    {
        outError = TextEncoding::Utf8ToWide (std::format ("The {} works in the {}.", card->label, BlockDeviceCatalog::GetHostList (*card)));
        CBREx (false, HRESULT_FROM_WIN32 (ERROR_NOT_SUPPORTED));
    }

    entry.kind      = HardwareEntryKind::Slot;
    entry.jsonIndex = (index >= 0) ? entries[(size_t) index].jsonIndex : -1;
    entry.slot      = slot;
    entry.enabled   = true;

    entry.type        = device;
    entry.displayName = MakeDisplayName (slot, card->label);
    entry.ports.assign ((size_t) card->portCount, std::string());

    if (std::string (card->device) == kpszAppleScsiCardDevice)
    {
        entry.ports[s_kScsiDefaultId] = kpszHd20scDevice;
    }
    else if (!card->drives.empty())
    {
        entry.ports[0] = card->drives[0];
    }

    entry.portImages.assign     (entry.ports.size(), std::string());
    entry.portRealTiming.assign (entry.ports.size(), false);

    PutEntry (entries, index, std::move (entry));

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  SetPortImage
//
////////////////////////////////////////////////////////////////////////////////

HRESULT SlotCards::SetPortImage (std::vector<HardwareEntry> & entries, size_t index, size_t port, const std::string & path)
{
    HRESULT          hr      = S_OK;
    bool             inRange = index < entries.size() && port < entries[index].ports.size();
    bool             isDrive = false;
    HardwareEntry  * entry   = nullptr;



    CBR (inRange);

    entry   = &entries[index];
    isDrive = BlockDeviceCatalog::FindDrive (entry->ports[port]) != nullptr;
    CBR (isDrive);

    entry->portImages.resize     (entry->ports.size());
    entry->portRealTiming.resize (entry->ports.size(), false);
    entry->portImages[port] = path;

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  AddChainDrive
//
////////////////////////////////////////////////////////////////////////////////

HRESULT SlotCards::AddChainDrive (std::vector<HardwareEntry> & entries, size_t index, std::wstring & outError)
{
    HRESULT                 hr      = S_OK;
    const BlockCardSpec   * card    = nullptr;
    HardwareEntry         * entry   = nullptr;
    size_t                  used    = 0;
    bool                    inRange = index < entries.size();
    bool                    isChain = false;



    CBR (inRange);

    entry   = &entries[index];
    card    = BlockDeviceCatalog::FindCard (entry->type);
    isChain = card != nullptr && card->isChain && !card->drives.empty();
    CBR (isChain);

    used = (size_t) std::count_if (entry->ports.begin(), entry->ports.end(), [] (const std::string & port) { return !port.empty(); });

    if (used >= (size_t) card->portCount)
    {
        outError = TextEncoding::Utf8ToWide (std::format ("The {} takes at most {} drives.", card->label, card->portCount));
        CBREx (false, HRESULT_FROM_WIN32 (ERROR_TOO_MANY_NAMES));
    }

    std::erase (entry->ports, std::string());
    entry->ports.push_back (card->drives[0]);
    entry->portImages.resize     (entry->ports.size());
    entry->portRealTiming.resize (entry->ports.size(), false);

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  RemoveChainDrive
//
////////////////////////////////////////////////////////////////////////////////

HRESULT SlotCards::RemoveChainDrive (std::vector<HardwareEntry> & entries, size_t index, size_t port)
{
    HRESULT          hr      = S_OK;
    bool             inRange = index < entries.size() && port < entries[index].ports.size();
    HardwareEntry  * entry   = nullptr;



    CBR (inRange);

    entry = &entries[index];
    entry->portImages.resize     (entry->ports.size());
    entry->portRealTiming.resize (entry->ports.size(), false);

    entry->ports.erase          (entry->ports.begin()          + (ptrdiff_t) port);
    entry->portImages.erase     (entry->portImages.begin()     + (ptrdiff_t) port);
    entry->portRealTiming.erase (entry->portRealTiming.begin() + (ptrdiff_t) port);

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  SetPortDrive
//
//  A drive the card doesn't take is not connected.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT SlotCards::SetPortDrive (std::vector<HardwareEntry> & entries, size_t index, size_t port, const std::string & device)
{
    HRESULT                 hr      = S_OK;
    const BlockCardSpec   * card    = nullptr;
    HardwareEntry         * entry   = nullptr;
    bool                    inRange = index < entries.size();
    bool                    isTaken = device.empty();



    CBR (inRange);

    entry = &entries[index];
    card  = BlockDeviceCatalog::FindPortCard (entry->type);
    CBR (card != nullptr && !card->isChain && port < (size_t) card->portCount);

    for (const char * drive : card->drives)
    {
        isTaken = isTaken || device == drive;
    }

    CBREx (isTaken, HRESULT_FROM_WIN32 (ERROR_NOT_SUPPORTED));

    entry->ports.resize          ((size_t) card->portCount);
    entry->portImages.resize     (entry->ports.size());
    entry->portRealTiming.resize (entry->ports.size(), false);

    if (entry->ports[port] != device)
    {
        entry->ports[port]      = device;
        entry->portImages[port] = std::string();
    }

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  SetChainCount
//
//  The images and timing of drives already connected are not changed.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT SlotCards::SetChainCount (std::vector<HardwareEntry> & entries, size_t index, size_t count)
{
    HRESULT                 hr      = S_OK;
    const BlockCardSpec   * card    = nullptr;
    HardwareEntry         * entry   = nullptr;
    bool                    inRange = index < entries.size();
    bool                    isChain = false;



    CBR (inRange);

    entry   = &entries[index];
    card    = BlockDeviceCatalog::FindCard (entry->type);
    isChain = card != nullptr && card->isChain && !card->drives.empty() && count <= (size_t) card->portCount;
    CBR (isChain);

    std::erase (entry->ports, std::string());
    entry->portImages.resize     (entry->ports.size());
    entry->portRealTiming.resize (entry->ports.size(), false);

    entry->ports.resize          (count, card->drives[0]);
    entry->portImages.resize     (count);
    entry->portRealTiming.resize (count, false);

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  MakeBlankImage
//
////////////////////////////////////////////////////////////////////////////////

HRESULT SlotCards::MakeBlankImage (const std::string & device, std::vector<Byte> & outImage)
{
    constexpr size_t         kBlockBytes = 512;
    HRESULT                  hr          = S_OK;
    const BlockDriveSpec   * drive       = BlockDeviceCatalog::FindDrive (device);



    outImage.clear();
    CBREx (drive != nullptr && drive->maxBlocks != 0, HRESULT_FROM_WIN32 (ERROR_NOT_FOUND));

    outImage.assign ((size_t) drive->maxBlocks * kBlockBytes, 0);

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  GetBlankImageExtension
//
////////////////////////////////////////////////////////////////////////////////

const char * SlotCards::GetBlankImageExtension (const std::string & device)
{
    bool  isSider = device == kpszSider10Device || device == kpszSider20Device;



    return isSider ? ".sider" : ".hdv";
}





////////////////////////////////////////////////////////////////////////////////
//
//  MakeDisplayName
//
////////////////////////////////////////////////////////////////////////////////

std::string SlotCards::MakeDisplayName (int slot, const std::string & label)
{
    return std::string ("Slot ") + std::to_string (slot) + ": " + label;
}
