#include "Pch.h"

#include "CassoExplorer/Model/LinkWizardChecklist.h"
#include "Core/TextEncoding.h"





static constexpr std::pair<AppleModel, const char *>  s_kModelKeys[] =
{
    { AppleModel::AppleII,      "apple2"      },
    { AppleModel::AppleIIe,     "apple2e"     },
    { AppleModel::AppleIIc,     "apple2c"     },
    { AppleModel::AppleIIcPlus, "apple2cPlus" },
    { AppleModel::AppleIIgs,    "apple2gs"    },
    { AppleModel::Apple3,       "apple3"      },
};





////////////////////////////////////////////////////////////////////////////////
//
//  LinkWizardChecklist::GetModelKey
//
////////////////////////////////////////////////////////////////////////////////

const char * LinkWizardChecklist::GetModelKey (AppleModel model)
{
    const char  * key = s_kModelKeys[0].second;



    for (const auto & [entryModel, entryKey] : s_kModelKeys)
    {
        key = (entryModel == model) ? entryKey : key;
    }

    return key;
}





////////////////////////////////////////////////////////////////////////////////
//
//  LinkWizardChecklist::TryGetModel
//
////////////////////////////////////////////////////////////////////////////////

bool LinkWizardChecklist::TryGetModel (const std::string & key, AppleModel & outModel)
{
    bool  found = false;



    for (const auto & [entryModel, entryKey] : s_kModelKeys)
    {
        if (key == entryKey)
        {
            outModel = entryModel;
            found    = true;
        }
    }

    return found;
}





////////////////////////////////////////////////////////////////////////////////
//
//  LinkWizardChecklist::ToJson
//
////////////////////////////////////////////////////////////////////////////////

JsonValue LinkWizardChecklist::ToJson() const
{
    std::vector<std::pair<std::string, JsonValue>>  fields;



    fields.emplace_back ("model",          JsonValue (std::string (GetModelKey (model))));
    fields.emplace_back ("superSerial",    JsonValue (hasSuperSerialCard));
    fields.emplace_back ("sscSlot",        JsonValue ((double) sscSlot));
    fields.emplace_back ("builtInSerial",  JsonValue (hasBuiltInSerial));
    fields.emplace_back ("iicPort",        JsonValue ((double) iicPort));
    fields.emplace_back ("nullModem",      JsonValue (hasNullModemCable));
    fields.emplace_back ("wifiModem",      JsonValue (hasWifiModem));
    fields.emplace_back ("audioCable",     JsonValue (hasAudioCable));
    fields.emplace_back ("uthernet2",      JsonValue (hasUthernet2));
    fields.emplace_back ("uthernet2Slot",  JsonValue ((double) uthernet2Slot));
    fields.emplace_back ("uthernet",       JsonValue (hasUthernet));
    fields.emplace_back ("uthernetSlot",   JsonValue ((double) uthernetSlot));
    fields.emplace_back ("adtProDisk",     JsonValue (hasAdtProDisk));
    fields.emplace_back ("blank525",       JsonValue (hasBlank525));
    fields.emplace_back ("blank35",        JsonValue (hasBlank35));
    fields.emplace_back ("floppyEmulator", JsonValue (hasFloppyEmulator));
    fields.emplace_back ("storageCard",    JsonValue (hasStorageCard));
    fields.emplace_back ("diskWriter",     JsonValue (hasDiskWriter));
    fields.emplace_back ("sosDisk",        JsonValue (hasSosDisk));
    fields.emplace_back ("sosDiskPath",    JsonValue (TextEncoding::WideToUtf8 (sosDiskPath)));

    return JsonValue (std::move (fields));
}





////////////////////////////////////////////////////////////////////////////////
//
//  LinkWizardChecklist::FromJson
//
////////////////////////////////////////////////////////////////////////////////

HRESULT LinkWizardChecklist::FromJson (const JsonValue & root)
{
    HRESULT      hr       = S_OK;
    bool         isObject = root.GetType() == JsonType::Object;
    std::string  text;



    CBREx (isObject, E_INVALIDARG);

    if (root.HasString ("model", text))
    {
        if (!TryGetModel (text, model))
        {
            model = LinkWizardChecklist().model;
        }
    }

    ReadBool (root, "superSerial",    hasSuperSerialCard);
    ReadSlot (root, "sscSlot",        sscSlot,       kDefaultSscSlot);
    ReadBool (root, "builtInSerial",  hasBuiltInSerial);
    ReadPort (root, "iicPort",        iicPort,       kDefaultIIcPort);
    ReadBool (root, "nullModem",      hasNullModemCable);
    ReadBool (root, "wifiModem",      hasWifiModem);
    ReadBool (root, "audioCable",     hasAudioCable);
    ReadBool (root, "uthernet2",      hasUthernet2);
    ReadSlot (root, "uthernet2Slot",  uthernet2Slot, kDefaultUthernetSlot);
    ReadBool (root, "uthernet",       hasUthernet);
    ReadSlot (root, "uthernetSlot",   uthernetSlot,  kDefaultUthernetSlot);
    ReadBool (root, "adtProDisk",     hasAdtProDisk);
    ReadBool (root, "blank525",       hasBlank525);
    ReadBool (root, "blank35",        hasBlank35);
    ReadBool (root, "floppyEmulator", hasFloppyEmulator);
    ReadBool (root, "storageCard",    hasStorageCard);
    ReadBool (root, "diskWriter",     hasDiskWriter);
    ReadBool (root, "sosDisk",        hasSosDisk);

    if (root.HasString ("sosDiskPath", text))
    {
        sosDiskPath = TextEncoding::Utf8ToWide (text);
    }

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  LinkWizardChecklist::ReadBool
//
////////////////////////////////////////////////////////////////////////////////

void LinkWizardChecklist::ReadBool (const JsonValue & root, const char * key, bool & inOut)
{
    bool  value = inOut;



    inOut = root.HasBool (key, value) ? value : inOut;
}





////////////////////////////////////////////////////////////////////////////////
//
//  LinkWizardChecklist::ReadSlot
//
//  A slot present with a value outside 1 to 7 reads as the default.
//
////////////////////////////////////////////////////////////////////////////////

void LinkWizardChecklist::ReadSlot (const JsonValue & root, const char * key, int & inOut, int defaultSlot)
{
    int   value  = inOut;
    bool  isRead = root.HasInt (key, value);
    bool  isSlot = value >= kMinSlot && value <= kMaxSlot;



    if (isRead)
    {
        inOut = isSlot ? value : defaultSlot;
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  LinkWizardChecklist::ReadPort
//
//  A port present with a value other than 1 or 2 reads as the default.
//
////////////////////////////////////////////////////////////////////////////////

void LinkWizardChecklist::ReadPort (const JsonValue & root, const char * key, int & inOut, int defaultPort)
{
    int   value  = inOut;
    bool  isRead = root.HasInt (key, value);
    bool  isPort = value >= kMinIIcPort && value <= kMaxIIcPort;



    if (isRead)
    {
        inOut = isPort ? value : defaultPort;
    }
}
