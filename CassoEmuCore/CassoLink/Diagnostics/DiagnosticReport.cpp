#include "Pch.h"

#include "CassoLink/Diagnostics/DiagnosticReport.h"
#include "Core/JsonParser.h"
#include "Core/JsonWriter.h"
#include "Core/TextEncoding.h"





////////////////////////////////////////////////////////////////////////////////
//
//  DriveUnderTest::Validate
//
//  E_INVALIDARG, asserting, for a slot or drive outside the Apple's range or
//  a controller or type that is not an enumerator. A caller that passes one
//  has a bug.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT DriveUnderTest::Validate() const
{
    HRESULT  hr              = S_OK;
    bool     slotInRange     = slot  >= kMinSlot  && slot  <= kMaxSlot;
    bool     driveInRange    = drive >= kMinDrive && drive <= kMaxDrive;
    bool     controllerKnown = controller == DriveController::DiskII || controller == DriveController::Iwm;
    bool     mediumKnown     = medium == DriveMedium::Disk525;



    CBRAEx (slotInRange,     E_INVALIDARG);
    CBRAEx (driveInRange,    E_INVALIDARG);
    CBRAEx (controllerKnown, E_INVALIDARG);
    CBRAEx (mediumKnown,       E_INVALIDARG);

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveUnderTest::GetControllerName
//
//  The text in a saved report. Null for a value that is not an enumerator.
//
////////////////////////////////////////////////////////////////////////////////

const char * DriveUnderTest::GetControllerName (DriveController controller)
{
    const char *  name = nullptr;



    if (controller == DriveController::DiskII)
    {
        name = "diskII";
    }
    else if (controller == DriveController::Iwm)
    {
        name = "iwm";
    }

    return name;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveUnderTest::GetMediumName
//
////////////////////////////////////////////////////////////////////////////////

const char * DriveUnderTest::GetMediumName (DriveMedium medium)
{
    const char *  name = nullptr;



    if (medium == DriveMedium::Disk525)
    {
        name = "5.25";
    }

    return name;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveUnderTest::TryParseController
//
////////////////////////////////////////////////////////////////////////////////

bool DriveUnderTest::TryParseController (const std::string & name, DriveController & outController)
{
    bool  found = true;



    if (name == GetControllerName (DriveController::DiskII))
    {
        outController = DriveController::DiskII;
    }
    else if (name == GetControllerName (DriveController::Iwm))
    {
        outController = DriveController::Iwm;
    }
    else
    {
        found = false;
    }

    return found;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveUnderTest::TryParseMedium
//
////////////////////////////////////////////////////////////////////////////////

bool DriveUnderTest::TryParseMedium (const std::string & name, DriveMedium & outMedium)
{
    bool  found = name == GetMediumName (DriveMedium::Disk525);



    if (found)
    {
        outMedium = DriveMedium::Disk525;
    }

    return found;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DiagnosticReport::IsValidTimestamp
//
//  YYYY-MM-DDTHH:MM:SSZ, digits in the number positions. Field ranges
//  (month 1 to 12 and so on) are not checked.
//
////////////////////////////////////////////////////////////////////////////////

bool DiagnosticReport::IsValidTimestamp (const std::string & text)
{
    static constexpr std::string_view  kPattern = "dddd-dd-ddTdd:dd:ddZ";



    bool  valid = text.size() == kPattern.size();



    for (size_t i = 0; valid && i < kPattern.size(); i++)
    {
        if (kPattern[i] == 'd')
        {
            valid = text[i] >= '0' && text[i] <= '9';
        }
        else
        {
            valid = text[i] == kPattern[i];
        }
    }

    return valid;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DiagnosticReport::Validate
//
//  E_INVALIDARG, asserting, for a report that could not have come from a
//  run: no test id, a malformed timestamp, a status that is not an
//  enumerator, or a drive that fails its own check.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT DiagnosticReport::Validate() const
{
    HRESULT  hr          = S_OK;
    bool     hasTestId   = testId != 0;
    bool     timestampOk = IsValidTimestamp (timestamp);
    bool     statusKnown = static_cast<Byte> (status) <= static_cast<Byte> (DiagnosticStatus::NoDrive);



    CBRAEx (hasTestId,   E_INVALIDARG);
    CBRAEx (timestampOk, E_INVALIDARG);
    CBRAEx (statusKnown, E_INVALIDARG);

    hr = drive.Validate();
    CHR (hr);

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DiagnosticReport::ToHex
//
////////////////////////////////////////////////////////////////////////////////

std::string DiagnosticReport::ToHex (const std::vector<Byte> & bytes)
{
    static constexpr std::string_view  kDigits   = "0123456789abcdef";
    static constexpr int               kNibble   = 4;
    static constexpr Byte              kLowMask  = 0x0F;



    std::string  text;



    text.reserve (bytes.size() * 2);

    for (Byte each : bytes)
    {
        text.push_back (kDigits[each >> kNibble]);
        text.push_back (kDigits[each & kLowMask]);
    }

    return text;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DiagnosticReport::TryFromHex
//
//  False for an odd length or a character that is not a hex digit. Either
//  case is upper or lower.
//
////////////////////////////////////////////////////////////////////////////////

bool DiagnosticReport::TryFromHex (const std::string & text, std::vector<Byte> & outBytes)
{
    static constexpr int  kNibble     = 4;
    static constexpr int  kLetterBase = 10;



    bool               valid = text.size() % 2 == 0;
    std::vector<Byte>  bytes;



    for (size_t i = 0; valid && i < text.size(); i += 2)
    {
        int  pair[2] = { -1, -1 };



        for (size_t half = 0; half < 2; half++)
        {
            char  ch = text[i + half];



            if (ch >= '0' && ch <= '9')
            {
                pair[half] = ch - '0';
            }
            else if (ch >= 'a' && ch <= 'f')
            {
                pair[half] = ch - 'a' + kLetterBase;
            }
            else if (ch >= 'A' && ch <= 'F')
            {
                pair[half] = ch - 'A' + kLetterBase;
            }
        }

        valid = pair[0] >= 0 && pair[1] >= 0;

        if (valid)
        {
            bytes.push_back (static_cast<Byte> ((pair[0] << kNibble) | pair[1]));
        }
    }

    if (valid)
    {
        outBytes = std::move (bytes);
    }

    return valid;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DiagnosticReport::TryGetByte
//
//  False when the key is missing, is not a number, or is outside 0 to 255.
//
////////////////////////////////////////////////////////////////////////////////

bool DiagnosticReport::TryGetByte (const JsonValue & object, const std::string & key, Byte & outValue)
{
    static constexpr int  kMaxByte = 255;



    int   value = 0;
    bool  found = object.HasInt (key, value);



    found = found && value >= 0 && value <= kMaxByte;

    if (found)
    {
        outValue = static_cast<Byte> (value);
    }

    return found;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DiagnosticReport::ToText
//
//  Fails with E_INVALIDARG (asserting) for a report that does not validate.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT DiagnosticReport::ToText (std::string & outText) const
{
    HRESULT                                         hr = S_OK;
    std::vector<std::pair<std::string, JsonValue>>  fields;
    std::vector<std::pair<std::string, JsonValue>>  driveFields;
    JsonWriter::Options                             options;
    std::string                                     text;



    hr = Validate();
    CHR (hr);

    driveFields.emplace_back ("slot",       JsonValue (static_cast<double> (drive.slot)));
    driveFields.emplace_back ("drive",      JsonValue (static_cast<double> (drive.drive)));
    driveFields.emplace_back ("controller", JsonValue (std::string (DriveUnderTest::GetControllerName (drive.controller))));
    driveFields.emplace_back ("medium",     JsonValue (std::string (DriveUnderTest::GetMediumName (drive.medium))));

    fields.emplace_back ("version",   JsonValue (static_cast<double> (kVersion)));
    fields.emplace_back ("testId",    JsonValue (static_cast<double> (testId)));
    fields.emplace_back ("timestamp", JsonValue (timestamp));
    fields.emplace_back ("drive",     JsonValue (std::move (driveFields)));
    fields.emplace_back ("status",    JsonValue (static_cast<double> (status)));
    fields.emplace_back ("summary",   JsonValue (summary));
    fields.emplace_back ("results",   JsonValue (ToHex (results)));

    hr = JsonWriter::Write (JsonValue (std::move (fields)), options, text);
    CHR (hr);

    outText = std::move (text);

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DiagnosticReport::FromText
//
//  Replaces this report only when the whole text is valid. A file that does
//  not parse or has a value out of range fails with ERROR_INVALID_DATA and
//  does not assert, since the file is outside the program's control.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT DiagnosticReport::FromText (const std::string & text)
{
    HRESULT             hr             = S_OK;
    JsonValue           root;
    JsonParseError      parseError;
    DiagnosticReport    parsed;
    const JsonValue   * driveJson      = nullptr;
    std::string         controllerName;
    std::string         mediumName;
    std::string         hex;
    int                 version        = 0;
    Byte                statusByte     = 0;
    bool                isObject       = false;
    bool                hasVersion     = false;
    bool                hasDrive       = false;
    bool                hasTestId      = false;
    bool                hasTimestamp   = false;
    bool                hasStatus      = false;
    bool                hasResults     = false;
    bool                hasSlot        = false;
    bool                hasDriveIndex  = false;
    bool                hasController  = false;
    bool                hasMedium      = false;
    bool                resultsParsed  = false;
    bool                statusKnown    = false;
    bool                versionMatches = false;
    bool                testIdSet      = false;
    bool                timestampOk    = false;
    bool                slotInRange    = false;
    bool                driveInRange   = false;



    hr = JsonParser::Parse (text, root, parseError);
    CHR (hr);

    isObject = root.GetType() == JsonType::Object;
    CBREx (isObject, kBadFile);

    hasVersion = root.HasInt ("version", version);
    CBREx (hasVersion, kBadFile);

    versionMatches = version == kVersion;
    CBREx (versionMatches, kBadFile);

    hasTestId    = TryGetByte (root, "testId", parsed.testId);
    hasTimestamp = root.HasString ("timestamp", parsed.timestamp);
    hasStatus    = TryGetByte (root, "status", statusByte);
    hasResults   = root.HasString ("results", hex);
    hasDrive     = root.HasObject ("drive", driveJson);
    CBREx (hasTestId,    kBadFile);
    CBREx (hasTimestamp, kBadFile);
    CBREx (hasStatus,    kBadFile);
    CBREx (hasResults,   kBadFile);
    CBREx (hasDrive,     kBadFile);

    root.HasString ("summary", parsed.summary);

    hasSlot       = TryGetByte (*driveJson, "slot",  parsed.drive.slot);
    hasDriveIndex = TryGetByte (*driveJson, "drive", parsed.drive.drive);
    hasController = driveJson->HasString ("controller", controllerName) && DriveUnderTest::TryParseController (controllerName, parsed.drive.controller);
    hasMedium       = driveJson->HasString ("medium", mediumName)             && DriveUnderTest::TryParseMedium (mediumName, parsed.drive.medium);
    CBREx (hasSlot,       kBadFile);
    CBREx (hasDriveIndex, kBadFile);
    CBREx (hasController, kBadFile);
    CBREx (hasMedium,     kBadFile);

    resultsParsed = TryFromHex (hex, parsed.results);
    CBREx (resultsParsed, kBadFile);

    statusKnown = statusByte <= static_cast<Byte> (DiagnosticStatus::NoDrive);
    CBREx (statusKnown, kBadFile);
    parsed.status = static_cast<DiagnosticStatus> (statusByte);

    testIdSet    = parsed.testId != 0;
    timestampOk  = IsValidTimestamp (parsed.timestamp);
    slotInRange  = parsed.drive.slot  >= DriveUnderTest::kMinSlot  && parsed.drive.slot  <= DriveUnderTest::kMaxSlot;
    driveInRange = parsed.drive.drive >= DriveUnderTest::kMinDrive && parsed.drive.drive <= DriveUnderTest::kMaxDrive;
    CBREx (testIdSet,    kBadFile);
    CBREx (timestampOk,  kBadFile);
    CBREx (slotInRange,  kBadFile);
    CBREx (driveInRange, kBadFile);

    *this = std::move (parsed);

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DiagnosticReport::Save
//
////////////////////////////////////////////////////////////////////////////////

HRESULT DiagnosticReport::Save (IFileSystem & fs, const std::wstring & path) const
{
    HRESULT      hr = S_OK;
    std::string  text;



    hr = ToText (text);
    CHR (hr);

    hr = fs.WriteAllText (path, text);
    CHR (hr);

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DiagnosticReport::Load
//
////////////////////////////////////////////////////////////////////////////////

HRESULT DiagnosticReport::Load (IFileSystem & fs, const std::wstring & path)
{
    HRESULT      hr = S_OK;
    std::string  text;



    hr = fs.ReadAllText (path, text);
    CHR (hr);

    hr = FromText (text);
    CHR (hr);

Error:
    return hr;
}





