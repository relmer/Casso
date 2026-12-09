#include "Pch.h"

#include "Devices/Disk/Stamp/CassSettings.h"

#include "Core/JsonParser.h"
#include "Core/JsonWriter.h"
#include "Devices/Disk/Stamp/FormatStamp.h"
#include "Devices/Disk/Stamp/FormatStampJson.h"





////////////////////////////////////////////////////////////////////////////////
//
//  CassSettings::TryParseOurs
//
////////////////////////////////////////////////////////////////////////////////

bool CassSettings::TryParseOurs (const std::string & text, JsonValue & outRoot)
{
    HRESULT         hr       = S_OK;
    JsonParseError  error;
    std::string     format;
    bool            hasText  = !text.empty();
    bool            isOurs   = false;



    CBR (hasText);

    hr = JsonParser::Parse (text, outRoot, error);
    CHR (hr);

    isOurs = outRoot.GetType() == JsonType::Object && outRoot.HasString ("format", format) &&
             format == FormatStampJson::kFormatName;
    CBR (isOurs);

Error:
    return SUCCEEDED (hr);
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassSettings::IsSettingsOnly
//
////////////////////////////////////////////////////////////////////////////////

bool CassSettings::IsSettingsOnly (const std::string & text)
{
    JsonValue          root;
    const JsonValue  * tracks   = nullptr;
    const JsonValue  * settings = nullptr;



    if (!TryParseOurs (text, root))
    {
        return false;
    }

    return !root.HasArray ("tracks", tracks) && root.HasObject (kSettingsKey, settings);
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassSettings::GetSettings
//
////////////////////////////////////////////////////////////////////////////////

JsonValue CassSettings::GetSettings (const std::string & text)
{
    JsonValue          root;
    const JsonValue  * settings = nullptr;



    if (TryParseOurs (text, root) && root.HasObject (kSettingsKey, settings))
    {
        return *settings;
    }

    return JsonValue();
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassSettings::TryGetRealSpeed
//
////////////////////////////////////////////////////////////////////////////////

bool CassSettings::TryGetRealSpeed (const std::string & text, bool & outIsRealSpeed)
{
    JsonValue  settings = GetSettings (text);



    return settings.GetType() == JsonType::Object && settings.HasBool (kRealSpeedKey, outIsRealSpeed);
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassSettings::MakeSettingsOnly
//
////////////////////////////////////////////////////////////////////////////////

HRESULT CassSettings::MakeSettingsOnly (const JsonValue & settings, std::string & outText)
{
    HRESULT                                         hr      = S_OK;
    std::vector<std::pair<std::string, JsonValue>>  members;
    JsonWriter::Options                             options;



    members.push_back ({ "format",     JsonValue (std::string (FormatStampJson::kFormatName)) });
    members.push_back ({ "version",    JsonValue (std::format ("{}.{}", FormatStamp::kVersionMajor, FormatStamp::kVersionMinor)) });
    members.push_back ({ kSettingsKey, settings });

    hr = JsonWriter::Write (JsonValue (std::move (members)), options, outText);
    CHR (hr);

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassSettings::SetRealSpeed
//
////////////////////////////////////////////////////////////////////////////////

HRESULT CassSettings::SetRealSpeed (
    const std::string  & text,
    bool                 isRealSpeed,
    std::string        & outText)
{
    HRESULT                                         hr       = S_OK;
    JsonValue                                       root;
    JsonValue                                       old      = GetSettings (text);
    std::vector<std::pair<std::string, JsonValue>>  members;
    std::vector<std::pair<std::string, JsonValue>>  settings;
    JsonWriter::Options                             options;
    bool                                            isOurs   = TryParseOurs (text, root);



    if (old.GetType() == JsonType::Object)
    {
        settings = old.GetObjectEntries();
    }

    std::erase_if (settings, [] (const auto & member) { return member.first == kRealSpeedKey; });
    settings.push_back ({ kRealSpeedKey, JsonValue (isRealSpeed) });

    if (isOurs)
    {
        members = root.GetObjectEntries();
        std::erase_if (members, [] (const auto & member) { return member.first == kSettingsKey; });
    }
    else
    {
        members.push_back ({ "format",  JsonValue (std::string (FormatStampJson::kFormatName)) });
        members.push_back ({ "version", JsonValue (std::format ("{}.{}", FormatStamp::kVersionMajor, FormatStamp::kVersionMinor)) });
    }

    members.push_back ({ kSettingsKey, JsonValue (std::move (settings)) });

    hr = JsonWriter::Write (JsonValue (std::move (members)), options, outText);
    CHR (hr);

Error:
    return hr;
}
