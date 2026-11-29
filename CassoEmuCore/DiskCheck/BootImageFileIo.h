#pragma once

#include "Pch.h"

#include "Devices/Disk/IDiskFileIo.h"





////////////////////////////////////////////////////////////////////////////////
//
//  BootImageFileIo
//
//  One image's bytes as a file in memory at one path, for a 3.5-inch drive
//  that BootProbe boots an image from. A boot's writes change the bytes in
//  memory, and the image's file is never written.
//
////////////////////////////////////////////////////////////////////////////////

class BootImageFileIo : public IDiskFileIo
{
public:
    BootImageFileIo (const std::string & path, const std::vector<Byte> & bytes) : m_path (path), m_bytes (bytes) {}

    HRESULT  ReadAllBytes           (const std::string & path, std::vector<Byte> & outBytes) override;
    HRESULT  WriteAllBytes          (const std::string & path, const std::vector<Byte> & bytes) override;
    HRESULT  WriteAt                (const std::string & path, uint64_t offset, std::span<const Byte> bytes) override;
    HRESULT  ReadAt                 (const std::string & path, uint64_t offset, std::span<Byte> outBytes) override;
    HRESULT  Stat                   (const std::string & path, FileStamp & outStamp) override;
    bool     Exists                 (const std::string & path) override { return path == m_path; }
    HRESULT  Remove                 (const std::string & path) override { (void) path; return E_NOTIMPL; }
    HRESULT  ListFiles              (const std::string & folder, std::vector<std::string> & outNames) override { (void) folder; outNames.clear(); return E_NOTIMPL; }
    HRESULT  ReplaceAtomically      (const std::string & tempPath, const std::string & targetPath) override { (void) tempPath; (void) targetPath; return E_NOTIMPL; }
    HRESULT  FlushToStorage         (const std::string & path) override { (void) path; return S_OK; }
    HRESULT  CopyFileMetadata       (const std::string & fromPath, const std::string & toPath) override { (void) fromPath; (void) toPath; return S_OK; }
    HRESULT  RenameWithoutReplacing (const std::string & tempPath, const std::string & targetPath) override { (void) tempPath; (void) targetPath; return E_NOTIMPL; }
    bool     IsHeldByAnotherProcess (const std::string & path) override { (void) path; return false; }

    HRESULT  WritePayloadToStandardOutput (const std::vector<Byte> & bytes) override { (void) bytes; return E_NOTIMPL; }

private:
    std::string        m_path;
    std::vector<Byte>  m_bytes;
};
