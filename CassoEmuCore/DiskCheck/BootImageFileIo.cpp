#include "Pch.h"

#include "DiskCheck/BootImageFileIo.h"





////////////////////////////////////////////////////////////////////////////////
//
//  BootImageFileIo::ReadAllBytes
//
////////////////////////////////////////////////////////////////////////////////

HRESULT BootImageFileIo::ReadAllBytes (const std::string & path, std::vector<Byte> & outBytes)
{
    HRESULT  hr = S_OK;



    CBREx (path == m_path, HRESULT_FROM_WIN32 (ERROR_FILE_NOT_FOUND));

    outBytes = m_bytes;

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  BootImageFileIo::WriteAllBytes
//
////////////////////////////////////////////////////////////////////////////////

HRESULT BootImageFileIo::WriteAllBytes (const std::string & path, const std::vector<Byte> & bytes)
{
    HRESULT  hr = S_OK;



    CBREx (path == m_path, HRESULT_FROM_WIN32 (ERROR_FILE_NOT_FOUND));

    m_bytes = bytes;

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  BootImageFileIo::WriteAt
//
////////////////////////////////////////////////////////////////////////////////

HRESULT BootImageFileIo::WriteAt (const std::string & path, uint64_t offset, std::span<const Byte> bytes)
{
    HRESULT  hr     = S_OK;
    bool     isPath = path == m_path;



    CBREx (isPath, HRESULT_FROM_WIN32 (ERROR_FILE_NOT_FOUND));

    if (offset + bytes.size() > m_bytes.size())
    {
        m_bytes.resize ((size_t) (offset + bytes.size()), 0);
    }

    std::copy (bytes.begin(), bytes.end(), m_bytes.begin() + (ptrdiff_t) offset);

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  BootImageFileIo::ReadAt
//
////////////////////////////////////////////////////////////////////////////////

HRESULT BootImageFileIo::ReadAt (const std::string & path, uint64_t offset, std::span<Byte> outBytes)
{
    HRESULT  hr     = S_OK;
    bool     isPath = path == m_path;
    bool     isIn   = offset + outBytes.size() <= m_bytes.size();



    CBREx (isPath, HRESULT_FROM_WIN32 (ERROR_FILE_NOT_FOUND));
    CBREx (isIn,   HRESULT_FROM_WIN32 (ERROR_HANDLE_EOF));

    std::copy_n (m_bytes.begin() + (ptrdiff_t) offset, outBytes.size(), outBytes.begin());

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  BootImageFileIo::Stat
//
////////////////////////////////////////////////////////////////////////////////

HRESULT BootImageFileIo::Stat (const std::string & path, FileStamp & outStamp)
{
    HRESULT  hr = S_OK;



    CBREx (path == m_path, HRESULT_FROM_WIN32 (ERROR_FILE_NOT_FOUND));

    outStamp           = FileStamp();
    outStamp.sizeBytes = m_bytes.size();

Error:
    return hr;
}
