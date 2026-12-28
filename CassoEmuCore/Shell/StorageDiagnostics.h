#pragma once

#include "Pch.h"

#include "Debugger/IDiagnosticsProvider.h"

struct DiagnosticsGroup;
struct MachineRefs;
class BlockDeviceMedia;





////////////////////////////////////////////////////////////////////////////////
//
//  StorageDiagnostics
//
//  One panel for the machine's hard disk cards, a group to a card: the
//  Sider, ProFile, and SCSI cards and the drives on each. Or one panel for
//  its 3.5-inch drives, a group to a drive, whichever card or port it is on;
//  for the chips that run those drives and the SCSI bus, a group to a chip;
//  or for its memory expansion cards, a group to a card.
//
////////////////////////////////////////////////////////////////////////////////

class StorageDiagnostics : public IDiagnosticsProvider
{
public:
    enum class Kind
    {
        HardDisks,
        Floppies35,
        Controllers,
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
    void         AddMedia      (DiagnosticsGroup & group, const std::string & label, const BlockDeviceMedia & media) const;

    void  AddHardDisks       (DiagnosticsSnapshot & snapshot) const;
    void  AddFloppies35      (DiagnosticsSnapshot & snapshot) const;
    void  AddControllers     (DiagnosticsSnapshot & snapshot) const;
    void  AddMemoryExpansion (DiagnosticsSnapshot & snapshot) const;

    const MachineRefs  & m_refs;
    Kind                 m_kind;

    mutable std::map<const BlockDeviceMedia *, VolumeName>  m_volumeNames;
};
