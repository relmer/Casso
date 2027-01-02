#pragma once

#include "Pch.h"

#include "Devices/Disk/IDiskImage.h"
#include "Devices/Disk/MountDiagnosis.h"





////////////////////////////////////////////////////////////////////////////////
//
//  DiskSourceFormat
//
//  Which container an existing image file is, from its extension or its first
//  bytes, and why a load of its bytes failed. Pure: no filesystem access.
//
////////////////////////////////////////////////////////////////////////////////

class DiskSourceFormat
{
public:
    static HRESULT         GetSourceFormatByExtension (const string & path, DiskFormat & outFmt);

    //  The extension's format, except that a .dsk file whose volume is found
    //  only in ProDOS order is a ProDOS-order image.
    static HRESULT         GetSourceFormat            (const string & path, const vector<Byte> & bytes, DiskFormat & outFmt);

    //  The format of the 5.25-inch disk in a file: a 2IMG file's from its
    //  header, whatever the file's extension, and any other file's from
    //  GetSourceFormat.
    static HRESULT         ResolveFormat              (const string        & path,
                                                       const vector<Byte>  & bytes,
                                                       DiskFormat          & outFmt,
                                                       MountDiagnosis      & outDiagnosis);

    //  Calls GetSourceFormatByExtension rather than checking a second list, so
    //  a file filter and the loader cannot disagree.
    static bool            IsMountableImageExtension  (const string  & path);
    static bool            IsMountableImageExtension  (const wstring & path);

    static MountDiagnosis  ClassifyLoadFailure        (DiskFormat fmt, const vector<Byte> & bytes);

private:
    static bool            IsTwoImgExtension          (const string & path);
    static bool            IsProDosOrder              (const vector<Byte> & bytes);
    static bool            HasVolume                  (const vector<Byte> & sectors);
};
