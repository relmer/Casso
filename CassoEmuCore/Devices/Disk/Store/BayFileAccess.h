#pragma once

#include "Pch.h"

#include "Devices/Disk/ImageIdentity.h"
#include "Devices/Disk/Store/DiskFileOps.h"

struct DiskStoreHooks;





////////////////////////////////////////////////////////////////////////////////
//
//  BayFileAccess
//
//  Every read and stat the store makes of a file, through the hooks when a
//  test has installed them and through the filesystem when it has not, and
//  the seams as the DiskFileOps value an I/O job copies to the I/O thread.
//
////////////////////////////////////////////////////////////////////////////////

class BayFileAccess
{
public:
    explicit BayFileAccess (const DiskStoreHooks & hooks) : m_hooks (hooks) {}

    HRESULT        ReadImageFile    (const string & path, vector<Byte> & bytes) const;
    ImageIdentity  ReadIdentity     (const string & path) const;
    bool           DoesPathExist    (const string & path) const;

    //  The seams set on the store, as the value a job copies.
    DiskFileOps    GetFileOps       () const;

    //  Where a recovery image goes for the Nth attempt, when an image cannot
    //  be written back to its own format without loss. The naming and the
    //  never-overwrite policy are part of the observable contract, and pure,
    //  so both are testable without a disk.
    static string  MakeRecoveryPath (const string & imagePath, int attempt);

    // Enough room to step past collisions without ever spinning.
    static constexpr int  kMaxRecoveryNameAttempts = 64;

private:
    const DiskStoreHooks  & m_hooks;
};
