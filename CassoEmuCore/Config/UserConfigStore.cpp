#include "Pch.h"

#include "Config/PrefsMerge.h"
#include "Config/UserConfigStore.h"
#include "Core/MachineConfig.h"


#include "Controllers/ControllerTokens.h"
#include "Core/JsonParser.h"
#include "Core/JsonWriter.h"
#include "Core/MachineConfigUpgrade.h"

#include "Devices/Disk/PreservedCopy.h"
#include "Core/TextEncoding.h"
#include "Config/GlobalUserPrefs.h"





////////////////////////////////////////////////////////////////////////////////
//
//  Anonymous helpers
//
////////////////////////////////////////////////////////////////////////////////

std::wstring UserConfigStore::Widen (const std::string & narrow)
{
    return TextEncoding::Utf8ToWide (narrow);
}





////////////////////////////////////////////////////////////////////////////////
//
//  UserConfigStore::Narrow
//
////////////////////////////////////////////////////////////////////////////////

std::string UserConfigStore::Narrow (const std::wstring & wide)
{
    std::string  out;



    out.reserve (wide.size());
    for (wchar_t c : wide)
    {
        out.push_back ((char) (unsigned char) c);
    }

    return out;
}





////////////////////////////////////////////////////////////////////////////////
//
//  UserConfigStore::JoinPath
//
////////////////////////////////////////////////////////////////////////////////

std::wstring UserConfigStore::JoinPath (
    const std::wstring & baseDir,
    const std::wstring & filename)
{
    std::wstring  result = baseDir;



    if (!result.empty() &&
        result.back() != L'\\' &&
        result.back() != L'/')
    {
        result += L'\\';
    }

    result += filename;
    return result;
}





////////////////////////////////////////////////////////////////////////////////
//
//  UserConfigStore::GetUserPrefsFilename
//
////////////////////////////////////////////////////////////////////////////////

std::wstring UserConfigStore::GetUserPrefsFilename()
{
    return std::wstring (L"User") + L"Prefs" + L".json";
}





////////////////////////////////////////////////////////////////////////////////
//
//  UserConfigStore::GetPreservedPrefsFilename
//
//  Where an unreadable prefs file goes, stamped with the local time it was
//  set aside.
//
//  The stamp comes from PreservedCopy, which the disk layer already uses for
//  the same job, so both kinds of rescue copy sort as text in the order they
//  happened and read the same way in a directory listing.
//
////////////////////////////////////////////////////////////////////////////////

std::wstring UserConfigStore::GetPreservedPrefsFilename (time_t when)
{
    std::string  stamp = PreservedCopy::MakeStamp (when);



    return std::wstring (L"User") + L"Prefs" + L"." + Widen (stamp) + L".original" + L".json";
}





////////////////////////////////////////////////////////////////////////////////
//
//  UserConfigStore::ComposeLoadFailureMessage
//
//  Two outcomes, and the difference is the whole point of the message.
//
//  With a preserved path every byte survived under a file the user can open,
//  and saving works from here, so the message says where the copy went and how
//  to put it back. Without one the original is still in place and every save
//  refuses over it, so the message says that instead of implying the session
//  will keep anything.
//
//  The instruction to close Casso first is not decoration. A repaired copy
//  renamed back while the session runs is a readable file again, which is
//  exactly the condition that lets the next save overwrite it.
//
////////////////////////////////////////////////////////////////////////////////

std::wstring UserConfigStore::ComposeLoadFailureMessage (
    const std::wstring  & userDir,
    const std::wstring  & prefsPath,
    const LoadReport    & report)
{
    std::wstring  message;
    bool          wasPreserved = !report.preservedPath.empty();
    bool          hasDetail    = !report.parseDetail.empty();



    message = std::wstring (L"Settings file unreadable\n\n");

    if (!report.hadPrefsFile)
    {
        // No unified file, so the failure came from the migration that would
        // have written one. Pointing the user at UserPrefs.json here would
        // send them after a file that does not exist, and saving is not
        // refused either, since the gate only guards a file that is present.
        // The DIRECTORY, not prefsPath: this branch runs precisely because
        // that file does not exist, so printing it sends the user after
        // something they cannot find.
        message = std::wstring (L"Settings could not be carried forward\n\n")
                + L"Casso could not move your settings from an older layout "
                  L"and has started with defaults. Your old settings files are "
                  L"still in:\n\n"
                + userDir
                + L"\n\nCasso will try again the next time it starts.";
    }
    else if (wasPreserved)
    {
        message += L"Casso could not read your settings and has started with "
                   L"defaults. Your file was saved as:\n\n"
                 + report.preservedPath
                 + L"\n\nRepair that copy, close Casso, and rename it to "
                   L"UserPrefs.json to get your settings back.";
    }
    else
    {
        message += L"Casso could not read your settings and has started with "
                   L"defaults. Your file is still where it was:\n\n"
                 + prefsPath
                 + L"\n\nSettings will not be saved over it while it cannot be "
                   L"read. Repair or move it, then restart Casso.";
    }

    if (hasDetail)
    {
        message += L"\n\n" + report.parseDetail;
    }

    return message;
}





////////////////////////////////////////////////////////////////////////////////
//
//  UserConfigStore::ComposeSkippedLegacyMessage
//
//  What to say when the migration carried forward what it could and left the
//  rest alone.
//
//  This is the SUCCESS path, which is why it needs saying at all. The load
//  worked, Casso is running, and nothing else will ever mention the files that
//  did not come across: the unified file now exists, so the migration gate
//  never opens again and those files sit unread forever. Reporting them once
//  is the difference between settings the user knows did not survive and
//  settings that silently reverted.
//
////////////////////////////////////////////////////////////////////////////////

std::wstring UserConfigStore::ComposeSkippedLegacyMessage (
    const std::wstring  & userDir,
    const LoadReport    & report)
{
    HRESULT       hr         = S_OK;
    std::wstring  message;
    bool          hasSkipped = !report.skippedLegacyFiles.empty();



    BAIL_OUT_IF (!hasSkipped, S_OK);

    message = std::wstring (L"Some settings could not be carried forward\n\n")
            + L"Casso moved your settings from an older layout, but could not "
              L"read these files and has left them in place:\n";

    for (const auto & filename : report.skippedLegacyFiles)
    {
        message += L"\n    " + filename;
    }

    message += L"\n\nThey are in:\n\n"
             + userDir
             + L"\n\nWhatever was in them has been reset to defaults.";

Error:
    return message;
}





////////////////////////////////////////////////////////////////////////////////
//
//  UserConfigStore::GetLegacyGlobalPrefsFilename
//
////////////////////////////////////////////////////////////////////////////////

std::wstring UserConfigStore::GetLegacyGlobalPrefsFilename()
{
    return std::wstring (L"Global") + L"User" + L"Prefs" + L".json";
}





////////////////////////////////////////////////////////////////////////////////
//
//  UserConfigStore::GetLegacyUserSuffix
//
////////////////////////////////////////////////////////////////////////////////

std::wstring UserConfigStore::GetLegacyUserSuffix()
{
    return std::wstring (L"_") + L"user" + L".json";
}


bool UserConfigStore::EndsWith (
    const std::wstring & text,
    const std::wstring & suffix)
{
    return text.size() >= suffix.size()
        && text.compare (text.size() - suffix.size(), suffix.size(), suffix) == 0;
}





////////////////////////////////////////////////////////////////////////////////
//
//  UserConfigStore::StripSuffix
//
////////////////////////////////////////////////////////////////////////////////

std::wstring UserConfigStore::StripSuffix (
    const std::wstring & text,
    const std::wstring & suffix)
{
    return text.substr (0, text.size() - suffix.size());
}





////////////////////////////////////////////////////////////////////////////////
//
//  UserConfigStore::FindObjectKey
//
////////////////////////////////////////////////////////////////////////////////

int  UserConfigStore::FindObjectKey (
    const std::vector<std::pair<std::string, JsonValue>> & entries,
    const std::string                                    & key)
{
    int  i     = 0;
    int  found = -1;



    for (i = 0; i < (int) entries.size() && found < 0; ++i)
    {
        if (entries[(size_t) i].first == key)
        {
            found = i;
        }
    }

    return found;
}





////////////////////////////////////////////////////////////////////////////////
//
//  UserConfigStore::FindObjectValue
//
////////////////////////////////////////////////////////////////////////////////

const JsonValue * UserConfigStore::FindObjectValue (
    const JsonValue   & obj,
    const std::string & key)
{
    const JsonValue *  value = nullptr;
    int                idx   = -1;



    if (obj.GetType() == JsonType::Object)
    {
        idx = FindObjectKey (obj.GetObjectEntries(), key);

        if (idx >= 0)
        {
            value = &obj.GetObjectEntries()[(size_t) idx].second;
        }
    }

    return value;
}





////////////////////////////////////////////////////////////////////////////////
//
//  UserConfigStore::ExtractVersion
//
////////////////////////////////////////////////////////////////////////////////

int  UserConfigStore::ExtractVersion (const JsonValue & v)
{
    return ExtractVersionForKey (v, kpszVersionKey);
}


int  UserConfigStore::ExtractVersionForKey (
    const JsonValue   & v,
    const std::string & key)
{
    const std::vector<std::pair<std::string, JsonValue>> * entries = nullptr;
    int                                                    found   = -1;
    // 0 means "no usable version here" for all three misses: not an object,
    // no such key, or a key holding something that is not a number.
    int                                                    version = 0;



    if (v.GetType() == JsonType::Object)
    {
        entries = &v.GetObjectEntries();
        found   = FindObjectKey (*entries, key);

        if (found >= 0 && (*entries)[(size_t) found].second.GetType() == JsonType::Number)
        {
            version = (int) (*entries)[(size_t) found].second.GetNumber();
        }
    }

    return version;
}





////////////////////////////////////////////////////////////////////////////////
//
//  UserConfigStore::HasLegacyVersionAlias
//
////////////////////////////////////////////////////////////////////////////////

bool UserConfigStore::HasLegacyVersionAlias (const JsonValue & v)
{
    return v.GetType() == JsonType::Object
        && FindObjectKey (v.GetObjectEntries(), kpszLegacyVersionKey) >= 0;
}


JsonValue UserConfigStore::CanonicalizeVersionStamp (
    const JsonValue & userJson,
    int               fallbackVersion)
{
    std::vector<std::pair<std::string, JsonValue>>  out;
    JsonValue                                       result           = userJson;
    int                                             canonicalVersion = 0;
    bool                                            fWroteVersion    = false;
    bool                                            isObject         = userJson.GetType() == JsonType::Object;
    HRESULT                                         hr               = S_OK;



    // A non-object round-trips unchanged.
    BAIL_OUT_IF (!isObject, S_OK);

    canonicalVersion = ExtractVersionForKey (userJson, kpszVersionKey);
    if (canonicalVersion <= 0)
    {
        canonicalVersion = ExtractVersionForKey (userJson, kpszLegacyVersionKey);
    }

    if (fallbackVersion > 0 && canonicalVersion < fallbackVersion)
    {
        canonicalVersion = fallbackVersion;
    }

    out.reserve (userJson.GetObjectEntries().size() + 1);

    for (const auto & kv : userJson.GetObjectEntries())
    {
        if (kv.first == kpszVersionKey)
        {
            if (!fWroteVersion && canonicalVersion > 0)
            {
                out.emplace_back (kpszVersionKey, JsonValue ((double) canonicalVersion));
                fWroteVersion = true;
            }

            continue;
        }

        if (kv.first == kpszLegacyVersionKey)
        {
            continue;
        }

        out.emplace_back (kv.first, kv.second);
    }

    if (!fWroteVersion && canonicalVersion > 0)
    {
        out.insert (out.begin(),
                    std::make_pair (std::string (kpszVersionKey),
                                    JsonValue ((double) canonicalVersion)));
    }

    result = JsonValue (std::move (out));

Error:
    return result;
}





////////////////////////////////////////////////////////////////////////////////
//
//  UserConfigStore::TryFindTypedField
//
////////////////////////////////////////////////////////////////////////////////

bool UserConfigStore::TryFindTypedField (
    const JsonValue    &  obj,
    const std::string  &  key,
    JsonType              wanted,
    const JsonValue    *& outValue)
{
    // FindObjectValue already answers null for "not an object" and "no such
    // key", so only the type still needs checking here.
    const JsonValue *  found   = FindObjectValue (obj, key);
    bool               isTyped = found != nullptr && found->GetType() == wanted;



    outValue = isTyped ? found : nullptr;

    return isTyped;
}





////////////////////////////////////////////////////////////////////////////////
//
//  UserConfigStore::TryGetBoolField
//
////////////////////////////////////////////////////////////////////////////////

bool UserConfigStore::TryGetBoolField (
    const JsonValue   & obj,
    const std::string & key,
    bool              & out)
{
    const JsonValue *  field = nullptr;
    bool               found = TryFindTypedField (obj, key, JsonType::Bool, field);



    if (found)
    {
        out = field->GetBool();
    }

    return found;
}





