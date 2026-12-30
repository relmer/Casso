#pragma once

#include "Pch.h"

#include "Core/JsonValue.h"





////////////////////////////////////////////////////////////////////////////////
//
//  PrefsMerge
//
//  Applies one running Casso's preference changes over the preferences file
//  as it is on disk, so another running Casso's changes stay in the file.
//
////////////////////////////////////////////////////////////////////////////////

class PrefsMerge
{
public:
    // Returns `theirs` with every key that differs between `base` and `mine`
    // set to its value in `mine`, or removed when `mine` lacks it.
    static JsonValue  ApplyChanges (const JsonValue & base,
                                    const JsonValue & mine,
                                    const JsonValue & theirs);

private:
    static const JsonValue *  FindValue       (const JsonValue & obj, const std::string & key);
    static bool               HasChanged      (const JsonValue & base, const JsonValue & mine, const std::string & key);
    static bool               HasGroupChanged (const JsonValue & base, const JsonValue & mine, const std::string & key);
};
