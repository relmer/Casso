#include "Pch.h"

#include "CassoLink/Session/SiderReportFolderOutput.h"
#include "Devices/Disk/IDiskFileIo.h"





////////////////////////////////////////////////////////////////////////////////
//
//  SiderReportFolderOutput::WriteFile
//
////////////////////////////////////////////////////////////////////////////////

HRESULT SiderReportFolderOutput::WriteFile (const std::string & name, std::span<const Byte> bytes)
{
    std::string  path = (std::filesystem::path (m_folder) / name).string();



    return m_io->WriteAllBytes (path, std::vector<Byte> (bytes.begin(), bytes.end()));
}