////////////////////////////////////////////////////////////////////////////////
//
//  UserConfigStore::TryGetIntField
//
////////////////////////////////////////////////////////////////////////////////

bool UserConfigStore::TryGetIntField (
    const JsonValue   & obj,
    const std::string & key,
    int               & out)
{
    const JsonValue *  field = nullptr;
    bool               found = TryFindTypedField (obj, key, JsonType::Number, field);



    if (found)
    {
        out = (int) field->GetNumber();
    }

    return found;
}





////////////////////////////////////////////////////////////////////////////////
//
//  UserConfigStore::TryGetStringField
//
////////////////////////////////////////////////////////////////////////////////

bool UserConfigStore::TryGetStringField (
    const JsonValue   & obj,
    const std::string & key,
    std::string       & out)
{
    const JsonValue *  field = nullptr;
    bool               found = TryFindTypedField (obj, key, JsonType::String, field);



    if (found)
    {
        out = field->GetString();
    }

    return found;
}





////////////////////////////////////////////////////////////////////////////////
//
//  UserConfigStore::BuildObjectWithOverrides
//
//  Returns `src` with the per-entry fields a user file may restate replaced:
//  the `enabled` bit, a card's `ports` connector list, a Super Serial Card's
//  `switches` and a network card's `network` settings, the last three when
//  the user entry declares them.
//
//  Everything else deliberately comes from the default. A user file records a
//  DIFFERENCE, so `device`, `rom` and the capability flags have to keep
//  tracking the shipped machine rather than freezing at whatever they held
//  the last time the settings dialog wrote the file.
//
////////////////////////////////////////////////////////////////////////////////

JsonValue UserConfigStore::BuildObjectWithOverrides (
    const JsonValue & src,
    bool              enabled,
    const JsonValue * ports,
    const JsonValue * switches,
    const JsonValue * network)
{
    std::vector<std::pair<std::string, JsonValue>>    rebuilt;
    const auto                                      * entries = &src.GetObjectEntries();



    rebuilt.reserve (entries->size() + 3);
    for (size_t i = 0; i < entries->size(); ++i)
    {
        const std::string &  key = (*entries)[i].first;

        if (key == "enabled" ||
            (key == "ports"    && ports    != nullptr) ||
            (key == "switches" && switches != nullptr) ||
            (key == "network"  && network  != nullptr))
        {
            continue;
        }

        rebuilt.emplace_back (key, (*entries)[i].second);
    }

    rebuilt.emplace_back ("enabled", JsonValue (enabled));

    if (ports != nullptr)
    {
        rebuilt.emplace_back ("ports", *ports);
    }

    if (switches != nullptr)
    {
        rebuilt.emplace_back ("switches", *switches);
    }

    if (network != nullptr)
    {
        rebuilt.emplace_back ("network", *network);
    }

    return JsonValue (std::move (rebuilt));
}





////////////////////////////////////////////////////////////////////////////////
//
//  KeepColorModeExplicit
//
//  Carries `colorMode` into a UI-prefs delta even when it matches the shared
//  default table.
//
//  The color mode is written out even when it is the default, so a later change
//  to the default cannot override a mode the user chose.
//
////////////////////////////////////////////////////////////////////////////////

static constexpr const char *  kpszColorModeKey = "colorMode";


