#include "Pch.h"

#include "Core/StateReader.h"
#include "Core/StateWriter.h"
#include "Machines/Apple2/Common/Disk2NibbleRecord.h"





////////////////////////////////////////////////////////////////////////////////
//
//  Disk2NibbleRecord::Clear
//
////////////////////////////////////////////////////////////////////////////////

void Disk2NibbleRecord::Clear()
{
    m_entries        = {};
    m_count          = 0;
    m_pendingNewDisk = 0;
    m_lastAssembled  = {};
}





////////////////////////////////////////////////////////////////////////////////
//
//  Disk2NibbleRecord::SaveState
//
//  The count, the drives whose disk changed since their last entry, each
//  drive's count of assembled nibbles at its last read, then the entries in
//  the ring, oldest first. A version 1 section has the counts of two drives.
//  It is written while drives 3 and 4 have no count and no pending disk
//  change, so a machine with two drives saves the same bytes.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT Disk2NibbleRecord::SaveState (StateWriter & writer) const
{
    HRESULT   hr          = S_OK;
    uint64_t  index       = 0;
    int       drive       = 0;
    int       drives      = kDriveCount;
    bool      isTwoDrives = false;



    isTwoDrives = (m_pendingNewDisk & ~0x03) == 0 && m_lastAssembled[2] == 0 && m_lastAssembled[3] == 0;
    drives      = isTwoDrives ? kTwoDriveCount : kDriveCount;

    writer.BeginSection (kStateTag, isTwoDrives ? kTwoDriveVersion : kStateVersion);

    writer.WriteUInt64 (m_count);
    writer.WriteByte   (m_pendingNewDisk);

    for (drive = 0; drive < drives; drive++)
    {
        writer.WriteUInt64 (m_lastAssembled[(size_t) drive]);
    }

    for (index = m_count - GetSize(); index < m_count; index++)
    {
        const Entry  & entry = GetEntry (index);



        writer.WriteByte (entry.nibble);
        writer.WriteByte (entry.flags);
        writer.WriteWord (entry.address);
    }

    hr = writer.EndSection();
    CHR (hr);

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  Disk2NibbleRecord::LoadState
//
////////////////////////////////////////////////////////////////////////////////

HRESULT Disk2NibbleRecord::LoadState (StateReader & reader)
{
    constexpr Byte      kDriveBits           = 0x0F;
    HRESULT             hr                   = S_OK;
    uint16_t            version              = 0;
    Disk2NibbleRecord   loaded;
    uint64_t            index                = 0;
    int                 drive                = 0;
    int                 drives               = 0;



    hr = reader.BeginSection (kStateTag, kStateVersion, version);
    CHR (hr);

    reader.ReadUInt64 (loaded.m_count);
    reader.ReadByte   (loaded.m_pendingNewDisk);
    drives = (version > kTwoDriveVersion) ? kDriveCount : kTwoDriveCount;

    for (drive = 0; drive < drives; drive++)
    {
        reader.ReadUInt64 (loaded.m_lastAssembled[(size_t) drive]);
    }

    for (index = loaded.m_count - loaded.GetSize(); index < loaded.m_count; index++)
    {
        Entry  & entry = loaded.m_entries[index % kCapacity];



        reader.ReadByte (entry.nibble);
        reader.ReadByte (entry.flags);
        reader.ReadWord (entry.address);
    }

    hr = reader.EndSection();
    CHR (hr);

    CBREx ((loaded.m_pendingNewDisk & ~kDriveBits) == 0, HRESULT_FROM_WIN32 (ERROR_INVALID_DATA));

    *this = loaded;

Error:
    return hr;
}
