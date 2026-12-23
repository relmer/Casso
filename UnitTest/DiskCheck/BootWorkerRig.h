#pragma once

#include "Pch.h"

#include "../EhmTestHelper.h"
#include "../EmuTests/FakeDiskFileIo.h"
#include "../EmuTests/TestMachine.h"
#include "FakeThumbnailFiles.h"
#include "CassoExplorer/ExplorerBootWorker.h"
#include "CassoLink/FullSend/FullSendManifest.h"
#include "Core/TextEncoding.h"
#include "DiskCheck/BootCheck.h"
#include "DiskCheck/BootProbe.h"
#include "Machines/Apple2/Common/NibbleFormat.h"





////////////////////////////////////////////////////////////////////////////////
//
//  BootWorkerRig
//
//  ExplorerBootWorker's surroundings for a test: a folder of images with a
//  Full Send manifest and a thumbnail cache, all in memory, machines built
//  from the test fixtures, and a small program for a boot sector.
//
////////////////////////////////////////////////////////////////////////////////

class BootWorkerRig
{
public:
    static constexpr const char *  kFolder = "C:\\captures";

    FakeDiskFileIo      io;
    FakeThumbnailFiles  thumbnails;
    ThumbnailStore      store { L"C:\\cache", &thumbnails };


    static HRESULT  BuildFromFixtures (const std::string & machineId, BootCheck::Built & outBuilt, std::string & outError)
    {
        std::shared_ptr<TestMachine>  machine = std::make_shared<TestMachine> (machineId);



        outError.clear();

        outBuilt.builder = &machine->GetBuilder();
        outBuilt.host    = machine;

        return S_OK;
    }


    //  The program at the start of an image: the screen changes, the drive
    //  stops, and the program reads the keyboard, which is a boot to
    //  BootProbe.
    static void  AddBootProgram (std::vector<Byte> & ioSectors)
    {
        constexpr Byte  kProgram[] =
        {
            0x01,                    //  one sector to load
            0x20, 0x58, 0xFC,        //  $801  JSR HOME
            0xA9, 0xC1,              //  $804  LDA #'A'
            0xA2, 0x27,              //  $806  LDX #39
            0x9D, 0x00, 0x04,        //  $808  STA $0400,X
            0xCA,                    //  $80B  DEX
            0x10, 0xFA,              //  $80C  BPL $808
            0xAD, 0xE8, 0xC0,        //  $80E  LDA MOTOROFF
            0xAD, 0x00, 0xC0,        //  $811  LDA KBD
            0x4C, 0x11, 0x08,        //  $814  JMP $0811
        };



        std::copy (std::begin (kProgram), std::end (kProgram), ioSectors.begin());
    }


    //  A 140 KB image with the program and no file system.
    static std::vector<Byte>  MakeBootDisk()
    {
        std::vector<Byte>  disk (NibbleFormat::kImageByteSize, 0);



        AddBootProgram (disk);

        return disk;
    }


    //  The program is at its end in the first few slices, so these limits are
    //  shorter than an operating system needs.
    static BootProbe::Limits  MakeLimits()
    {
        BootProbe::Limits  limits;



        limits.sliceCycles   = 100'000;
        limits.settledSlices = 2;
        limits.bootedSlices  = 1;

        return limits;
    }


    static std::string  GetPath (const std::string & file)
    {
        return std::string (kFolder) + "\\" + file;
    }


    void  AddImage (const std::string & file, const std::vector<Byte> & bytes)
    {
        AssertSucceeded (io.WriteAllBytes (GetPath (file), bytes));
        thumbnails.AddFile (TextEncoding::NarrowToWide (GetPath (file)), bytes);
    }


    //  A manifest with one row for the file, as a Full Send writes it before
    //  the image is booted.
    void  AddManifest (const std::string & file, const char * status)
    {
        FullSendManifest  manifest;
        FullSendRow       row;



        row.sequence    = 1;
        row.file        = file;
        row.fingerprint = std::string (64, 'a');
        row.hash        = std::string (64, 'b');
        row.time        = "2026-11-16T10:00:00";
        row.status      = status;
        manifest.Add (row);

        AssertSucceeded (io.WriteAllBytes (GetPath (FullSendManifest::kFileName), manifest.Format()));
    }


    FullSendRow  ReadRow()
    {
        FullSendManifest   manifest;
        std::vector<Byte>  bytes;



        AssertSucceeded (io.ReadAllBytes (GetPath (FullSendManifest::kFileName), bytes));
        AssertSucceeded (manifest.Parse (bytes));
        Microsoft::VisualStudio::CppUnitTestFramework::Assert::AreEqual ((size_t) 1, manifest.GetRows().size());

        return manifest.GetRows()[0];
    }


    ExplorerBootWorker::Result  Check (const std::string & file)
    {
        ExplorerBootWorker  worker (store, BuildFromFixtures);



        worker.SetLimits     (MakeLimits());
        worker.SetManifestIo (&io);

        return worker.Check (TextEncoding::NarrowToWide (GetPath (file)), "Apple //e enhanced");
    }
};
