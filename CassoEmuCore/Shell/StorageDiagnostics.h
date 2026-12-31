#pragma once

#include "Pch.h"

#include "Debugger/IDiagnosticsProvider.h"

enum class BlockDeviceKind : uint8_t;
struct BlockTransferStats;
struct DiagnosticsGroup;
struct MachineRefs;
class  AppleScsiCard;
class  BlockDeviceMedia;
class  Apple3ProFileCard;
class  ProFileCard;
class  SiderCard;
class  Sony35Drive;





////////////////////////////////////////////////////////////////////////////////
//
//  StorageDiagnostics
//
//  One panel for the machine's hard disks, or for its 3.5-inch drives: a group
//  for each card or port, in slot order, with a group in it for each chip and
//  drive on it. Or one for its memory expansion cards, a group to a card.
//
////////////////////////////////////////////////////////////////////////////////

class StorageDiagnostics : public IDiagnosticsProvider
{
public:
    enum class Kind
    {
        HardDisks,
        Floppies35,
        MemoryExpansion,
    };

    StorageDiagnostics (const MachineRefs & refs, Kind kind) : m_refs (refs), m_kind (kind) {}

    //  Whether the machine has a card, a drive, or a chip of the kind.
    bool  HasDevices () const;

    std::string  GetDiagnosticsId    () const override;
    std::string  GetDiagnosticsTitle () const override;
    void         GetDiagnostics      (DiagnosticsSnapshot & snapshot) const override;
    void         AddIoRegisters      (std::vector<DiagnosticsIoRegister> & registers) const override;

    //  An image's file name and its size in blocks, or "Empty".
    static std::string  FormatMedia (const BlockDeviceMedia & media);

    //  A drive's last read or write, such as "Read blocks 64 to 71", and how
    //  it ended: "OK", or the drive's error in words with its code.
    static std::string  FormatTransfer (const BlockTransferStats & activity);
    static std::string  FormatResult   (BlockDeviceKind kind, Byte result);

private:
    //  The volume on a drive's media as of one version of its blocks, so the
    //  panel doesn't read the block again each time it is drawn.
    struct VolumeName
    {
        std::string  path;
        uint64_t     version = 0;
        std::string  name;
    };

    std::string  GetVolumeName (const BlockDeviceMedia & media) const;
    void         AddMedia      (DiagnosticsGroup & group, const BlockDeviceMedia & media) const;

    static void  AddActivity (DiagnosticsGroup & group, BlockDeviceKind kind, const BlockTransferStats & activity);

    void  AddHardDisks       (DiagnosticsSnapshot & snapshot) const;
    void  AddFloppies35      (DiagnosticsSnapshot & snapshot) const;
    void  AddSider           (DiagnosticsSnapshot & snapshot, SiderCard & card) const;
    void  AddProFile         (DiagnosticsSnapshot & snapshot, ProFileCard & card) const;
    void  AddApple3ProFile   (DiagnosticsSnapshot & snapshot, Apple3ProFileCard & card) const;
    void  AddScsi            (DiagnosticsSnapshot & snapshot, AppleScsiCard & card) const;
    void  AddMemoryExpansion (DiagnosticsSnapshot & snapshot) const;

    static std::string  GetCardTitle   (int slot, const char * device);
    static void         AddFloppyDrive (DiagnosticsSnapshot & snapshot, const std::string & title, const Sony35Drive & drive);

    const MachineRefs  & m_refs;
    Kind                 m_kind;

    mutable std::map<const BlockDeviceMedia *, VolumeName>  m_volumeNames;
};
