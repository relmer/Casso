#include "Pch.h"

#include "CassoLink/Diagnostics/DiagnosticStore.h"
#include "Core/JsonParser.h"
#include "Core/JsonWriter.h"
#include "Core/TextEncoding.h"

using JsonFields = std::vector<std::pair<std::string, JsonValue>>;





////////////////////////////////////////////////////////////////////////////////
//
//  DiagnosticStore::DiagnosticStore
//
//  root is the profile folder. It must exist.
//
////////////////////////////////////////////////////////////////////////////////

DiagnosticStore::DiagnosticStore (IFileSystem & fs, const std::wstring & root) :
    m_fs   (fs),
    m_root (root)
{
}





////////////////////////////////////////////////////////////////////////////////
//
//  DiagnosticStore::GetDriveKindName
//
//  The text in the saved files. Null for a value that is not an enumerator.
//
////////////////////////////////////////////////////////////////////////////////

const char * DiagnosticStore::GetDriveKindName (DriveKind kind)
{
    const char *  name = nullptr;



    switch (kind)
    {
        case DriveKind::DiskII:     name = "diskII";     break;
        case DriveKind::Apple525:   name = "apple525";   break;
        case DriveKind::BuiltIn525: name = "builtIn525"; break;
        case DriveKind::Unidisk35:  name = "unidisk35";  break;
        case DriveKind::Apple35:    name = "apple35";    break;
    }

    return name;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DiagnosticStore::GetPositionKindName
//
////////////////////////////////////////////////////////////////////////////////

const char * DiagnosticStore::GetPositionKindName (DrivePositionKind kind)
{
    const char *  name = nullptr;



    switch (kind)
    {
        case DrivePositionKind::BuiltIn:  name = "builtIn";  break;
        case DrivePositionKind::External: name = "external"; break;
        case DrivePositionKind::Slot:     name = "slot";     break;
    }

    return name;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DiagnosticStore::GetRunKindName
//
////////////////////////////////////////////////////////////////////////////////

const char * DiagnosticStore::GetRunKindName (DiagnosticRunKind kind)
{
    const char *  name = nullptr;



    switch (kind)
    {
        case DiagnosticRunKind::Test:  name = "test";  break;
        case DiagnosticRunKind::Suite: name = "suite"; break;
        case DiagnosticRunKind::Quick: name = "quick"; break;
    }

    return name;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DiagnosticStore::TryParseDriveKind
//
////////////////////////////////////////////////////////////////////////////////

bool DiagnosticStore::TryParseDriveKind (const std::string & name, DriveKind & outKind)
{
    static constexpr DriveKind  kKinds[] = { DriveKind::DiskII, DriveKind::Apple525, DriveKind::BuiltIn525, DriveKind::Unidisk35, DriveKind::Apple35 };
    bool                        found    = false;



    for (DriveKind kind : kKinds)
    {
        if (!found && name == GetDriveKindName (kind))
        {
            outKind = kind;
            found   = true;
        }
    }

    return found;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DiagnosticStore::TryParsePositionKind
//
////////////////////////////////////////////////////////////////////////////////

bool DiagnosticStore::TryParsePositionKind (const std::string & name, DrivePositionKind & outKind)
{
    static constexpr DrivePositionKind  kKinds[] = { DrivePositionKind::BuiltIn, DrivePositionKind::External, DrivePositionKind::Slot };
    bool                                found    = false;



    for (DrivePositionKind kind : kKinds)
    {
        if (!found && name == GetPositionKindName (kind))
        {
            outKind = kind;
            found   = true;
        }
    }

    return found;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DiagnosticStore::TryParseRunKind
//
////////////////////////////////////////////////////////////////////////////////

bool DiagnosticStore::TryParseRunKind (const std::string & name, DiagnosticRunKind & outKind)
{
    static constexpr DiagnosticRunKind  kKinds[] = { DiagnosticRunKind::Test, DiagnosticRunKind::Suite, DiagnosticRunKind::Quick };
    bool                                found    = false;



    for (DiagnosticRunKind kind : kKinds)
    {
        if (!found && name == GetRunKindName (kind))
        {
            outKind = kind;
            found   = true;
        }
    }

    return found;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DiagnosticStore::ToJson (Computer)
//
////////////////////////////////////////////////////////////////////////////////

JsonValue DiagnosticStore::ToJson (const Computer & computer)
{
    JsonFields  fields;



    fields.emplace_back ("id",             JsonValue (computer.id));
    fields.emplace_back ("label",          JsonValue (computer.label));
    fields.emplace_back ("model",          JsonValue (computer.model));
    fields.emplace_back ("lastConnection", JsonValue (computer.lastConnection));
    fields.emplace_back ("lastSeen",       JsonValue (computer.lastSeen));

    if (computer.isEmulated.has_value())
    {
        fields.emplace_back ("emulated", JsonValue (*computer.isEmulated));
    }

    return JsonValue (std::move (fields));
}





////////////////////////////////////////////////////////////////////////////////
//
//  DiagnosticStore::ToJson (DrivePosition)
//
////////////////////////////////////////////////////////////////////////////////

JsonValue DiagnosticStore::ToJson (const DrivePosition & position)
{
    JsonFields  fields;



    fields.emplace_back ("kind",       JsonValue (std::string (GetPositionKindName (position.kind))));
    fields.emplace_back ("slot",       JsonValue (static_cast<double> (position.slot)));
    fields.emplace_back ("drive",      JsonValue (static_cast<double> (position.driveNumber)));
    fields.emplace_back ("controller", JsonValue (std::string (DriveUnderTest::GetControllerName (position.controller))));

    return JsonValue (std::move (fields));
}





////////////////////////////////////////////////////////////////////////////////
//
//  DiagnosticStore::ToJson (Drive)
//
//  The position is saved for an attached drive only. isDetected is not saved.
//
////////////////////////////////////////////////////////////////////////////////

JsonValue DiagnosticStore::ToJson (const Drive & drive)
{
    JsonFields  fields;
    bool        isAttached = !drive.computerId.empty();



    fields.emplace_back ("id",         JsonValue (drive.id));
    fields.emplace_back ("label",      JsonValue (drive.label));
    fields.emplace_back ("kind",       JsonValue (std::string (GetDriveKindName (drive.kind))));
    fields.emplace_back ("builtIn",    JsonValue (drive.isBuiltIn));
    fields.emplace_back ("computerId", JsonValue (drive.computerId));

    if (drive.isEmulated.has_value())
    {
        fields.emplace_back ("emulated", JsonValue (*drive.isEmulated));
    }

    if (isAttached)
    {
        fields.emplace_back ("position", ToJson (drive.position));
    }

    return JsonValue (std::move (fields));
}





////////////////////////////////////////////////////////////////////////////////
//
//  DiagnosticStore::ToJson (TestDisk)
//
////////////////////////////////////////////////////////////////////////////////

JsonValue DiagnosticStore::ToJson (const TestDisk & disk)
{
    JsonFields              fields;
    std::vector<JsonValue>  ids;



    fields.emplace_back ("id",        JsonValue (disk.id));
    fields.emplace_back ("label",     JsonValue (disk.label));
    fields.emplace_back ("reference", JsonValue (disk.isReference));

    if (disk.side == DiskSide::B)
    {
        fields.emplace_back ("side", JsonValue (std::string (kSideB)));
    }

    if (!disk.otherSideId.empty())
    {
        fields.emplace_back ("otherSide", JsonValue (disk.otherSideId));
    }

    if (disk.isByName)
    {
        fields.emplace_back ("byName", JsonValue (true));
    }

    for (const std::string & id : disk.writtenIds)
    {
        ids.push_back (JsonValue (id));
    }

    if (!ids.empty())
    {
        fields.emplace_back ("writtenIds", JsonValue (std::move (ids)));
    }

    return JsonValue (std::move (fields));
}





////////////////////////////////////////////////////////////////////////////////
//
//  DiagnosticStore::IsDiskId
//
//  True for 32 hex digits.
//
////////////////////////////////////////////////////////////////////////////////

bool DiagnosticStore::IsDiskId (const std::string & id)
{
    bool  hasLength = id.size() == TestDisk::kIdHexLength;
    bool  isHex     = std::all_of (id.begin(), id.end(), [] (char ch) { return std::isxdigit (static_cast<unsigned char> (ch)) != 0; });



    return hasLength && isHex;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DiagnosticStore::ParseComputer
//
//  ERROR_INVALID_DATA, not asserting, for a missing or empty field: the file
//  is outside the program's control.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT DiagnosticStore::ParseComputer (const JsonValue & json, Computer & outComputer)
{
    HRESULT   hr         = S_OK;
    Computer  parsed;
    bool      hasId      = false;
    bool      hasLabel   = false;
    bool      hasModel   = false;
    bool      idNotEmpty = false;
    bool      isEmulated = false;



    hasId    = json.HasString ("id",    parsed.id);
    hasLabel = json.HasString ("label", parsed.label);
    hasModel = json.HasString ("model", parsed.model);
    CBREx (hasId,    kBadFile);
    CBREx (hasLabel, kBadFile);
    CBREx (hasModel, kBadFile);

    idNotEmpty = !parsed.id.empty();
    CBREx (idNotEmpty, kBadFile);

    json.HasString ("lastConnection", parsed.lastConnection);
    json.HasString ("lastSeen",       parsed.lastSeen);

    if (json.HasBool ("emulated", isEmulated))
    {
        parsed.isEmulated = isEmulated;
    }

    outComputer = std::move (parsed);

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DiagnosticStore::ParsePosition
//
////////////////////////////////////////////////////////////////////////////////

HRESULT DiagnosticStore::ParsePosition (const JsonValue & json, DrivePosition & outPosition)
{
    static constexpr int  kMaxByte       = 255;
    HRESULT               hr             = S_OK;
    DrivePosition         parsed;
    std::string           kindName;
    std::string           controllerName;
    int                   slot           = 0;
    int                   driveNumber    = 0;
    bool                  hasKind        = false;
    bool                  hasSlot        = false;
    bool                  hasDrive       = false;
    bool                  hasController  = false;
    bool                  slotInRange    = false;
    bool                  driveInRange   = false;



    hasKind       = json.HasString ("kind", kindName) && TryParsePositionKind (kindName, parsed.kind);
    hasSlot       = json.HasInt    ("slot",  slot);
    hasDrive      = json.HasInt    ("drive", driveNumber);
    hasController = json.HasString ("controller", controllerName) && DriveUnderTest::TryParseController (controllerName, parsed.controller);
    CBREx (hasKind,       kBadFile);
    CBREx (hasSlot,       kBadFile);
    CBREx (hasDrive,      kBadFile);
    CBREx (hasController, kBadFile);

    slotInRange  = slot >= 0 && slot <= kMaxByte;
    driveInRange = driveNumber >= 0 && driveNumber <= kMaxByte;
    CBREx (slotInRange,  kBadFile);
    CBREx (driveInRange, kBadFile);

    parsed.slot        = static_cast<Byte> (slot);
    parsed.driveNumber = static_cast<Byte> (driveNumber);
    outPosition        = parsed;

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DiagnosticStore::ParseDrive
//
//  A drive with a computer must have a position.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT DiagnosticStore::ParseDrive (const JsonValue & json, Drive & outDrive)
{
    HRESULT            hr           = S_OK;
    Drive              parsed;
    const JsonValue  * positionJson = nullptr;
    std::string        kindName;
    bool               hasId        = false;
    bool               hasLabel     = false;
    bool               hasKind      = false;
    bool               hasBuiltIn   = false;
    bool               isEmulated   = false;
    bool               idNotEmpty   = false;
    bool               isAttached   = false;
    bool               hasPosition  = false;



    hasId      = json.HasString ("id",    parsed.id);
    hasLabel   = json.HasString ("label", parsed.label);
    hasKind    = json.HasString ("kind",  kindName) && TryParseDriveKind (kindName, parsed.kind);
    hasBuiltIn = json.HasBool   ("builtIn", parsed.isBuiltIn);
    CBREx (hasId,      kBadFile);
    CBREx (hasLabel,   kBadFile);
    CBREx (hasKind,    kBadFile);
    CBREx (hasBuiltIn, kBadFile);

    idNotEmpty = !parsed.id.empty();
    CBREx (idNotEmpty, kBadFile);

    json.HasString ("computerId", parsed.computerId);

    if (json.HasBool ("emulated", isEmulated))
    {
        parsed.isEmulated = isEmulated;
    }

    isAttached = !parsed.computerId.empty();

    if (isAttached)
    {
        hasPosition = json.HasObject ("position", positionJson);
        CBREx (hasPosition, kBadFile);

        hr = ParsePosition (*positionJson, parsed.position);
        CHR (hr);
    }

    outDrive = std::move (parsed);

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DiagnosticStore::ParseDisk
//
////////////////////////////////////////////////////////////////////////////////

HRESULT DiagnosticStore::ParseDisk (const JsonValue & json, TestDisk & outDisk)
{
    HRESULT            hr           = S_OK;
    TestDisk           parsed;
    const JsonValue  * idsJson      = nullptr;
    std::string        side;
    bool               hasId        = false;
    bool               hasLabel     = false;
    bool               hasReference = false;
    bool               hasIds       = false;
    bool               idIsValid    = false;



    hasId        = json.HasString ("id",        parsed.id);
    hasLabel     = json.HasString ("label",     parsed.label);
    hasReference = json.HasBool   ("reference", parsed.isReference);
    CBREx (hasId,        kBadFile);
    CBREx (hasLabel,     kBadFile);
    CBREx (hasReference, kBadFile);

    idIsValid = IsDiskId (parsed.id);
    CBREx (idIsValid, kBadFile);

    json.HasString ("side",      side);
    json.HasString ("otherSide", parsed.otherSideId);
    json.HasBool   ("byName",    parsed.isByName);

    parsed.side = (side == kSideB) ? DiskSide::B : DiskSide::A;
    hasIds      = json.HasArray ("writtenIds", idsJson);

    for (size_t index = 0; hasIds && index < idsJson->GetArraySize(); index++)
    {
        const JsonValue  & each = idsJson->GetArrayElement (index);

        if (each.GetType() == JsonType::String && IsDiskId (each.GetString()))
        {
            parsed.writtenIds.push_back (each.GetString());
        }
    }

    outDisk = std::move (parsed);

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DiagnosticStore::ToCatalogText
//
////////////////////////////////////////////////////////////////////////////////

HRESULT DiagnosticStore::ToCatalogText (const DiagnosticCatalogData & catalog, std::string & outText)
{
    HRESULT                 hr = S_OK;
    JsonFields              fields;
    std::vector<JsonValue>  computers;
    std::vector<JsonValue>  drives;
    std::vector<JsonValue>  disks;
    JsonWriter::Options     options;
    std::string             text;



    for (const Computer & computer : catalog.computers)
    {
        computers.push_back (ToJson (computer));
    }

    for (const Drive & drive : catalog.drives)
    {
        drives.push_back (ToJson (drive));
    }

    for (const TestDisk & disk : catalog.disks)
    {
        disks.push_back (ToJson (disk));
    }

    fields.emplace_back ("version",   JsonValue (static_cast<double> (kVersion)));
    fields.emplace_back ("nextId",    JsonValue (static_cast<double> (catalog.nextId)));
    fields.emplace_back ("computers", JsonValue (std::move (computers)));
    fields.emplace_back ("drives",    JsonValue (std::move (drives)));
    fields.emplace_back ("disks",     JsonValue (std::move (disks)));

    if (catalog.diskOrder == DiskOrder::Name)
    {
        fields.emplace_back ("diskOrder", JsonValue (std::string (kOrderByName)));
    }

    hr = JsonWriter::Write (JsonValue (std::move (fields)), options, text);
    CHR (hr);

    outText = std::move (text);

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DiagnosticStore::FromCatalogText
//
//  Replaces outCatalog only when the whole text is valid. A file that does
//  not parse or has a value out of range fails with ERROR_INVALID_DATA and
//  does not assert.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT DiagnosticStore::FromCatalogText (const std::string & text, DiagnosticCatalogData & outCatalog)
{
    HRESULT                  hr             = S_OK;
    JsonValue                root;
    JsonParseError           parseError;
    DiagnosticCatalogData    parsed;
    std::string              order;
    const JsonValue        * computersJson  = nullptr;
    const JsonValue        * drivesJson     = nullptr;
    const JsonValue        * disksJson      = nullptr;
    int                      version        = 0;
    bool                     parseOk        = false;
    bool                     isObject       = false;
    bool                     hasVersion     = false;
    bool                     versionMatches = false;
    bool                     hasNextId      = false;
    bool                     hasComputers   = false;
    bool                     hasDrives      = false;
    bool                     hasDisks       = false;



    hr      = JsonParser::Parse (text, root, parseError);
    parseOk = hr == S_OK;
    CBREx (parseOk, kBadFile);

    isObject = root.GetType() == JsonType::Object;
    CBREx (isObject, kBadFile);

    hasVersion = root.HasInt ("version", version);
    CBREx (hasVersion, kBadFile);

    versionMatches = version == kVersion;
    CBREx (versionMatches, kBadFile);

    hasNextId    = root.HasInt   ("nextId", parsed.nextId);
    hasComputers = root.HasArray ("computers", computersJson);
    hasDrives    = root.HasArray ("drives",    drivesJson);
    hasDisks     = root.HasArray ("disks",     disksJson);
    CBREx (hasNextId,    kBadFile);
    CBREx (hasComputers, kBadFile);
    CBREx (hasDrives,    kBadFile);
    CBREx (hasDisks,     kBadFile);

    for (size_t i = 0; i < computersJson->GetArraySize(); i++)
    {
        Computer  computer;



        hr = ParseComputer (computersJson->GetArrayElement (i), computer);
        CHR (hr);

        parsed.computers.push_back (std::move (computer));
    }

    for (size_t i = 0; i < drivesJson->GetArraySize(); i++)
    {
        Drive  drive;



        hr = ParseDrive (drivesJson->GetArrayElement (i), drive);
        CHR (hr);

        parsed.drives.push_back (std::move (drive));
    }

    for (size_t i = 0; i < disksJson->GetArraySize(); i++)
    {
        TestDisk  disk;



        hr = ParseDisk (disksJson->GetArrayElement (i), disk);
        CHR (hr);

        parsed.disks.push_back (std::move (disk));
    }

    RepairSides (parsed);

    if (root.HasString ("diskOrder", order) && order == kOrderByName)
    {
        parsed.diskOrder = DiskOrder::Name;
    }

    outCatalog = std::move (parsed);

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DiagnosticStore::ToRunText
//
//  Each report is embedded as the JSON object DiagnosticReport::ToText
//  writes. Fails with E_INVALIDARG for a run whose timestamp or reports do
//  not validate.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT DiagnosticStore::ToRunText (const DiagnosticRun & run, std::string & outText)
{
    HRESULT                 hr          = S_OK;
    JsonFields              fields;
    std::vector<JsonValue>  reports;
    JsonWriter::Options     options;
    std::string             text;
    bool                    timestampOk = DiagnosticReport::IsValidTimestamp (run.timestamp);



    CBREx (timestampOk, E_INVALIDARG);

    for (const DiagnosticReport & report : run.reports)
    {
        std::string     reportText;
        JsonValue       reportJson;
        JsonParseError  parseError;



        hr = report.ToText (reportText);
        CHR (hr);

        hr = JsonParser::Parse (reportText, reportJson, parseError);
        CHR (hr);

        reports.push_back (std::move (reportJson));
    }

    fields.emplace_back ("version",    JsonValue (static_cast<double> (kVersion)));
    fields.emplace_back ("id",         JsonValue (run.id));
    fields.emplace_back ("kind",       JsonValue (std::string (GetRunKindName (run.kind))));
    fields.emplace_back ("timestamp",  JsonValue (run.timestamp));
    fields.emplace_back ("computerId", JsonValue (run.computerId));
    fields.emplace_back ("driveId",    JsonValue (run.driveId));
    fields.emplace_back ("diskId",     JsonValue (run.diskId));
    fields.emplace_back ("diskPicked", JsonValue (run.isDiskPicked));
    fields.emplace_back ("imagePath",  JsonValue (run.imagePath));
    fields.emplace_back ("status",     JsonValue (static_cast<double> (run.status)));
    fields.emplace_back ("reports",    JsonValue (std::move (reports)));

    hr = JsonWriter::Write (JsonValue (std::move (fields)), options, text);
    CHR (hr);

    outText = std::move (text);

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DiagnosticStore::FromRunText
//
//  Replaces outRun only when the whole text is valid. Text that does not
//  parse fails with ERROR_INVALID_DATA.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT DiagnosticStore::FromRunText (const std::string & text, DiagnosticRun & outRun)
{
    HRESULT              hr             = S_OK;
    JsonValue            root;
    JsonParseError       parseError;
    JsonWriter::Options  options;
    DiagnosticRun        parsed;
    const JsonValue    * reportsJson    = nullptr;
    std::string          kindName;
    int                  version        = 0;
    int                  statusValue    = 0;
    bool                 parseOk        = false;
    bool                 isObject       = false;
    bool                 hasVersion     = false;
    bool                 versionMatches = false;
    bool                 hasId          = false;
    bool                 hasKind        = false;
    bool                 hasTimestamp   = false;
    bool                 hasComputerId  = false;
    bool                 hasDriveId     = false;
    bool                 hasStatus      = false;
    bool                 hasReports     = false;
    bool                 statusKnown    = false;
    bool                 timestampOk    = false;



    hr      = JsonParser::Parse (text, root, parseError);
    parseOk = hr == S_OK;
    CBREx (parseOk, kBadFile);

    isObject = root.GetType() == JsonType::Object;
    CBREx (isObject, kBadFile);

    hasVersion = root.HasInt ("version", version);
    CBREx (hasVersion, kBadFile);

    versionMatches = version == kVersion;
    CBREx (versionMatches, kBadFile);

    hasId         = root.HasString ("id", parsed.id);
    hasKind       = root.HasString ("kind", kindName) && TryParseRunKind (kindName, parsed.kind);
    hasTimestamp  = root.HasString ("timestamp",  parsed.timestamp);
    hasComputerId = root.HasString ("computerId", parsed.computerId);
    hasDriveId    = root.HasString ("driveId",    parsed.driveId);
    hasStatus     = root.HasInt    ("status",     statusValue);
    hasReports    = root.HasArray  ("reports",    reportsJson);
    CBREx (hasId,         kBadFile);
    CBREx (hasKind,       kBadFile);
    CBREx (hasTimestamp,  kBadFile);
    CBREx (hasComputerId, kBadFile);
    CBREx (hasDriveId,    kBadFile);
    CBREx (hasStatus,     kBadFile);
    CBREx (hasReports,    kBadFile);

    root.HasString ("diskId",     parsed.diskId);
    root.HasBool   ("diskPicked", parsed.isDiskPicked);
    root.HasString ("imagePath",  parsed.imagePath);

    statusKnown = statusValue >= 0 && statusValue <= static_cast<int> (DiagnosticStatus::Failed);
    timestampOk = DiagnosticReport::IsValidTimestamp (parsed.timestamp);
    CBREx (statusKnown, kBadFile);
    CBREx (timestampOk, kBadFile);

    parsed.status = static_cast<DiagnosticStatus> (statusValue);

    for (size_t i = 0; i < reportsJson->GetArraySize(); i++)
    {
        DiagnosticReport  report;
        std::string       reportText;



        hr = JsonWriter::Write (reportsJson->GetArrayElement (i), options, reportText);
        CHR (hr);

        hr = report.FromText (reportText);
        CHR (hr);

        parsed.reports.push_back (std::move (report));
    }

    outRun = std::move (parsed);

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DiagnosticStore::RepairSides
//
//  A side whose other side isn't in the catalog, or isn't paired with it, is a
//  disk with one side.
//
////////////////////////////////////////////////////////////////////////////////

void DiagnosticStore::RepairSides (DiagnosticCatalogData & catalog)
{
    for (TestDisk & disk : catalog.disks)
    {
        auto  other = std::find_if (catalog.disks.begin(), catalog.disks.end(), [&disk] (const TestDisk & each)
        {
            return each.id == disk.otherSideId && each.otherSideId == disk.id && each.side != disk.side;
        });



        if (other == catalog.disks.end())
        {
            disk.otherSideId.clear();
        }
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  DiagnosticStore::GetDiagnosticsPath
//
////////////////////////////////////////////////////////////////////////////////

std::wstring DiagnosticStore::GetDiagnosticsPath() const
{
    return m_root + L"/Diagnostics";
}





////////////////////////////////////////////////////////////////////////////////
//
//  DiagnosticStore::GetCatalogPath
//
////////////////////////////////////////////////////////////////////////////////

std::wstring DiagnosticStore::GetCatalogPath() const
{
    return GetDiagnosticsPath() + L"/Catalog.json";
}





////////////////////////////////////////////////////////////////////////////////
//
//  DiagnosticStore::GetRunsPath
//
////////////////////////////////////////////////////////////////////////////////

std::wstring DiagnosticStore::GetRunsPath() const
{
    return GetDiagnosticsPath() + L"/Runs";
}





////////////////////////////////////////////////////////////////////////////////
//
//  DiagnosticStore::GetDriveRunsPath
//
////////////////////////////////////////////////////////////////////////////////

std::wstring DiagnosticStore::GetDriveRunsPath (const std::string & driveId) const
{
    return GetRunsPath() + L"/" + TextEncoding::Utf8ToWide (driveId);
}





////////////////////////////////////////////////////////////////////////////////
//
//  DiagnosticStore::GetRunFileName
//
//  <digits of the timestamp>-<run id>.cassodiag, so a folder listing sorts by
//  date.
//
////////////////////////////////////////////////////////////////////////////////

std::wstring DiagnosticStore::GetRunFileName (const DiagnosticRun & run) const
{
    std::string  name;



    for (char ch : run.timestamp)
    {
        if (ch >= '0' && ch <= '9')
        {
            name.push_back (ch);
        }
    }

    name += "-" + run.id + DiagnosticReport::kExtension;

    return TextEncoding::Utf8ToWide (name);
}





////////////////////////////////////////////////////////////////////////////////
//
//  DiagnosticStore::MakeRunsFolder
//
////////////////////////////////////////////////////////////////////////////////

HRESULT DiagnosticStore::MakeRunsFolder (const std::string & driveId)
{
    HRESULT  hr = S_OK;



    hr = m_fs.MakeDirectory (GetDiagnosticsPath());
    CHR (hr);

    hr = m_fs.MakeDirectory (GetRunsPath());
    CHR (hr);

    hr = m_fs.MakeDirectory (GetDriveRunsPath (driveId));
    CHR (hr);

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DiagnosticStore::TakeId
//
////////////////////////////////////////////////////////////////////////////////

std::string DiagnosticStore::TakeId (DiagnosticCatalogData & catalog, const char * prefix)
{
    std::string  id = prefix + std::to_string (catalog.nextId);



    catalog.nextId++;

    return id;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DiagnosticStore::Load
//
//  A missing Catalog.json is an empty catalog. One that does not parse fails
//  with ERROR_INVALID_DATA, and the catalog in memory is not replaced.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT DiagnosticStore::Load()
{
    HRESULT                hr            = S_OK;
    DiagnosticCatalogData  parsed;
    std::string            text;
    bool                   catalogExists = m_fs.Exists (GetCatalogPath());



    if (catalogExists)
    {
        hr = m_fs.ReadAllText (GetCatalogPath(), text);
        CHR (hr);

        hr = FromCatalogText (text, parsed);
        CHR (hr);
    }

    m_catalog = std::move (parsed);

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DiagnosticStore::Save
//
////////////////////////////////////////////////////////////////////////////////

HRESULT DiagnosticStore::Save()
{
    HRESULT      hr = S_OK;
    std::string  text;



    BAIL_OUT_IF (m_isExample, S_OK);

    hr = ToCatalogText (m_catalog, text);
    CHR (hr);

    hr = m_fs.MakeDirectory (GetDiagnosticsPath());
    CHR (hr);

    hr = m_fs.WriteAllText (GetCatalogPath(), text);
    CHR (hr);

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DiagnosticStore::FindComputer
//
//  Null for an id that is not in the catalog. The pointer is valid until the
//  next add or delete.
//
////////////////////////////////////////////////////////////////////////////////

Computer * DiagnosticStore::FindComputer (const std::string & id)
{
    auto  it = std::find_if (m_catalog.computers.begin(), m_catalog.computers.end(), [&id] (const Computer & each) { return each.id == id; });



    return it == m_catalog.computers.end() ? nullptr : &*it;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DiagnosticStore::FindDrive
//
////////////////////////////////////////////////////////////////////////////////

Drive * DiagnosticStore::FindDrive (const std::string & id)
{
    auto  it = std::find_if (m_catalog.drives.begin(), m_catalog.drives.end(), [&id] (const Drive & each) { return each.id == id; });



    return it == m_catalog.drives.end() ? nullptr : &*it;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DiagnosticStore::FindDisk
//
////////////////////////////////////////////////////////////////////////////////

TestDisk * DiagnosticStore::FindDisk (const std::string & id)
{
    auto  it = std::find_if (m_catalog.disks.begin(), m_catalog.disks.end(), [&id] (const TestDisk & each)
    {
        return each.id == id || std::find (each.writtenIds.begin(), each.writtenIds.end(), id) != each.writtenIds.end();
    });



    return it == m_catalog.disks.end() ? nullptr : &*it;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DiagnosticStore::AddComputer
//
//  Returns the new computer's id.
//
////////////////////////////////////////////////////////////////////////////////

std::string DiagnosticStore::AddComputer (const std::string & label, const std::string & model)
{
    Computer  computer;



    computer.id    = TakeId (m_catalog, "c");
    computer.label = label;
    computer.model = model;

    m_catalog.computers.push_back (computer);

    return computer.id;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DiagnosticStore::RenameComputer
//
////////////////////////////////////////////////////////////////////////////////

HRESULT DiagnosticStore::RenameComputer (const std::string & id, const std::string & label)
{
    HRESULT     hr       = S_OK;
    Computer  * computer = FindComputer (id);
    bool        isFound  = computer != nullptr;



    CBREx (isFound, kNotFound);

    computer->label = label;

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DiagnosticStore::DeleteComputer
//
//  The computer's built-in drives are deleted with their runs. Its other
//  drives become not attached.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT DiagnosticStore::DeleteComputer (const std::string & id)
{
    HRESULT                   hr       = S_OK;
    Computer                * computer = FindComputer (id);
    bool                      isFound  = computer != nullptr;
    std::vector<std::string>  builtIn;



    CBREx (isFound, kNotFound);

    for (Drive & drive : m_catalog.drives)
    {
        if (drive.computerId != id)
        {
            continue;
        }

        if (drive.isBuiltIn)
        {
            builtIn.push_back (drive.id);
        }
        else
        {
            drive.computerId.clear();
            drive.position   = DrivePosition();
            drive.isDetected = false;
        }
    }

    for (const std::string & driveId : builtIn)
    {
        hr = DeleteDrive (driveId);
        CHR (hr);
    }

    std::erase_if (m_catalog.computers, [&id] (const Computer & each) { return each.id == id; });

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DiagnosticStore::AddDrive
//
//  A new drive is not attached. Returns its id.
//
////////////////////////////////////////////////////////////////////////////////

std::string DiagnosticStore::AddDrive (const std::string & label, DriveKind kind, bool isBuiltIn)
{
    Drive  drive;



    drive.id        = TakeId (m_catalog, "d");
    drive.label     = label;
    drive.kind      = kind;
    drive.isBuiltIn = isBuiltIn;

    m_catalog.drives.push_back (drive);

    return drive.id;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DiagnosticStore::RenameDrive
//
////////////////////////////////////////////////////////////////////////////////

HRESULT DiagnosticStore::RenameDrive (const std::string & id, const std::string & label)
{
    HRESULT  hr      = S_OK;
    Drive  * drive   = FindDrive (id);
    bool     isFound = drive != nullptr;



    CBREx (isFound, kNotFound);

    drive->label = label;

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DiagnosticStore::DeleteDriveRuns
//
//  Deletes every file in the drive's runs folder.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT DiagnosticStore::DeleteDriveRuns (const std::string & driveId)
{
    HRESULT                    hr           = S_OK;
    std::wstring               folder       = GetDriveRunsPath (driveId);
    std::vector<std::wstring>  fileNames;
    bool                       folderExists = m_fs.DirectoryExists (folder);



    BAIL_OUT_IF (m_isExample, S_OK);

    if (folderExists)
    {
        hr = m_fs.EnumerateFiles (folder, fileNames);
        CHR (hr);

        for (const std::wstring & fileName : fileNames)
        {
            hr = m_fs.Delete (folder + L"/" + fileName);
            CHR (hr);
        }
    }

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DiagnosticStore::DeleteDrive
//
//  Deletes the drive and its runs.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT DiagnosticStore::DeleteDrive (const std::string & id)
{
    HRESULT  hr      = S_OK;
    Drive  * drive   = FindDrive (id);
    bool     isFound = drive != nullptr;



    CBREx (isFound, kNotFound);

    hr = DeleteDriveRuns (id);
    CHR (hr);

    std::erase_if (m_catalog.drives, [&id] (const Drive & each) { return each.id == id; });

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DiagnosticStore::AddDisk
//
//  id is 32 hex digits. Fails with E_INVALIDARG for any other id and with
//  ERROR_ALREADY_EXISTS for one that is in the catalog.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT DiagnosticStore::AddDisk (const std::string & id, const std::string & label, bool isReference)
{
    HRESULT   hr        = S_OK;
    TestDisk  disk;
    bool      idIsValid = IsDiskId (id);
    bool      isNew     = FindDisk (id) == nullptr;



    CBREx (idIsValid, E_INVALIDARG);
    CBREx (isNew,     HRESULT_FROM_WIN32 (ERROR_ALREADY_EXISTS));

    disk.id          = id;
    disk.label       = label;
    disk.isReference = isReference;

    m_catalog.disks.push_back (disk);

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DiagnosticStore::AddDiskByName
//
////////////////////////////////////////////////////////////////////////////////

HRESULT DiagnosticStore::AddDiskByName (const std::string & id, const std::string & label, DiskSide side)
{
    HRESULT  hr = S_OK;



    hr = AddDisk (id, label, false);
    CHR (hr);

    m_catalog.disks.back().isByName = true;
    m_catalog.disks.back().side     = side;

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DiagnosticStore::AddOtherSide
//
//  ERROR_ALREADY_EXISTS for a disk that has both sides.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT DiagnosticStore::AddOtherSide (const std::string & diskId, const std::string & id)
{
    HRESULT     hr      = S_OK;
    TestDisk  * disk    = FindDisk (diskId);
    bool        isFound = disk != nullptr;
    bool        isOne   = isFound && disk->otherSideId.empty();
    TestDisk    first;



    CBREx (isFound, kNotFound);
    CBREx (isOne,   HRESULT_FROM_WIN32 (ERROR_ALREADY_EXISTS));

    first = *disk;

    hr = AddDiskByName (id, first.label, (first.side == DiskSide::A) ? DiskSide::B : DiskSide::A);
    CHR (hr);

    m_catalog.disks.back().otherSideId = first.id;

    FindDisk (first.id)->otherSideId = id;

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DiagnosticStore::SetDiskWritten
//
////////////////////////////////////////////////////////////////////////////////

HRESULT DiagnosticStore::SetDiskWritten (const std::string & id)
{
    HRESULT     hr      = S_OK;
    TestDisk  * disk    = FindDisk (id);
    bool        isFound = disk != nullptr;



    CBREx (isFound, kNotFound);

    disk->isByName = false;

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DiagnosticStore::MergeDisk
//
//  When `intoId` has only one side, the other side of the removed entry becomes
//  its other side if the sides fit. Otherwise that side is a separate disk. A
//  side that had the removed entry's label gets the label of `intoId`.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT DiagnosticStore::MergeDisk (const std::string & fromId, const std::string & intoId)
{
    HRESULT     hr      = S_OK;
    TestDisk  * from    = FindDisk (fromId);
    TestDisk  * into    = FindDisk (intoId);
    TestDisk  * other   = nullptr;
    TestDisk    removed;
    bool        isFound = from != nullptr && into != nullptr;
    bool        isTwo   = isFound && from != into;



    CBREx (isFound, kNotFound);
    CBREx (isTwo,   kNotValid);

    removed = *from;
    other   = removed.otherSideId.empty() ? nullptr : FindDisk (removed.otherSideId);

    into->writtenIds.push_back (removed.id);
    into->writtenIds.insert    (into->writtenIds.end(), removed.writtenIds.begin(), removed.writtenIds.end());

    into->isByName    = into->isByName    && removed.isByName;
    into->isReference = into->isReference || removed.isReference;

    if (other == into)
    {
        into->otherSideId.clear();
    }
    else if (other != nullptr)
    {
        other->otherSideId.clear();

        if (into->otherSideId.empty() && other->side != into->side)
        {
            other->otherSideId = into->id;
            other->label       = (other->label == removed.label) ? into->label : other->label;
            into->otherSideId  = other->id;
        }
    }

    std::erase_if (m_catalog.disks, [&removed] (const TestDisk & each) { return each.id == removed.id; });

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DiagnosticStore::RenameDisk
//
////////////////////////////////////////////////////////////////////////////////

HRESULT DiagnosticStore::RenameDisk (const std::string & id, const std::string & label)
{
    HRESULT     hr      = S_OK;
    TestDisk  * disk    = FindDisk (id);
    bool        isFound = disk != nullptr;



    CBREx (isFound, kNotFound);

    disk->label = label;

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DiagnosticStore::SetReferenceDisk
//
////////////////////////////////////////////////////////////////////////////////

HRESULT DiagnosticStore::SetReferenceDisk (const std::string & id, bool isReference)
{
    HRESULT     hr      = S_OK;
    TestDisk  * disk    = FindDisk (id);
    bool        isFound = disk != nullptr;



    CBREx (isFound, kNotFound);

    for (TestDisk & each : m_catalog.disks)
    {
        each.isReference = each.isReference && !isReference;
    }

    disk->isReference = isReference;

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DiagnosticStore::SwapSides
//
////////////////////////////////////////////////////////////////////////////////

HRESULT DiagnosticStore::SwapSides (const std::string & id)
{
    HRESULT     hr      = S_OK;
    TestDisk  * disk    = FindDisk (id);
    TestDisk  * other   = nullptr;
    bool        isFound = disk != nullptr;



    CBREx (isFound, kNotFound);

    other = disk->otherSideId.empty() ? nullptr : FindDisk (disk->otherSideId);

    disk->side = (disk->side == DiskSide::A) ? DiskSide::B : DiskSide::A;

    if (other != nullptr)
    {
        other->side = (disk->side == DiskSide::A) ? DiskSide::B : DiskSide::A;
    }

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DiagnosticStore::DeleteDisk
//
//  Both sides are removed from the catalog. Saved runs are not changed.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT DiagnosticStore::DeleteDisk (const std::string & id)
{
    HRESULT     hr      = S_OK;
    TestDisk  * disk    = FindDisk (id);
    TestDisk    removed;
    bool        isFound = disk != nullptr;



    CBREx (isFound, kNotFound);

    removed = *disk;

    std::erase_if (m_catalog.disks, [&removed] (const TestDisk & each) { return each.id == removed.id || each.id == removed.otherSideId; });

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DiagnosticStore::SaveRun
//
//  Writes the run's file under its drive's folder. A run with no id gets
//  one. Fails with E_INVALIDARG for a run whose drive is not in the catalog.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT DiagnosticStore::SaveRun (DiagnosticRun & run)
{
    HRESULT      hr         = S_OK;
    std::string  text;
    bool         driveKnown = FindDrive (run.driveId) != nullptr;
    bool         needsId    = run.id.empty();



    BAIL_OUT_IF (m_isExample, S_OK);
    CBREx (driveKnown, E_INVALIDARG);

    if (needsId)
    {
        run.id = TakeId (m_catalog, "r");
    }

    hr = ToRunText (run, text);
    CHR (hr);

    hr = MakeRunsFolder (run.driveId);
    CHR (hr);

    hr = m_fs.WriteAllText (GetDriveRunsPath (run.driveId) + L"/" + GetRunFileName (run), text);
    CHR (hr);

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DiagnosticStore::ListRuns
//
//  The drive's runs, newest first. outUnreadable is the number of files in
//  the folder that did not load, so a damaged file does not hide the rest.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT DiagnosticStore::ListRuns (const std::string & driveId, std::vector<DiagnosticRun> & outRuns, size_t & outUnreadable)
{
    static constexpr std::wstring_view  kExtension = L".cassodiag";
    HRESULT                     hr           = S_OK;
    std::wstring                folder       = GetDriveRunsPath (driveId);
    std::vector<std::wstring>   fileNames;
    std::vector<DiagnosticRun>  runs;
    size_t                      unreadable   = 0;
    bool                        folderExists = !m_isExample && m_fs.DirectoryExists (folder);



    if (m_isExample)
    {
        std::ranges::copy_if (m_exampleRuns, std::back_inserter (runs), [&driveId] (const DiagnosticRun & run) { return run.driveId == driveId; });
    }

    if (folderExists)
    {
        hr = m_fs.EnumerateFiles (folder, fileNames);
        CHR (hr);

        for (const std::wstring & fileName : fileNames)
        {
            std::string    text;
            DiagnosticRun  run;
            HRESULT        loadHr    = S_OK;
            bool           isRunFile = fileName.size() >= kExtension.size() && fileName.compare (fileName.size() - kExtension.size(), kExtension.size(), kExtension) == 0;



            if (!isRunFile)
            {
                continue;
            }

            loadHr = m_fs.ReadAllText (folder + L"/" + fileName, text);

            if (SUCCEEDED (loadHr))
            {
                loadHr = FromRunText (text, run);
            }

            if (SUCCEEDED (loadHr))
            {
                const TestDisk  * disk = FindDisk (run.diskId);

                run.diskId = (disk != nullptr) ? disk->id : run.diskId;
                runs.push_back (std::move (run));
            }
            else
            {
                unreadable++;
            }
        }
    }

    SortNewestFirst (runs);

    outRuns       = std::move (runs);
    outUnreadable = unreadable;

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DiagnosticStore::FindRunFile
//
//  ERROR_NOT_FOUND when the drive's folder has no file for the run.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT DiagnosticStore::FindRunFile (const std::string & driveId, const std::string & runId, std::wstring & outPath)
{
    HRESULT                    hr      = S_OK;
    std::wstring               folder  = GetDriveRunsPath (driveId);
    std::wstring               suffix  = TextEncoding::Utf8ToWide ("-" + runId + DiagnosticReport::kExtension);
    std::vector<std::wstring>  fileNames;
    bool                       isFound = false;



    hr = m_fs.EnumerateFiles (folder, fileNames);
    CHR (hr);

    for (const std::wstring & fileName : fileNames)
    {
        bool  matches = fileName.size() > suffix.size() && fileName.compare (fileName.size() - suffix.size(), suffix.size(), suffix) == 0;



        if (matches && !isFound)
        {
            outPath = folder + L"/" + fileName;
            isFound = true;
        }
    }

    CBREx (isFound, kNotFound);

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DiagnosticStore::SortNewestFirst
//
////////////////////////////////////////////////////////////////////////////////

void DiagnosticStore::SortNewestFirst (std::vector<DiagnosticRun> & ioRuns)
{
    std::ranges::sort (ioRuns, [] (const DiagnosticRun & a, const DiagnosticRun & b)
    {
        return a.timestamp != b.timestamp ? a.timestamp > b.timestamp : a.id > b.id;
    });
}





////////////////////////////////////////////////////////////////////////////////
//
//  DiagnosticStore::StartExample
//
//  Does nothing during an example, so the saved catalog isn't lost.
//
////////////////////////////////////////////////////////////////////////////////

void DiagnosticStore::StartExample (DiagnosticCatalogData catalog, std::vector<DiagnosticRun> runs)
{
    if (!m_isExample)
    {
        m_isExample    = true;
        m_savedCatalog = std::exchange (m_catalog, std::move (catalog));
        m_exampleRuns  = std::move (runs);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  DiagnosticStore::EndExample
//
////////////////////////////////////////////////////////////////////////////////

void DiagnosticStore::EndExample()
{
    if (m_isExample)
    {
        m_isExample = false;
        m_catalog   = std::exchange (m_savedCatalog, DiagnosticCatalogData());
        m_exampleRuns.clear();
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  DiagnosticStore::DeleteRun
//
//  Deletes the run's file. ERROR_NOT_FOUND for a drive or run that does not
//  exist.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT DiagnosticStore::DeleteRun (const std::string & driveId, const std::string & runId)
{
    HRESULT       hr         = S_OK;
    std::wstring  path;
    bool          driveKnown = FindDrive (driveId) != nullptr;



    BAIL_OUT_IF (m_isExample, S_OK);
    CBREx (driveKnown, kNotFound);

    hr = FindRunFile (driveId, runId, path);
    CHR (hr);

    hr = m_fs.Delete (path);
    CHR (hr);

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DiagnosticStore::MoveRun
//
//  The run is written under its new drive before the old file is deleted. When
//  the old file can't be deleted, the new one is removed, so the run isn't
//  under both. ERROR_NOT_FOUND for a drive or run that does not exist.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT DiagnosticStore::MoveRun (const std::string & driveId, const std::string & runId, const std::string & toDriveId)
{
    HRESULT        hr          = S_OK;
    HRESULT        deleteHr    = S_OK;
    std::wstring   path;
    std::string    text;
    DiagnosticRun  run;
    bool           drivesKnown = FindDrive (driveId) != nullptr && FindDrive (toDriveId) != nullptr;
    bool           isOther     = driveId != toDriveId;



    BAIL_OUT_IF (m_isExample, S_OK);
    CBREx (drivesKnown, kNotFound);
    CBREx (isOther,     E_INVALIDARG);

    hr = FindRunFile (driveId, runId, path);
    CHR (hr);

    hr = m_fs.ReadAllText (path, text);
    CHR (hr);

    hr = FromRunText (text, run);
    CHR (hr);

    run.driveId = toDriveId;

    hr = SaveRun (run);
    CHR (hr);

    deleteHr = m_fs.Delete (path);

    if (FAILED (deleteHr))
    {
        hr = DeleteRun (toDriveId, runId);
        IGNORE_RETURN_VALUE (hr, S_OK);
    }

    hr = deleteHr;
    CHR (hr);

Error:
    return hr;
}
