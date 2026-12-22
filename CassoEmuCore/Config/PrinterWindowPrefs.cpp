#include "Pch.h"

#include "Config/PrinterWindowPrefs.h"





////////////////////////////////////////////////////////////////////////////////
//
//  PrinterWindowPrefs::ToJson
//
////////////////////////////////////////////////////////////////////////////////

JsonValue PrinterWindowPrefs::ToJson() const
{
    vector<pair<string, JsonValue>>  fields;



    fields.emplace_back ("x",         JsonValue ((double) x));
    fields.emplace_back ("y",         JsonValue ((double) y));
    fields.emplace_back ("w",         JsonValue ((double) w));
    fields.emplace_back ("h",         JsonValue ((double) h));
    fields.emplace_back ("maximized", JsonValue (isMaximized));

    return JsonValue (std::move (fields));
}





////////////////////////////////////////////////////////////////////////////////
//
//  PrinterWindowPrefs::FromJson
//
//  A field is read only when its key is present with the right type.
//
////////////////////////////////////////////////////////////////////////////////

void PrinterWindowPrefs::FromJson (const JsonValue & obj)
{
    int   intValue  = 0;
    bool  boolValue = false;



    x           = obj.HasInt  ("x",         intValue)  ? intValue  : x;
    y           = obj.HasInt  ("y",         intValue)  ? intValue  : y;
    w           = obj.HasInt  ("w",         intValue)  ? intValue  : w;
    h           = obj.HasInt  ("h",         intValue)  ? intValue  : h;
    isMaximized = obj.HasBool ("maximized", boolValue) ? boolValue : isMaximized;

    w = (std::max) (w, 0);
    h = (std::max) (h, 0);
}
