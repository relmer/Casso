#include "Pch.h"

#include "CassoExplorer/Model/CassoLinkConnections.h"
#include "CassoLink/CassoLinkSession.h"
#include "Core/TextEncoding.h"





////////////////////////////////////////////////////////////////////////////////
//
//  CassoLinkConnections::ProbeDrives
//
////////////////////////////////////////////////////////////////////////////////

void CassoLinkConnections::ProbeDrives()
{
    std::lock_guard<std::mutex>  lock (m_lock);



    for (const std::unique_ptr<Link> & link : m_started)
    {
        LinkState  state       = link->session->GetState();
        uint32_t   connections = link->session->GetConnectionCount();
        Byte       map         = link->session->GetDriveMap();
        bool       connected   = state == LinkState::Ready || state == LinkState::Busy;
        bool       again       = connected && connections != link->connections;

        //  A link connected again drops the reads that finished before:
        //  they may have failed with the line, and the Apple's disks may
        //  have changed while it was gone. A drive read then has its volume
        //  again, for its row and Write image's confirmation. The count
        //  changes even when the line dropped and connected between calls.
        if (again)
        {
            link->connections = connections;

            std::erase_if (link->requests, [] (const auto & request)
            {
                LinkOperationState  done = request.second->state;

                return done != LinkOperationState::Queued && done != LinkOperationState::Running;
            });
        }

        //  Reads blocked while a Full Send ran are made again once it ends.
        if (!link->session->IsFullSendRunning())
        {
            std::erase_if (link->requests, [] (const auto & request) { return request.second->isBlocked; });
        }

        if (!connected)
        {
            continue;
        }

        for (int drive = 1; drive <= CassoLinkSessionTypes::kDriveCount; drive++)
        {
            std::string  key = MakeKey (drive, std::string(), false);

            if ((map & (1 << (drive - 1))) != 0 && link->requests.find (key) == link->requests.end())
            {
                link->requests[key] = link->session->Enumerate (drive, FilePath());
            }
        }

        ProbeBlockDevices (*link);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoLinkConnections::ProbeBlockDevices
//
//  The Apple's block devices are listed once a connection, after the
//  drives' catalogs, and each one's catalog is read once it is listed.
//
////////////////////////////////////////////////////////////////////////////////

void CassoLinkConnections::ProbeBlockDevices (Link & link)
{
    HRESULT                            hr     = S_OK;
    auto                               listed = link.requests.find (s_kBlockListKey);
    std::vector<CassoLinkBlockDevice>  devices;
    size_t                             count  = 0;



    if (listed == link.requests.end())
    {
        link.requests[s_kBlockListKey] = link.session->ListBlockDevices();
        return;
    }

    BAIL_OUT_IF (listed->second->state != LinkOperationState::Done, S_OK);

    devices = link.session->GetBlockDevices();
    count   = devices.size();

    //  A Sider's partitions are read when one is opened: a DOS 3.3, CP/M or
    //  Pascal volume's catalog reads the whole volume.
    for (size_t each = 0; each < count; each++)
    {
        int          drive = CassoLinkBlockDevices::kFirstDrive + (int) each;
        std::string  key   = MakeKey (drive, std::string(), false);

        if (!devices[each].isWholeDrive && link.requests.find (key) == link.requests.end())
        {
            link.requests[key] = link.session->Enumerate (drive, FilePath());
        }
    }

Error:
    IGNORE_RETURN_VALUE (hr, S_OK);
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoLinkConnections::GetBlockDevices
//
////////////////////////////////////////////////////////////////////////////////

std::vector<CassoLinkBlockDevice> CassoLinkConnections::GetBlockDevices (const std::string & name) const
{
    //  FindLink locks m_lock, which isn't recursive.
    const Link  * link = FindLink (name);



    return (link != nullptr && link->session != nullptr) ? link->session->GetBlockDevices() : std::vector<CassoLinkBlockDevice>();
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoLinkConnections::AddBlockDevices
//
//  A row for each block device listed, with its volume from its catalog
//  once read, or from block 2 as the list found it.
//
////////////////////////////////////////////////////////////////////////////////

void CassoLinkConnections::AddBlockDevices (const Link & link, LinkTreeEntry & ioEntry)
{
    std::vector<CassoLinkBlockDevice>  devices = link.session->GetBlockDevices();



    for (size_t each = 0; each < devices.size(); each++)
    {
        LinkTreeEntry::Drive  row;
        int                   drive   = CassoLinkBlockDevices::kFirstDrive + (int) each;
        auto                  catalog = link.requests.find (MakeKey (drive, std::string(), false));

        row.slot          = devices[each].slot;
        row.drive         = drive;
        row.isBlockDevice = true;
        row.isSmartPort   = devices[each].isSmartPort;
        row.unit          = devices[each].unit;
        row.kind          = devices[each].kind;
        row.blocks        = devices[each].blocks;
        row.volume        = devices[each].volume.empty() ? std::wstring() : L"/" + TextEncoding::NarrowToWide (devices[each].volume);
        row.device        = TextEncoding::NarrowToWide (devices[each].device);
        row.isWholeDrive  = devices[each].isWholeDrive;
        row.partition     = devices[each].partition;

        row.empty = catalog != link.requests.end() && catalog->second->state == LinkOperationState::Failed
                    && catalog->second->result == HRESULT_FROM_WIN32 (ERROR_NOT_READY);

        //  A disk changed since the list was made has no volume, or another
        //  one, so a catalog read since replaces the list's volume.
        if (catalog != link.requests.end() && catalog->second->state == LinkOperationState::Failed)
        {
            row.volume.clear();
        }

        if (catalog != link.requests.end() && catalog->second->state == LinkOperationState::Done)
        {
            row.volume = catalog->second->listing.volumeName.empty() ? std::wstring() : L"/" + TextEncoding::NarrowToWide (catalog->second->listing.volumeName);

            for (const FileEntry & file : catalog->second->listing.entries)
            {
                if (file.isDirectory)
                {
                    row.folders.push_back (TextEncoding::NarrowToWide (file.name));
                }
            }
        }

        ioEntry.drives.push_back (row);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoLinkConnections::MarkInternalDrive
//
//  The drive built into the Apple: a //c's 5.25-inch drive, S6,D1, and a
//  //c Plus's 3.5-inch drive, its SmartPort's first unit.
//
////////////////////////////////////////////////////////////////////////////////

void CassoLinkConnections::MarkInternalDrive (LinkTreeEntry & ioEntry)
{
    static constexpr int  kDiskSlot      = 6;
    static constexpr int  kSmartPortSlot = 5;
    bool                  isPlus         = ioEntry.model.starts_with (L"Apple //c Plus");
    bool                  isC            = !isPlus && ioEntry.model.starts_with (L"Apple //c");



    for (LinkTreeEntry::Drive & drive : ioEntry.drives)
    {
        drive.isInternal = (isC && !drive.isBlockDevice && drive.slot == kDiskSlot && drive.drive == 1)
                        || (isPlus && drive.isBlockDevice && drive.isSmartPort && drive.slot == kSmartPortSlot && drive.unit == 1);
    }
}
