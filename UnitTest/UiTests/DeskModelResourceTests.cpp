#include "Pch.h"

#include "../EmuTests/EmbeddedMachineJson.h"
#include "Core/TextEncoding.h"
#include "Devices/Printer/MeshBlob.h"
#include "Devices/Printer/ObjMeshParser.h"
#include "resource.h"
#include "Ui/Scene/DeskSceneModel.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





////////////////////////////////////////////////////////////////////////////////
//
//  DeskModelResourceTests
//
//  The models of the drives other than the Disk II pair, and of the printer,
//  as they are in Casso.exe: each drive loads as the desk loads it, with a
//  lamp, and each 3.5-inch drive with a slot. The colors and part names of
//  each model are checked too.
//
////////////////////////////////////////////////////////////////////////////////

TEST_CLASS (DeskModelResourceTests)
{
public:

    struct Model
    {
        const wchar_t  * name       = nullptr;
        int              resourceId = 0;
    };

    static constexpr Model  kUniDisk35   = { L"UniDisk 3.5",   IDR_MODEL_UNIDISK35_MESH };
    static constexpr Model  kApple35     = { L"Apple 3.5",     IDR_MODEL_APPLE35_MESH };
    static constexpr Model  kHardDisk20  = { L"Hard Disk 20SC", IDR_MODEL_HARDDISK20SC_MESH };
    static constexpr Model  kProFile     = { L"ProFile",       IDR_MODEL_PROFILE_MESH };
    static constexpr Model  kSider       = { L"Sider",         IDR_MODEL_SIDER_MESH };
    static constexpr Model  kImageWriter = { L"ImageWriter II", IDR_MODEL_IMAGEWRITER_MESH };



    //  The build bakes each mesh into Casso.exe only, so it is read from
    //  there. A failed read frees the module before the assert throws.
    static std::vector<uint8_t> ReadMesh (const Model & model)
    {
        std::wstring           path   = EmbeddedMachineJson::LocateCassoExe().wstring();
        HMODULE                module = nullptr;
        HRSRC                  found  = nullptr;
        HGLOBAL                loaded = nullptr;
        const uint8_t        * data   = nullptr;
        DWORD                  size   = 0;
        std::vector<uint8_t>   bytes;



        Assert::IsFalse (path.empty(), L"Casso.exe is beside the test assembly");

        module = LoadLibraryExW (path.c_str(), nullptr, LOAD_LIBRARY_AS_IMAGE_RESOURCE | LOAD_LIBRARY_AS_DATAFILE_EXCLUSIVE);
        Assert::IsNotNull (module, L"Casso.exe loads as data");

        found  = FindResourceW (module, MAKEINTRESOURCEW (model.resourceId), RT_RCDATA);
        size   = (found  != nullptr) ? SizeofResource (module, found) : 0;
        loaded = (found  != nullptr) ? LoadResource (module, found) : nullptr;
        data   = (loaded != nullptr) ? static_cast<const uint8_t *> (LockResource (loaded)) : nullptr;

        if (data != nullptr)
        {
            bytes.assign (data, data + size);
        }

        FreeLibrary (module);

        Assert::IsFalse (bytes.empty(), model.name);

        return bytes;
    }



    static void ReadParts (const Model & model, std::vector<ObjTriangle> & outTriangles, std::vector<std::string> & outNames)
    {
        Assert::AreEqual (S_OK, MeshBlob::Read (ReadMesh (model), outTriangles, outNames), model.name);
        Assert::IsFalse  (outTriangles.empty(), model.name);
        Assert::IsFalse  (outNames.empty(),     model.name);
    }



    static void CheckDrive (const Model & drive, bool hasSlot)
    {
        DeskSceneModel  model;



        Assert::AreEqual (S_OK, model.Load (DeskDeviceKind::HardDisk20SC, ReadMesh (drive)), drive.name);
        Assert::IsFalse  (model.Lamps().empty(),    std::format (L"{} has a lamp", drive.name).c_str());
        Assert::AreEqual (hasSlot, model.HasSlot(), std::format (L"{} has a slot only if it takes a disk", drive.name).c_str());

        if (hasSlot)
        {
            CheckDiskInSlot (model, drive);
        }
    }



    //  The front of a disk in the slot is a couple of millimeters behind the
    //  front of the case and well ahead of the back of the slot, so it can be
    //  seen against the dark back.
    static void CheckDiskInSlot (const DeskSceneModel & model, const Model & drive)
    {
        constexpr float  kDeepest    = 4.0f;    // millimeters behind the case's front
        constexpr float  kLeastSpace = 3.0f;    // millimeters to the back of the slot

        std::vector<Dxui3DRenderer::Vertex>  disk;
        float                                lo[3] = {};
        float                                front = FLT_MAX;



        model.BuildDiskInSlot (disk);
        model.BoundsMin (lo);

        Assert::IsFalse (disk.empty(), std::format (L"{} draws a disk in its slot", drive.name).c_str());

        for (const Dxui3DRenderer::Vertex & vertex : disk)
        {
            front = std::min (front, vertex.y);
        }

        Assert::IsTrue (front > lo[1] && front < lo[1] + kDeepest,
                        std::format (L"{}: the disk's front is {:.1f} mm behind the case's front", drive.name, front - lo[1]).c_str());
        Assert::IsTrue (front < model.SlotBox()[1] - kLeastSpace,
                        std::format (L"{}: the disk is well ahead of the back of the slot", drive.name).c_str());
    }



    //  The parts of a color near one of the finish colors, but not equal to it.
    static std::wstring FindDriftedParts (const Model & model)
    {
        constexpr float  kExactly    = 0.001f;
        const float    * kFinishes[] = { DeskSceneModel::kPlatePebbledKd, DeskSceneModel::kPlateRecessKd };

        std::vector<ObjTriangle>  triangles;
        std::vector<std::string>  names;
        std::set<int>             seen;
        std::wstring              drifted;



        ReadParts (model, triangles, names);

        for (const ObjTriangle & triangle : triangles)
        {
            if (!seen.insert (triangle.material).second)
            {
                continue;
            }

            for (const float * finish : kFinishes)
            {
                float  farthest = std::max ({ std::fabs (triangle.r - finish[0]), std::fabs (triangle.g - finish[1]), std::fabs (triangle.b - finish[2]) });

                if (farthest > kExactly && farthest <= DeskSceneModel::kKdEpsilon)
                {
                    drifted += std::format (L"{} {}: {} {} {}\n", model.name, TextEncoding::NarrowToWide (ObjMeshParser::MaterialName (triangle, names)), triangle.r, triangle.g, triangle.b);
                }
            }
        }

        return drifted;
    }



    TEST_METHOD (UniDisk35_HasALampAndASlot)
    {
        CheckDrive (kUniDisk35, true);
    }



    TEST_METHOD (Apple35Drive_HasALampAndASlot)
    {
        CheckDrive (kApple35, true);
    }



    TEST_METHOD (HardDisk20SC_HasALampAndNoSlot)
    {
        CheckDrive (kHardDisk20, false);
    }



    TEST_METHOD (ProFile_HasALampAndNoSlot)
    {
        CheckDrive (kProFile, false);
    }



    TEST_METHOD (Sider_HasALampAndNoSlot)
    {
        CheckDrive (kSider, false);
    }



    //  A part's finish is matched by its color, within kKdEpsilon on each
    //  channel. Every color is either equal to a finish color or farther from
    //  both than that, so no part has a finish by accident.
    TEST_METHOD (EveryPartColor_IsAFinishOrFarFromOne)
    {
        std::wstring  drifted;



        for (const Model & model : { kUniDisk35, kApple35, kHardDisk20, kProFile, kSider, kImageWriter })
        {
            drifted += FindDriftedParts (model);
        }

        Assert::AreEqual (std::wstring(), drifted);
    }



    //  The desk scene draws a `chrome` part only on the cassette recorder. On
    //  any other model it is loaded and never drawn.
    TEST_METHOD (NoDrive_HasAChromePart)
    {
        std::wstring  chrome;



        for (const Model & model : { kUniDisk35, kApple35, kHardDisk20, kProFile, kSider })
        {
            std::vector<ObjTriangle>  triangles;
            std::vector<std::string>  names;

            ReadParts (model, triangles, names);

            for (const std::string & name : names)
            {
                if (name.starts_with (DeskSceneModel::s_kpszChromePrefix))
                {
                    chrome += std::format (L"{} {}\n", model.name, TextEncoding::NarrowToWide (name));
                }
            }
        }

        Assert::AreEqual (std::wstring(), chrome);
    }
};