static JsonValue  KeepColorModeExplicit (JsonValue uiDiff, const JsonValue & current)
{
    std::string  colorMode;
    bool         haveColor = current.HasString (kpszColorModeKey, colorMode);



    if (!haveColor || uiDiff.GetType() != JsonType::Object)
    {
        return uiDiff;
    }

    for (const auto & entry : uiDiff.GetObjectEntries())
    {
        if (entry.first == kpszColorModeKey)
        {
            return uiDiff;
        }
    }

    {
        std::vector<std::pair<std::string, JsonValue>>  entries = uiDiff.GetObjectEntries();

        entries.emplace_back (kpszColorModeKey, JsonValue (colorMode));

        return JsonValue (std::move (entries));
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  UserConfigStore::BuildUiPrefsDefaults
//
////////////////////////////////////////////////////////////////////////////////

JsonValue UserConfigStore::BuildUiPrefsDefaults()
{
    std::vector<std::pair<std::string, JsonValue>> uiObj;
    std::vector<JsonValue>                         wp;



    uiObj.emplace_back ("speedMode",          JsonValue (std::string ("authentic")));
    uiObj.emplace_back (kpszColorModeKey,     JsonValue (std::string ("color")));
    uiObj.emplace_back ("writeMode",          JsonValue (std::string ("buffer-and-flush")));
    uiObj.emplace_back ("floppySoundEnabled", JsonValue (true));
    uiObj.emplace_back ("floppyMechanism",    JsonValue (std::string ("shugart")));
    uiObj.emplace_back ("fastTapeLoading",    JsonValue (true));
    uiObj.emplace_back ("fastFloppyLoading",  JsonValue (true));
    uiObj.emplace_back ("tapeVolume",         JsonValue (1.0));
    uiObj.emplace_back ("tapeAutoStop",       JsonValue (true));
    uiObj.emplace_back ("tapeIdleStop",       JsonValue (true));
    uiObj.emplace_back ("tapeEightBit",       JsonValue (false));
    uiObj.emplace_back ("tapeRecorderConnected", JsonValue (false));
    uiObj.emplace_back ("gamePortAdapter",    JsonValue (std::string (ControllerTokens::kpszAdapterNone)));
    wp.emplace_back (JsonValue (false));
    wp.emplace_back (JsonValue (false));
    uiObj.emplace_back ("writeProtect", JsonValue (std::move (wp)));

    return JsonValue (std::move (uiObj));
}





////////////////////////////////////////////////////////////////////////////////
//
//  UserConfigStore::FindInternalByType
//
////////////////////////////////////////////////////////////////////////////////

int UserConfigStore::FindInternalByType (
    const JsonValue   & arr,
    const std::string & type)
{
    std::string  candidate;
    size_t       i     = 0;
    int          found = -1;



    if (arr.GetType() == JsonType::Array)
    {
        for (i = 0; i < arr.GetArraySize() && found < 0; ++i)
        {
            const JsonValue & e = arr.GetArrayElement (i);

            if (e.GetType() == JsonType::Object)
            {
                candidate.clear();

                if (TryGetStringField (e, "type", candidate) && candidate == type)
                {
                    found = (int) i;
                }
            }
        }
    }

    return found;
}





////////////////////////////////////////////////////////////////////////////////
//
//  UserConfigStore::FindSlotByNumber
//
////////////////////////////////////////////////////////////////////////////////

int UserConfigStore::FindSlotByNumber (
    const JsonValue & arr,
    int               slot)
{
    size_t  i         = 0;
    int     candidate = -1;
    int     found     = -1;



    if (arr.GetType() == JsonType::Array)
    {
        for (i = 0; i < arr.GetArraySize() && found < 0; ++i)
        {
            const JsonValue & e = arr.GetArrayElement (i);

            if (e.GetType() == JsonType::Object)
            {
                candidate = -1;

                if (TryGetIntField (e, "slot", candidate) && candidate == slot)
                {
                    found = (int) i;
                }
            }
        }
    }

    return found;
}





////////////////////////////////////////////////////////////////////////////////
//
//  UserConfigStore::IsSlotCard
//
//  Whether a slot entry has a card: a device, a ROM, or both.
//
////////////////////////////////////////////////////////////////////////////////

bool UserConfigStore::IsSlotCard (const JsonValue & entry)
{
    std::string  device;
    std::string  rom;



    if (entry.GetType() != JsonType::Object)
    {
        return false;
    }

    return (TryGetStringField (entry, "device", device) && !device.empty()) ||
           (TryGetStringField (entry, "rom",    rom)    && !rom.empty());
}





////////////////////////////////////////////////////////////////////////////////
//
//  UserConfigStore::IsSameCard
//
//  Whether the shipped entry at `defIdx` is for the same card as `entry`:
//  it exists, and the two have the same device. An entry without a device
//  matches any shipped entry in its slot.
//
////////////////////////////////////////////////////////////////////////////////

bool UserConfigStore::IsSameCard (
    const JsonValue & entry,
    const JsonValue & defaultArr,
    int               defIdx)
{
    std::string  device;
    std::string  defDevice;
    bool         isSame = false;



    if (defIdx >= 0)
    {
        const JsonValue &  defEntry = defaultArr.GetArrayElement ((size_t) defIdx);

        isSame = defEntry.GetType() != JsonType::Object
              || !TryGetStringField (entry,    "device", device)
              || !TryGetStringField (defEntry, "device", defDevice)
              || device == defDevice;
    }

    return isSame;
}





////////////////////////////////////////////////////////////////////////////////
//
//  UserConfigStore::FindMovedCard
//
//  The user entry for the shipped card `defEntry` after the card moved: an
//  unmatched entry with the same device, in a slot with no shipped entry.
//  -1 when the card did not move.
//
////////////////////////////////////////////////////////////////////////////////

int UserConfigStore::FindMovedCard (
    const JsonValue          & defEntry,
    const JsonValue          & defaultArr,
    const JsonValue          & userArr,
    const std::vector<bool>  & userMatched)
{
    std::string  defDevice;
    std::string  device;
    size_t       i         = 0;
    int          slot      = -1;
    int          found     = -1;
    bool         hasDevice = defEntry.GetType() == JsonType::Object
                          && TryGetStringField (defEntry, "device", defDevice);



    for (i = 0; hasDevice && i < userArr.GetArraySize() && found < 0; ++i)
    {
        const JsonValue & e = userArr.GetArrayElement (i);

        device.clear();
        slot = -1;

        if (!userMatched[i]
            && e.GetType() == JsonType::Object
            && TryGetStringField (e, "device", device)
            && device == defDevice
            && TryGetIntField (e, "slot", slot)
            && FindSlotByNumber (defaultArr, slot) < 0)
        {
            found = (int) i;
        }
    }

    return found;
}





////////////////////////////////////////////////////////////////////////////////
//
//  UserConfigStore::MergeHardwareArray
//
////////////////////////////////////////////////////////////////////////////////

JsonValue UserConfigStore::MergeHardwareArray (
    const JsonValue & defaultArr,
    const JsonValue & userArr,
    bool              slotArray)
{
    std::vector<JsonValue>  merged;
    std::vector<bool>       userMatched;
    JsonValue               result   = userArr;
    HRESULT                 hr       = S_OK;
    bool                    bothArrays = defaultArr.GetType() == JsonType::Array &&
                                         userArr.GetType()    == JsonType::Array;



    // Nothing to merge unless both sides really are arrays; the user's copy
    // wins unchanged.
    BAIL_OUT_IF (!bothArrays, S_OK);

    userMatched.resize (userArr.GetArraySize(), false);
    merged.reserve (defaultArr.GetArraySize() + userArr.GetArraySize());

    for (size_t i = 0; i < defaultArr.GetArraySize(); ++i)
    {
        const JsonValue & defEntry = defaultArr.GetArrayElement (i);
        int               userIdx  = -1;
        bool              enabled  = true;

        if (defEntry.GetType() == JsonType::Object)
        {
            if (slotArray)
            {
                int slot = -1;
                if (TryGetIntField (defEntry, "slot", slot))
                {
                    userIdx = FindSlotByNumber (userArr, slot);
                }
            }
            else
            {
                std::string type;
                if (TryGetStringField (defEntry, "type", type))
                {
                    userIdx = FindInternalByType (userArr, type);
                }
            }
        }

        if (userIdx < 0 && slotArray)
        {
            userIdx = FindMovedCard (defEntry, defaultArr, userArr, userMatched);

            if (userIdx >= 0)
            {
                // The card moved to a slot with no shipped entry: the user
                // entry, merged over the shipped one, replaces it.
                userMatched[(size_t) userIdx] = true;
                merged.emplace_back (MergeJson (defEntry, userArr.GetArrayElement ((size_t) userIdx)));
                continue;
            }
        }

        if (userIdx >= 0)
        {
            const JsonValue & userEntry    = userArr.GetArrayElement ((size_t) userIdx);
            const JsonValue * userPorts    = nullptr;
            const JsonValue * userSwitches = nullptr;
            const JsonValue * userNetwork  = nullptr;
            std::string       userDevice;
            std::string       defDevice;
            userMatched[(size_t) userIdx] = true;

            // The user's own card in a slot a later default fills is theirs:
            // a default that gains a card in that slot does not replace it.
            if (slotArray &&
                TryGetStringField (userEntry, "device", userDevice) &&
                TryGetStringField (defEntry,  "device", defDevice)  &&
                userDevice != defDevice)
            {
                merged.emplace_back (userEntry);
                continue;
            }

            // Only a slot entry has connectors, switches or network settings,
            // and only the user's own values may override the default's. For
            // an absent or malformed one, the default's value is used, as the
            // card shipped.
            if (slotArray)
            {
                (void) TryFindTypedField (userEntry, "ports",    JsonType::Array,  userPorts);
                (void) TryFindTypedField (userEntry, "switches", JsonType::Object, userSwitches);
                (void) TryFindTypedField (userEntry, "network",  JsonType::Object, userNetwork);
            }

            if (TryGetBoolField (userEntry, "enabled", enabled) &&
                defEntry.GetType() == JsonType::Object)
            {
                merged.emplace_back (BuildObjectWithOverrides (defEntry,
                                                               enabled,
                                                               userPorts,
                                                               userSwitches,
                                                               userNetwork));
            }
            else if (slotArray && IsSlotCard (userEntry))
            {
                merged.emplace_back (userEntry);
            }
            else if (slotArray)
            {
                //  Settings for the shipped card that specify no card,
                //  such as a list of ports added in a text editor.
                enabled = true;
                (void) TryGetBoolField (defEntry, "enabled", enabled);
                merged.emplace_back (BuildObjectWithOverrides (defEntry, enabled, userPorts, userSwitches, userNetwork));
            }
            else
            {
                //
                //  An internal device the user described some other way. Only
                //  its enablement is theirs to set, so the machine's own entry
                //  stands: whether a //c HAS a keyboard is not a preference,
                //  and letting the user's copy replace this one is what made a
                //  hand-edited capabilityFlag able to unlock soldered hardware.
                //
                merged.emplace_back (defEntry);
            }
        }
        else
        {
            merged.emplace_back (defEntry);
        }
    }

    //
    //  User entries matching no default. For slots these are real: a card in a
    //  slot the shipped config left empty is the owner's business. For
    //  internal devices they are not -- a device the machine does not have
    //  cannot be added to it by editing a file, which is exactly how a //c
    //  came to have an original keyboard.
    //
    //  A slot entry with no card of its own, such as an enablement for a card
    //  the shipped config no longer has, is dropped: it has no device or ROM,
    //  and the machine would fail to load.
    //
    if (slotArray)
    {
        for (size_t i = 0; i < userArr.GetArraySize(); ++i)
        {
            if (!userMatched[i] && IsSlotCard (userArr.GetArrayElement (i)))
            {
                merged.emplace_back (userArr.GetArrayElement (i));
            }
        }
    }

    result = JsonValue (std::move (merged));

Error:
    return result;
}





////////////////////////////////////////////////////////////////////////////////
//
//  UserConfigStore::BuildHardwareDeltaArray
//
////////////////////////////////////////////////////////////////////////////////

JsonValue UserConfigStore::BuildHardwareDeltaArray (
    const JsonValue & currentArr,
    const JsonValue & defaultArr,
    bool              slotArray)
{
    std::vector<JsonValue>  delta;
    JsonValue               result     = currentArr;
    HRESULT                 hr         = S_OK;
    bool                    bothArrays = currentArr.GetType() == JsonType::Array &&
                                         defaultArr.GetType() == JsonType::Array;



    // No delta to compute unless both sides are arrays; the current value
    // stands as its own delta.
    BAIL_OUT_IF (!bothArrays, S_OK);

    for (size_t i = 0; i < currentArr.GetArraySize(); ++i)
    {
        const JsonValue  & curEntry       = currentArr.GetArrayElement (i);
        const JsonValue  * curPorts       = nullptr;
        const JsonValue  * defPorts       = nullptr;
        const JsonValue  * curSwitches    = nullptr;
        const JsonValue  * defSwitches    = nullptr;
        const JsonValue  * curNetwork     = nullptr;
        const JsonValue  * defNetwork     = nullptr;
        int                defIdx         = -1;
        bool               curEn          = true;
        bool               defEn          = true;
        bool               portsDiffer    = false;
        bool               switchesDiffer = false;
        bool               networkDiffer  = false;

        if (curEntry.GetType() != JsonType::Object)
        {
            continue;
        }

        if (slotArray)
        {
            int slot = -1;
            if (TryGetIntField (curEntry, "slot", slot))
            {
                defIdx = FindSlotByNumber (defaultArr, slot);
            }
        }
        else
        {
            std::string type;
            if (TryGetStringField (curEntry, "type", type))
            {
                defIdx = FindInternalByType (defaultArr, type);
            }
        }

        // A slot entry with no shipped card of the same device in its slot
        // is the user's own: a card in a slot with no shipped entry, or a
        // card moved there. The whole entry is saved.
        if (slotArray && !IsSameCard (curEntry, defaultArr, defIdx))
        {
            delta.push_back (curEntry);
            continue;
        }

        (void) TryGetBoolField (curEntry, "enabled", curEn);
        if (defIdx >= 0 && defaultArr.GetArrayElement ((size_t) defIdx).GetType() == JsonType::Object)
        {
            const JsonValue &  defEntry = defaultArr.GetArrayElement ((size_t) defIdx);

            (void) TryGetBoolField (defEntry, "enabled", defEn);

            if (slotArray)
            {
                (void) TryFindTypedField (curEntry, "ports",    JsonType::Array,  curPorts);
                (void) TryFindTypedField (defEntry, "ports",    JsonType::Array,  defPorts);
                (void) TryFindTypedField (curEntry, "switches", JsonType::Object, curSwitches);
                (void) TryFindTypedField (defEntry, "switches", JsonType::Object, defSwitches);
                (void) TryFindTypedField (curEntry, "network",  JsonType::Object, curNetwork);
                (void) TryFindTypedField (defEntry, "network",  JsonType::Object, defNetwork);
            }
        }

        // A card's connector list is a setting in its own right: detaching
        // the second Disk ][ drive edits `ports` and leaves `enabled` alone.
        // Diffing the enabled bit by itself threw that edit away -- the
        // dialog applied it live, nothing reached the user file, and the
        // drive was back the next time the machine or the dialog loaded.
        // A Super Serial Card's switches and a network card's settings are
        // settings of the same kind.
        portsDiffer    = curPorts != nullptr &&
                         (defPorts == nullptr || !AreJsonEqual (*curPorts, *defPorts));
        switchesDiffer = curSwitches != nullptr &&
                         (defSwitches == nullptr || !AreJsonEqual (*curSwitches, *defSwitches));
        networkDiffer  = curNetwork != nullptr &&
                         (defNetwork == nullptr || !AreJsonEqual (*curNetwork, *defNetwork));

        if (curEn != defEn || portsDiffer || switchesDiffer || networkDiffer)
        {
            std::vector<std::pair<std::string, JsonValue>>  obj;
            std::string                                     type;
            int                                             slot = -1;

            if (slotArray)
            {
                if (TryGetIntField (curEntry, "slot", slot))
                {
                    obj.emplace_back ("slot", JsonValue ((double) slot));
                }
            }
            else
            {
                if (TryGetStringField (curEntry, "type", type))
                {
                    obj.emplace_back ("type", JsonValue (type));
                }
            }

            obj.emplace_back ("enabled", JsonValue (curEn));

            if (portsDiffer)
            {
                obj.emplace_back ("ports", *curPorts);
            }

            if (switchesDiffer)
            {
                obj.emplace_back ("switches", *curSwitches);
            }

            if (networkDiffer)
            {
                obj.emplace_back ("network", *curNetwork);
            }

            delta.emplace_back (JsonValue (std::move (obj)));
        }
    }

    if (slotArray)
    {
        AddShippedCardChanges (currentArr, defaultArr, delta);
    }

    result = JsonValue (std::move (delta));

Error:
    return result;
}





////////////////////////////////////////////////////////////////////////////////
//
//  UserConfigStore::AddShippedCardChanges
//
//  Adds an entry for a shipped card that the current slots don't have, or
//  MergeHardwareArray would put it back. The entry turns the card off. Also
//  adds an entry for a shipped card in its slot when the user has a second one
//  in a slot with no shipped card, or MergeHardwareArray would treat the second
//  one as the shipped card, moved.
//
////////////////////////////////////////////////////////////////////////////////

void UserConfigStore::AddShippedCardChanges (
    const JsonValue         & currentArr,
    const JsonValue         & defaultArr,
    std::vector<JsonValue>  & delta)
{
    JsonValue          saved   (std::vector<JsonValue> { delta });
    std::vector<bool>  matched (delta.size(), false);



    for (size_t i = 0; i < defaultArr.GetArraySize(); ++i)
    {
        const JsonValue  & defEntry    = defaultArr.GetArrayElement (i);
        int                slot        = -1;
        int                savedIdx    = -1;
        int                currentIdx  = -1;
        int                movedIdx    = -1;
        bool               isInstalled = true;

        if (!TryGetIntField (defEntry, "slot", slot))
        {
            continue;
        }

        savedIdx = FindSlotByNumber (saved, slot);

        if (savedIdx >= 0)
        {
            matched[(size_t) savedIdx] = true;
            continue;
        }

        currentIdx = FindSlotByNumber (currentArr, slot);
        movedIdx   = FindMovedCard (defEntry, defaultArr, saved, matched);

        if (currentIdx < 0 && movedIdx >= 0)
        {
            matched[(size_t) movedIdx] = true;
            continue;
        }

        (void) TryGetBoolField (defEntry, "enabled", isInstalled);

        if (isInstalled && (currentIdx < 0 || movedIdx >= 0))
        {
            std::vector<std::pair<std::string, JsonValue>>  obj;

            obj.emplace_back ("slot",    JsonValue ((double) slot));
            obj.emplace_back ("enabled", JsonValue (currentIdx >= 0));
            delta.emplace_back (JsonValue (std::move (obj)));
        }
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  UserConfigStore::IsObjectArray
//
////////////////////////////////////////////////////////////////////////////////

bool UserConfigStore::IsObjectArray (const JsonValue & v)
{
    size_t  i         = 0;
    bool    allAreObj = v.GetType() == JsonType::Array;



    for (i = 0; allAreObj && i < v.GetArraySize(); ++i)
    {
        allAreObj = v.GetArrayElement (i).GetType() == JsonType::Object;
    }

    return allAreObj;
}





////////////////////////////////////////////////////////////////////////////////
//
//  UserConfigStore::UserConfigStore
//
////////////////////////////////////////////////////////////////////////////////

UserConfigStore::UserConfigStore (const std::wstring & userDir)
    : m_userDir (userDir)
{
}





////////////////////////////////////////////////////////////////////////////////
//
//  UserConfigStore::GetUserPrefsFilePath
//
////////////////////////////////////////////////////////////////////////////////

std::wstring UserConfigStore::GetUserPrefsFilePath() const
{
    return JoinPath (m_userDir, GetUserPrefsFilename());
}





////////////////////////////////////////////////////////////////////////////////
//
//  UserConfigStore::GetUserFilePath
//
////////////////////////////////////////////////////////////////////////////////

std::wstring UserConfigStore::GetUserFilePath (const std::string & machineName) const
{
    UNREFERENCED_PARAMETER (machineName);
    return GetUserPrefsFilePath();
}





////////////////////////////////////////////////////////////////////////////////
//
//  UserConfigStore::LoadAll
//
//  Unified user prefs JSON shape:
//
//  {
//    "global": { ...GlobalUserPrefs fields... },
//    "machines": {
//      "Apple //e Enhanced": { "$cassoMachineVersion": 2, ...user overrides... },
//      "Apple ][+":          { "$cassoMachineVersion": 1, ...user overrides... }
//    }
//  }
//
//  Machine entries are keyed by display name, matching the existing
//  variantOverrides pattern. The per-machine version stamp remains
//  inside each entry so MachineConfigUpgrade::MigrateUserConfig can run
//  independently for each machine.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT UserConfigStore::LoadAll (
    GlobalUserPrefs  & prefs,
    IFileSystem      & fs,
    LoadReport       & outReport)
{
    std::lock_guard<std::mutex>  guard (m_lock);



    return LoadAllLocked (prefs, fs, outReport);
}





////////////////////////////////////////////////////////////////////////////////
//
//  UserConfigStore::LoadAllLocked
//
//  LoadAll's body, for a caller that has m_lock.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT UserConfigStore::LoadAllLocked (
    GlobalUserPrefs  & prefs,
    IFileSystem      & fs,
    LoadReport       & outReport)
{
    HRESULT         hr         = S_OK;
    HRESULT         hrPreserve = S_OK;
    std::wstring    path       = GetUserPrefsFilePath();
    std::string     text;
    JsonValue       root;
    JsonParseError  err;
    bool            hasText    = false;



    //  Only this thread reads the prefs. A save from another thread writes
    //  the global section on disk back verbatim (GetPrefsForCaller).
    m_prefs      = &prefs;
    m_prefsOwner = std::this_thread::get_id();
    m_machinePrefs.clear();
    m_savedMachines.clear();
    m_hasReadFile = false;
    outReport = LoadReport {};

    // Recorded before anything can change it, because a failure past this
    // point moves or replaces the file and the caller still has to say which
    // of the two states it started from.
    outReport.hadPrefsFile = fs.Exists (path);

    if (!outReport.hadPrefsFile)
    {
        bool  fFoundLegacy = false;

        hr = MigrateLegacyFiles (prefs, fs, fFoundLegacy, outReport.skippedLegacyFiles);
        CHR (hr);

        // The migration wrote the document, so this store knows its contents
        // as surely as if it had read them.
        m_hasReadFile = true;

        // No unified file and nothing legacy to carry forward: a genuine
        // first run, so start from struct defaults.
        if (!fFoundLegacy)
        {
            prefs = GlobalUserPrefs {};
        }

        BAIL_OUT_IF (true, S_OK);
    }

    hr = fs.ReadAllText (path, text);
    CHR (hr);

    // Only now. A read that never happened has established nothing, and a
    // store that believes otherwise stops going back for the file when a
    // transient lock clears -- which would leave every machine on shipped
    // defaults for the rest of the session over a file that reads fine.
    hasText       = true;
    m_hasReadFile = true;

    // A file that exists but will not parse is the case worth explaining:
    // the user still has settings, we just cannot read them. Capture where
    // the parse broke so the caller can say so instead of quietly starting
    // over with defaults.
    hr = JsonParser::Parse (text, root, err);
    CHRF (hr, outReport.parseDetail = std::format (L"{}\n\nline {}, column {}: {}",
                                                   path,
                                                   err.line,
                                                   err.column,
                                                   TextEncoding::Utf8ToWide (err.message)));

    hr = LoadCombinedJson (root, prefs);
    CHR (hr);

Error:
    // A file that read but did not load is the one case where the bytes are in
    // hand and the original is worth nothing where it is. Moving it aside is
    // what buys back the right to write: the user keeps every byte under a
    // name they can open, and the next save creates a fresh file rather than
    // overwriting settings they can still repair.
    //
    // A preservation that FAILED leaves the original in place, and the latch
    // set below refuses every save until a later load succeeds. That outlasts
    // the condition on purpose: the file being readable again is not the same
    // as this store holding what is in it, and the caller has by then reset
    // its prefs to defaults.
    if (FAILED (hr) && hasText)
    {
        hrPreserve = PreserveUnreadableFile (text, fs, outReport.preservedPath);
        IGNORE_RETURN_VALUE (hrPreserve, S_OK);
    }

    // A load that failed and left the file where it was means this store's
    // prefs are not a continuation of that file. Saves stay refused until a
    // later load succeeds, because the alternative is writing the caller's
    // fallback defaults over settings that were only ever unreachable.
    m_loadUnresolved = FAILED (hr) && outReport.preservedPath.empty();

    // After a failed load the caller resets its prefs to defaults. The machine
    // deltas that did load are in no file once theirs was moved aside, so the
    // next save writes all of them.
    if (SUCCEEDED (hr))
    {
        m_savedGlobal = prefs.ToJson();
    }
    else
    {
        m_savedGlobal = GlobalUserPrefs {}.ToJson();
        m_savedMachines.clear();
    }

    if (m_isTemporary && !m_temporaryPrefs.IsStarted())
    {
        m_temporaryPrefs.Start (prefs);
    }

    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  UserConfigStore::ReadGlobalPrefs
//
//  The global section of the prefs file as it is on disk now, for a value
//  another running Casso may have written since this one loaded. Unlike
//  LoadAll it migrates nothing, caches nothing and never moves a file
//  aside: a file that will not read or parse is only a failed read.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT UserConfigStore::ReadGlobalPrefs (
    IFileSystem      & fs,
    GlobalUserPrefs  & outPrefs) const
{
    HRESULT            hr        = S_OK;
    std::string        text;
    JsonValue          root;
    JsonParseError     err;
    const JsonValue  * global    = nullptr;
    bool               hasGlobal = false;



    outPrefs = GlobalUserPrefs {};

    hr = fs.ReadAllText (GetUserPrefsFilePath(), text);
    CHR (hr);

    hr = JsonParser::Parse (text, root, err);
    CHR (hr);

    global    = FindObjectValue (root, kpszGlobalKey);
    hasGlobal = global != nullptr;
    CBREx (hasGlobal, HRESULT_FROM_WIN32 (ERROR_INVALID_DATA));

    hr = outPrefs.FromJson (*global);
    CHR (hr);

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  UserConfigStore::PreserveUnreadableFile
//
//  Sets the unreadable prefs file aside so a later save cannot destroy it.
//
//  The copy is written BEFORE the original is removed. Ordering it the other
//  way makes the copy worthless: the original is the thing being protected, so
//  a copy that did not land must not cost the user the file it was copying.
//
//  outPreservedPath is set only when both steps succeeded, so a caller can
//  read a non-empty path as "every byte is safe under this name".
//
////////////////////////////////////////////////////////////////////////////////

HRESULT UserConfigStore::PreserveUnreadableFile (
    const std::string  & text,
    IFileSystem        & fs,
    std::wstring       & outPreservedPath) const
{
    HRESULT       hr        = S_OK;
    HRESULT       hrCleanup = S_OK;
    std::wstring  preserved;
    time_t        when      = 0;
    bool          wroteCopy = false;



    outPreservedPath.clear();

    when      = m_timestamp ? m_timestamp() : time (nullptr);
    preserved = JoinPath (m_userDir, GetPreservedPrefsFilename (when));

    hr = fs.WriteAllText (preserved, text);
    CHR (hr);

    wroteCopy = true;

    hr = fs.Delete (GetUserPrefsFilePath());
    CHR (hr);

    outPreservedPath = preserved;

Error:
    // The copy exists to make removing the original safe. An original that
    // could not be removed is still intact, so the copy now protects nothing,
    // and leaving it would stack up one more every launch for as long as the
    // file stays both unreadable and undeletable.
    if (FAILED (hr) && wroteCopy)
    {
        hrCleanup = fs.Delete (preserved);
        IGNORE_RETURN_VALUE (hrCleanup, S_OK);
    }

    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  UserConfigStore::SaveAll
//
//  An existing file's update fields stay as they are: Casso Explorer and other
//  running Cassos write them, and only SaveUpdateFields changes them.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT UserConfigStore::SaveAll (
    const GlobalUserPrefs & prefs,
    IFileSystem           & fs) const
{
    std::lock_guard<std::mutex>  guard  (m_lock);
    GlobalUserPrefs              merged = GetPrefsToWrite (prefs);



    return SaveCombinedJson (&merged, fs, nullptr);
}





////////////////////////////////////////////////////////////////////////////////
//
//  UserConfigStore::SaveUpdateFields
//
//  Every other field comes from the file, so an app with no other use for the
//  global section can write here. With no file yet, the load runs any legacy
//  migration first, since the file written here would otherwise prevent it.
//
//  m_lock is locked before the file, as in every other save. In the opposite
//  order, two threads could each wait for the other's lock.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT UserConfigStore::SaveUpdateFields (
    const GlobalUserPrefs & prefs,
    IFileSystem           & fs)
{
    std::lock_guard<std::mutex>  guard (m_lock);



    return fs.RunLocked (GetUserPrefsFilePath(), [&] ()
    {
        HRESULT          hr      = S_OK;
        GlobalUserPrefs  stored;
        LoadReport       report;
        bool             hasFile = fs.Exists (GetUserPrefsFilePath());



        if (hasFile)
        {
            hr = ReadGlobalPrefs (fs, stored);
        }
        else
        {
            hr      = LoadAllLocked (stored, fs, report);
            m_prefs = nullptr;
        }

        CHR (hr);

        stored.CopyUpdateFieldsFrom (GetPrefsToWrite (prefs));

        hr = SaveCombinedJson (&stored, fs, nullptr, GlobalWrite::Whole);
        CHR (hr);

    Error:
        return hr;
    });
}





////////////////////////////////////////////////////////////////////////////////
//
//  UserConfigStore::Load
//
//  Produces the effective machine config: the shipped defaults with the user's
//  saved deltas merged over them, migrating an out-of-date delta on the way.
//
//  Deltas are stored rather than whole configs, which is the design decision
//  everything else here follows from. A user who changed one slot keeps
//  receiving every other improvement when a machine definition ships updated;
//  storing the full config would freeze them at whatever the file looked like
//  the day they touched it.
//
//  That is also why migration is needed at all. A delta names keys in a schema,
//  so when the shipped schema moves the delta has to move with it, or it starts
//  referring to keys that no longer exist. Three conditions trigger it: an
//  older version stamp, a MISSING stamp (which predates versioning), and a
//  legacy alias key.
//
//  Migration failure is deliberately non-fatal -- the un-migrated content is
//  used as-is. A config that fails to upgrade is far better than a machine
//  that will not load, and the canonicalize-and-save below is idempotent, so a
//  half-migrated file settles on the next run rather than compounding.
//
//  The lazy first-load path handles the case where nothing is cached yet and a
//  prefs file exists on disk. It accepts both shapes the file has had -- the
//  current combined form with a machines key, and the older bare per-machine
//  object -- so an upgrade from an older build finds its settings.
//
//  A machine with no saved prefs at all returns the defaults untouched, which
//  is the common case and costs nothing.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT UserConfigStore::Load (
    const std::string  & machineName,
    const JsonValue    & defaultJson,
    IFileSystem        & fs,
    JsonValue          & outMerged) const
{
    std::lock_guard<std::mutex>  guard (m_lock);



    return LoadLocked (machineName, defaultJson, fs, outMerged);
}





////////////////////////////////////////////////////////////////////////////////
//
//  UserConfigStore::LoadLocked
//
//  Load's body, for a caller that has m_lock.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT UserConfigStore::LoadLocked (
    const std::string  & machineName,
    const JsonValue    & defaultJson,
    IFileSystem        & fs,
    JsonValue          & outMerged) const
{
    return LoadMerged (machineName, defaultJson, fs, nullptr, false, outMerged);
}





