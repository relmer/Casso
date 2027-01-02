#include "Pch.h"

#include "Core/StateReader.h"
#include "Core/StateWriter.h"
#include "Devices/Floppy35/SmartPortHost.h"





////////////////////////////////////////////////////////////////////////////////
//
//  SmartPortHost
//
////////////////////////////////////////////////////////////////////////////////

SmartPortHost::SmartPortHost()
{
    m_iwm.AttachDrive (0, &m_bus);
    m_iwm.AttachDrive (1, &m_bus);
}





////////////////////////////////////////////////////////////////////////////////
//
//  Access
//
////////////////////////////////////////////////////////////////////////////////

Byte SmartPortHost::Access (int offset, bool isWrite, Byte value)
{
    uint64_t  nowNs = m_clock.GetNowNs();



    CatchUp();

    return m_iwm.Access (offset, isWrite, value, nowNs);
}





////////////////////////////////////////////////////////////////////////////////
//
//  CatchUp
//
//  A reading IWM moves its cells after the drives catch up, as an access
//  moves them, so a turn-off delay ends without an access too.
//
////////////////////////////////////////////////////////////////////////////////

void SmartPortHost::CatchUp (CatchUpKind kind)
{
    uint64_t  nowNs = m_clock.GetNowNs();



    if (m_iwm.IsWriting())
    {
        m_iwm.AdvanceTo (nowNs);
    }

    m_bus.CatchUp (nowNs, kind);

    m_iwm.AdvanceTo (nowNs);
}





////////////////////////////////////////////////////////////////////////////////
//
//  Reset
//
////////////////////////////////////////////////////////////////////////////////

void SmartPortHost::Reset()
{
    m_iwm.Reset();
    m_clock.Restart();
}





////////////////////////////////////////////////////////////////////////////////
//
//  AddDrive
//
////////////////////////////////////////////////////////////////////////////////

void SmartPortHost::AddDrive (std::unique_ptr<UniDisk35Drive> drive)
{
    m_bus.AddDevice (drive.get());
    m_drives.push_back (std::move (drive));
}





////////////////////////////////////////////////////////////////////////////////
//
//  SetFloppy35EventSink
//
////////////////////////////////////////////////////////////////////////////////

void SmartPortHost::SetFloppy35EventSink (IFloppy35EventSink * sink, ObserverSlot slot)
{
    for (auto & drive : m_drives)
    {
        drive->SetFloppy35EventSink (sink, slot);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  SmartPortHost::SaveState
//
////////////////////////////////////////////////////////////////////////////////

HRESULT SmartPortHost::SaveState (StateWriter & writer) const
{
    HRESULT  hr = S_OK;



    m_clock.SaveState (writer);
    m_iwm.SaveState   (writer, m_clock.GetLastNs());
    m_bus.SaveState   (writer);

    writer.WriteUInt32 (static_cast<uint32_t> (m_drives.size()));

    for (const std::unique_ptr<UniDisk35Drive> & drive : m_drives)
    {
        hr = drive->SaveState (writer, m_clock.GetLastNs());
        CHR (hr);
    }

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  SmartPortHost::LoadState
//
////////////////////////////////////////////////////////////////////////////////

HRESULT SmartPortHost::LoadState (StateReader & reader)
{
    HRESULT   hr          = S_OK;
    bool      isSameCount = false;
    uint32_t  driveCount  = 0;



    m_clock.LoadState (reader);

    hr = m_iwm.LoadState (reader, m_clock.GetLastNs());
    CHR (hr);

    hr = m_bus.LoadState (reader);
    CHR (hr);

    reader.ReadUInt32 (driveCount);
    isSameCount = driveCount == m_drives.size();
    CBREx (isSameCount, HRESULT_FROM_WIN32 (ERROR_INVALID_DATA));

    for (std::unique_ptr<UniDisk35Drive> & drive : m_drives)
    {
        hr = drive->LoadState (reader, m_clock.GetLastNs());
        CHR (hr);
    }

    hr = reader.GetResult();

Error:
    return hr;
}
