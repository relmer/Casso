#pragma once

#include "Pch.h"

struct HardwareEntry;





////////////////////////////////////////////////////////////////////////////////
//
//  SlotCardChoice
//
//  One card the Machine tab offers for a slot: the device id, its label,
//  whether the machine can host it, and for one it can't, the machines that
//  can. An empty device is "no card".
//
////////////////////////////////////////////////////////////////////////////////

struct SlotCardChoice
{
    std::string   device;
    std::wstring  label;
    bool          allowed   = true;
    std::wstring  tip;
    bool          isHeading = false;   // a group's name, which can't be chosen
};





////////////////////////////////////////////////////////////////////////////////
//
//  SlotAdvice
//
//  A note about the card in a slot: software that expects the card in another
//  slot (Info), or a card ROM that the //e's 80-column firmware hides in slot
//  3 (Warning). Empty text means there is nothing to say.
//
////////////////////////////////////////////////////////////////////////////////

struct SlotAdvice
{
    enum class Level
    {
        Info,
        Warning,
    };

    Level         level = Level::Info;
    std::wstring  text;
};





////////////////////////////////////////////////////////////////////////////////
//
//  SlotCards
//
//  The Machine tab's edits of a machine's storage cards, over its hardware
//  entries: putting a SmartPort, hard disk or 3.5-inch card in a slot with
//  its default drives, taking a card out, attaching an image to a drive, and
//  adding or removing a drive on a chain up to the card's limit.
//
//  A card's default drives: an HD20SC with no image at SCSI ID 6, a ProFile
//  5 MB, one UniDisk 3.5, one Apple 3.5 Drive.
//
////////////////////////////////////////////////////////////////////////////////

class SlotCards
{
public:
    //  "No card", each card the machine ships in its slots (`stock`, from its
    //  stock config), the add-on cards that aren't in any stock config, then every
    //  storage card, each marked with whether `machineId` hosts it.
    static std::vector<SlotCardChoice>  GetChoices (const std::string & machineId, const std::vector<HardwareEntry> & stock);

    //  What to tell the user about `entry`'s card in its slot.
    static SlotAdvice  GetSlotAdvice (const std::string & machineId, const HardwareEntry & entry);

    //  The index of the entry for `slot`, or -1.
    static int  FindSlot (const std::vector<HardwareEntry> & entries, int slot);

    //  Puts `device` in `slot`, replacing what the slot has; an empty device
    //  takes the card out. A card from `stock` is copied with its ROM,
    //  firmware and connectors. Fails with ERROR_NOT_SUPPORTED, and
    //  `outError`, for a card the machine can't host.
    static HRESULT  SetCard (std::vector<HardwareEntry> & entries, const std::string & machineId,
                             int slot, const std::string & device, const std::vector<HardwareEntry> & stock,
                             std::wstring & outError);

    //  Attaches the image at `path` to the drive on `port` of the entry at
    //  `index`; an empty path empties the drive.
    static HRESULT  SetPortImage (std::vector<HardwareEntry> & entries, size_t index, size_t port, const std::string & path);

    //  Adds a drive at the end of a chain card's ports, failing with
    //  ERROR_TOO_MANY_NAMES, and `outError`, at the card's limit.
    static HRESULT  AddChainDrive (std::vector<HardwareEntry> & entries, size_t index, std::wstring & outError);

    //  Removes the drive on `port` of a chain card.
    static HRESULT  RemoveChainDrive (std::vector<HardwareEntry> & entries, size_t index, size_t port);

    //  Connects the drive `device` to `port` of a card whose ports each take
    //  their own kind of drive, such as a SCSI ID; an empty device leaves
    //  the port with no drive.
    static HRESULT  SetPortDrive (std::vector<HardwareEntry> & entries, size_t index, size_t port, const std::string & device);

    //  Connects the first `count` drives of a chain card, in chain order.
    static HRESULT  SetChainCount (std::vector<HardwareEntry> & entries, size_t index, size_t count);

    //  Sets the size of the memory expansion card at `index`.
    static HRESULT  SetMemoryKB (std::vector<HardwareEntry> & entries, size_t index, int memoryKB);

    //  A blank image for the drive device: zeros of the model's size, which
    //  the drive's installer formats. Fails with ERROR_NOT_FOUND for a device
    //  that isn't a hard disk or SmartPort drive.
    static HRESULT  MakeBlankImage (const std::string & device, std::vector<Byte> & outImage);

    //  The extension a blank image for the drive device is saved with:
    //  .sider for a Sider drive, .hdv for any other.
    static const char *  GetBlankImageExtension (const std::string & device);

    //  "Slot 5: UniDisk 3.5 interface card".
    static std::string  MakeDisplayName (int slot, const std::string & label);
};
