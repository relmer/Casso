#pragma once

#include "Pch.h"

#include "Core/IMachineState.h"
#include "Devices/Disk/DiskImageStore.h"

class Prng;
class StateReader;
class StateWriter;
struct MachineConfig;
struct PortConfig;
struct SlotConfig;





////////////////////////////////////////////////////////////////////////////////
//
//  HardDiskPath
//
//  A hard disk's card's slot, its port on the card, and the path it was
//  attached with.
//
////////////////////////////////////////////////////////////////////////////////

struct HardDiskPath
{
    int          slot = 0;
    size_t       port = 0;
    std::string  firstPath;

    bool operator== (const HardDiskPath &) const = default;
};





////////////////////////////////////////////////////////////////////////////////
//
//  IMachineStateParts
//
//  What a machine's state stream reads from the machine it is for: the
//  parts in their save order, the ROM identity, the power-on Prng, the paths
//  the hard disks were attached with, and the drives to point at the bays once
//  the saved disks are back in them.
//
////////////////////////////////////////////////////////////////////////////////

class IMachineStateParts
{
public:
    virtual ~IMachineStateParts() = default;

    virtual void      GetStateParts  (std::vector<IMachineState *> & outParts) = 0;
    virtual uint64_t  GetRomIdentity () const                                 = 0;
    virtual bool      HasRomIdentity (uint64_t identity) const                 = 0;
    virtual Prng    * GetStatePrng   () const                                 = 0;
    virtual void      BindDiskDrives ()                                       = 0;

    virtual std::vector<HardDiskPath>  GetHardDiskPaths () const = 0;
};





////////////////////////////////////////////////////////////////////////////////
//
//  MachineStateStream
//
//  The whole machine's state as one stream, and back: a header with the
//  machine's name, its ROM identity, its cards (MachineCards), the disk in
//  each drive bay, the part count and the power-on Prng, then each part's
//  section in the save order. A state from another machine, ROM set or set
//  of cards fails to load with ERROR_INVALID_DATA.
//
////////////////////////////////////////////////////////////////////////////////

class MachineStateStream
{
public:
    //  The disk each drive bay holds, slot-major, as a snapshot records it,
    //  zero for an empty bay.
    using MediaIds = std::array<uint64_t, DiskBayTable::kSlotCount * DiskBayTable::kDriveCount>;

    static constexpr uint32_t  kStateTag           = IMachineState::MakeTag ('M', 'A', 'C', 'H');
    static constexpr uint16_t  kStateVersion       = 5;
    static constexpr uint16_t  kFirstWithCassette  = 5;   // a state before version 5 has no part for the cassette port
    static constexpr uint16_t  kOldestStateVersion = 4;   // a state before version 4 has no list of its cards

    MachineStateStream (IMachineStateParts & parts, DiskImageStore & disks, const MachineConfig & config, const std::wstring & name);

    MachineStateStream (const MachineStateStream &)             = delete;
    MachineStateStream & operator= (const MachineStateStream &) = delete;

    //  The whole machine's state as one stream, and back. The stream opens
    //  with the machine's name and ROM identity, so a state from another
    //  machine or another ROM set fails to load with ERROR_INVALID_DATA. The
    //  machine must already be built with the same devices and the same disks
    //  mounted; after a failed load it is unusable. Call both on the thread
    //  that runs the machine.
    HRESULT  SaveState                 (StateWriter & writer) const;
    HRESULT  LoadState                 (StateReader & reader);

    //  The same load for a state read back from a file, in a session that
    //  never had the saved disks: the caller has mounted them, and each bay
    //  that had a disk at the save must have one now, and each empty bay
    //  must be empty.
    HRESULT  LoadStateOverMountedMedia (StateReader & reader);

    //  Enough of a state to draw its screen, into a machine built from the
    //  same configuration with no disks: the disks the state has, and any
    //  part this machine has no counterpart for, are passed over. The machine
    //  and ROM set must match. The machine is for drawing only afterward;
    //  running it is undefined.
    HRESULT  LoadStateForPicture       (StateReader & reader);

    //  The media a saved state's bays had, from its header alone, so a second
    //  machine can check whether the disks it mounted are the ones the state
    //  was saved with before it loads it over them.
    static HRESULT  ReadSavedMedia  (const std::vector<Byte> & state, MediaIds & outIds);

    //  A checksum over the tag and version of each section a save of this
    //  machine writes, part by part, which changes when a build saves the
    //  machine differently.
    HRESULT  ComputeFingerprint (uint64_t & outFingerprint) const;

    //  The cards a saved state was taken with (MachineCards), from its header
    //  alone, so a machine can be rebuilt with them before the state loads.
    static HRESULT  ReadSavedCards  (const std::vector<Byte> & state, std::string & outCards);

    //  Debug builds only: asserts that every run a sharing save stored by
    //  reference matches the bytes of its buffer. A mismatch is a RAM write
    //  that missed the page marking or a track change that missed the
    //  generation count. Call it right after the save.
    static void     CheckSharedSave (const StateWriter & writer);

private:
    static constexpr uint32_t  kLongestCards = 1024 * 1024;

    const std::string &  GetCards () const;

    //  The cards with the path each hard disk was attached with and without
    //  the 3.5-inch disks' paths, so they are the same in the keyframes before
    //  and after a disk is saved to a new file.
    const std::string &  GetKeyframeCards () const;

    static void  RemoveFloppyImages (std::vector<PortConfig> & ioPorts);

    void            WriteStateHeader  (StateWriter & writer, size_t partCount) const;
    HRESULT         LoadStateSeating  (StateReader & reader, bool isOverMounted);
    HRESULT         CheckStateHeader  (StateReader & reader, bool isOverMounted, uint32_t & outParts);
    HRESULT         ReadPictureHeader (StateReader & reader, uint32_t & outParts) const;
    static HRESULT  ReadCards         (StateReader & reader, std::string & outCards);
    static HRESULT  ReadSavedStart    (StateReader & reader, std::string & outCards);
    static HRESULT  GetPartTag        (const IMachineState & part, uint32_t & outTag);
    bool            CanSeatMedia      (const MediaIds & mediaIds) const;
    bool            AreBaysAsSaved    (const MediaIds & mediaIds) const;
    HRESULT         SeatMedia         (const MediaIds & mediaIds);

    IMachineStateParts    & m_parts;
    DiskImageStore        & m_disks;
    const MachineConfig   & m_config;
    const std::wstring    & m_name;

    // The part list a save or load fills; kept so it keeps its capacity.
    mutable std::vector<IMachineState *>  m_stateParts;

    // MachineCards::Write of the config, and the config's cards it was
    // written from. Comparing them allocates nothing, so a save on the
    // machine thread writes the text again only after the cards change.
    mutable std::string              m_cards;
    mutable bool                     m_hasCards          = false;
    mutable bool                     m_cardsLanguageCard = false;
    mutable std::vector<SlotConfig>  m_cardsSlots;
    mutable std::vector<PortConfig>  m_cardsPorts;

    // The same for GetKeyframeCards: the cards it was written from, and the
    // paths put in them.
    mutable std::string                m_keyframeCards;
    mutable std::string                m_keyframeCardsFrom;
    mutable std::vector<HardDiskPath>  m_keyframeCardsPaths;
};
