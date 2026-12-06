#include "Pch.h"

#include "CassoExplorer/Actions/ActionsTape.h"
#include "CassoExplorer/CassoExplorerActions.h"
#include "CassoExplorer/CassoExplorerBrowser.h"
#include "Core/TextEncoding.h"
#include "CassoLink/Audio/DiskAudioRecording.h"
#include "Devices/Tape/MfTapeAudioEncoder.h"
#include "Machines/Apple2/Common/SectorDecodeReport.h"
#include "Machines/Apple2/Common/VolumeImage.h"
#include "Devices/Tape/TapeRecordingVolume.h"
#include "Machines/Apple2/Common/Dos33Volume.h"
#include "CassoExplorer/Browser/BrowserRowPaths.h"





////////////////////////////////////////////////////////////////////////////////
//
//  ActionsTape::TryGetTapeKind
//
//  DOS 3.3's A, I and B types, and ProDOS's BAS, INT and BIN, which an
//  archive's and a tape's files have too.
//
////////////////////////////////////////////////////////////////////////////////

bool ActionsTape::TryGetTapeKind (VolumeKind volume, Byte type, TapeFileKind & outKind)
{
    bool  isDos    = volume == VolumeKind::Dos33;
    bool  isProDos = volume == VolumeKind::ProDos || volume == VolumeKind::Archive || volume == VolumeKind::Tape;
    bool  found    = true;



    if (isDos && type == Dos33Volume::kTypeApplesoft)
    {
        outKind = TapeFileKind::Applesoft;
    }
    else if (isDos && type == Dos33Volume::kTypeInteger)
    {
        outKind = TapeFileKind::IntegerBasic;
    }
    else if (isDos && type == Dos33Volume::kTypeBinary)
    {
        outKind = TapeFileKind::Binary;
    }
    else if (isProDos && type == TapeRecordingVolume::kTypeApplesoft)
    {
        outKind = TapeFileKind::Applesoft;
    }
    else if (isProDos && type == TapeRecordingVolume::kTypeInteger)
    {
        outKind = TapeFileKind::IntegerBasic;
    }
    else if (isProDos && type == TapeRecordingVolume::kTypeBinary)
    {
        outKind = TapeFileKind::Binary;
    }
    else
    {
        found = false;
    }

    return found;
}





////////////////////////////////////////////////////////////////////////////////
//
//  ActionsTape::CanMakeRecording
//
////////////////////////////////////////////////////////////////////////////////

bool ActionsTape::CanMakeRecording (VolumeKind volume, const std::vector<FileEntry> & entries)
{
    TapeFileKind  kind = TapeFileKind::Binary;



    return std::any_of (entries.begin(), entries.end(),
                        [&] (const FileEntry & entry) { return !entry.isDirectory && TryGetTapeKind (volume, entry.type, kind); });
}





////////////////////////////////////////////////////////////////////////////////
//
//  ActionsTape::GetFormat
//
////////////////////////////////////////////////////////////////////////////////

TapeRecordingFormat ActionsTape::GetFormat (const std::wstring & path)
{
    std::wstring  extension = std::filesystem::path (path).extension().wstring();



    std::transform (extension.begin(), extension.end(), extension.begin(), [] (wchar_t c) { return (wchar_t) towlower (c); });

    return (extension == L".mp3") ? TapeRecordingFormat::Mp3
         : (extension == L".ogg") ? TapeRecordingFormat::Ogg
                                  : TapeRecordingFormat::Wav;
}





////////////////////////////////////////////////////////////////////////////////
//
//  ActionsTape::GetSidecarPath
//
////////////////////////////////////////////////////////////////////////////////

std::wstring ActionsTape::GetSidecarPath (const std::wstring & path)
{
    std::filesystem::path  sidecar = path;



    sidecar.replace_extension (L".tape.txt");

    return sidecar.wstring();
}





////////////////////////////////////////////////////////////////////////////////
//
//  ActionsTape::MakeRecording
//
////////////////////////////////////////////////////////////////////////////////

