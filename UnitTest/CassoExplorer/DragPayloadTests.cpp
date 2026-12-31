#include "Pch.h"
#include "../EhmTestHelper.h"
#include "CassoExplorer/Model/DragPayload.h"
#include "Machines/Apple2/Common/Dos33Volume.h"
#include "Machines/Apple2/Common/ProDosVolume.h"
#include "Machines/Apple2/Common/VolumeImage.h"
#include "HResultAssert.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





////////////////////////////////////////////////////////////////////////////////
//
//  DragPayloadTests
//
//  What each kind of drag offers, and the names the host side would receive.
//
////////////////////////////////////////////////////////////////////////////////

TEST_CLASS (DragPayloadTests)
{
public:

    using Format = DragPayload::Format;
    using Source = DragPayload::SourceKind;
    using Style  = HostFileNaming::Style;



    static FileEntry MakeEntry (const char * name, Byte type, bool isDirectory = false, bool hasAddress = false, Word address = 0)
    {
        FileEntry  entry;

        entry.name           = name;
        entry.type           = type;
        entry.isDirectory    = isDirectory;
        entry.hasLoadAddress = hasAddress;
        entry.loadAddress    = address;
        entry.hasAuxType     = hasAddress;
        entry.auxType        = address;

        return entry;
    }



    static bool Offers (const DragPayload::Plan & plan, Format format)
    {
        return std::find (plan.formats.begin(), plan.formats.end(), format) != plan.formats.end();
    }



    //  A file with a format from the finder has that format's conversion name;
    //  the finder isn't called for a folder or in the AppleSingle style.
    TEST_METHOD (CatalogEntries_WithAFormat_HaveTheConversionName)
    {
        std::vector<FileEntry>     entries = { MakeEntry ("DEMO.S", ProDosVolume::kTypeText),
                                               MakeEntry ("PIC", ProDosVolume::kTypeBinary, false, true, 0x2000) };
        int                        calls   = 0;
        DragPayload::FormatFinder  finder  = [&calls] (const std::string & catalogPath, const FileEntry &)
        {
            calls++;

            return catalogPath == "SRC/DEMO.S" ? FileFormat::Merlin : FileFormat::None;
        };
        DragPayload::Plan          plan    = DragPayload::Build (Source::CatalogEntries, "C:\\a.po", VolumeKind::ProDos,
                                                                 entries, Style::Descriptive, nullptr, {}, "SRC", finder);

        Assert::AreEqual (2, calls);
        Assert::AreEqual (std::wstring (L"DEMO.S.Merlin.txt"), plan.descriptors[0].relativePath);
        Assert::IsTrue   (plan.descriptors[0].format == FileFormat::Merlin && plan.descriptors[0].converted);
        Assert::AreEqual (std::string ("DEMO.S"), plan.descriptors[0].entry.name);
        Assert::IsTrue   (plan.descriptors[1].format == FileFormat::None && !plan.descriptors[1].converted);

        plan = DragPayload::Build (Source::CatalogEntries, "C:\\a.po", VolumeKind::ProDos, entries, Style::AppleSingle, nullptr, {}, "SRC", finder);

        Assert::AreEqual (2, calls);
        Assert::IsTrue   (plan.descriptors[0].format == FileFormat::None);
    }


    //  A raw copy has no conversion: the finder isn't called, and a BASIC
    //  program has its raw name.
    TEST_METHOD (CatalogEntries_OfARawCopy_HaveNoConversion)
    {
        std::vector<FileEntry>     entries   = { MakeEntry ("HELLO", ProDosVolume::kTypeBasic),
                                                 MakeEntry ("DEMO.S", ProDosVolume::kTypeText) };
        int                        calls     = 0;
        DragPayload::FormatFinder  finder    = [&calls] (const std::string &, const FileEntry &)
        {
            calls++;

            return FileFormat::Merlin;
        };
        DragPayload::Plan          plan      = DragPayload::Build (Source::CatalogEntries, "C:\\a.po", VolumeKind::ProDos,
                                                                   entries, Style::Descriptive, nullptr, {}, "", finder, true);
        bool                       converted = true;

        Assert::AreEqual (0, calls);
        Assert::IsFalse  (plan.descriptors[0].converted);
        Assert::IsFalse  (plan.descriptors[1].converted);
        Assert::IsTrue   (plan.descriptors[1].format == FileFormat::None);
        Assert::AreEqual (HostFileNaming::ForRaw ("HELLO", VolumeKind::ProDos, ProDosVolume::kTypeBasic, false, 0, Style::Descriptive), plan.descriptors[0].relativePath);
        Assert::AreEqual (plan.descriptors[1].relativePath, DragPayload::GetHostName (entries[1], VolumeKind::ProDos, Style::Descriptive, converted, FileFormat::Merlin, true));
        Assert::IsTrue   (plan.descriptors[1].relativePath.find (L"Merlin") == std::wstring::npos);
    }


    TEST_METHOD (CatalogEntries_OfferThePrivateFormatAndDescriptors_NotHDrop)
    {
        std::vector<FileEntry>  entries = { MakeEntry ("HELLO", ProDosVolume::kTypeBasic),
                                            MakeEntry ("PIC", ProDosVolume::kTypeBinary, false, true, 0x2000) };
        DragPayload::Plan       plan    = DragPayload::Build (Source::CatalogEntries, "C:\\a.po", VolumeKind::ProDos,
                                                              entries, Style::Descriptive, nullptr, {});
        std::string               image;
        VolumeKind                kind  = VolumeKind::Unknown;
        std::vector<std::string>  paths;

        Assert::IsTrue  (Offers (plan, Format::CatalogEntries));
        Assert::IsTrue  (Offers (plan, Format::FileDescriptors));
        Assert::IsTrue  (Offers (plan, Format::FileContents));
        Assert::IsFalse (Offers (plan, Format::HDrop));

        Assert::AreEqual ((size_t) 2, plan.descriptors.size());
        Assert::AreEqual (std::wstring (L"HELLO.Applesoft BASIC.txt"), plan.descriptors[0].relativePath);
        Assert::IsTrue   (plan.descriptors[0].converted);
        Assert::AreEqual (std::wstring (L"PIC.Binary.$2000.bin"), plan.descriptors[1].relativePath);
        Assert::IsFalse  (plan.descriptors[1].converted);
        Assert::AreEqual (std::string ("PIC"), plan.descriptors[1].catalogPath);

        Assert::IsTrue   (DragPayload::DecodeCatalogEntries (plan.privateBytes, image, kind, paths));
        Assert::AreEqual (std::string ("C:\\a.po"), image);
        Assert::IsTrue   (kind == VolumeKind::ProDos);
        Assert::AreEqual ((size_t) 2, paths.size());
        Assert::AreEqual (std::string ("PIC"), paths[1]);
    }



    //  Entries listed in a folder inside the image are addressed by their
    //  path from the volume's top, in the descriptors and the private format
    //  both, so a copy or a move takes the folder's file and not one of the
    //  same name at the top.
    TEST_METHOD (CatalogEntriesInAFolder_AreAddressedByTheirPath)
    {
        std::vector<FileEntry>    entries = { MakeEntry ("PIC", ProDosVolume::kTypeBinary, false, true, 0x2000) };
        DragPayload::Plan         plan    = DragPayload::Build (Source::CatalogEntries, "C:\\a.po", VolumeKind::ProDos,
                                                                entries, Style::Descriptive, nullptr, {}, "GAMES/ART");
        std::string               image;
        VolumeKind                kind    = VolumeKind::Unknown;
        std::vector<std::string>  paths;

        Assert::AreEqual (std::string ("GAMES/ART/PIC"), plan.descriptors[0].catalogPath);
        Assert::AreEqual (std::wstring (L"PIC.Binary.$2000.bin"), plan.descriptors[0].relativePath, L"the host name has no folders in it");

        Assert::IsTrue   (DragPayload::DecodeCatalogEntries (plan.privateBytes, image, kind, paths));
        Assert::AreEqual ((size_t) 1, paths.size());
        Assert::AreEqual (std::string ("GAMES/ART/PIC"), paths[0]);
    }



    TEST_METHOD (DiskImagesAndHostFiles_OfferOnlyHDrop)
    {
        DragPayload::Plan  images = DragPayload::Build (Source::DiskImages, "", VolumeKind::Unknown, {},
                                                        Style::Descriptive, nullptr, { L"C:\\a.dsk", L"C:\\b.woz" });
        DragPayload::Plan  files  = DragPayload::Build (Source::HostFiles, "", VolumeKind::Unknown, {},
                                                        Style::Descriptive, nullptr, { L"C:\\notes.txt" });

        Assert::AreEqual ((size_t) 1, images.formats.size());
        Assert::IsTrue   (Offers (images, Format::HDrop));
        Assert::AreEqual ((size_t) 2, images.hostPaths.size());
        Assert::IsTrue   (images.descriptors.empty());

        Assert::IsTrue   (Offers (files, Format::HDrop));
        Assert::IsFalse  (Offers (files, Format::CatalogEntries));
    }



    TEST_METHOD (HostNames_FollowTheNamingRuleAndTheStyle)
    {
        bool  converted = false;

        Assert::AreEqual (std::wstring (L"NOTES.Text.txt"),
                          DragPayload::GetHostName (MakeEntry ("NOTES", Dos33Volume::kTypeText), VolumeKind::Dos33, Style::CiderPress, converted));
        Assert::IsTrue (converted);

        Assert::AreEqual (std::wstring (L"INTPROG.Integer BASIC.txt"),
                          DragPayload::GetHostName (MakeEntry ("INTPROG", Dos33Volume::kTypeInteger), VolumeKind::Dos33, Style::Descriptive, converted));

        Assert::AreEqual (std::wstring (L"PIC#062000"),
                          DragPayload::GetHostName (MakeEntry ("PIC", ProDosVolume::kTypeBinary, false, true, 0x2000), VolumeKind::ProDos, Style::CiderPress, converted));
        Assert::IsFalse (converted);
    }



    TEST_METHOD (CpmTextFile_IsConvertedAndKeepsItsName)
    {
        bool  converted = false;



        Assert::AreEqual (std::wstring (L"NOTES.TXT"),
                          DragPayload::GetHostName (MakeEntry ("NOTES.TXT", 0), VolumeKind::Cpm, Style::Descriptive, converted));
        Assert::IsTrue (converted);

        DragPayload::GetHostName (MakeEntry ("GAME.COM", 0), VolumeKind::Cpm, Style::Descriptive, converted);
        Assert::IsFalse (converted);
    }



    TEST_METHOD (AppleSingleStyle_NamesEveryFileDotAsUnconverted)
    {
        bool  converted = true;

        Assert::AreEqual (std::wstring (L"HELLO.as"),
                          DragPayload::GetHostName (MakeEntry ("HELLO", Dos33Volume::kTypeApplesoft), VolumeKind::Dos33, Style::AppleSingle, converted));
        Assert::IsFalse (converted, L"The container keeps the tokenized program as it is");

        Assert::AreEqual (std::wstring (L"PIC.as"),
                          DragPayload::GetHostName (MakeEntry ("PIC", ProDosVolume::kTypeBinary, false, true, 0x2000), VolumeKind::ProDos, Style::AppleSingle, converted));
        Assert::IsFalse (converted);
    }



    TEST_METHOD (MakeAppleSingle_CarriesNameTypeAuxAndDate)
    {
        FileEntry        entry = MakeEntry ("GAME", Dos33Volume::kTypeBinary, false, true, 0x6000);
        AppleSingleFile    file;
        AppleSingleFile    decoded;
        std::vector<Byte>  bytes;
        std::string        error;

        entry.hasModified  = true;
        entry.modifiedUnix = 946684800 + 86400;

        file      = DragPayload::MakeAppleSingle (entry, VolumeKind::Dos33);
        file.data = { 0xA9, 0x00, 0x60 };
        AppleSingleCodec::Encode (file, bytes);

        AssertSucceeded  (AppleSingleCodec::Decode (std::span<const Byte> (bytes.data(), bytes.size()), decoded, error), L"Decode");
        Assert::AreEqual (std::string ("GAME"), decoded.realName);
        Assert::IsTrue   (decoded.hasProDosInfo);
        Assert::AreEqual ((int) ProDosVolume::kTypeBinary, (int) decoded.fileType, L"DOS 3.3's B is ProDOS's BIN");
        Assert::AreEqual ((int) 0x6000, (int) decoded.auxType, L"The load address is the aux type");
        Assert::IsTrue   (decoded.modifyDate.has_value());
        Assert::AreEqual (86400, (int) *decoded.modifyDate, L"Dates count from 2000");
        Assert::IsTrue   (decoded.data == file.data);
    }



    TEST_METHOD (ADirectory_YieldsNestedDescriptorsWithRelativePaths)
    {
        std::vector<FileEntry>  entries = { MakeEntry ("SUBDIR", 0x0F, true) };
        DragPayload::Plan       plan;

        plan = DragPayload::Build (Source::CatalogEntries, "C:\\a.po", VolumeKind::ProDos, entries, Style::Descriptive,
                                   [] (const std::string & directoryPath, VolumeListing & outListing)
                                   {
                                       outListing = VolumeListing();

                                       if (directoryPath == "SUBDIR")
                                       {
                                           outListing.entries.push_back (MakeEntry ("INNER", 0x0F, true));
                                           outListing.entries.push_back (MakeEntry ("README", ProDosVolume::kTypeText));
                                       }
                                       else if (directoryPath == "SUBDIR/INNER")
                                       {
                                           outListing.entries.push_back (MakeEntry ("DEEP", ProDosVolume::kTypeBinary, false, true, 0x300));
                                       }

                                       return S_OK;
                                   },
                                   {});

        Assert::AreEqual ((size_t) 4, plan.descriptors.size());
        Assert::AreEqual (std::wstring (L"SUBDIR"),                            plan.descriptors[0].relativePath);
        Assert::IsTrue   (plan.descriptors[0].isDirectory);
        Assert::AreEqual (std::wstring (L"SUBDIR\\INNER"),                     plan.descriptors[1].relativePath);
        Assert::AreEqual (std::wstring (L"SUBDIR\\INNER\\DEEP.Binary.$0300.bin"), plan.descriptors[2].relativePath);
        Assert::AreEqual (std::string ("SUBDIR/INNER/DEEP"),                    plan.descriptors[2].catalogPath);
        Assert::AreEqual (std::wstring (L"SUBDIR\\README.Text.txt"),          plan.descriptors[3].relativePath);
    }



    TEST_METHOD (Folders_LandOnProDosAndNotOnDos33)
    {
        Assert::IsTrue  (DragPayload::CanReceiveFolder (VolumeKind::ProDos));
        Assert::IsFalse (DragPayload::CanReceiveFolder (VolumeKind::Dos33));
    }



    TEST_METHOD (PrivateFormat_RefusesWhatItDidNotWrite)
    {
        std::string               image;
        VolumeKind                kind = VolumeKind::Unknown;
        std::vector<std::string>  paths;

        Assert::IsFalse (DragPayload::DecodeCatalogEntries ("", image, kind, paths));
        Assert::IsFalse (DragPayload::DecodeCatalogEntries ("C:\\a.dsk\nhfs\nX\n", image, kind, paths));
        Assert::IsTrue  (DragPayload::DecodeCatalogEntries ("C:\\a.dsk\ndos33\n", image, kind, paths));
        Assert::IsTrue  (paths.empty());
        Assert::IsTrue  (kind == VolumeKind::Dos33);
    }


    TEST_METHOD (ChooseDropEffect_FollowsExplorersRules)
    {
        DWORD  both = DROPEFFECT_COPY | DROPEFFECT_MOVE;

        Assert::AreEqual ((DWORD) DROPEFFECT_MOVE, DragPayload::ChooseDropEffect (true,  0, both), L"Within one volume, a move");
        Assert::AreEqual ((DWORD) DROPEFFECT_COPY, DragPayload::ChooseDropEffect (false, 0, both), L"Onto another, a copy");
        Assert::AreEqual ((DWORD) DROPEFFECT_COPY, DragPayload::ChooseDropEffect (true,  MK_CONTROL, both), L"Ctrl copies");
        Assert::AreEqual ((DWORD) DROPEFFECT_MOVE, DragPayload::ChooseDropEffect (false, MK_SHIFT,   both), L"Shift moves");
        Assert::AreEqual ((DWORD) DROPEFFECT_COPY, DragPayload::ChooseDropEffect (false, MK_CONTROL | MK_SHIFT, both),
                          L"Both would link, which changes nothing");
        Assert::AreEqual ((DWORD) DROPEFFECT_COPY, DragPayload::ChooseDropEffect (true,  0, DROPEFFECT_COPY),
                          L"A source that allows no move gets a copy");
        Assert::AreEqual ((DWORD) DROPEFFECT_NONE, DragPayload::ChooseDropEffect (true,  0, DROPEFFECT_LINK),
                          L"and one that allows neither gets nothing");
    }
};