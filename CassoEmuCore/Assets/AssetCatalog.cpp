#include "Pch.h"

#include "Assets/AssetCatalog.h"
#include "Core/JsonParser.h"
#include "Core/JsonValue.h"

#include "AssetCatalogJson.h"





////////////////////////////////////////////////////////////////////////////////
//
//  AssetCatalog::Parse
//
//  Every row must have an id, a kind, a file, a size, a pinned SHA-256, and
//  at least one https source, so the downloader never receives a row that
//  cannot be checked.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT AssetCatalog::Parse (
    const std::string       & jsonText,
    std::vector<AssetSpec>  & outAssets,
    std::string             & outError)
{
    HRESULT            hr     = S_OK;
    JsonValue          root;
    JsonParseError     parseError;
    const JsonValue  * assets = nullptr;
    size_t             count  = 0;



    outAssets.clear();
    outError.clear();

    hr = JsonParser::Parse (jsonText, root, parseError);
    CHRF (hr, outError = std::format ("AssetCatalog.json line {}: {}", parseError.line, parseError.message));

    hr = root.GetArray ("assets", assets);
    CHRF (hr, outError = "AssetCatalog.json has no \"assets\" array");

    count = assets->GetArraySize();

    for (size_t i = 0; i < count; i++)
    {
        AssetSpec  asset;



        hr = ParseAsset (assets->GetArrayElement (i), asset, outError);
        CHRF (hr, outError = std::format ("AssetCatalog.json asset {}: {}", i, outError));

        outAssets.push_back (std::move (asset));
    }

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  AssetCatalog::ParseAsset
//
////////////////////////////////////////////////////////////////////////////////

HRESULT AssetCatalog::ParseAsset (
    const JsonValue  & value,
    AssetSpec        & outAsset,
    std::string      & outError)
{
    HRESULT            hr        = S_OK;
    std::string        kind;
    double             size      = 0;
    const JsonValue  * sources   = nullptr;
    size_t             count     = 0;
    bool               isKnown   = false;
    bool               isPinned  = false;
    bool               hasFile   = false;
    bool               hasSource = false;



    hr = value.GetString ("id", outAsset.id);
    CHRF (hr, outError = "no id");

    hr = value.GetString ("kind", kind);
    CHRF (hr, outError = std::format ("{} has no kind", outAsset.id));

    isKnown = kind == "rom" || kind == "disk";
    CBRF (isKnown, outError = std::format ("{} has unknown kind {}", outAsset.id, kind));

    outAsset.kind = (kind == "disk") ? AssetKind::Disk : AssetKind::Rom;

    hr = value.GetString ("file", outAsset.file);
    CHRF (hr, outError = std::format ("{} has no file", outAsset.id));

    hasFile = !outAsset.file.empty();
    CBRF (hasFile, outError = std::format ("{} has an empty file", outAsset.id));

    hr = value.GetNumber ("size", size);
    CHRF (hr, outError = std::format ("{} has no size", outAsset.id));
    CBRF (size > 0, outError = std::format ("{} has no size", outAsset.id));

    outAsset.size = (size_t) size;

    hr = value.GetString ("sha256", outAsset.sha256);
    CHRF (hr, outError = std::format ("{} has no sha256", outAsset.id));

    isPinned = IsSha256Hex (outAsset.sha256);
    CBRF (isPinned, outError = std::format ("{} has no SHA-256 pinned", outAsset.id));

    value.HasString ("machine",          outAsset.machine);
    value.HasString ("dir",              outAsset.dir);
    value.HasString ("label",            outAsset.label);
    value.HasString ("description",      outAsset.description);
    value.HasString ("supersededSha256", outAsset.supersededSha256);

    hr = value.GetArray ("sources", sources);
    CHRF (hr, outError = std::format ("{} has no sources", outAsset.id));

    count     = sources->GetArraySize();
    hasSource = count > 0;
    CBRF (hasSource, outError = std::format ("{} has no sources", outAsset.id));

    for (size_t i = 0; i < count; i++)
    {
        AssetSource  source;



        hr = ParseSource (sources->GetArrayElement (i), source, outError);
        CHRF (hr, outError = std::format ("{} source {}: {}", outAsset.id, i, outError));

        outAsset.sources.push_back (std::move (source));
    }

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  AssetCatalog::ParseSource
//
////////////////////////////////////////////////////////////////////////////////

HRESULT AssetCatalog::ParseSource (
    const JsonValue  & value,
    AssetSource      & outSource,
    std::string      & outError)
{
    static constexpr std::string_view  kHttps   = "https://";
    HRESULT                            hr       = S_OK;
    std::string                        decode;
    bool                               isHttps  = false;
    bool                               isDecode = true;
    bool                               isPinned = true;



    hr = value.GetString ("label", outSource.label);
    CHRF (hr, outError = "no label");

    hr = value.GetString ("url", outSource.url);
    CHRF (hr, outError = "no url");

    isHttps = outSource.url.starts_with (kHttps);
    CBRF (isHttps, outError = std::format ("{} is not https", outSource.url));

    value.HasString ("zipEntry", outSource.zipEntry);

    if (value.HasString ("decode", decode))
    {
        isDecode = decode == "woz";
    }

    CBRF (isDecode, outError = std::format ("unknown decode {}", decode));

    outSource.decode = decode.empty() ? AssetDecode::None : AssetDecode::Woz;

    if (value.HasString ("sha256", outSource.sha256))
    {
        isPinned = IsSha256Hex (outSource.sha256);
    }

    CBRF (isPinned, outError = std::format ("{} has a malformed sha256", outSource.url));

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  AssetCatalog::IsSha256Hex
//
//  Lowercase only, the form Casso compares against.
//
////////////////////////////////////////////////////////////////////////////////

bool AssetCatalog::IsSha256Hex (const std::string & text)
{
    static constexpr size_t  kHexDigits = 64;
    auto                     isHexDigit = [] (char c)
    {
        return (c >= '0' && c <= '9') || (c >= 'a' && c <= 'f');
    };



    return text.size() == kHexDigits && std::ranges::all_of (text, isHexDigit);
}





////////////////////////////////////////////////////////////////////////////////
//
//  AssetCatalog::GetEmbeddedJson
//
////////////////////////////////////////////////////////////////////////////////

std::string_view AssetCatalog::GetEmbeddedJson()
{
    return std::string_view (kAssetCatalogJson, sizeof (kAssetCatalogJson) - 1);
}





////////////////////////////////////////////////////////////////////////////////
//
//  AssetCatalog::GetAssets
//
//  The compiled-in catalog, parsed on first use. A catalog that does not
//  parse is a build defect; the unit suite parses the same text.
//
////////////////////////////////////////////////////////////////////////////////

const std::vector<AssetSpec> & AssetCatalog::GetAssets()
{
    static const std::vector<AssetSpec>  s_assets = []
    {
        HRESULT                 hr = S_OK;
        std::vector<AssetSpec>  assets;
        std::string             error;



        hr = Parse (std::string (GetEmbeddedJson()), assets, error);
        CHRA (hr);

    Error:
        return assets;
    }();



    return s_assets;
}





////////////////////////////////////////////////////////////////////////////////
//
//  AssetCatalog::FindById
//
////////////////////////////////////////////////////////////////////////////////

const AssetSpec * AssetCatalog::FindById (std::string_view id)
{
    const std::vector<AssetSpec>  & assets = GetAssets();
    auto                            found  = std::ranges::find (assets, id, &AssetSpec::id);



    return (found != assets.end()) ? &*found : nullptr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  AssetCatalog::FindRom
//
////////////////////////////////////////////////////////////////////////////////

const AssetSpec * AssetCatalog::FindRom (std::string_view machine, std::string_view file)
{
    const AssetSpec  * shared = nullptr;



    for (const AssetSpec & asset : GetAssets())
    {
        if (asset.kind != AssetKind::Rom || asset.file != file || asset.dir.empty())
        {
            continue;
        }

        if (asset.machine == machine)
        {
            return &asset;
        }

        if (asset.machine.empty() && shared == nullptr)
        {
            shared = &asset;
        }
    }

    return shared;
}





////////////////////////////////////////////////////////////////////////////////
//
//  AssetCatalog::GetExpectedSha256
//
////////////////////////////////////////////////////////////////////////////////

const std::string & AssetCatalog::GetExpectedSha256 (const AssetSpec & asset, const AssetSource & source)
{
    return source.sha256.empty() ? asset.sha256 : source.sha256;
}
