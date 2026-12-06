#include "Pch.h"

#include "Devices/Disk/MemoryImageFileIo.h"





////////////////////////////////////////////////////////////////////////////////
//
//  MemoryImageFileIo::MemoryImageFileIo
//
////////////////////////////////////////////////////////////////////////////////

MemoryImageFileIo::MemoryImageFileIo (const std::string & path, const std::vector<Byte> & bytes) :
    m_path  (path),
    m_bytes (bytes)
{
}





////////////////////////////////////////////////////////////////////////////////
//
//  MemoryImageFileIo::ReadAllBytes
//
////////////////////////////////////////////////////////////////////////////////

HRESULT MemoryImageFileIo::ReadAllBytes (const std::string & path, std::vector<Byte> & outBytes)
{
    HRESULT  hr = S_OK;



    CBREx (path == m_path, HRESULT_FROM_WIN32 (ERROR_FILE_NOT_FOUND));

    outBytes = m_bytes;

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  MemoryImageFileIo::WriteAllBytes
//
////////////////////////////////////////////////////////////////////////////////

HRESULT MemoryImageFileIo::WriteAllBytes (const std::string & path, const std::vector<Byte> & bytes)
{
    HRESULT  hr = S_OK;



    CBREx (path == m_path, HRESULT_FROM_WIN32 (ERROR_ACCESS_DENIED));

    m_bytes = bytes;

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  MemoryImageFileIo::WriteAt
//
//  The bytes at an offset within the image. A write past its end fails, as
//  a drive never grows its image.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT MemoryImageFileIo::WriteAt (const std::string & path, uint64_t offset, std::span<const Byte> bytes)
{
    HRESULT  hr     = S_OK;
    size_t   size   = m_bytes.size();
    size_t   count  = bytes.size();



    CBREx (path == m_path, HRESULT_FROM_WIN32 (ERROR_ACCESS_DENIED));
    CBREx (offset <= size && count <= size - offset, HRESULT_FROM_WIN32 (ERROR_HANDLE_EOF));

    std::copy (bytes.begin(), bytes.end(), m_bytes.begin() + (ptrdiff_t) offset);

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  MemoryImageFileIo::ReadAt
//
////////////////////////////////////////////////////////////////////////////////

HRESULT MemoryImageFileIo::ReadAt (const std::string & path, uint64_t offset, std::span<Byte> outBytes)
{
    HRESULT  hr     = S_OK;
    size_t   size   = m_bytes.size();
    size_t   count  = outBytes.size();



    CBREx (path == m_path, HRESULT_FROM_WIN32 (ERROR_FILE_NOT_FOUND));
    CBREx (offset <= size && count <= size - offset, HRESULT_FROM_WIN32 (ERROR_HANDLE_EOF));

    std::copy_n (m_bytes.begin() + (ptrdiff_t) offset, outBytes.size(), outBytes.begin());

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  MemoryImageFileIo::Stat
//
////////////////////////////////////////////////////////////////////////////////

HRESULT MemoryImageFileIo::Stat (const std::string & path, FileStamp & outStamp)
{
    HRESULT  hr = S_OK;



    CBREx (path == m_path, HRESULT_FROM_WIN32 (ERROR_FILE_NOT_FOUND));

    outStamp.sizeBytes    = m_bytes.size();
    outStamp.modifiedUnix = 0;

Error:
    return hr;
}
