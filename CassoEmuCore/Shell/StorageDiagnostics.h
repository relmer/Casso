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
//  its 3.5-inch drives, a group to a drive, whichever card or port it is on.
//
////////////////////////////////////////////////////////////////////////////////

class StorageDiagnostics : public IDiagnosticsProvider
{
public:
    enum class Kind
    {
        HardDisks,
        Floppies35,
    };

    StorageDiagnostics (const MachineRefs & refs, Kind kind) : m_refs (refs), m_kind (kind) {}

    //  Whether the machine has a card or a drive of the kind.
    bool  HasDevices () const;

    std::string  GetDiagnosticsId    () const override { return (m_kind == Kind::HardDisks) ? "hard-disks" : "floppy35"; }
    std::string  GetDiagnosticsTitle () const override { return (m_kind == Kind::HardDisks) ? "Hard disks" : "3.5-inch drives"; }
    void         GetDiagnostics      (DiagnosticsSnapshot & snapshot) const override;

    //  An image's file name and its size in blocks, or "Empty".
    static std::string  FormatMedia (const BlockDeviceMedia & media);

private:
    void  AddHardDisks  (DiagnosticsSnapshot & snapshot) const;
    void  AddFloppies35 (DiagnosticsSnapshot & snapshot) const;

    const MachineRefs  & m_refs;
    Kind                 m_kind;
};
