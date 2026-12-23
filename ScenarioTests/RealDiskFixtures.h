#pragma once

#include "Pch.h"

#include "FakeDiskFileIo.h"
#include "DiskRunnerFixtures.h"





////////////////////////////////////////////////////////////////////////////////
//
//  RealDiskFixtures
//
//  The Merlin disks the disk command scenarios run against, read from the
//  fixture folder.
//
////////////////////////////////////////////////////////////////////////////////

class RealDiskFixtures
{
public:
    static void          SeedRealDisk       (FakeDiskFileIo & io, const char * fixture = "Disks/Merlin-proDos2.23.dsk", const char * asPath = DiskRunnerFixtures::kImage);
    static vector<Byte>  OriginalImageBytes ();
};
