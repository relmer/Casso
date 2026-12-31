#include "Pch.h"

#include "Devices/Disk/Store/BayFileAccess.h"
#include "Devices/Disk/Store/DiskStoreHooks.h"





////////////////////////////////////////////////////////////////////////////////
//
//  BayFileAccess::MakeRecoveryPath
//
//  Recovery images sit beside the original under its own name, so the pairing
//  is obvious in a folder listing. WOZ because it is the only format that can
//  hold what the sector formats could not -- including the very track whose
//  content caused the refusal.
//
//  The attempt index exists so another file at a recovery name is never
//  overwritten; losing a previous rescue to a later one would repeat the
//  mistake being fixed. The one copy replaced is the copy this mount wrote,
//  and the replacement is always a later state of the same session.
//
////////////////////////////////////////////////////////////////////////////////

string BayFileAccess::MakeRecoveryPath (const string & imagePath, int attempt)
{
    fs::path  base = fs::path (imagePath);
    string    stem;



    base.replace_extension();
    stem = base.string();

    if (attempt <= 0)
    {
        return stem + ".recovered.woz";
    }

    return stem + ".recovered." + std::to_string (attempt) + ".woz";
}





////////////////////////////////////////////////////////////////////////////////
//
//  BayFileAccess::ReadImageFile
//
//  Whole-file read for a mounted image's backing file, through the test
//  reader hook when one is installed.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT BayFileAccess::ReadImageFile (const string & path, vector<Byte> & bytes) const
{
    return GetFileOps().Read (path, bytes);
}





////////////////////////////////////////////////////////////////////////////////
//
//  BayFileAccess::ReadIdentity
//
//  What the file at `path` looks like right now.
//
//  THROUGH THE SEAM WHEN ONE IS INSTALLED. A test that has redirected reads and
//  writes into memory has no file to stat, and reaching past the seam to the
//  filesystem here would have the store checking one world and writing another.
//
////////////////////////////////////////////////////////////////////////////////

ImageIdentity BayFileAccess::ReadIdentity (const string & path) const
{
    return GetFileOps().ReadIdentity (path);
}





////////////////////////////////////////////////////////////////////////////////
//
//  BayFileAccess::DoesPathExist
//
//  Whether something is already at `path`, through the file seam when one is
//  installed and through the filesystem when none is.
//
////////////////////////////////////////////////////////////////////////////////

bool BayFileAccess::DoesPathExist (const string & path) const
{
    return GetFileOps().Exists (path);
}





////////////////////////////////////////////////////////////////////////////////
//
//  BayFileAccess::GetFileOps
//
////////////////////////////////////////////////////////////////////////////////

DiskFileOps BayFileAccess::GetFileOps() const
{
    DiskFileOps  ops;



    ops.flushSink      = m_hooks.flushSink;
    ops.imageReader    = m_hooks.imageReader;
    ops.identityReader = m_hooks.identityReader;
    ops.fileIo         = m_hooks.fileIo;
    ops.copyFolder     = m_hooks.copyFolder;

    return ops;
}
