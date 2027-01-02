#include "Pch.h"

#include "../EhmTestHelper.h"
#include "../EmuTests/EmbeddedMachineJson.h"
#include "Core/TextEncoding.h"
#include "Devices/Printer/MeshBlob.h"
#include "Devices/Printer/ObjMeshParser.h"
#include "resource.h"
#include "Ui/Scene/DeskCardConnector.h"
#include "Ui/Scene/DeskCaseSwitch.h"
#include "Ui/Scene/DeskSceneModel.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





////////////////////////////////////////////////////////////////////////////////
//
//  DeskModelResourceTests
//
//  The models of the drives other than the Disk II pair, and of the printer,
//  as Casso.exe embeds them: each drive loads as the desk loads it, with a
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
    static constexpr Model  kInterlace   = { L"Text interlace switch", IDR_MODEL_APPLE3_SWITCH_MESH };
    static constexpr Model  kProFileCard = { L"Apple /// ProFile card", IDR_MODEL_APPLE3_PROFILE_CARD_MESH };



    static std::vector<uint8_t> ReadMesh (const Model & model)
    {
        std::string  bytes = EmbeddedMachineJson::Load (model.resourceId);



        return std::vector<uint8_t> (bytes.begin(), bytes.end());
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



    //  The switch's front is toward -y, the keyboard, and forward is on. Only
    //  the lever moves.
    TEST_METHOD (InterlaceSwitch_LeverIsForwardWhenOn)
    {
        DeskCaseSwitch  part;
        size_t          moved = 0;



        Assert::IsFalse  (part.IsLoaded());
        Assert::AreEqual (S_OK, part.Load (ReadMesh (kInterlace)));
        Assert::IsTrue   (part.IsLoaded());

        const std::vector<Dxui3DRenderer::Vertex>  & off = part.GetVerts (false);
        const std::vector<Dxui3DRenderer::Vertex>  & on  = part.GetVerts (true);

        Assert::AreEqual (off.size(), on.size());

        for (size_t i = 0; i < on.size(); i++)
        {
            Assert::AreEqual (off[i].x, on[i].x);
            Assert::AreEqual (off[i].z, on[i].z);
            Assert::IsTrue   (on[i].y <= off[i].y);

            moved += (on[i].y < off[i].y) ? 1 : 0;
        }

        Assert::IsTrue (moved > 0 && moved < on.size(), L"the lever moves and the plate doesn't");
    }



    //  The click target is outside the case's left side, so the machine's
    //  box is behind it, and it has both positions of the lever in it. The
    //  "plus" on the case's front is in the same mesh and not in the box.
    TEST_METHOD (InterlaceSwitch_HitBoxIsOutsideTheCase)
    {
        constexpr float  kCaseSideMm   = 1.0f;   // past the switch's parts, which start just inside the case
        constexpr float  kFaceBottomMm = 44.8f;
        DeskCaseSwitch   part;
        float            lo[3]         = {};
        float            hi[3]         = {};
        int              badgeVerts    = 0;



        Assert::AreEqual (S_OK, part.Load (ReadMesh (kInterlace)));
        part.GetHitBox (lo, hi);

        Assert::AreEqual (0.0f, hi[0]);
        Assert::IsTrue   (lo[0] < 0.0f);
        Assert::IsTrue   (hi[2] < kFaceBottomMm, L"the box is below the front face");

        for (bool isOn : { false, true })
        {
            for (const Dxui3DRenderer::Vertex & vertex : part.GetVerts (isOn))
            {
                if (vertex.x > kCaseSideMm)
                {
                    badgeVerts++;
                    continue;
                }

                Assert::IsTrue (vertex.x > lo[0] && vertex.y > lo[1] && vertex.y < hi[1] && vertex.z > lo[2] && vertex.z < hi[2]);
            }
        }

        Assert::IsTrue (badgeVerts > 0);
    }



    //  A mesh with no lever isn't the switch.
    TEST_METHOD (InterlaceSwitch_MeshWithNoLever_Fails)
    {
        UnitTestHelpers::ExpectedEhmAssert  expect;
        DeskCaseSwitch                      part;



        Assert::AreNotEqual (S_OK, part.Load (ReadMesh (kProFile)));
    }



    //  The connector is in its slot's opening: inside the case's back, and
    //  between the opening's edges, seen from behind. Slot 4 is on the left
    //  from there, which is the case's right side.
    TEST_METHOD (ProFileCard_IsInItsSlotsOpening)
    {
        constexpr float    kCaseWidthMm  = 444.5f;
        constexpr float    kCaseBackMm   = 282.2f;
        constexpr float    kOpeningLow   = 42.8f;
        constexpr float    kOpeningHigh  = 125.6f;
        //  From the left edge seen from behind, slot 4's opening first.
        constexpr float    kOpenings[][2] = { { 172.5f, 194.8f }, { 199.8f, 220.5f }, { 225.5f, 245.9f }, { 250.9f, 269.0f } };
        DeskCardConnector  part;



        Assert::IsTrue   (part.GetVerts().empty());
        Assert::AreEqual (S_OK, part.Load (ReadMesh (kProFileCard)));
        Assert::IsTrue   (part.GetVerts().empty(), L"no card");

        for (int slot = 1; slot <= DeskCardConnector::s_kLastSlot; slot++)
        {
            const float  (& opening)[2] = kOpenings[DeskCardConnector::s_kLastSlot - slot];

            Assert::IsTrue  (part.SetSlots ({ slot }));
            Assert::IsFalse (part.SetSlots ({ slot }));
            Assert::IsFalse (part.GetVerts().empty());

            for (const Dxui3DRenderer::Vertex & vertex : part.GetVerts())
            {
                float  fromLeft = kCaseWidthMm - vertex.x;

                Assert::IsTrue (fromLeft > opening[0] && fromLeft < opening[1], std::format (L"slot {}: {:.1f}", slot, fromLeft).c_str());
                Assert::IsTrue (vertex.z > kOpeningLow && vertex.z < kOpeningHigh);
                Assert::IsTrue (vertex.y < kCaseBackMm);
            }
        }
    }



    TEST_METHOD (ProFileCard_IsDrawnOncePerCard)
    {
        DeskCardConnector  part;
        size_t             one = 0;



        Assert::IsTrue   (part.SetSlots ({ 4 }));
        Assert::AreEqual (S_OK, part.Load (ReadMesh (kProFileCard)));

        one = part.GetVerts().size();

        Assert::IsTrue   (one > 0, L"a mesh loaded after the slots are set");
        Assert::IsTrue   (part.SetSlots ({ 1, 4 }));
        Assert::AreEqual (2 * one, part.GetVerts().size());
        Assert::IsTrue   (part.SetSlots ({}));
        Assert::IsTrue   (part.GetVerts().empty());
    }



    //  A part's finish is matched by its color, within kKdEpsilon on each
    //  channel. Every color is either equal to a finish color or farther from
    //  both than that, so no part has a finish by accident.
    TEST_METHOD (EveryPartColor_IsAFinishOrFarFromOne)
    {
        std::wstring  drifted;



        for (const Model & model : { kUniDisk35, kApple35, kHardDisk20, kProFile, kSider, kImageWriter, kInterlace, kProFileCard })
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
