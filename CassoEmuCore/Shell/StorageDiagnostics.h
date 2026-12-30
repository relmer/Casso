#pragma once

#include "Pch.h"

#include "Debugger/IDiagnosticsProvider.h"

struct DiagnosticsGroup;
struct BlockTransferStats;
struct MachineRefs;
enum class BlockDeviceKind : uint8_t;
class BlockDeviceMedia;





////////////////////////////////////////////////////////////////////////////////
//
//  StorageDiagnostics
//
//  One panel for the machine's hard disks: for each Sider, ProFile, or SCSI
//  card, a group for the card and its chip, then one for each drive on it. Or
//  one panel for its 3.5-inch drives: a group for each chip that runs them,
//  then one for each drive, whichever card or port it is on. Or one for its
//  memory expansion cards, a group to a card.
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
    void  AddSiders          (DiagnosticsSnapshot & snapshot) const;
    void  AddProFiles        (DiagnosticsSnapshot & snapshot) const;
    void  AddScsiDisks       (DiagnosticsSnapshot & snapshot) const;
    void  AddFloppyChips     (DiagnosticsSnapshot & snapshot) const;
    void  AddMemoryExpansion (DiagnosticsSnapshot & snapshot) const;

    const MachineRefs  & m_refs;
    Kind                 m_kind;

    mutable std::map<const BlockDeviceMedia *, VolumeName>  m_volumeNames;
};
