#include "Pch.h"

#include "PreservedCopy.h"

#include "Devices/Disk/Archives/ContainerPath.h"
#include "Devices/Disk/IDiskFileIo.h"





////////////////////////////////////////////////////////////////////////////////
//
//  PreservedCopy::MakePath
//
//  Where a preserved version goes.
//
//  BESIDE THE ORIGINAL, so the pairing is obvious in a folder listing and the
//  copy is somewhere the user is already looking. The alternative -- a
//  application-owned backup folder -- hides the one thing they need to find at
//  the moment they need it most.
//
//  ATTEMPT ZERO IS `-01` RATHER THAN NOTHING. A bare name sorts after the
//  numbered ones that follow it in the same second -- the comparison reaches
//  `.dsk` where they have `-02` -- so leaving the first copy unnumbered would
//  put it last in the listing it is supposed to lead.
//
////////////////////////////////////////////////////////////////////////////////

std::string PreservedCopy::MakePath (const std::string & imagePath,
                                     const std::string & stamp,
                                     int                 attempt)
{
    fs::path     original (imagePath);
    fs::path     folder    = original.parent_path();
    std::string  stem      = original.stem().string();
    std::string  extension = original.extension().string();
    std::string  name;



    if (stem.empty())
    {
        stem = "disk";
    }

    if (extension.empty())
    {
        extension = ".dsk";
    }

    //  Zero-padded, because `-10` sorting before `-2` would break the same
    //  promise the counter exists to keep.
    {
        std::string  counter = std::to_string (attempt + 1);

        if (counter.size() < 2)
        {
            counter = "0" + counter;
        }

        name = stem + "." + stamp + "-" + counter + extension;
    }

    return (folder.empty() ? fs::path (name) : (folder / name)).string();
}





////////////////////////////////////////////////////////////////////////////////
//
//  PreservedCopy::MakeStamp
//
//  `20260830-014233` for a point in time.
//
//  SORTABLE AS TEXT, which is what makes a directory listing readable in the
//  order things happened without anything sorting it by date.
//
////////////////////////////////////////////////////////////////////////////////

std::string PreservedCopy::MakeStamp (time_t when)
{
    tm      parts    = {};
    char    text[32] = {};
    size_t  written  = 0;



    if (localtime_s (&parts, &when) != 0)
    {
        return "unknown-time";
    }

    written = strftime (text, sizeof (text), "%Y%m%d-%H%M%S", &parts);

    //  A buffer this size cannot be too small for that format, so a zero here
    //  would mean something is wrong with the time itself rather than with the
    //  formatting -- and a name is still needed either way.
    if (written == 0)
    {
        return "unknown-time";
    }

    return std::string (text);
}





////////////////////////////////////////////////////////////////////////////////
//
//  PreservedCopy::FindPathBeside
//
//  The extension is replaced as text, since the path is UTF-8.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT PreservedCopy::FindPathBeside (
    IDiskFileIo       & fileIo,
    const std::string & imagePath,
    const std::string & extension,
    std::string       & outPath)
{
    constexpr std::string_view  kStem     = "disk";
    HRESULT                     hr        = S_OK;
    std::string                 base      = imagePath.substr (0, imagePath.find (ContainerPath::kPathSeparator));
    std::string                 blank     = std::string (kStem) + extension;
    std::string                 stamp     = MakeStamp (time (nullptr));
    std::string                 candidate;
    size_t                      slash     = base.find_last_of ("\\/");
    size_t                      dot       = base.find_last_of ('.');
    bool                        hasName   = false;



    if (dot != std::string::npos && (slash == std::string::npos || dot > slash + 1))
    {
        base.resize (dot);
    }

    for (int attempt = 0; !hasName && attempt < kMaxAttempts; attempt++)
    {
        candidate = base + MakePath (blank, stamp, attempt).substr (kStem.size());
        hasName   = !fileIo.Exists (candidate);
    }

    CBREx (hasName, HRESULT_FROM_WIN32 (ERROR_FILE_EXISTS));

    outPath = candidate;

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  PreservedCopy::GetPathInFolder
//
//  An image inside another file has that file's name.
//
////////////////////////////////////////////////////////////////////////////////

std::string PreservedCopy::GetPathInFolder (const std::string & folder, const std::string & imagePath)
{
    std::string  base  = imagePath.substr (0, imagePath.find (ContainerPath::kPathSeparator));
    size_t       slash = base.find_last_of ("\\/");



    return folder + "\\" + (slash == std::string::npos ? base : base.substr (slash + 1));
}





////////////////////////////////////////////////////////////////////////////////
//
//  PreservedCopy::WriteBeside
//
////////////////////////////////////////////////////////////////////////////////

HRESULT PreservedCopy::WriteBeside (
    IDiskFileIo       & fileIo,
    const std::string & imagePath,
    const std::string & extension,
    const std::string & copyFolder,
    const WriteFn     & write,
    std::string       & outPath)
{
    HRESULT  hr     = S_OK;
    HRESULT  hrCopy = S_OK;



    hr = WriteOneBeside (fileIo, imagePath, extension, write, outPath);

    if (FAILED (hr) && !copyFolder.empty())
    {
        hrCopy = fileIo.CreateFolder (copyFolder);

        if (SUCCEEDED (hrCopy))
        {
            hrCopy = WriteOneBeside (fileIo, GetPathInFolder (copyFolder, imagePath), extension, write, outPath);
        }

        hr = SUCCEEDED (hrCopy) ? S_OK : hr;
    }

    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  PreservedCopy::WriteOneBeside
//
////////////////////////////////////////////////////////////////////////////////

HRESULT PreservedCopy::WriteOneBeside (
    IDiskFileIo       & fileIo,
    const std::string & imagePath,
    const std::string & extension,
    const WriteFn     & write,
    std::string       & outPath)
{
    HRESULT      hr        = S_OK;
    HRESULT      hrRemove  = S_OK;
    bool         isWriting = false;
    std::string  path;



    hr = FindPathBeside (fileIo, imagePath, extension, path);
    CHR (hr);

    isWriting = true;

    hr = write (path);
    CHR (hr);

    outPath = path;

Error:
    if (FAILED (hr) && isWriting)
    {
        hrRemove = fileIo.Remove (path);
        IGNORE_RETURN_VALUE (hrRemove, S_OK);
    }

    return hr;
}
