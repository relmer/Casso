#include "Pch.h"
#include "AssetBootstrap.h"
#include "Assets/AssetCatalog.h"
#include "Assets/AssetFetcher.h"
#include "Core/MachineConfig.h"
#include "Core/TextEncoding.h"
#include "EmbeddedMachineConfigs.h"
#include "EmbeddedMachineJson.h"
#include "Machines/Apple2/Common/StockBootDisks.h"
#include "resource.h"
#include "../UpdateTests/MockHttpClient.h"
#include "../UpdateTests/TestZipBuilder.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





////////////////////////////////////////////////////////////////////////////////
//
//  AssetCatalogTests
//
//  The compiled-in asset catalog, and the fetch that falls back through an
//  asset's sources. Downloads go through MockHttpClient; nothing touches the
//  network. scripts/TestRemoteAssets.ps1 checks the real sources.
//
////////////////////////////////////////////////////////////////////////////////

TEST_CLASS (AssetCatalogTests)
{
public:

    TEST_METHOD (EmbeddedCatalog_ParsesWithEveryRowPinned)
    {
        std::vector<AssetSpec>  assets;
        std::string             error;
        HRESULT                 hr     = AssetCatalog::Parse (std::string (AssetCatalog::GetEmbeddedJson()), assets, error);



        Assert::IsTrue (SUCCEEDED (hr), TextEncoding::NarrowToWide (error).c_str());
        Assert::IsTrue (assets.size() > 0, L"an empty catalog checks nothing");
    }


    //  The sweep is over the enum, so a stock disk added without a catalog row
    //  fails here, as does a row whose file differs from the one the command
    //  line looks for.
    TEST_METHOD (EveryStockDisk_HasARowWithItsFile)
    {
        static constexpr StockBootDisks::Which  kDisks[] =
        {
            StockBootDisks::Which::Dos33Master,
            StockBootDisks::Which::ProDosUsersDisk,
            StockBootDisks::Which::ProDos243Disk,
            StockBootDisks::Which::PascalBootDisk,
            StockBootDisks::Which::CpamBootDisk,
            StockBootDisks::Which::SoftCardBootDisk,
            StockBootDisks::Which::SosSystemDisk,
            StockBootDisks::Which::SosDriverDisk,
            StockBootDisks::Which::Apple2EmulationDisk,
        };

        for (StockBootDisks::Which disk : kDisks)
        {
            const AssetSpec  * asset = AssetBootstrap::FindStockBootDiskAsset (disk);
            std::wstring       file  = StockBootDisks::GetFileName (disk);



            Assert::IsNotNull (asset, file.c_str());
            Assert::AreEqual  (file, TextEncoding::Utf8ToWide (asset->file));
            Assert::IsTrue    (asset->kind == AssetKind::Disk, file.c_str());
        }
    }


    //  Every ROM an embedded machine config lists can be downloaded.
    TEST_METHOD (EveryMachineRom_HasARow)
    {
        size_t  checked = 0;



        for (const EmbeddedConfig & cfg : s_kEmbeddedConfigs)
        {
            std::vector<std::string>  roms;
            std::string               error;
            HRESULT                   hr    = MachineConfigLoader::CollectRomFiles (EmbeddedMachineJson::Load (cfg.resourceId), roms, error);



            Assert::IsTrue (SUCCEEDED (hr), TextEncoding::NarrowToWide (error).c_str());

            for (const std::string & rom : roms)
            {
                std::wstring  what = TextEncoding::NarrowToWide (std::format ("{} {}", cfg.machineName, rom));



                Assert::IsNotNull (AssetCatalog::FindRom (cfg.machineName, rom), what.c_str());
                checked++;
            }
        }

        Assert::IsTrue (checked > 0, L"no machine listed a ROM");
    }


    TEST_METHOD (Parse_RejectsARowWithNoPinnedHash)
    {
        AssertParseFails (MakeJson (R"("sha256": "")", R"([{ "label": "A", "url": "https://a.test/rom" }])"));
    }


    TEST_METHOD (Parse_RejectsARowWithNoSources)
    {
        AssertParseFails (MakeJson (PinnedHash(), "[]"));
    }


    TEST_METHOD (Parse_RejectsAPlainHttpSource)
    {
        AssertParseFails (MakeJson (PinnedHash(), R"([{ "label": "A", "url": "http://a.test/rom" }])"));
    }


    TEST_METHOD (Parse_RejectsAnUnknownDecode)
    {
        AssertParseFails (MakeJson (PinnedHash(), R"([{ "label": "A", "url": "https://a.test/rom", "decode": "nib" }])"));
    }


    TEST_METHOD (Parse_ReadsSourcesInOrder)
    {
        std::vector<AssetSpec>  assets;
        std::string             error;
        HRESULT                 hr     = S_OK;



        hr = AssetCatalog::Parse (MakeJson (PinnedHash(),
                                            R"([{ "label": "A", "url": "https://a.test/rom" },
                                                { "label": "B", "url": "https://b.test/x.zip", "zipEntry": "x/rom" }])"),
                                  assets,
                                  error);

        Assert::IsTrue   (SUCCEEDED (hr), TextEncoding::NarrowToWide (error).c_str());
        Assert::AreEqual (size_t (1), assets.size());
        Assert::AreEqual (size_t (2), assets[0].sources.size());
        Assert::AreEqual (std::string ("A"),     assets[0].sources[0].label);
        Assert::AreEqual (std::string ("B"),     assets[0].sources[1].label);
        Assert::AreEqual (std::string ("x/rom"), assets[0].sources[1].zipEntry);
    }


    TEST_METHOD (Fetch_UsesThePrimaryWhenItMatches)
    {
        MockHttpClient     http;
        AssetSpec          asset  = MakeAsset();
        std::vector<Byte>  bytes;
        size_t             served = 99;
        std::string        error;
        HRESULT            hr     = S_OK;



        http.SetBytes (L"a.test", L"/rom", Payload());
        http.SetBytes (L"b.test", L"/rom", Payload());

        hr = AssetFetcher::Fetch (http, asset, bytes, served, error);

        Assert::IsTrue   (SUCCEEDED (hr), TextEncoding::NarrowToWide (error).c_str());
        Assert::AreEqual (size_t (0), served);
        Assert::AreEqual (size_t (1), http.GetRequestCount());
        Assert::IsTrue   (bytes == Payload());
    }


    TEST_METHOD (Fetch_FallsBackWhenThePrimaryIsMissing)
    {
        MockHttpClient        http;
        AssetSpec             asset   = MakeAsset();
        std::vector<Byte>     bytes;
        size_t                served  = 99;
        std::atomic<size_t>   current = 0;
        std::string           error;
        HRESULT               hr      = S_OK;



        http.SetBytes (L"b.test", L"/rom", Payload());

        hr = AssetFetcher::Fetch (http, asset, bytes, served, error, nullptr, nullptr, &current);

        Assert::IsTrue   (SUCCEEDED (hr), TextEncoding::NarrowToWide (error).c_str());
        Assert::AreEqual (size_t (1), served);
        Assert::AreEqual (size_t (1), current.load());
        Assert::IsTrue   (bytes == Payload());
    }


    TEST_METHOD (Fetch_FallsBackWhenThePrimaryHashDiffers)
    {
        MockHttpClient     http;
        AssetSpec          asset   = MakeAsset();
        std::vector<Byte>  bytes;
        std::vector<Byte>  altered = Payload();
        size_t             served  = 99;
        std::string        error;
        HRESULT            hr      = S_OK;



        altered[0] ^= 1;

        http.SetBytes (L"a.test", L"/rom", altered);
        http.SetBytes (L"b.test", L"/rom", Payload());

        hr = AssetFetcher::Fetch (http, asset, bytes, served, error);

        Assert::IsTrue   (SUCCEEDED (hr), TextEncoding::NarrowToWide (error).c_str());
        Assert::AreEqual (size_t (1), served);
        Assert::IsTrue   (bytes == Payload());
    }


    TEST_METHOD (Fetch_FailsWithEverySourcesReason)
    {
        MockHttpClient     http;
        AssetSpec          asset  = MakeAsset();
        std::vector<Byte>  bytes;
        size_t             served = 99;
        std::string        error;
        HRESULT            hr     = S_OK;



        http.SetFailure (L"b.test", L"/rom", E_FAIL);

        hr = AssetFetcher::Fetch (http, asset, bytes, served, error);

        Assert::IsTrue (FAILED (hr));
        Assert::IsTrue (bytes.empty());
        Assert::IsTrue (error.find ("Primary: HTTP 404")    != std::string::npos, TextEncoding::NarrowToWide (error).c_str());
        Assert::IsTrue (error.find ("Backup: no network")   != std::string::npos, TextEncoding::NarrowToWide (error).c_str());
    }


    TEST_METHOD (Fetch_StopsWhenCanceled)
    {
        MockHttpClient     http;
        AssetSpec          asset  = MakeAsset();
        std::vector<Byte>  bytes;
        size_t             served = 99;
        std::string        error;
        HRESULT            hr     = S_OK;



        http.SetFailure (L"a.test", L"/rom", E_ABORT);
        http.SetBytes   (L"b.test", L"/rom", Payload());

        hr = AssetFetcher::Fetch (http, asset, bytes, served, error);

        Assert::AreEqual (E_ABORT, hr);
        Assert::AreEqual (size_t (1), http.GetRequestCount());
    }


    TEST_METHOD (Fetch_ExtractsTheZipEntry)
    {
        MockHttpClient     http;
        AssetSpec          asset   = MakeAsset();
        std::vector<Byte>  payload = Payload();
        TestZipBuilder     zip;
        std::vector<Byte>  bytes;
        size_t             served  = 99;
        std::string        error;
        HRESULT            hr      = S_OK;



        asset.sources[1].url      = "https://b.test/rom.zip";
        asset.sources[1].zipEntry = "dir/rom.bin";

        zip.Add ("__MACOSX/", "");
        zip.Add ("__MACOSX/._rom.bin", "resource fork");
        zip.Add ("dir/rom.bin", std::string (payload.begin(), payload.end()));
        http.SetBytes (L"b.test", L"/rom.zip", zip.Build());

        hr = AssetFetcher::Fetch (http, asset, bytes, served, error);

        Assert::IsTrue   (SUCCEEDED (hr), TextEncoding::NarrowToWide (error).c_str());
        Assert::AreEqual (size_t (1), served);
        Assert::IsTrue   (bytes == Payload());
    }


    //  A backup that is not byte-identical to the primary is checked against
    //  the hash in its source entry, not the primary's hash.
    TEST_METHOD (Fetch_ChecksASourceAgainstItsOwnHash)
    {
        MockHttpClient     http;
        AssetSpec          asset   = MakeAsset();
        std::vector<Byte>  bytes;
        std::vector<Byte>  variant = Payload();
        size_t             served  = 99;
        std::string        error;
        HRESULT            hr      = S_OK;



        variant[1] ^= 1;

        asset.sources[1].sha256 = AssetFetcher::ComputeSha256Hex (variant);
        http.SetBytes (L"b.test", L"/rom", variant);

        hr = AssetFetcher::Fetch (http, asset, bytes, served, error);

        Assert::IsTrue   (SUCCEEDED (hr), TextEncoding::NarrowToWide (error).c_str());
        Assert::AreEqual (size_t (1), served);
        Assert::IsTrue   (bytes == variant);
    }


    TEST_METHOD (SplitUrl_KeepsThePathsLeadingSlash)
    {
        std::wstring  host;
        std::wstring  path;
        HRESULT       hr   = AssetFetcher::SplitUrl ("https://mirrors.apple2.org.za/A%20B/c.bin", host, path);



        Assert::IsTrue   (SUCCEEDED (hr));
        Assert::AreEqual (std::wstring (L"mirrors.apple2.org.za"), host);
        Assert::AreEqual (std::wstring (L"/A%20B/c.bin"),          path);
    }

private:

    static std::vector<Byte> Payload()
    {
        return { 0x4C, 0x00, 0xC6, 0xEA };
    }


    static AssetSpec MakeAsset()
    {
        AssetSpec    asset;
        AssetSource  primary;
        AssetSource  backup;



        asset.id     = "Test.rom";
        asset.file   = "Test.rom";
        asset.dir    = "Devices/Test";
        asset.size   = Payload().size();
        asset.sha256 = AssetFetcher::ComputeSha256Hex (Payload());

        primary.label = "Primary";
        primary.url   = "https://a.test/rom";
        backup.label  = "Backup";
        backup.url    = "https://b.test/rom";

        asset.sources = { primary, backup };
        return asset;
    }


    static std::string PinnedHash()
    {
        return std::format (R"("sha256": "{}")", std::string (64, 'a'));
    }


    static std::string MakeJson (const std::string & hashField, const std::string & sources)
    {
        return std::format (R"({{ "assets": [ {{ "id": "T", "kind": "rom", "file": "T.rom", "size": 4, {}, "sources": {} }} ] }})",
                            hashField,
                            sources);
    }


    static void AssertParseFails (const std::string & json)
    {
        std::vector<AssetSpec>  assets;
        std::string             error;
        HRESULT                 hr     = AssetCatalog::Parse (json, assets, error);



        Assert::IsTrue (FAILED (hr), TextEncoding::NarrowToWide (json).c_str());
        Assert::IsFalse (error.empty());
    }
};