////////////////////////////////////////////////////////////////////////////////
//
//  UserConfigStore::ResolveCards
//
////////////////////////////////////////////////////////////////////////////////

HRESULT UserConfigStore::ResolveCards (
    const std::string        & machineName,
    const JsonValue          & defaultJson,
    const std::vector<bool>  & takeStock,
    IFileSystem              & fs,
    JsonValue                & outMerged) const
{
    std::lock_guard<std::mutex>  guard (m_lock);



    return LoadMerged (machineName, defaultJson, fs, &takeStock, true, outMerged);
}





////////////////////////////////////////////////////////////////////////////////
//
//  UserConfigStore::PreviewCards
//
////////////////////////////////////////////////////////////////////////////////

HRESULT UserConfigStore::PreviewCards (
    const std::string        & machineName,
    const JsonValue          & defaultJson,
    const std::vector<bool>  & takeStock,
    IFileSystem              & fs,
    JsonValue                & outMerged) const
{
    std::lock_guard<std::mutex>  guard (m_lock);



    return LoadMerged (machineName, defaultJson, fs, &takeStock, false, outMerged);
}





////////////////////////////////////////////////////////////////////////////////
//
//  UserConfigStore::GetCardConflicts
//
////////////////////////////////////////////////////////////////////////////////

std::vector<MachineCardConflict> UserConfigStore::GetCardConflicts (const std::string & machineName) const
{
    std::lock_guard<std::mutex>  guard (m_lock);
    auto                         found = m_cardConflicts.find (machineName);



    return found != m_cardConflicts.end() ? found->second : std::vector<MachineCardConflict>();
}





