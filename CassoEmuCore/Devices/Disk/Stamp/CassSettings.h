#pragma once

#include "Pch.h"

#include "Core/JsonValue.h"





////////////////////////////////////////////////////////////////////////////////
//
//  CassSettings
//
//  The optional "settings" object of a WOZ file's CASS chunk: choices about
//  how Casso runs the disk, apart from its format stamp. A chunk can have a
//  stamp, settings, or both. The file format is in
//  docs/file-formats/woz-format-stamp.md.
//
////////////////////////////////////////////////////////////////////////////////

class CassSettings
{
public:
    static constexpr const char *  kSettingsKey  = "settings";
    static constexpr const char *  kRealSpeedKey = "realSpeed";

    //  True for a chunk of ours with settings and no tracks, which has no
    //  stamp to read.
    static bool       IsSettingsOnly (const std::string & text);

    //  The "settings" object, or null when the text has no settings.
    static JsonValue  GetSettings    (const std::string & text);

    static bool       TryGetRealSpeed (const std::string & text, bool & outIsRealSpeed);

    //  Sets settings.realSpeed in the text and copies every other member.
    //  For empty or foreign text, the result is a chunk with settings only.
    static HRESULT    SetRealSpeed    (const std::string & text, bool isRealSpeed, std::string & outText);

    //  A chunk's text with these settings and no stamp.
    static HRESULT    MakeSettingsOnly (const JsonValue & settings, std::string & outText);

private:
    static bool       TryParseOurs    (const std::string & text, JsonValue & outRoot);
};
