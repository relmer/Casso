#include "Pch.h"
#include "../EhmTestHelper.h"

#include "Machines/Apple2/Common/Dos33Skeleton.h"
#include "Machines/Apple2/Common/Dos33Volume.h"
#include "Machines/Apple2/Common/NibbleFormat.h"
#include "Machines/Apple2/Common/PascalVolume.h"
#include "Machines/Apple2/Common/ProDosSkeleton.h"
#include "Machines/Apple2/Common/ProDosVolume.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





////////////////////////////////////////////////////////////////////////////////
//
//  VolumeLabelTests
//
//  A new name in a ProDOS or Pascal volume directory header, and a new DOS 3.3
//  volume number in the VTOC. A name or number outside the file system's
//  rules fails, and no buffer is produced.
//
////////////////////////////////////////////////////////////////////////////////

TEST_CLASS (VolumeLabelTests)
{
public:

    static constexpr size_t  kImageBytes = NibbleFormat::kImageByteSize;



    static VolumeListing List (const IVolume & volume)
    {
        VolumeListing  listing;



        AssertSucceeded (volume.Enumerate (listing));

        return listing;
    }



    TEST_METHOD (ProDos_SetVolumeName_ChangesTheHeaderName)
    {
        vector<Byte>  image (kImageBytes, 0);
        vector<Byte>  edited;



        AssertSucceeded (ProDosSkeleton::Write (image, "OLD.NAME"));
        AssertSucceeded (ProDosVolume (image).SetVolumeName ("NEW.DISK", edited));

        Assert::AreEqual (std::string ("NEW.DISK"), List (ProDosVolume (edited)).volumeName);
    }



    TEST_METHOD (ProDos_SetVolumeName_FailsForAnInvalidName)
    {
        vector<Byte>  image (kImageBytes, 0);
        vector<Byte>  edited;
        HRESULT       hr     = S_OK;



        AssertSucceeded (ProDosSkeleton::Write (image, "OLD.NAME"));

        hr = ProDosVolume (image).SetVolumeName ("1BAD", edited);

        Assert::IsTrue (FAILED (hr));
        Assert::IsTrue (edited.empty());
    }



    TEST_METHOD (Pascal_SetVolumeName_ChangesTheHeaderNameInUpperCase)
    {
        vector<Byte>  image (kImageBytes, 0);
        vector<Byte>  edited;



        PascalVolume::WriteBlank ("APPLE0", 0, image);
        AssertSucceeded (PascalVolume (image).SetVolumeName ("work", edited));

        Assert::AreEqual (std::string ("WORK"), List (PascalVolume (edited)).volumeName);
    }



    TEST_METHOD (Pascal_SetVolumeName_FailsForANameOverSevenCharacters)
    {
        vector<Byte>  image (kImageBytes, 0);
        vector<Byte>  edited;
        HRESULT       hr     = S_OK;



        PascalVolume::WriteBlank ("APPLE0", 0, image);

        hr = PascalVolume (image).SetVolumeName ("TOOLONGNAME", edited);

        Assert::IsTrue (FAILED (hr));
        Assert::IsTrue (edited.empty());
    }



    TEST_METHOD (Dos33_SetVolumeNumber_ChangesTheVtoc)
    {
        vector<Byte>  image (kImageBytes, 0);
        vector<Byte>  edited;



        AssertSucceeded (Dos33Skeleton::Write (image, 254));
        AssertSucceeded (Dos33Volume (image).SetVolumeNumber (17, edited));

        Assert::AreEqual (17, (int) List (Dos33Volume (edited)).volumeNumber);
    }



    TEST_METHOD (Dos33_SetVolumeNumber_FailsForZeroAnd255)
    {
        vector<Byte>  image (kImageBytes, 0);
        vector<Byte>  edited;
        HRESULT       zero   = S_OK;
        HRESULT       high   = S_OK;



        AssertSucceeded (Dos33Skeleton::Write (image, 254));

        zero = Dos33Volume (image).SetVolumeNumber (0,    edited);
        high = Dos33Volume (image).SetVolumeNumber (0xFF, edited);

        Assert::IsTrue (FAILED (zero));
        Assert::IsTrue (FAILED (high));
        Assert::IsTrue (edited.empty());
    }



    TEST_METHOD (ProDos_SetVolumeNumber_IsNotSupported)
    {
        vector<Byte>  image (kImageBytes, 0);
        vector<Byte>  edited;



        AssertSucceeded (ProDosSkeleton::Write (image, "DISK"));

        Assert::AreEqual (HRESULT_FROM_WIN32 (ERROR_NOT_SUPPORTED), ProDosVolume (image).SetVolumeNumber (17, edited));
    }
};