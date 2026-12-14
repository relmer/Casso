#include "Pch.h"

#include "CassoExplorer/Model/DriveTestConnections.h"
#include "CassoLink/Diagnostics/DiagnosticStore.h"





////////////////////////////////////////////////////////////////////////////////
//
//  DriveTestConnections::DriveTestConnections
//
////////////////////////////////////////////////////////////////////////////////

DriveTestConnections::DriveTestConnections (DiagnosticStore & store)
    : m_store (store)
{
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveTestConnections::Sync
//
//  Each ready connection is attached when it is new or its model or drives
//  changed. A connection that is gone or not ready is detached. The store is
//  saved when anything changed.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT DriveTestConnections::Sync (const std::vector<DriveTestLinkInfo> & links, const std::string & now, bool & outChanged)
{
    HRESULT                    hr        = S_OK;
    std::set<std::string>      present;
    std::vector<std::string>   gone;
    bool                       isChanged = false;



    outChanged = false;

    for (const DriveTestLinkInfo & info : links)
    {
        auto  found = m_active.find (info.link);



        if (!info.isReady || info.model.empty())
        {
            continue;
        }

        present.insert (info.link);

        if (found != m_active.end() && found->second.model == info.model && IsSamePositions (found->second.positions, info.positions))
        {
            continue;
        }

        hr = Attach (info, now);
        CHR (hr);

        isChanged = true;
    }

    for (const auto & [link, active] : m_active)
    {
        if (!present.contains (link))
        {
            gone.push_back (link);
        }
    }

    for (const std::string & link : gone)
    {
        Detach (link, now);

        isChanged = true;
    }

    if (isChanged)
    {
        hr = m_store.Save();
        CHR (hr);
    }

    outChanged = isChanged;

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveTestConnections::Attach
//
//  A connection already matched to a computer of its model stays on it, and
//  one that is new takes the computer of its model that connected last and
//  that no other connection has, or a new computer.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT DriveTestConnections::Attach (const DriveTestLinkInfo & info, const std::string & now)
{
    HRESULT           hr         = S_OK;
    auto              found      = m_active.find (info.link);
    bool              isSame     = found != m_active.end() && found->second.model == info.model;
    std::string       computerId;
    ConnectionResult  result;



    if (found != m_active.end() && !isSame)
    {
        Detach (info.link, now);
    }

    if (isSame)
    {
        computerId = found->second.computerId;
    }
    else
    {
        computerId = FindFreeComputer (info.model, info.link);

        if (computerId.empty())
        {
            computerId = DriveAssignment::CreateComputer (m_store, info.model, info.model, info.positions);
        }
    }

    hr = DriveAssignment::UseComputer (m_store, computerId, now, info.positions, result);
    CHR (hr);

    m_active[info.link] = Active { computerId, info.model, info.positions };

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveTestConnections::Detach
//
//  The computer's drives are not detected, and it was last seen now.
//
////////////////////////////////////////////////////////////////////////////////

void DriveTestConnections::Detach (const std::string & link, const std::string & now)
{
    auto        found    = m_active.find (link);
    Computer  * computer = nullptr;



    if (found == m_active.end())
    {
        return;
    }

    for (Drive & drive : m_store.GetCatalog().drives)
    {
        if (drive.computerId == found->second.computerId)
        {
            drive.isDetected = false;
        }
    }

    computer = m_store.FindComputer (found->second.computerId);

    if (computer != nullptr)
    {
        computer->lastSeen = now;
    }

    m_active.erase (found);
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveTestConnections::UseComputer
//
//  The connection goes to another known computer. Its old computer is left
//  not connected. Fails when the connection is not attached, or another
//  connection has the computer.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT DriveTestConnections::UseComputer (const std::string & link, const std::string & computerId, const std::string & now)
{
    constexpr HRESULT             kNotAttached = HRESULT_FROM_WIN32 (ERROR_NOT_FOUND);
    constexpr HRESULT             kInUse       = HRESULT_FROM_WIN32 (ERROR_ALREADY_EXISTS);
    HRESULT                       hr           = S_OK;
    auto                          found        = m_active.find (link);
    bool                          isAttached   = found != m_active.end();
    std::string                   holder       = FindLinkOfComputer (computerId);
    bool                          isFree       = holder.empty() || holder == link;
    Active                        active;
    ConnectionResult              result;



    CBREx (isAttached, kNotAttached);
    CBREx (isFree,     kInUse);

    active = found->second;

    if (active.computerId != computerId)
    {
        Detach (link, now);
    }

    hr = DriveAssignment::UseComputer (m_store, computerId, now, active.positions, result);
    CHR (hr);

    active.computerId = computerId;
    m_active[link]    = active;

    hr = m_store.Save();
    CHR (hr);

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveTestConnections::CreateComputer
//
//  A new computer of the connection's model, with its built-in drives, takes
//  the connection.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT DriveTestConnections::CreateComputer (const std::string & link, const std::string & now, std::string & outComputerId)
{
    constexpr HRESULT  kNotAttached = HRESULT_FROM_WIN32 (ERROR_NOT_FOUND);
    HRESULT            hr           = S_OK;
    auto               found        = m_active.find (link);
    bool               isAttached   = found != m_active.end();
    std::string        computerId;



    CBREx (isAttached, kNotAttached);

    computerId = DriveAssignment::CreateComputer (m_store, found->second.model, found->second.model, found->second.positions);

    hr = UseComputer (link, computerId, now);
    CHR (hr);

    outComputerId = computerId;

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveTestConnections::FindFreeComputer
//
//  The id of the computer of the model that connected last and that no
//  connection but `exceptLink` has; empty for none.
//
////////////////////////////////////////////////////////////////////////////////

std::string DriveTestConnections::FindFreeComputer (const std::string & model, const std::string & exceptLink) const
{
    std::vector<std::string>  ids    = DriveAssignment::GetComputersOfModel (m_store.GetCatalog(), model);
    std::string               holder;



    for (const std::string & id : ids)
    {
        holder = FindLinkOfComputer (id);

        if (holder.empty() || holder == exceptLink)
        {
            return id;
        }
    }

    return std::string();
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveTestConnections::GetConnectedComputerIds
//
////////////////////////////////////////////////////////////////////////////////

std::set<std::string> DriveTestConnections::GetConnectedComputerIds() const
{
    std::set<std::string>  ids;



    for (const auto & [link, active] : m_active)
    {
        ids.insert (active.computerId);
    }

    return ids;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveTestConnections::FindLinkOfComputer
//
//  The name of the connection that has the computer; empty for none.
//
////////////////////////////////////////////////////////////////////////////////

std::string DriveTestConnections::FindLinkOfComputer (const std::string & computerId) const
{
    for (const auto & [link, active] : m_active)
    {
        if (active.computerId == computerId)
        {
            return link;
        }
    }

    return std::string();
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveTestConnections::FindComputerOfLink
//
////////////////////////////////////////////////////////////////////////////////

std::string DriveTestConnections::FindComputerOfLink (const std::string & link) const
{
    auto  found = m_active.find (link);



    return (found != m_active.end()) ? found->second.computerId : std::string();
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveTestConnections::GetPositionsOfComputer
//
//  The positions the computer's connection reported; none when it is not
//  connected.
//
////////////////////////////////////////////////////////////////////////////////

std::vector<DetectedPosition> DriveTestConnections::GetPositionsOfComputer (const std::string & computerId) const
{
    for (const auto & [link, active] : m_active)
    {
        if (active.computerId == computerId)
        {
            return active.positions;
        }
    }

    return std::vector<DetectedPosition>();
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveTestConnections::GetDetectedPositions
//
////////////////////////////////////////////////////////////////////////////////

std::vector<DetectedPosition> DriveTestConnections::GetDetectedPositions (const std::string & model, DriveController controller, Byte driveMap)
{
    static constexpr const char *  kIIcPrefix = "Apple //c";
    bool                           isIIc      = model.starts_with (kIIcPrefix);
    std::vector<DetectedPosition>  positions;



    for (Byte drive : { kFirstDrive, kSecondDrive })
    {
        Byte              bit = (drive == kFirstDrive) ? kFirstDriveBit : kSecondDriveBit;
        DetectedPosition  detected;



        if ((driveMap & bit) == 0)
        {
            continue;
        }

        detected.position.controller = controller;

        if (isIIc)
        {
            detected.position.kind = (drive == kFirstDrive) ? DrivePositionKind::BuiltIn : DrivePositionKind::External;
            detected.kind          = (drive == kFirstDrive) ? DriveKind::BuiltIn525 : DriveKind::Apple525;
        }
        else
        {
            detected.position.kind        = DrivePositionKind::Slot;
            detected.position.slot        = kDiskSlot;
            detected.position.driveNumber = drive;
            detected.kind                 = (controller == DriveController::DiskII) ? DriveKind::DiskII : DriveKind::Apple525;
        }

        positions.push_back (detected);
    }

    return positions;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveTestConnections::GetDriveNumber
//
////////////////////////////////////////////////////////////////////////////////

int DriveTestConnections::GetDriveNumber (const DrivePosition & position)
{
    int  number = position.driveNumber;



    switch (position.kind)
    {
        case DrivePositionKind::BuiltIn:  number = kFirstDrive;  break;
        case DrivePositionKind::External: number = kSecondDrive; break;
        case DrivePositionKind::Slot:     break;
    }

    return number;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveTestConnections::IsSamePositions
//
////////////////////////////////////////////////////////////////////////////////

bool DriveTestConnections::IsSamePositions (const std::vector<DetectedPosition> & a, const std::vector<DetectedPosition> & b)
{
    bool  isSame = a.size() == b.size();



    for (size_t index = 0; isSame && index < a.size(); index++)
    {
        isSame = DriveAssignment::IsSamePlace (a[index].position, b[index].position) &&
                 a[index].position.controller == b[index].position.controller &&
                 a[index].kind == b[index].kind;
    }

    return isSame;
}





