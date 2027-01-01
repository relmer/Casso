#pragma once

#include "Pch.h"

#include "../EhmTestHelper.h"
#include "CassoLink/FullSend/FullSendDisk.h"
#include "CassoLink/FullSend/FullSendManifest.h"
#include "Machines/Apple2/Common/Dos33Geometry.h"
#include "Machines/Apple2/Common/Dos33Skeleton.h"
#include "Machines/Apple2/Common/Dos33Volume.h"
#include "Machines/Apple2/Common/NibbleFormat.h"
#include "Machines/Apple2/Common/ProDosSkeleton.h"
#include "Machines/Apple2/Common/ProDosVolume.h"





////////////////////////////////////////////////////////////////////////////////
//
//  FullSendTestDisks
//
//  The disk images and manifest rows the Full Send tests are built from.
//
////////////////////////////////////////////////////////////////////////////////

namespace FullSendTestDisks
{
    using Image = std::vector<Byte>;

    constexpr size_t  kTrackBytes = 16 * 256;

    inline Image  Dos (const char * program, Byte seed = 1)
    {
        Image        buffer (NibbleFormat::kImageByteSize, 0);
        Image        next;
        FilePayload  payload;

        payload.type           = Dos33Volume::kTypeBinary;
        payload.loadAddress    = 0x2000;
        payload.hasLoadAddress = true;
        payload.bytes.assign (600, seed);

        AssertSucceeded (Dos33Skeleton::Write (buffer, 254));
        AssertSucceeded (Dos33Volume (buffer).Write (FilePath::Parse (program), payload, next));

        return next;
    }

    //  A DOS 3.2 disk of 35 tracks of 13 sectors, as a .d13 buffer, with one file.
    inline Image  ThirteenDos (const char * program, Byte seed = 1)
    {
        Dos33Geometry  geometry = Dos33Geometry::Make (35, 13);
        Image          buffer (geometry.GetImageByteSize(), 0);
        Image          next;
        FilePayload    payload;

        payload.type           = Dos33Volume::kTypeBinary;
        payload.loadAddress    = 0x2000;
        payload.hasLoadAddress = true;
        payload.bytes.assign (600, seed);

        AssertSucceeded (Dos33Skeleton::Write (buffer, 254, geometry));
        AssertSucceeded (Dos33Volume (buffer).Write (FilePath::Parse (program), payload, next));

        return next;
    }

    //  A ProDOS disk with one file, so it isn't blank.
    inline Image  ProDos (const char * volume)
    {
        Image        buffer (NibbleFormat::kImageByteSize, 0);
        Image        next;
        FilePayload  payload;

        payload.type           = ProDosVolume::kTypeBinary;
        payload.loadAddress    = 0x2000;
        payload.hasLoadAddress = true;
        payload.bytes.assign (600, 1);

        AssertSucceeded (ProDosSkeleton::Write (buffer, volume));
        AssertSucceeded (ProDosVolume (buffer).Write (FilePath::Parse ("DATA"), payload, next));

        return next;
    }

    //  A formatted disk with no files.
    inline Image  BlankProDos (const char * volume)
    {
        Image  buffer (NibbleFormat::kImageByteSize, 0);

        AssertSucceeded (ProDosSkeleton::Write (buffer, volume));

        return buffer;
    }

    inline Image  BlankDos()
    {
        Image  buffer (NibbleFormat::kImageByteSize, 0);

        AssertSucceeded (Dos33Skeleton::Write (buffer, 254));

        return buffer;
    }

    //  A DOS 3.3 disk whose one file is a BASIC program with the given bytes.
    inline Image  DosProgram (std::initializer_list<Byte> program)
    {
        Image        next;
        FilePayload  payload;

        payload.type  = Dos33Volume::kTypeApplesoft;
        payload.bytes = program;

        AssertSucceeded (Dos33Volume (BlankDos()).Write (FilePath::Parse ("HELLO"), payload, next));

        return next;
    }

    //  An unrecognized disk, with bytes of its seed in every sector.
    inline Image  Other (Byte seed)
    {
        return Image (NibbleFormat::kImageByteSize, seed);
    }

    inline FullSendRow  Row (int sequence, const std::string & file, char fingerprint = 'a', char hash = 'b')
    {
        FullSendRow  row;

        row.sequence    = sequence;
        row.file        = file;
        row.drive       = 2;
        row.fingerprint = std::string (64, fingerprint);
        row.hash        = std::string (64, hash);
        row.time        = "2026-10-30T12:00:00Z";
        row.unreadable  = 3;
        row.status      = FullSendManifest::kStatusProtected;

        return row;
    }

    //  The row of a disk sent with every sector read, with the fingerprint and
    //  hash its image has.
    inline FullSendRow  SentRow (int sequence, const std::string & file, const Image & disk)
    {
        FullSendRow  row = Row (sequence, file);

        row.unreadable = 0;
        row.status     = FullSendManifest::kStatusSent;

        AssertSucceeded (FullSendDisk::ComputeFingerprint (disk, row.fingerprint));
        AssertSucceeded (FullSendDisk::ComputeHash (disk, row.hash));

        return row;
    }

    //  A manifest as written before it had a fingerprint version.
    inline std::vector<Byte>  FormatWithoutVersion (const FullSendManifest & manifest)
    {
        std::vector<Byte>  bytes = manifest.Format();
        std::string        text (bytes.begin(), bytes.end());
        size_t             at    = text.find ("# Fingerprint version:");

        Microsoft::VisualStudio::CppUnitTestFramework::Assert::IsTrue (at != std::string::npos);
        text.erase (at, text.find ('\n', at) + 1 - at);

        return std::vector<Byte> (text.begin(), text.end());
    }
}
