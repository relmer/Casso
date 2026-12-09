#pragma once

#include "Pch.h"

struct FormatStamp;
struct WozMetadata;





////////////////////////////////////////////////////////////////////////////////
//
//  FormatStampChunk
//
//  The CASS chunk that has a format stamp: in a loaded image's WOZ metadata,
//  where it is one of the chunks a save writes back, and in a WOZ file's
//  bytes, for an edit that moves no other chunk. A file with more than one
//  uses the first.
//
////////////////////////////////////////////////////////////////////////////////

enum class StampState
{
    Absent,
    Readable,
    Unreadable,
};


class FormatStampChunk
{
public:
    static constexpr Byte  kId[4] = { 'C', 'A', 'S', 'S' };

    static StampState  GetStamp          (const WozMetadata & meta, FormatStamp & outStamp);
    static HRESULT     SetStamp          (WozMetadata & ioMeta, const FormatStamp & stamp);
    static void        RemoveStamp       (WozMetadata & ioMeta);
    static bool        HasStampChunk     (const WozMetadata & meta);

    static HRESULT     GetStampFromFile  (std::span<const Byte> file, std::string & outText, StampState & outState, FormatStamp & outStamp);
    static HRESULT     SetStampInFile    (vector<Byte> & ioFile, const FormatStamp & stamp);

    //  The first CASS chunk's text, a stamp, settings, or both. False when
    //  there is no CASS chunk.
    static bool        TryGetText        (const WozMetadata & meta, std::string & outText);
    static bool        TryGetTextInFile  (std::span<const Byte> file, std::string & outText);

    //  Replace the first CASS chunk's text, or add the chunk. In a file, the
    //  rules are SetStampInFile's.
    static HRESULT     SetText           (WozMetadata & ioMeta, const std::string & text);
    static HRESULT     SetTextInFile     (vector<Byte> & ioFile, const std::string & text);

private:
    static bool        IsWozFile         (std::span<const Byte> file);
    static HRESULT     WriteStampText    (const FormatStamp & stamp, const std::string & oldText, std::string & outText);
};
