#pragma once

#include "Pch.h"

#include "Devices/Disk/Inspector/DiskCopy.h"
#include "Devices/Disk/SectorFieldWriter.h"





////////////////////////////////////////////////////////////////////////////////
//
//  InspectorImageLoader
//
//  An image file read into a copy the inspector can analyze, for a disk no
//  drive has: an image file compared with the window's disk, or a drive's
//  file as saved now (FR-117). Every format a drive mounts loads the same
//  way it mounts, and a file that cannot be opened gives the reason a mount
//  would. Each load gets a media id of its own, apart from the drives' ids.
//
////////////////////////////////////////////////////////////////////////////////

class InspectorImageLoader
{
public:
    static constexpr uint64_t  kFirstMediaId = 1ull << 62;

    static HRESULT  LoadFile  (const std::string & utf8Path, std::shared_ptr<const DiskCopy> & outCopy, std::wstring & outReason);
    static HRESULT  LoadBytes (const vector<Byte> & bytes, const std::string & utf8Path, bool isReadOnly,
                               std::shared_ptr<const DiskCopy> & outCopy, std::wstring & outReason);

    //  The list of the original disk's bad sectors from the file beside the
    //  image, for an image without the list in its META.
    static void     AddSectorListFile (const std::string & utf8Path, std::shared_ptr<const DiskCopy> & ioCopy);

    //  An image file's bytes with sector writes made in them, in the file's
    //  format, for saving edits to an image no drive has.
    static HRESULT  ApplyWrites (const vector<Byte> & bytes, const std::string & utf8Path, std::span<const SectorWrite> writes,
                                 vector<Byte> & outBytes, std::wstring & outReason);

    static uint64_t  MakeMediaId ();
};