////////////////////////////////////////////////////////////////////////////////
//
//  UserConfigStore::LoadMerged
//
//  Load, and ResolveCards or PreviewCards when takeStock isn't null, for a
//  caller that has m_lock.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT UserConfigStore::LoadMerged (
    const std::string        & machineName,
    const JsonValue          & defaultJson,
    IFileSystem              & fs,
    const std::vector<bool>  * takeStock,
    bool                       isSaving,
    JsonValue                & outMerged) const
{
    HRESULT              hr            = S_OK;
    std::string          userContent;
    JsonValue            userJson;
    JsonValue            baseCards;
    const JsonValue    * savedBase     = nullptr;
    JsonParseError       parseErr;
    int                  defaultVer    = 0;
    int                  userVer       = 0;
    bool                 fNeedMigrate  = false;
    bool                 fHasLegacyKey = false;
    bool                 hasUserPrefs  = false;
    auto                 found         = m_machinePrefs.find (machineName);



    m_cardConflicts.erase (machineName);

    if (found == m_machinePrefs.end() && !m_hasReadFile && fs.Exists (GetUserPrefsFilePath()))
    {
        GlobalUserPrefs  fallbackPrefs;
        JsonValue        root;


        hr = fs.ReadAllText (GetUserPrefsFilePath(), userContent);
        CHR (hr);

        m_hasReadFile = true;

        hr = JsonParser::Parse (userContent, root, parseErr);
        CHR (hr);

        if (FindObjectValue (root, kpszMachinesKey) != nullptr)
        {
            hr = LoadCombinedJson (root, fallbackPrefs);

            // The machines are cached by the time this returns, and the only
            // thing it can fail on here is the global section -- which this
            // path parses into a local and throws away. Failing over it would
            // cost a caller that came for one machine's delta the delta it
            // came for, and every such caller treats the failure as "nothing
            // saved for this machine" rather than "read the file again".
            IGNORE_RETURN_VALUE (hr, S_OK);
        }
        else if (root.GetType() == JsonType::Object)
        {
            m_machinePrefs[machineName] = root;
        }

        found = m_machinePrefs.find (machineName);
    }

    hasUserPrefs = (found != m_machinePrefs.end());

    if (!hasUserPrefs)
    {
        // Nothing saved for this machine, so the defaults are the answer.
        outMerged = defaultJson;
    }

    BAIL_OUT_IF (!hasUserPrefs, S_OK);

    userJson = found->second;
    defaultVer = ExtractVersion (defaultJson);
    userVer    = ExtractVersion (userJson);
    fHasLegacyKey = HasLegacyVersionAlias (userJson);
    fNeedMigrate = (defaultVer > 0 && userVer > 0 && userVer < defaultVer)
                || (userVer == 0)
                || fHasLegacyKey;

    if (fNeedMigrate)
    {
        hr = MigrateMachinePrefs (machineName, defaultJson, fs, userJson);
        CHR (hr);
    }

    savedBase = FindObjectValue (userJson, kpszStockCardsKey);

    if (savedBase != nullptr)
    {
        baseCards = *savedBase;
        userJson  = RemoveKey (userJson, kpszStockCardsKey);
    }

    outMerged = MergeJson (defaultJson, userJson);

    if (baseCards.GetType() == JsonType::Object)
    {
        hr = MergeStockCards (machineName, defaultJson, userJson, baseCards, fs, takeStock, isSaving, outMerged);
        CHR (hr);
    }

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  UserConfigStore::MigrateMachinePrefs
//
//  Upgrades a machine's out-of-date delta to the shipped schema, caches it
//  with the default's version stamp and saves, for a caller that has m_lock.
//  inOutUserJson is the delta, and becomes the migrated one.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT UserConfigStore::MigrateMachinePrefs (
    const std::string  & machineName,
    const JsonValue    & defaultJson,
    IFileSystem        & fs,
    JsonValue          & inOutUserJson) const
{
    HRESULT              hr         = S_OK;
    std::string          userContent;
    std::string          migrated;
    JsonValue            canonicalJson;
    JsonParseError       parseErr;
    JsonWriter::Options  opts;
    bool                 fRewritten = false;



    opts.fPretty = true;
    hr = JsonWriter::Write (inOutUserJson, opts, userContent);
    CHR (hr);

    migrated = userContent;

    // The default's port list is the template the external-drive fold
    // materializes: a user array replaces the default's wholesale, so a
    // delta naming one port would leave the machine with one connector.
    {
        const JsonValue *  defaultPorts = nullptr;

        if (!defaultJson.HasArray ("ports", defaultPorts))
        {
            defaultPorts = nullptr;
        }

        // Whether anything actually moved does not change what happens
        // next -- the canonicalize/save below is idempotent either way.
        hr = MachineConfigUpgrade::MigrateUserConfig (
                 userContent, defaultPorts, migrated, fRewritten);
    }

    if (FAILED (hr))
    {
        migrated = userContent;
        hr = S_OK;
    }

    hr = JsonParser::Parse (migrated, inOutUserJson, parseErr);
    CHR (hr);

    canonicalJson = CanonicalizeVersionStamp (inOutUserJson, ExtractVersion (defaultJson));
    m_machinePrefs[machineName] = canonicalJson;
    inOutUserJson = canonicalJson;

    // Non-fatal, per Load's banner: the canonicalize-and-save is
    // idempotent, so a write that could not land settles on the next run.
    // Failing here instead would turn an unreadable prefs file into a
    // failed machine load, which EmulatorShell answers with an assert.
    hr = SaveWithGlobalPrefs (fs, nullptr);
    IGNORE_RETURN_VALUE (hr, S_OK);

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  UserConfigStore::SaveDelta
//
////////////////////////////////////////////////////////////////////////////////

HRESULT UserConfigStore::SaveDelta (
    const std::string  & machineName,
    const JsonValue    & currentJson,
    const JsonValue    & defaultJson,
    IFileSystem        & fs) const
{
    std::lock_guard<std::mutex>  guard (m_lock);



    return SaveDeltaLocked (machineName, currentJson, defaultJson, fs);
}





////////////////////////////////////////////////////////////////////////////////
//
//  UserConfigStore::SaveDeltaLocked
//
//  SaveDelta's body, for a caller that has m_lock.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT UserConfigStore::SaveDeltaLocked (
    const std::string  & machineName,
    const JsonValue    & currentJson,
    const JsonValue    & defaultJson,
    IFileSystem        & fs) const
{
    HRESULT      hr       = S_OK;
    JsonValue    delta;
    JsonValue    saved;
    auto         found    = m_machinePrefs.find (machineName);
    bool         hasEntry = false;



    hasEntry = (found != m_machinePrefs.end());

    if (hasEntry)
    {
        saved = found->second;
    }

    KeepBeforeTemporary (machineName);

    delta = AddStockCards (DiffJson (currentJson, defaultJson), defaultJson);
    m_machinePrefs[machineName] = delta;

    hr = SaveWithGlobalPrefs (fs, nullptr);
    CHR (hr);

Error:
    // A refused write leaves the old delta on disk, so the cache has to hold
    // the old delta too. Keeping the new one makes every later read answer
    // with a value that was never saved, and makes the next successful save
    // write it without the user asking again.
    if (FAILED (hr))
    {
        if (hasEntry)
        {
            m_machinePrefs[machineName] = saved;
        }
        else
        {
            m_machinePrefs.erase (machineName);
        }
    }

    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  UserConfigStore::MergeStockCards
//
//  When the stock cards differ from the ones the user's changes were made
//  from, ioMerged gets the cards MachineCards::Merge returns. Without
//  takeStock they are saved when there are no conflicts; otherwise
//  GetCardConflicts returns the conflicts and the settings stay as they were.
//  With takeStock, which has the user's picks, they are saved when isSaving
//  is true.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT UserConfigStore::MergeStockCards (
    const std::string        & machineName,
    const JsonValue          & defaultJson,
    const JsonValue          & userJson,
    const JsonValue          & baseCards,
    IFileSystem              & fs,
    const std::vector<bool>  * takeStock,
    bool                       isSaving,
    JsonValue                & ioMerged) const
{
    HRESULT                           hr         = S_OK;
    HRESULT                           hrSave     = S_OK;
    std::string                       baseText   = JsonWriter::Write (baseCards);
    std::string                       stockText  = JsonWriter::Write (GetCards (defaultJson));
    JsonValue                         baseRoot   = defaultJson;
    std::string                       merged;
    std::vector<MachineCardConflict>  conflicts;
    bool                              hasPicks   = takeStock != nullptr;



    BAIL_OUT_IF (baseText == stockText, S_OK);

    hr = MachineCards::Splice (baseText, baseRoot);
    CHR (hr);

    hr = MachineCards::Merge (baseText,
                              stockText,
                              JsonWriter::Write (GetCards (MergeJson (baseRoot, userJson))),
                              takeStock != nullptr ? *takeStock : std::vector<bool>(),
                              merged,
                              conflicts);
    CHR (hr);

    hr = MachineCards::Splice (merged, ioMerged);
    CHR (hr);

    if (!hasPicks)
    {
        isSaving = conflicts.empty();
    }

    if (!hasPicks && !isSaving)
    {
        m_cardConflicts[machineName] = conflicts;
    }

    BAIL_OUT_IF (!isSaving, S_OK);

    m_machinePrefs[machineName] = AddStockCards (DiffJson (ioMerged, defaultJson), defaultJson);

    // As with a migration, a write that didn't land is made again by the next
    // load.
    hrSave = SaveWithGlobalPrefs (fs, nullptr);
    IGNORE_RETURN_VALUE (hrSave, S_OK);

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  UserConfigStore::GetCards
//
//  The languageCard, slots and ports keys of a machine config, those it has.
//
////////////////////////////////////////////////////////////////////////////////

JsonValue UserConfigStore::GetCards (const JsonValue & root)
{
    std::vector<std::pair<std::string, JsonValue>>  cards;



    if (root.GetType() == JsonType::Object)
    {
        for (const auto & [key, value] : root.GetObjectEntries())
        {
            if (key == kpszLanguageCardKey || key == MachineCards::kpszSlotsKey || key == MachineCards::kpszPortsKey)
            {
                cards.emplace_back (key, value);
            }
        }
    }

    return JsonValue (std::move (cards));
}





////////////////////////////////////////////////////////////////////////////////
//
//  UserConfigStore::AddStockCards
//
//  A delta that changes the machine's cards gets the stock cards it was made
//  from; any other delta is returned as it is.
//
////////////////////////////////////////////////////////////////////////////////

JsonValue UserConfigStore::AddStockCards (const JsonValue & delta, const JsonValue & defaultJson)
{
    std::vector<std::pair<std::string, JsonValue>>  entries;
    bool                                            isCardDelta = false;



    if (delta.GetType() == JsonType::Object)
    {
        isCardDelta = !GetCards (delta).GetObjectEntries().empty();
    }

    if (!isCardDelta)
    {
        return delta;
    }

    entries = delta.GetObjectEntries();
    entries.emplace_back (kpszStockCardsKey, GetCards (defaultJson));

    return JsonValue (std::move (entries));
}





////////////////////////////////////////////////////////////////////////////////
//
//  UserConfigStore::RemoveKey
//
////////////////////////////////////////////////////////////////////////////////

JsonValue UserConfigStore::RemoveKey (const JsonValue & root, const std::string & key)
{
    std::vector<std::pair<std::string, JsonValue>>  entries;



    for (const auto & [entryKey, value] : root.GetObjectEntries())
    {
        if (entryKey != key)
        {
            entries.emplace_back (entryKey, value);
        }
    }

    return JsonValue (std::move (entries));
}





////////////////////////////////////////////////////////////////////////////////
//
//  UserConfigStore::Reset
//
//  Discards a machine's saved overrides so it falls back to the shipped
//  defaults.
//
//  Erasing the cache entry is not enough on its own, which is the whole
//  reason this function is more than one line. BuildCombinedJson reads the
//  existing file back and merges every machine it finds there, so the entry
//  erased here returns from disk before the document is written and the file
//  comes out unchanged. The erasure set is what the read-back consults: the
//  machine goes in before the save and comes out after it, so exactly one
//  write suppresses exactly one entry.
//
//  The set is deliberately NOT session-lifetime state. After a successful
//  write neither the file nor the cache holds the entry, so every later save
//  already produces a document without it and a surviving tombstone would buy
//  nothing. It would cost something, though: anything that legitimately put
//  the machine back -- another store over the same directory, or the user
//  editing the file -- would be deleted again by the next save.
//
//  Two obligations fall on the caller, neither of which this function can
//  discharge. A merged config still held for this machine is stale, so saving
//  it back restores exactly what was erased; re-Load first. And another store
//  open over the same directory that still holds the machine in its own cache
//  will write it back on its next save, so reset through the store that owns
//  the machine's state.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT UserConfigStore::Reset (
    const std::string  & machineName,
    IFileSystem        & fs) const
{
    std::lock_guard<std::mutex>  guard    (m_lock);
    HRESULT                      hr       = S_OK;
    JsonValue                    saved;
    auto                         found    = m_machinePrefs.find (machineName);
    bool                         hasEntry = false;
    bool                         hasFile  = false;



    KeepBeforeTemporary (machineName);

    hasEntry = (found != m_machinePrefs.end());

    if (hasEntry)
    {
        saved = found->second;
        m_machinePrefs.erase (found);
    }

    // Nothing on disk is nothing to erase from, and writing an empty document
    // here would cost a user upgrading from an older build everything they
    // have. LoadAll gates the legacy-file migration on the unified file being
    // absent, so creating one strands GlobalUserPrefs.json and every
    // <machine>_user.json permanently unread.
    hasFile = fs.Exists (GetUserPrefsFilePath());
    BAIL_OUT_IF (!hasFile, S_OK);

    hr = SaveWithGlobalPrefs (fs, &machineName);
    CHR (hr);

Error:
    // The write is what removes the entry from the file, so a write that
    // failed leaves it there and the cache has to agree. Dropping it anyway
    // makes Load answer with the shipped defaults for the rest of the session
    // over overrides that are still on disk.
    if (FAILED (hr) && hasEntry)
    {
        m_machinePrefs[machineName] = saved;
    }

    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  UserConfigStore::UpdateUiPrefs
//
//  Loads a machine's config, splices `values` into its uiPrefs and saves the
//  delta under one lock, so a save from another thread cannot land between
//  the read and the write and be overwritten by it.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT UserConfigStore::UpdateUiPrefs (
    const std::string                                     & machineName,
    const JsonValue                                       & defaultJson,
    const std::vector<std::pair<std::string, JsonValue>>  & values,
    IFileSystem                                           & fs) const
{
    std::lock_guard<std::mutex>  guard (m_lock);
    HRESULT                      hr    = S_OK;
    JsonValue                    mergedJson;
    JsonValue                    updatedJson;



    hr = LoadLocked (machineName, defaultJson, fs, mergedJson);
    CHR (hr);

    BAIL_OUT_IF (mergedJson.GetType() != JsonType::Object, S_OK);

    updatedJson = SpliceUiPrefs (mergedJson, values);

    hr = SaveDeltaLocked (machineName, updatedJson, defaultJson, fs);
    CHR (hr);

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  UserConfigStore::GetPrefsForCaller
//
//  Returns the prefs LoadAll bound when the caller is the thread that ran
//  LoadAll, and null otherwise. With null prefs, BuildCombinedJson writes
//  the global section on disk back verbatim, so a save from another thread
//  writes its machine delta without reading prefs that the LoadAll thread
//  may be changing.
//
////////////////////////////////////////////////////////////////////////////////

const GlobalUserPrefs * UserConfigStore::GetPrefsForCaller() const
{
    return (std::this_thread::get_id() == m_prefsOwner) ? m_prefs : nullptr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  UserConfigStore::BuildCombinedJson
//
//  Assembles the whole prefs document -- global settings plus every machine's
//  deltas -- ready to write.
//
//  The on-disk file is READ BACK and merged under the in-memory entries, which
//  is the point of this function. m_machinePrefs is populated lazily, one
//  machine at a time as they are loaded, so a save that fires before some
//  machine has ever been loaded this session would otherwise write a document
//  omitting it -- silently deleting that machine's settings from disk. Reading
//  first preserves what this process never touched.
//
//  An in-memory entry is not always the newer one, since another running Casso
//  may have saved since this store read the file. So only the keys this store
//  changed go over the ones on disk; see BuildGlobal and BuildMachine.
//
//  The global section is preserved the same way, and for the same reason. A
//  null `prefs` means this store never ran LoadAll, so it holds no global
//  state at all: most stores the app builds are short-lived helpers that only
//  read or rewrite one machine delta. Emitting struct defaults for those would
//  overwrite every global preference on disk with a value nobody chose, so the
//  on-disk object is carried through verbatim instead. With no prefs and
//  nothing on disk the key is omitted, which LoadCombinedJson already reads as
//  constructed defaults.
//
//  Reset is the one caller that needs an on-disk entry left out, which is what
//  `omitMachine` is for. The skip belongs to the on-disk pass alone: applying
//  it after the in-memory overlay below would let a Reset followed by a
//  SaveDelta of the same machine write the new delta and then drop it again,
//  which is the same silent loss in the other direction.
//
//  A read or parse failure REFUSES THE SAVE. This function reads the file back
//  precisely because nothing here records what was never loaded, so concluding
//  "there is nothing to preserve" from a failed read asserts the one thing it
//  exists because it does not know. Writing anyway replaces settings that are
//  still on disk and still repairable with a document built from whatever
//  happens to be in memory.
//
//  That does not trap the user. LoadAll moves an unreadable file aside under a
//  stamped name, after which the file is simply absent and saving works
//  normally. What this check cannot see is a store whose load failed over a
//  file it could not move, so SaveCombinedJson holds a separate latch for
//  that; the two are not redundant, and removing either reopens a path that
//  writes fallback defaults over settings that were never lost.
//
//  The merge goes through an ordered map, so machines land in a stable order
//  and the file does not churn between saves.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT UserConfigStore::BuildCombinedJson (
    const GlobalUserPrefs * prefs,
    IFileSystem           & fs,
    const std::string     * omitMachine,
    GlobalWrite             write,
    CombinedJson          & outDocument) const
{
    std::vector<std::pair<std::string, JsonValue>>  root;
    std::vector<std::pair<std::string, JsonValue>>  machines;
    std::map<std::string, JsonValue>                merged;
    std::string                                     existingText;
    JsonValue                                       existing;
    JsonParseError                                  err;
    const JsonValue                               * existingMachines = nullptr;
    const JsonValue                               * existingGlobal   = nullptr;
    JsonValue                                       global;
    HRESULT                                         hr               = S_OK;
    bool                                            isObject         = false;
    bool                                            hasFile          = fs.Exists (GetUserPrefsFilePath());



    outDocument            = CombinedJson {};
    outDocument.hasChanges = !hasFile;

    // Preserve any machines present in the on-disk file that we haven't
    // touched in this process. m_machinePrefs is populated lazily; if a
    // save fires before a given machine has been Load'd, that machine
    // would otherwise be wiped from disk on the next write.
    if (hasFile)
    {
        hr = fs.ReadAllText (GetUserPrefsFilePath(), existingText);
        CHR (hr);

        hr = JsonParser::Parse (existingText, existing, err);
        CHREx (hr, HRESULT_FROM_WIN32 (ERROR_FILE_CORRUPT));

        isObject = (existing.GetType() == JsonType::Object);
        CBREx (isObject, HRESULT_FROM_WIN32 (ERROR_FILE_CORRUPT));

        existingGlobal = FindObjectValue (existing, kpszGlobalKey);

        existingMachines = FindObjectValue (existing, kpszMachinesKey);
        if (existingMachines != nullptr && existingMachines->GetType() == JsonType::Object)
        {
            for (const auto & kv : existingMachines->GetObjectEntries())
            {
                if (omitMachine != nullptr && kv.first == *omitMachine)
                {
                    outDocument.hasChanges = true;
                    continue;
                }

                if (kv.second.GetType() == JsonType::Object)
                {
                    merged[kv.first] = kv.second;
                }
            }
        }
    }

    // The keys changed in memory override the ones on disk.
    for (const auto & kv : m_machinePrefs)
    {
        auto       onDisk    = merged.find (kv.first);
        auto       saved     = m_savedMachines.find (kv.first);
        bool       isChanged = !hasFile || saved == m_savedMachines.end() || !AreJsonEqual (saved->second, kv.second);
        JsonValue  machine;


        if (!isChanged)
        {
            continue;
        }

        machine = BuildMachine (kv.first, kv.second, onDisk != merged.end() ? &onDisk->second : nullptr);

        if (onDisk == merged.end() || !AreJsonEqual (onDisk->second, machine))
        {
            merged[kv.first]       = machine;
            outDocument.hasChanges = true;
        }
    }

    machines.reserve (merged.size());
    for (const auto & kv : merged)
    {
        machines.emplace_back (kv.first, kv.second);
    }

    if (prefs != nullptr)
    {
        BuildGlobal (*prefs, existingGlobal, write, outDocument, global);
        root.emplace_back (kpszGlobalKey, global);
    }
    else if (existingGlobal != nullptr)
    {
        root.emplace_back (kpszGlobalKey, *existingGlobal);
    }

    root.emplace_back (kpszMachinesKey, JsonValue (std::move (machines)));

    outDocument.root = JsonValue (std::move (root));

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  UserConfigStore::BuildGlobal
//
//  The global section to write. The section on disk goes through
//  GlobalUserPrefs before it is compared, so a key from an older build is
//  converted rather than counted as a change.
//
//  A section on disk that isn't an object has nothing to preserve, and is
//  replaced.
//
////////////////////////////////////////////////////////////////////////////////

void UserConfigStore::BuildGlobal (
    const GlobalUserPrefs & prefs,
    const JsonValue       * existing,
    GlobalWrite             write,
    CombinedJson          & outDocument,
    JsonValue             & outGlobal) const
{
    GlobalUserPrefs  mine      = prefs;
    GlobalUserPrefs  stored;
    JsonValue        onDisk;
    HRESULT          hrStored  = E_FAIL;
    bool             isMerging = write == GlobalWrite::Changes;



    if (existing != nullptr)
    {
        hrStored = stored.FromJson (*existing);
    }

    if (SUCCEEDED (hrStored) && isMerging)
    {
        mine.CopyUpdateFieldsFrom (stored);
    }

    WindowTrace::Log ("prefs.store", "prefs",
                      "saving with " + std::to_string (mine.window.debuggerPlacements.size()) +
                      " debugger and " + std::to_string (mine.window.placements.size()) +
                      " main placement(s)");

    outDocument.global = mine.ToJson();
    outGlobal          = outDocument.global;

    if (SUCCEEDED (hrStored))
    {
        onDisk = stored.ToJson();

        if (isMerging && m_savedGlobal.GetType() == JsonType::Object)
        {
            outGlobal = PrefsMerge::ApplyChanges (m_savedGlobal, outDocument.global, onDisk);
        }
    }

    // With nothing to change, the section goes back exactly as it was read.
    if (SUCCEEDED (hrStored) && AreJsonEqual (outGlobal, onDisk))
    {
        outGlobal = *existing;
    }
    else
    {
        outDocument.hasChanges = true;
    }

    IGNORE_RETURN_VALUE (hrStored, S_OK);
}





////////////////////////////////////////////////////////////////////////////////
//
//  UserConfigStore::BuildMachine
//
//  One machine's delta to write. Every delta has a version stamp, because Load
//  migrates one without it as a file from before versioning. Another running
//  Casso may have reset the machine, which removes the stamp with the rest, so
//  it is added again here.
//
////////////////////////////////////////////////////////////////////////////////

JsonValue UserConfigStore::BuildMachine (
    const std::string & machineName,
    const JsonValue   & mine,
    const JsonValue   * existing) const
{
    std::vector<std::pair<std::string, JsonValue>>  entries;
    const JsonValue                               * stamp  = FindObjectValue (mine, kpszVersionKey);
    auto                                            saved  = m_savedMachines.find (machineName);
    JsonValue                                       result = mine;



    if (saved != m_savedMachines.end())
    {
        result = PrefsMerge::ApplyChanges (saved->second, mine, existing != nullptr ? *existing : JsonValue());
    }

    if (stamp != nullptr && FindObjectValue (result, kpszVersionKey) == nullptr)
    {
        entries = result.GetObjectEntries();
        entries.emplace (entries.begin(), kpszVersionKey, *stamp);
        result  = JsonValue (std::move (entries));
    }

    return result;
}





////////////////////////////////////////////////////////////////////////////////
//
//  UserConfigStore::LoadCombinedJson
//
//  Reads a parsed prefs document into the global prefs and the per-machine
//  delta cache.
//
//  A global section that will not load is reported, but only AFTER the
//  machines are cached. The two sections are independent data in one document,
//  and the machines are readable on their own: LoadAll answers a failure by
//  setting the whole file aside, so anything cached here is what the next save
//  puts back. Reporting the failure first instead cost the user their slot
//  configuration and remembered disks over a fault in a different section.
//
//  Only the ROOT being a non-object is an error outright. Everything inside is
//  optional: a missing global section resets to constructed defaults, a
//  missing machines section leaves the cache alone, and any machine entry that
//  is not an object is skipped. A prefs file is user-writable and
//  version-skewed by nature, so one damaged entry must not cost the user every
//  other setting in the file.
//
//  Machine entries are MERGED into the cache rather than replacing it, so
//  loading does not discard deltas for machines this document happens not to
//  mention.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT UserConfigStore::LoadCombinedJson (
    const JsonValue & root,
    GlobalUserPrefs & prefs) const
{
    HRESULT            hr       = S_OK;
    HRESULT            hrGlobal = S_OK;
    const JsonValue  * global   = nullptr;
    const JsonValue  * machines = nullptr;
    bool               isObject = false;



    isObject = (root.GetType() == JsonType::Object);
    CBREx (isObject, E_INVALIDARG);

    global = FindObjectValue (root, kpszGlobalKey);
    if (global != nullptr)
    {
        hrGlobal = prefs.FromJson (*global);
    }

    if (global == nullptr || FAILED (hrGlobal))
    {
        prefs = GlobalUserPrefs {};
    }

    machines = FindObjectValue (root, kpszMachinesKey);
    if (machines != nullptr && machines->GetType() == JsonType::Object)
    {
        for (const auto & kv : machines->GetObjectEntries())
        {
            if (kv.second.GetType() == JsonType::Object)
            {
                m_machinePrefs[kv.first]  = kv.second;
                m_savedMachines[kv.first] = kv.second;
            }
        }
    }

    // Reported last, with the machines already cached.
    hr = hrGlobal;

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  UserConfigStore::SetRunningMachine
//
////////////////////////////////////////////////////////////////////////////////

void UserConfigStore::SetRunningMachine (const MachineConfig & config)
{
    std::lock_guard<std::mutex>  guard (m_lock);



    m_hasTemporaryEnded = (m_isTemporary || m_hasTemporaryEnded) && !config.isTemporary;
    m_isTemporary       = config.isTemporary;

    SyncTemporaryPrefsLocked();

    if (m_isTemporary)
    {
        return;
    }

    for (const auto & [name, settings] : m_beforeTemporary)
    {
        if (name != config.machineId && settings.has_value())
        {
            m_machinePrefs[name] = *settings;
        }
        else if (name != config.machineId)
        {
            m_machinePrefs.erase (name);
        }
    }

    m_beforeTemporary.clear();
}





////////////////////////////////////////////////////////////////////////////////
//
//  UserConfigStore::SyncTemporaryPrefs
//
//  Starts or stops m_temporaryPrefs to match the running machine. A machine
//  switch calls SetRunningMachine on the CPU thread, where the prefs can't be
//  read. The shell then posts a message, and the thread that called LoadAll
//  calls this before it handles any later input.
//
////////////////////////////////////////////////////////////////////////////////

void UserConfigStore::SyncTemporaryPrefs() const
{
    std::lock_guard<std::mutex>  guard (m_lock);



    SyncTemporaryPrefsLocked();
}





////////////////////////////////////////////////////////////////////////////////
//
//  UserConfigStore::SyncTemporaryPrefsLocked
//
//  SyncTemporaryPrefs's body, for a caller that has m_lock.
//
////////////////////////////////////////////////////////////////////////////////

void UserConfigStore::SyncTemporaryPrefsLocked() const
{
    const GlobalUserPrefs  * prefs = GetPrefsForCaller();



    if (prefs != nullptr && m_isTemporary && !m_temporaryPrefs.IsStarted())
    {
        m_temporaryPrefs.Start (*prefs);
    }
    else if (prefs != nullptr && !m_isTemporary && m_temporaryPrefs.IsStarted())
    {
        m_temporaryPrefs.Stop (*prefs);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  UserConfigStore::GetPrefsToWrite
//
//  The preferences to write for `prefs`: without the ones changed only while a
//  temporary machine ran, and without an open window's unsaved edits. For a
//  caller that has m_lock.
//
////////////////////////////////////////////////////////////////////////////////

GlobalUserPrefs UserConfigStore::GetPrefsToWrite (const GlobalUserPrefs & prefs) const
{
    GlobalUserPrefs  written;



    SyncTemporaryPrefsLocked();

    written = m_temporaryPrefs.Remove (prefs);

    for (PrefsWindow window : GlobalUserPrefs::kWindows)
    {
        const std::unique_ptr<GlobalUserPrefs> & baseline = m_unsavedBaselines[(size_t) window];

        if (baseline != nullptr)
        {
            written.CopyEditsFrom (window, *baseline);
        }
    }

    return written;
}





////////////////////////////////////////////////////////////////////////////////
//
//  UserConfigStore::SetUnsavedEdits
//
////////////////////////////////////////////////////////////////////////////////

void UserConfigStore::SetUnsavedEdits (
    PrefsWindow             window,
    const GlobalUserPrefs & baseline)
{
    std::lock_guard<std::mutex>  guard (m_lock);



    m_unsavedBaselines[(size_t) window] = std::make_unique<GlobalUserPrefs> (baseline);
}





////////////////////////////////////////////////////////////////////////////////
//
//  UserConfigStore::ClearUnsavedEdits
//
////////////////////////////////////////////////////////////////////////////////

void UserConfigStore::ClearUnsavedEdits (PrefsWindow window)
{
    std::lock_guard<std::mutex>  guard (m_lock);



    m_unsavedBaselines[(size_t) window].reset();
}





////////////////////////////////////////////////////////////////////////////////
//
//  UserConfigStore::TakeTemporaryEnd
//
////////////////////////////////////////////////////////////////////////////////

bool UserConfigStore::TakeTemporaryEnd()
{
    std::lock_guard<std::mutex>  guard (m_lock);



    return std::exchange (m_hasTemporaryEnded, false);
}





////////////////////////////////////////////////////////////////////////////////
//
//  UserConfigStore::KeepBeforeTemporary
//
//  Copies a machine's settings ahead of the first change made while the
//  running machine is temporary.
//
////////////////////////////////////////////////////////////////////////////////

void UserConfigStore::KeepBeforeTemporary (const std::string & machineName) const
{
    auto  found = m_machinePrefs.find (machineName);



    if (m_isTemporary)
    {
        m_beforeTemporary.try_emplace (machineName, found != m_machinePrefs.end() ? std::optional<JsonValue> (found->second) : std::nullopt);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  UserConfigStore::SaveWithGlobalPrefs
//
//  Saves with the preferences LoadAll loaded, or with the file's global
//  section when it wasn't called or was called on another thread.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT UserConfigStore::SaveWithGlobalPrefs (IFileSystem & fs, const std::string * omitMachine) const
{
    const GlobalUserPrefs           * loaded = GetPrefsForCaller();
    std::optional<GlobalUserPrefs>    prefs;



    if (loaded != nullptr && !m_isTemporary)
    {
        prefs = GetPrefsToWrite (*loaded);
    }

    return SaveCombinedJson (prefs.has_value() ? &*prefs : nullptr, fs, omitMachine);
}





////////////////////////////////////////////////////////////////////////////////
//
//  UserConfigStore::SaveCombinedJson
//
//  The file is read and written back under a lock, so two Cassos saving at
//  once can't lose each other's changes.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT UserConfigStore::SaveCombinedJson (
    const GlobalUserPrefs * prefs,
    IFileSystem           & fs,
    const std::string     * omitMachine,
    GlobalWrite             write) const
{
    HRESULT  hr         = S_OK;
    bool     canAccount = !m_loadUnresolved;



    // A temporary machine's session writes nothing (MachineConfig::isTemporary).
    BAIL_OUT_IF (m_isTemporary, S_OK);

    // A store whose load failed over a file it could not move aside holds
    // nothing it can honestly write. The file is intact and the caller has
    // since reset its prefs to defaults, so the document this would build is
    // those defaults over settings that were never actually lost.
    CBREx (canAccount, HRESULT_FROM_WIN32 (ERROR_FILE_CORRUPT));

    hr = fs.RunLocked (GetUserPrefsFilePath(), [&] () { return WriteCombinedJson (prefs, fs, omitMachine, write); });
    CHR (hr);

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  UserConfigStore::WriteCombinedJson
//
//  A failed write doesn't update what was last saved, so the next save writes
//  the same changes again.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT UserConfigStore::WriteCombinedJson (
    const GlobalUserPrefs * prefs,
    IFileSystem           & fs,
    const std::string     * omitMachine,
    GlobalWrite             write) const
{
    HRESULT              hr       = S_OK;
    JsonWriter::Options  opts;
    CombinedJson         document;
    std::string          text;



    hr = BuildCombinedJson (prefs, fs, omitMachine, write, document);
    CHR (hr);

    if (document.hasChanges)
    {
        opts.fPretty = true;
        hr = JsonWriter::Write (document.root, opts, text);
        CHR (hr);

        hr = fs.WriteAllText (GetUserPrefsFilePath(), text);
        CHR (hr);
    }

    m_savedMachines = m_machinePrefs;

    if (prefs != nullptr && write == GlobalWrite::Changes)
    {
        m_savedGlobal = document.global;
    }

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  UserConfigStore::MigrateLegacyFiles
//
//  One-time upgrade from the old layout -- a global prefs file plus one file
//  per machine -- into the single combined document.
//
//  The order is write-then-delete, and it is the difference between an
//  interrupted upgrade being harmless and being a data loss. The combined file
//  is fully written first; only then are the legacy files removed. A crash
//  between the two leaves both copies on disk, and the next run finds legacy
//  files still present and simply migrates again -- the operation is
//  idempotent. Deleting first would lose everything on any failure to write.
//
//  Legacy per-machine files are DISCOVERED by suffix rather than by asking
//  which machines exist, so a machine that has since been removed from the
//  product still has its settings carried forward instead of stranded.
//
//  Each legacy delta is version-stamped as it is read. Those files predate
//  versioning entirely, so without a stamp every one of them would look
//  un-migratable to Load forever after.
//
//  Finding nothing to migrate is a FIRST RUN, not a failure, and is reported
//  through outFoundLegacy rather than a second success code -- which keeps the
//  caller from having to distinguish two flavors of S_OK.
//
//  A missing legacy global with legacy machine files present still migrates:
//  the global section is written from constructed defaults so the combined
//  document is complete either way.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT UserConfigStore::MigrateLegacyFiles (
    GlobalUserPrefs           & prefs,
    IFileSystem               & fs,
    bool                      & outFoundLegacy,
    std::vector<std::wstring> & outSkipped) const
{
    HRESULT                   hr                = S_OK;
    HRESULT                   hrGlobal          = S_OK;
    std::wstring              legacyGlobalPath  = JoinPath (m_userDir, GetLegacyGlobalPrefsFilename());
    std::wstring              legacySuffix      = GetLegacyUserSuffix();
    std::vector<std::wstring> filenames;
    std::vector<std::wstring> legacyUserFiles;
    std::vector<std::wstring> migratedFiles;
    std::string               text;
    std::string               combinedText;
    JsonValue                 parsed;
    JsonValue                 canonical;
    JsonValue                 legacyGlobalJson;
    JsonParseError            err;
    JsonWriter::Options       opts;
    bool                      fHaveLegacyGlobal = false;
    bool                      fHaveLegacyUsers  = false;
    std::wstring              trace;



    std::vector<std::pair<std::string, JsonValue>>  rootEntries;
    std::vector<std::pair<std::string, JsonValue>>  machines;



    outFoundLegacy    = false;
    outSkipped.clear();
    fHaveLegacyGlobal = fs.Exists (legacyGlobalPath);

    hr = fs.EnumerateFiles (m_userDir, filenames);
    if (FAILED (hr))
    {
        filenames.clear();
        hr = S_OK;
    }

    for (const auto & filename : filenames)
    {
        if (EndsWith (filename, legacySuffix))
        {
            legacyUserFiles.push_back (filename);
        }
    }

    // Nothing from an older layout to pull forward. That is a first run,
    // not a failure, so it leaves via outFoundLegacy rather than a
    // second success code.
    fHaveLegacyUsers = !legacyUserFiles.empty();
    BAIL_OUT_IF (!fHaveLegacyGlobal && !fHaveLegacyUsers, S_OK);

    outFoundLegacy = true;

    // A legacy file that will not read is skipped rather than fatal, and it
    // stays on disk. Failing the whole migration over one of them cost the user
    // every OTHER file too: nothing was written and nothing was deleted, and
    // once anything else created the unified file, the gate in LoadAll never
    // opened again and the readable files were stranded unread. Casso can do
    // nothing with a file it cannot parse, so leaving it in place is both the
    // most it can offer and the only record the user has left of it.
    if (fHaveLegacyGlobal)
    {
        hrGlobal = fs.ReadAllText (legacyGlobalPath, text);

        if (SUCCEEDED (hrGlobal))
        {
            hrGlobal = JsonParser::Parse (text, parsed, err);
        }

        if (SUCCEEDED (hrGlobal))
        {
            hrGlobal = prefs.FromJson (parsed);
        }

        if (SUCCEEDED (hrGlobal))
        {
            // What FromJson made of the document, not the document. The two
            // differ whenever loading converts something -- a v1 CRT block
            // becoming the sparse override map, most recently -- and passing
            // the original through would write the pre-conversion form into
            // the file that replaces it, then delete the only other copy.
            // Unknown keys still survive: FromJson keeps them and ToJson
            // emits them again.
            //
            // The branch below already does exactly this for a first run, so
            // agreeing with it is also what makes the two paths produce the
            // same document from the same preferences.
            legacyGlobalJson = prefs.ToJson();
        }
    }

    if (fHaveLegacyGlobal && FAILED (hrGlobal))
    {
        outSkipped.push_back (GetLegacyGlobalPrefsFilename());
    }

    if (!fHaveLegacyGlobal || FAILED (hrGlobal))
    {
        prefs = GlobalUserPrefs {};
        legacyGlobalJson = prefs.ToJson();
    }

    for (const auto & filename : legacyUserFiles)
    {
        std::wstring  path        = JoinPath (m_userDir, filename);
        std::string   machineName = Narrow (StripSuffix (filename, legacySuffix));
        HRESULT       hrFile      = fs.ReadAllText (path, text);


        if (SUCCEEDED (hrFile))
        {
            hrFile = JsonParser::Parse (text, parsed, err);
        }

        if (FAILED (hrFile))
        {
            outSkipped.push_back (filename);
            continue;
        }

        canonical = CanonicalizeVersionStamp (parsed, 1);
        m_machinePrefs[machineName] = canonical;
        migratedFiles.push_back (filename);
    }

    machines.reserve (m_machinePrefs.size());
    for (const auto & kv : m_machinePrefs)
    {
        machines.emplace_back (kv.first, kv.second);
    }

    rootEntries.emplace_back (kpszGlobalKey,   legacyGlobalJson);
    rootEntries.emplace_back (kpszMachinesKey, JsonValue (std::move (machines)));

    opts.fPretty = true;
    hr = JsonWriter::Write (JsonValue (std::move (rootEntries)), opts, combinedText);
    CHR (hr);

    // A temporary machine's session leaves the legacy files to a later run.
    BAIL_OUT_IF (m_isTemporary, S_OK);

    hr = fs.WriteAllText (GetUserPrefsFilePath(), combinedText);
    CHR (hr);

    m_savedMachines = m_machinePrefs;

    // Only what actually came across is removed. A skipped file is the user's
    // sole copy of whatever is in it.
    if (fHaveLegacyGlobal && SUCCEEDED (hrGlobal))
    {
        hr = fs.Delete (legacyGlobalPath);
        CHR (hr);
    }

    for (const auto & filename : migratedFiles)
    {
        std::wstring  path = JoinPath (m_userDir, filename);

        hr = fs.Delete (path);
        CHR (hr);
    }

    trace = L"[UserConfigStore] Migrated user prefs:";
    if (fHaveLegacyGlobal && SUCCEEDED (hrGlobal))
    {
        trace += L" global";
    }

    for (const auto & filename : migratedFiles)
    {
        trace += L" ";
        trace += filename;
    }

    if (!outSkipped.empty())
    {
        trace += L" -- left in place, unreadable:";

        for (const auto & filename : outSkipped)
        {
            trace += L" ";
            trace += filename;
        }
    }

    trace += L"\n";
    OutputDebugStringW (trace.c_str());

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  UserConfigStore::MergeJson
//
//  Returns a new JsonValue equal to `defaultV` with every leaf that
//  appears in `userV` replaced. Object keys deep-merge; arrays in `userV`
//  replace the corresponding default array wholesale.
//
////////////////////////////////////////////////////////////////////////////////

JsonValue UserConfigStore::MergeJson (
    const JsonValue & defaultV,
    const JsonValue & userV)
{
    std::vector<std::pair<std::string, JsonValue>>          merged;
    const std::vector<std::pair<std::string, JsonValue>>  * defaultEntries = nullptr;
    const std::vector<std::pair<std::string, JsonValue>>  * userEntries    = nullptr;
    int                                                     idx            = 0;
    size_t                                                  i              = 0;
    JsonValue                                               result         = userV;
    HRESULT                                                 hr             = S_OK;
    bool                                                    bothObjects    = defaultV.GetType() == JsonType::Object &&
                                                                             userV.GetType()    == JsonType::Object;



    // Scalar / array / type mismatch: user value wins (copy).
    BAIL_OUT_IF (!bothObjects, S_OK);

    defaultEntries = &defaultV.GetObjectEntries();
    userEntries    = &userV.GetObjectEntries();

    merged.reserve (defaultEntries->size() + userEntries->size());

    // Walk defaults in original order, replacing with merged-user value
    // when a corresponding user key exists.
    for (i = 0; i < defaultEntries->size(); ++i)
    {
        const std::string & key = (*defaultEntries)[i].first;

        idx = FindObjectKey (*userEntries, key);
        if (idx >= 0)
        {
            const JsonValue & dv = (*defaultEntries)[i].second;
            const JsonValue & uv = (*userEntries)[(size_t) idx].second;

            if (key == "internalDevices" && IsObjectArray (dv) && IsObjectArray (uv))
            {
                merged.emplace_back (key, MergeHardwareArray (dv, uv, false));
            }
            else if (key == "slots" && IsObjectArray (dv) && IsObjectArray (uv))
            {
                merged.emplace_back (key, MergeHardwareArray (dv, uv, true));
            }
            else
            {
                merged.emplace_back (key, MergeJson (dv, uv));
            }
        }
        else
        {
            merged.emplace_back (key, (*defaultEntries)[i].second);
        }
    }

    // Append user-only keys (preserves user-introduced fields like
    // `lastMountedImages` per FR-047).
    for (i = 0; i < userEntries->size(); ++i)
    {
        const std::string & key = (*userEntries)[i].first;

        idx = FindObjectKey (*defaultEntries, key);
        if (idx < 0)
        {
            merged.emplace_back (key, (*userEntries)[i].second);
        }
    }

    result = JsonValue (std::move (merged));

Error:
    return result;
}





////////////////////////////////////////////////////////////////////////////////
//
//  UserConfigStore::DiffJson
//
//  Returns a JsonValue containing only keys/values from `currentV` that
//  differ from `defaultV`. Always returns an object. `$cassoMachineVersion`
//  is preserved from `currentV` even when equal.
//
////////////////////////////////////////////////////////////////////////////////

JsonValue UserConfigStore::DiffJson (
    const JsonValue & currentV,
    const JsonValue & defaultV)
{
    std::vector<std::pair<std::string, JsonValue>>          diff;
    const std::vector<std::pair<std::string, JsonValue>>  * curEntries = nullptr;
    const std::vector<std::pair<std::string, JsonValue>>  * defEntries = nullptr;
    int                                                     idx        = 0;
    size_t                                                  i          = 0;
    JsonValue                                               result;
    HRESULT                                                 hr         = S_OK;
    bool                                                    isObject   = currentV.GetType() == JsonType::Object;



    // Not an object: the empty `diff` below still yields an object, which is
    // what callers expect.
    if (!isObject)
    {
        result = JsonValue (std::move (diff));
    }

    BAIL_OUT_IF (!isObject, S_OK);

    curEntries = &currentV.GetObjectEntries();

    if (defaultV.GetType() == JsonType::Object)
    {
        defEntries = &defaultV.GetObjectEntries();
    }

    for (i = 0; i < curEntries->size(); ++i)
    {
        const std::string & key = (*curEntries)[i].first;
        const JsonValue   & cv  = (*curEntries)[i].second;

        if (defEntries == nullptr)
        {
            // Defaults isn't an object: keep everything from current.
            diff.emplace_back (key, cv);
            continue;
        }

        idx = FindObjectKey (*defEntries, key);

        if (idx < 0)
        {
            if (key == kpszUiPrefsKey && cv.GetType() == JsonType::Object)
            {
                JsonValue uiDiff = KeepColorModeExplicit (DiffJson (cv, BuildUiPrefsDefaults()), cv);
                if (!uiDiff.GetObjectEntries().empty())
                {
                    diff.emplace_back (key, std::move (uiDiff));
                }

                continue;
            }

            // User-only key — always include.
            diff.emplace_back (key, cv);
            continue;
        }

        DiffMatchedKey (diff, key, cv, (*defEntries)[(size_t) idx].second);
    }

    result = JsonValue (std::move (diff));

Error:
    return result;
}





////////////////////////////////////////////////////////////////////////////////
//
//  UserConfigStore::DiffMatchedKey
//
//  One DiffJson step for a key present in BOTH current and defaults. The
//  version key always passes through; the two hardware arrays and uiPrefs
//  diff through their dedicated builders; same-type objects recurse; and
//  anything else is kept only when it differs from the default. Factored
//  out of DiffJson's loop so `dv` binds at the top of a function rather
//  than mid-loop behind the existence guards.
//
////////////////////////////////////////////////////////////////////////////////

void UserConfigStore::DiffMatchedKey (
    std::vector<std::pair<std::string, JsonValue>> & diff,
    const std::string                              & key,
    const JsonValue                                & cv,
    const JsonValue                                & dv)
{
    bool  fIsVersionKey = (key == kpszVersionKey);
    bool  fSameType     = (cv.GetType() == dv.GetType());



    if (fIsVersionKey)
    {
        // Always pass through.
        diff.emplace_back (key, cv);
    }
    else if (key == "internalDevices" && IsObjectArray (cv) && IsObjectArray (dv))
    {
        JsonValue hwDelta = BuildHardwareDeltaArray (cv, dv, false);

        if (hwDelta.GetType() == JsonType::Array && hwDelta.GetArraySize() > 0)
        {
            diff.emplace_back (key, std::move (hwDelta));
        }
    }
    else if (key == "slots" && IsObjectArray (cv) && IsObjectArray (dv))
    {
        JsonValue hwDelta = BuildHardwareDeltaArray (cv, dv, true);

        if (hwDelta.GetType() == JsonType::Array && hwDelta.GetArraySize() > 0)
        {
            diff.emplace_back (key, std::move (hwDelta));
        }
    }
    else if (key == kpszUiPrefsKey && cv.GetType() == JsonType::Object)
    {
        JsonValue uiDiff = KeepColorModeExplicit (DiffJson (cv, BuildUiPrefsDefaults()), cv);

        if (!uiDiff.GetObjectEntries().empty())
        {
            diff.emplace_back (key, std::move (uiDiff));
        }
    }
    else if (fSameType && cv.GetType() == JsonType::Object)
    {
        JsonValue  nested = DiffJson (cv, dv);

        if (!nested.GetObjectEntries().empty())
        {
            diff.emplace_back (key, std::move (nested));
        }
    }
    else if (!AreJsonEqual (cv, dv))
    {
        diff.emplace_back (key, cv);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  UserConfigStore::SpliceUiPrefs
//
//  Read-modify-write of the $cassoUiPrefs block: every key in `values`
//  either replaces the entry already under that name or is appended, and
//  everything else in the document survives untouched. A document with no
//  such block gains one.
//
//  THE SPLICE IS THE POINT. Writing a fresh block holding only the key being
//  changed would discard the user's color mode, speed, mounted disks and
//  peripheral settings on every save. Callers hand over a whole batch rather
//  than calling once per key so a setting spread over two keys costs one
//  read-modify-write instead of two.
//
//  The rebuild is verbose because the JsonValue API is read-mostly: there is
//  no in-place mutation, so swap-and-replace is the available shape.
//
////////////////////////////////////////////////////////////////////////////////

JsonValue UserConfigStore::SpliceUiPrefs (
    const JsonValue                                      & mergedJson,
    const std::vector<std::pair<std::string, JsonValue>> & values)
{
    HRESULT                                         hr         = S_OK;
    JsonValue                                       result     = mergedJson;
    std::vector<std::pair<std::string, JsonValue>>  rootEntries;
    std::vector<std::pair<std::string, JsonValue>>  uiEntries;
    int                                             uiPrefsIdx = -1;
    int                                             existing   = 0;
    size_t                                          i          = 0;
    bool                                            isObject   = mergedJson.GetType() == JsonType::Object;



    BAIL_OUT_IF (!isObject, S_OK);

    rootEntries = mergedJson.GetObjectEntries();
    uiPrefsIdx  = FindObjectKey (rootEntries, kpszUiPrefsKey);

    if (uiPrefsIdx >= 0 && rootEntries[(size_t) uiPrefsIdx].second.GetType() == JsonType::Object)
    {
        uiEntries = rootEntries[(size_t) uiPrefsIdx].second.GetObjectEntries();
    }

    for (i = 0; i < values.size(); ++i)
    {
        existing = FindObjectKey (uiEntries, values[i].first);

        if (existing >= 0)
        {
            uiEntries[(size_t) existing].second = values[i].second;
        }
        else
        {
            uiEntries.emplace_back (values[i]);
        }
    }

    if (uiPrefsIdx < 0)
    {
        rootEntries.emplace_back (kpszUiPrefsKey, JsonValue (std::move (uiEntries)));
    }
    else
    {
        rootEntries[(size_t) uiPrefsIdx].second = JsonValue (std::move (uiEntries));
    }

    result = JsonValue (std::move (rootEntries));

Error:
    return result;
}





////////////////////////////////////////////////////////////////////////////////
//
//  UserConfigStore::AreJsonEqual
//
//  Structural equality. Object key order is ignored.
//
////////////////////////////////////////////////////////////////////////////////

bool UserConfigStore::AreJsonEqual (
    const JsonValue & a,
    const JsonValue & b)
{
    size_t  i     = 0;
    int     idx   = 0;
    // Mismatched types are never equal, and that also makes every arm below
    // safe to read `b` with the same accessor it reads `a`.
    bool    equal = a.GetType() == b.GetType();



    if (equal)
    {
        switch (a.GetType())
        {
            case JsonType::Null:
                break;                                        // both null

            case JsonType::Bool:
                equal = a.GetBool() == b.GetBool();
                break;

            case JsonType::Number:
                equal = a.GetNumber() == b.GetNumber();
                break;

            case JsonType::String:
                equal = a.GetString() == b.GetString();
                break;

            case JsonType::Array:
                equal = a.GetArraySize() == b.GetArraySize();

                for (i = 0; equal && i < a.GetArraySize(); ++i)
                {
                    equal = AreJsonEqual (a.GetArrayElement (i), b.GetArrayElement (i));
                }

                break;

            case JsonType::Object:
            {
                const auto & ae = a.GetObjectEntries();
                const auto & be = b.GetObjectEntries();

                // Key ORDER is ignored: each of a's keys is looked up in b.
                // Equal sizes plus every a-key present makes that sufficient.
                equal = ae.size() == be.size();

                for (i = 0; equal && i < ae.size(); ++i)
                {
                    idx   = FindObjectKey (be, ae[i].first);
                    equal = idx >= 0 && AreJsonEqual (ae[i].second, be[(size_t) idx].second);
                }

                break;
            }
        }
    }

    return equal;
}

