#include "Pch.h"

#include "Config/DiskInspectorPrefs.h"





////////////////////////////////////////////////////////////////////////////////
//
//  BlockPanes::ToJson
//
////////////////////////////////////////////////////////////////////////////////

JsonValue BlockPanes::ToJson() const
{
    vector<pair<string, JsonValue>>  fields;



    fields.emplace_back ("map",             JsonValue (mapShare));
    fields.emplace_back ("tabs",            JsonValue (tabsShare));
    fields.emplace_back ("hex",             JsonValue (hexShare));
    fields.emplace_back ("fieldsCollapsed", JsonValue (isFieldsCollapsed));
    fields.emplace_back ("maximized",       JsonValue (isMaximized));

    return JsonValue (std::move (fields));
}





////////////////////////////////////////////////////////////////////////////////
//
//  BlockPanes::FromJson
//
//  A field is read only when its key is present with the right type.
//
////////////////////////////////////////////////////////////////////////////////

void BlockPanes::FromJson (const JsonValue & obj)
{
    (void) obj.HasNumber ("map",             mapShare);
    (void) obj.HasNumber ("tabs",            tabsShare);
    (void) obj.HasNumber ("hex",             hexShare);
    (void) obj.HasBool   ("fieldsCollapsed", isFieldsCollapsed);
    (void) obj.HasBool   ("maximized",       isMaximized);
}





////////////////////////////////////////////////////////////////////////////////
//
//  DiskInspectorPrefs::ToJson
//
//  Follow head and the drives with a window open at exit are written only
//  for Casso (FR-080).
//
////////////////////////////////////////////////////////////////////////////////

JsonValue DiskInspectorPrefs::ToJson (bool hasDriveState) const
{
    vector<pair<string, JsonValue>>  fields;



    fields.emplace_back ("x",           JsonValue ((double) x));
    fields.emplace_back ("y",           JsonValue ((double) y));
    fields.emplace_back ("w",           JsonValue ((double) w));
    fields.emplace_back ("h",           JsonValue ((double) h));
    fields.emplace_back ("maximized",   JsonValue (isMaximized));
    fields.emplace_back ("timingMode",  JsonValue (isTimingMode));
    fields.emplace_back ("timingRange", JsonValue (timingRange));
    fields.emplace_back ("alignment",   JsonValue (isAlignment));
    fields.emplace_back ("files",       JsonValue (isFiles));
    fields.emplace_back ("reads",       JsonValue (isReads));
    fields.emplace_back ("writes",      JsonValue (isWrites));
    fields.emplace_back ("scans",       JsonValue (isScans));
    fields.emplace_back ("showDeleted", JsonValue (isShowDeleted));

    if (hasDriveState)
    {
        fields.emplace_back ("followHead", JsonValue (isFollowHead));
    }

    fields.emplace_back ("zoom", JsonValue (zoom));
    fields.emplace_back ("tilt", JsonValue (tilt));

    if (hasDriveState)
    {
        fields.emplace_back ("lastDrive",  JsonValue ((double) lastDrive));
        fields.emplace_back ("open",       JsonValue (isOpen));
        fields.emplace_back ("openDrives", JsonValue ((double) openDrives));
    }

    fields.emplace_back ("walkthroughSeen", JsonValue (isWalkthroughSeen));
    fields.emplace_back ("goToKind",        JsonValue ((double) goToKind));
    fields.emplace_back ("blockFields",     JsonValue ((double) blockFields));
    fields.emplace_back ("blockFiles",      JsonValue (isBlockFiles));
    fields.emplace_back ("blockSingle",     blockSingle.ToJson());
    fields.emplace_back ("blockCompare",    blockCompare.ToJson());

    return JsonValue (std::move (fields));
}





////////////////////////////////////////////////////////////////////////////////
//
//  DiskInspectorPrefs::FromJson
//
//  A field is read only when its key is present with the right type.
//
////////////////////////////////////////////////////////////////////////////////

void DiskInspectorPrefs::FromJson (const JsonValue & obj)
{
    const JsonValue  * panes = nullptr;



    ReadInt    (obj, "x",               x);
    ReadInt    (obj, "y",               y);
    ReadInt    (obj, "w",               w);
    ReadInt    (obj, "h",               h);
    ReadBool   (obj, "maximized",       isMaximized);
    ReadBool   (obj, "timingMode",      isTimingMode);
    ReadNumber (obj, "timingRange",     timingRange);
    ReadBool   (obj, "alignment",       isAlignment);
    ReadBool   (obj, "files",           isFiles);
    ReadBool   (obj, "reads",           isReads);
    ReadBool   (obj, "writes",          isWrites);
    ReadBool   (obj, "scans",           isScans);
    ReadBool   (obj, "showDeleted",     isShowDeleted);
    ReadBool   (obj, "followHead",      isFollowHead);
    ReadNumber (obj, "zoom",            zoom);
    ReadNumber (obj, "tilt",            tilt);
    ReadInt    (obj, "lastDrive",       lastDrive);
    ReadBool   (obj, "open",            isOpen);
    ReadInt    (obj, "openDrives",      openDrives);
    ReadBool   (obj, "walkthroughSeen", isWalkthroughSeen);
    ReadInt    (obj, "goToKind",        goToKind);
    ReadInt    (obj, "blockFields",     blockFields);
    ReadBool   (obj, "blockFiles",      isBlockFiles);

    if (obj.HasObject ("blockSingle", panes))
    {
        blockSingle.FromJson (*panes);
    }

    if (obj.HasObject ("blockCompare", panes))
    {
        blockCompare.FromJson (*panes);
    }

    w = std::max (w, 0);
    h = std::max (h, 0);
}





////////////////////////////////////////////////////////////////////////////////
//
//  DiskInspectorPrefs::ReadBool
//
////////////////////////////////////////////////////////////////////////////////

void DiskInspectorPrefs::ReadBool (const JsonValue & obj, const char * key, bool & inOut)
{
    bool  value = inOut;



    inOut = obj.HasBool (key, value) ? value : inOut;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DiskInspectorPrefs::ReadInt
//
////////////////////////////////////////////////////////////////////////////////

void DiskInspectorPrefs::ReadInt (const JsonValue & obj, const char * key, int & inOut)
{
    int  value = inOut;



    inOut = obj.HasInt (key, value) ? value : inOut;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DiskInspectorPrefs::ReadNumber
//
////////////////////////////////////////////////////////////////////////////////

void DiskInspectorPrefs::ReadNumber (const JsonValue & obj, const char * key, double & inOut)
{
    double  value = inOut;



    inOut = obj.HasNumber (key, value) ? value : inOut;
}