ActionsTypes::Outcome ActionsTape::MakeRecording (const std::wstring & target)
{
    ActionsTypes::Outcome           outcome;
    CassoExplorerBrowser          & browser = m_actions.m_browser;
    std::string                     image   = TextEncoding::WideToNarrow (browser.GetLocation().path);
    VolumeKind                      volume  = browser.GetVolumeKind();
    std::vector<FileEntry>          entries;
    std::vector<TapeRecordingFile>  files;
    TapeAudio                       audio;
    std::string                     sidecar;
    std::vector<Byte>               bytes;
    std::string                     error;
    MfTapeAudioEncoder              encoder;
    HRESULT                         hr      = S_OK;



    browser.GetSelection().GetSelectedEntries (entries);

    for (const FileEntry & entry : entries)
    {
        TapeRecordingFile  file;
        FilePayload        payload;

        if (entry.isDirectory || !TryGetTapeKind (volume, entry.type, file.kind))
        {
            ActionsCopy::AppendMessage (outcome, S_OK, std::format (L"{} isn't a BASIC program or a binary, so it was left out.", TextEncoding::NarrowToWide (entry.name)));
            continue;
        }

        CassoExplorerActions::Append (outcome, browser.GetOperations().Read (image, BrowserRowPaths::GetEntryPath (browser.GetLocation(), entry), payload, entry.catalogIndex));

        if (!outcome.Succeeded())
        {
            return outcome;
        }

        file.name        = entry.name;
        file.bytes       = payload.bytes;
        file.loadAddress = payload.hasLoadAddress ? payload.loadAddress : payload.auxType;

        files.push_back (std::move (file));
    }

    if (files.empty())
    {
        outcome.hr = E_INVALIDARG;
        return outcome;
    }

    TapeRecordingWriter::Render (files, audio, sidecar, m_timing);

    hr = TapeRecordingWriter::Encode (audio, GetFormat (target), encoder, bytes, error);

    if (FAILED (hr))
    {
        ActionsCopy::AppendMessage (outcome, hr, std::format (L"The recording wasn't made. {}", TextEncoding::NarrowToWide (error)));
        return outcome;
    }

    hr = browser.GetOperations().GetFileIo().WriteAllBytes (TextEncoding::WideToNarrow (target), bytes);

    if (SUCCEEDED (hr))
    {
        hr = browser.GetOperations().GetFileIo().WriteAllBytes (TextEncoding::WideToNarrow (GetSidecarPath (target)),
                                                                std::vector<Byte> (sidecar.begin(), sidecar.end()));
    }

    if (FAILED (hr))
    {
        ActionsCopy::AppendMessage (outcome, hr, CassoExplorerActions::GetLeafName (target) + L" could not be written.");
        return outcome;
    }

    outcome.written = (int) files.size();

    return outcome;
}





////////////////////////////////////////////////////////////////////////////////
//
//  ActionsTape::CanMakeDiskRecording
//
////////////////////////////////////////////////////////////////////////////////

bool ActionsTape::CanMakeDiskRecording (const std::wstring & imagePath)
{
    static constexpr const wchar_t *  s_kExtensions[] = { L".dsk", L".do", L".po", L".d13", L".nib", L".app", L".woz" };
    std::wstring                      extension       = std::filesystem::path (imagePath).extension().wstring();



    std::transform (extension.begin(), extension.end(), extension.begin(), [] (wchar_t c) { return (wchar_t) towlower (c); });

    return std::any_of (std::begin (s_kExtensions), std::end (s_kExtensions), [&extension] (const wchar_t * known) { return extension == known; });
}





////////////////////////////////////////////////////////////////////////////////
//
//  ActionsTape::MakeDiskRecording
//
////////////////////////////////////////////////////////////////////////////////

ActionsTypes::Outcome ActionsTape::MakeDiskRecording (const std::wstring & imagePath, const std::wstring & target, std::string & outCommand, double & outSeconds)
{
    static constexpr uint32_t  kSampleRate = 44100;
    ActionsTypes::Outcome      outcome;
    IDiskFileIo              & io          = m_actions.m_browser.GetOperations().GetFileIo();
    std::string                path        = TextEncoding::WideToNarrow (imagePath);
    std::vector<Byte>          bytes;
    std::vector<Byte>          sectors;
    SectorDecodeReport         report;
    TapeAudio                  audio;
    MfTapeAudioEncoder         encoder;
    std::string                error;
    HRESULT                    hr          = io.ReadAllBytes (path, bytes);



    outSeconds = 0.0;

    if (SUCCEEDED (hr))
    {
        hr = VolumeImage::Load (bytes, path, sectors, report);
    }

    if (SUCCEEDED (hr))
    {
        audio.sampleRate = kSampleRate;
        hr               = DiskAudioRecording::Build (sectors, kSampleRate, audio.samples, outCommand);
    }

    if (FAILED (hr))
    {
        ActionsCopy::AppendMessage (outcome, hr, std::format (L"{} isn't a 140K 5.25-inch disk image, so no recording was made.", CassoExplorerActions::GetLeafName (imagePath)));
        return outcome;
    }

    hr = TapeRecordingWriter::Encode (audio, GetFormat (target), encoder, bytes, error);

    if (SUCCEEDED (hr))
    {
        hr = io.WriteAllBytes (TextEncoding::WideToNarrow (target), bytes);
    }

    if (FAILED (hr))
    {
        ActionsCopy::AppendMessage (outcome, hr, CassoExplorerActions::GetLeafName (target) + L" could not be written.");
        return outcome;
    }

    outSeconds      = (double) audio.samples.size() / kSampleRate;
    outcome.written = 1;

    return outcome;
}
