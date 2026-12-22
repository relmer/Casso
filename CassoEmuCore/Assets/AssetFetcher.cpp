#include "Pch.h"

#include "Assets/AssetFetcher.h"
#include "Assets/AssetCatalog.h"
#include "Machines/Apple2/Common/SectorDecodeReport.h"
#include "Machines/Apple2/Common/VolumeImage.h"
#include "Net/IHttpClient.h"
#include "Core/TextEncoding.h"
#include "Update/Sha256Digest.h"
#include "Update/ZipArchive.h"





////////////////////////////////////////////////////////////////////////////////
//
//  AssetFetcher::Fetch
//
//  A canceled download stops at once rather than moving on to the next
//  source. When every source fails, the error lists each one's reason.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT AssetFetcher::Fetch (
    IHttpClient                 & http,
    const AssetSpec             & asset,
    std::vector<Byte>           & outBytes,
    size_t                      & outSource,
    std::string                 & outError,
    std::atomic<std::uint64_t>  * progressBytes,
    std::atomic<bool>           * cancelRequested,
    std::atomic<size_t>         * currentSource)
{
    HRESULT      hr       = E_FAIL;
    std::string  reasons;
    size_t       count    = asset.sources.size();
    bool         hasAny   = count > 0;



    outBytes.clear();
    outSource = 0;
    outError.clear();

    CBRF (hasAny, outError = std::format ("Casso has no download source for {}.", asset.file));

    for (size_t i = 0; i < count; i++)
    {
        const AssetSource  & source = asset.sources[i];
        std::string          reason;



        if (currentSource != nullptr)
        {
            currentSource->store (i);
        }

        if (progressBytes != nullptr)
        {
            progressBytes->store (0);
        }

        hr = FetchSource (http, asset, source, outBytes, reason, progressBytes, cancelRequested);

        if (SUCCEEDED (hr))
        {
            outSource = i;
            break;
        }

        outBytes.clear();
        reasons += std::format ("\n{}: {}", source.label, reason);

        if (hr == E_ABORT)
        {
            break;
        }
    }

    CHRF (hr, outError = std::format ("Casso could not download {}.{}", asset.file, reasons));

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  AssetFetcher::FetchSource
//
////////////////////////////////////////////////////////////////////////////////

HRESULT AssetFetcher::FetchSource (
    IHttpClient                 & http,
    const AssetSpec             & asset,
    const AssetSource           & source,
    std::vector<Byte>           & outBytes,
    std::string                 & outError,
    std::atomic<std::uint64_t>  * progressBytes,
    std::atomic<bool>           * cancelRequested)
{
    HRESULT       hr       = S_OK;
    HttpRequest   request;
    HttpResponse  response;
    bool          isOk     = false;



    hr = SplitUrl (source.url, request.host, request.path);
    CHRF (hr, outError = std::format ("malformed URL {}", source.url));

    request.displayName     = asset.file;
    request.progressBytes   = progressBytes;
    request.cancelRequested = cancelRequested;

    hr = http.Get (request, response, outError);
    CHR (hr);

    isOk = response.statusCode == HTTP_STATUS_OK;
    CBRF (isOk, outError = std::format ("HTTP {}", response.statusCode));

    outBytes = std::move (response.body);

    hr = ApplyTransform (source, outBytes, outError);
    CHR (hr);

    hr = CheckBytes (asset, source, outBytes, outError);
    CHR (hr);

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  AssetFetcher::SplitUrl
//
//  "https://host/path" to the host and the path. The path starts with a
//  slash. The catalog's URLs are already percent-encoded.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT AssetFetcher::SplitUrl (
    const std::string  & url,
    std::wstring       & outHost,
    std::wstring       & outPath)
{
    static constexpr std::string_view  kHttps  = "https://";
    HRESULT                            hr      = S_OK;
    size_t                             slash   = std::string::npos;
    bool                               isHttps = url.starts_with (kHttps);
    bool                               hasHost = false;



    outHost.clear();
    outPath.clear();

    CBREx (isHttps, E_INVALIDARG);

    slash   = url.find ('/', kHttps.size());
    hasHost = slash != std::string::npos && slash > kHttps.size();
    CBREx (hasHost, HRESULT_FROM_WIN32 (ERROR_INVALID_DATA));

    outHost = TextEncoding::Utf8ToWide (url.substr (kHttps.size(), slash - kHttps.size()));
    outPath = TextEncoding::Utf8ToWide (url.substr (slash));

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  AssetFetcher::ApplyTransform
//
////////////////////////////////////////////////////////////////////////////////

HRESULT AssetFetcher::ApplyTransform (
    const AssetSource  & source,
    std::vector<Byte>  & ioBytes,
    std::string        & outError)
{
    HRESULT                 hr        = S_OK;
    std::vector<ZipEntry>   entries;
    std::vector<Byte>       sectors;
    SectorDecodeReport      report;
    bool                    hasEntry  = false;



    if (!source.zipEntry.empty())
    {
        hr = ZipArchive::Extract (ioBytes, entries);
        CHRF (hr, outError = "not a readable zip");

        for (ZipEntry & entry : entries)
        {
            if (entry.path == source.zipEntry)
            {
                ioBytes  = std::move (entry.data);
                hasEntry = true;
                break;
            }
        }

        CBRF (hasEntry, outError = std::format ("zip entry {} not found", source.zipEntry));
    }

    if (source.decode == AssetDecode::Woz)
    {
        hr = VolumeImage::Load (ioBytes, "download.woz", sectors, report);
        CHRF (hr, outError = "not a readable WOZ image");

        ioBytes = std::move (sectors);
    }

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  AssetFetcher::CheckBytes
//
////////////////////////////////////////////////////////////////////////////////

HRESULT AssetFetcher::CheckBytes (
    const AssetSpec          & asset,
    const AssetSource        & source,
    const std::vector<Byte>  & bytes,
    std::string              & outError)
{
    HRESULT              hr       = S_OK;
    size_t               size     = bytes.size();
    const std::string  & expected = AssetCatalog::GetExpectedSha256 (asset, source);
    std::string          actual;
    bool                 isSize   = size == asset.size;
    bool                 isMatch  = false;



    CBRF (isSize, outError = std::format ("wrong size: got {}, expected {}", size, asset.size));

    actual  = ComputeSha256Hex (bytes);
    isMatch = actual == expected;
    CBRF (isMatch, outError = "the SHA-256 doesn't match");

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  AssetFetcher::ComputeSha256Hex
//
//  Lowercase hex, or empty when BCrypt fails.
//
////////////////////////////////////////////////////////////////////////////////

std::string AssetFetcher::ComputeSha256Hex (std::span<const Byte> bytes)
{
    HRESULT            hr     = S_OK;
    std::vector<Byte>  digest;
    std::string        hex;



    hr = Sha256Digest::Compute (bytes, digest);
    CHRA (hr);

    for (Byte b : digest)
    {
        hex += std::format ("{:02x}", b);
    }

Error:
    return hex;
}
