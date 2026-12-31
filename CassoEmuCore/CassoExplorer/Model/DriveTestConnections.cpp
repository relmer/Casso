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
//  saved when anything changed. A change in the text displayed for an
//  attached connection is reported as a change, and does not save the store.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT DriveTestConnections::Sync (const std::vector<DriveTestLinkInfo> & links, const std::string & now, bool & outChanged)
{
    HRESULT                    hr        = S_OK;
    std::set<std::string>      present;
    std::vector<std::string>   gone;
    bool                       isChanged = false;
    bool                       isTextNew = false;
    std::string                text;



    outChanged = false;

    for (const DriveTestLinkInfo & info : links)
    {
        auto  found = m_active.find (info.link);



        text      = info.displayText.empty() ? info.link : info.displayText;
        isTextNew = isTextNew || (found != m_active.end() && GetLinkText (info.link) != text);

        m_linkText[info.link] = text;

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

    outChanged = isChanged || isTextNew;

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
        computerId = FindFreeComputer (info.model, info.isEmulated, info.link);

        if (computerId.empty())
        {
            computerId = DriveAssignment::CreateComputer (m_store, info.model, info.model, info.positions);
        }
    }

    hr = DriveAssignment::UseComputer (m_store, computerId, now, info.positions, result);
    CHR (hr);

    DriveAssignment::SetEmulated (m_store, computerId, info.isEmulated);

    m_active[info.link] = Active { computerId, info.model, info.positions, info.isEmulated };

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

    DriveAssignment::SetEmulated (m_store, computerId, active.isEmulated);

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
//  DriveTestConnections::UpdateDetected
//
////////////////////////////////////////////////////////////////////////////////

void DriveTestConnections::UpdateDetected()
{
    for (const auto & [link, active] : m_active)
    {
        for (Drive & drive : m_store.GetCatalog().drives)
        {
            if (drive.computerId == active.computerId)
            {
                drive.isDetected = std::any_of (active.positions.begin(), active.positions.end(),
                                                [&drive] (const DetectedPosition & each) { return DriveAssignment::IsSamePlace (each.position, drive.position); });
            }
        }
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveTestConnections::StartExample
//
////////////////////////////////////////////////////////////////////////////////

void DriveTestConnections::StartExample()
{
    m_savedActive   = std::exchange (m_active,   {});
    m_savedLinkText = std::exchange (m_linkText, {});
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveTestConnections::EndExample
//
////////////////////////////////////////////////////////////////////////////////

void DriveTestConnections::EndExample()
{
    m_active   = std::exchange (m_savedActive,   {});
    m_linkText = std::exchange (m_savedLinkText, {});
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveTestConnections::FindFreeComputer
//
//  The id of the computer of the model that connected last, that no
//  connection but `exceptLink` has, and that isn't known to be the other
//  kind, emulated or real; empty for none.
//
////////////////////////////////////////////////////////////////////////////////

std::string DriveTestConnections::FindFreeComputer (const std::string & model, bool isEmulated, const std::string & exceptLink) const
{
    std::vector<std::string>  ids      = DriveAssignment::GetComputersOfModel (m_store.GetCatalog(), model);
    std::string               holder;
    const Computer          * computer = nullptr;
    bool                      isKind   = false;



    for (const std::string & id : ids)
    {
        holder   = FindLinkOfComputer (id);
        computer = m_store.FindComputer (id);
        isKind   = computer != nullptr && (!computer->isEmulated.has_value() || *computer->isEmulated == isEmulated);

        if (isKind && (holder.empty() || holder == exceptLink))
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
//  DriveTestConnections::GetLinksByComputer
//
////////////////////////////////////////////////////////////////////////////////

std::map<std::string, std::string> DriveTestConnections::GetLinksByComputer() const
{
    std::map<std::string, std::string>  links;



    for (const auto & [link, active] : m_active)
    {
        links[active.computerId] = link;
    }

    return links;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveTestConnections::GetLinkText
//
////////////////////////////////////////////////////////////////////////////////

std::string DriveTestConnections::GetLinkText (const std::string & link) const
{
    auto  found = m_linkText.find (link);



    return found != m_linkText.end() ? found->second : link;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveTestConnections::FindLinkTextOfComputer
//
////////////////////////////////////////////////////////////////////////////////

std::string DriveTestConnections::FindLinkTextOfComputer (const std::string & computerId) const
{
    std::string  link = FindLinkOfComputer (computerId);



    return link.empty() ? link : GetLinkText (link);
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveTestConnections::GetLinkTextsByComputer
//
////////////////////////////////////////////////////////////////////////////////

std::map<std::string, std::string> DriveTestConnections::GetLinkTextsByComputer() const
{
    std::map<std::string, std::string>  texts;



    for (const auto & [link, active] : m_active)
    {
        texts[active.computerId] = GetLinkText (link);
    }

    return texts;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveTestConnections::GetShortLinkText
//
//  The first COM port in the name, then a port number that ends the name
//  after "port " or a colon, and otherwise the name.
//
////////////////////////////////////////////////////////////////////////////////

std::string DriveTestConnections::GetShortLinkText (const std::string & link)
{
    static constexpr const char  * kComPrefix  = "COM";
    static constexpr const char  * kPortPrefix = " port ";
    static constexpr const char    kColon      = ':';
    std::string                    text        = link;
    size_t                         at          = link.find (kComPrefix);
    size_t                         end         = at;
    size_t                         portAt      = link.rfind (kPortPrefix);
    size_t                         colonAt     = link.rfind (kColon);
    size_t                         numberAt    = std::string::npos;
    std::string                    number;



    if (at != std::string::npos)
    {
        end = at + strlen (kComPrefix);

        while (end < link.size() && std::isdigit ((unsigned char) link[end]))
        {
            end++;
        }
    }

    numberAt = (portAt != std::string::npos) ? portAt + strlen (kPortPrefix) : (colonAt != std::string::npos) ? colonAt + 1 : std::string::npos;
    number   = (numberAt != std::string::npos) ? link.substr (numberAt) : std::string();

    if (at != std::string::npos && end > at + strlen (kComPrefix))
    {
        text = link.substr (at, end - at);
    }
    else if (!number.empty() && std::all_of (number.begin(), number.end(), [] (char ch) { return std::isdigit ((unsigned char) ch) != 0; }))
    {
        text = "port " + number;
    }

    return text;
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
//  DriveTestConnections::GetSlotNumber
//
////////////////////////////////////////////////////////////////////////////////

Byte DriveTestConnections::GetSlotNumber (const DrivePosition & position)
{
    return (position.kind == DrivePositionKind::Slot) ? position.slot : kDiskSlot;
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





