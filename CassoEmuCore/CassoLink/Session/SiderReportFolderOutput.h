#pragma once

#include "Pch.h"

#include "CassoLink/Session/ISiderReportOutput.h"

class IDiskFileIo;





////////////////////////////////////////////////////////////////////////////////
//
//  SiderReportFolderOutput
//
//  A Sider report's files written into a folder through IDiskFileIo.
//
////////////////////////////////////////////////////////////////////////////////

class SiderReportFolderOutput : public ISiderReportOutput
{
public:
    SiderReportFolderOutput (std::shared_ptr<IDiskFileIo> io, const std::string & folder) : m_io (std::move (io)), m_folder (folder) {}

    HRESULT  WriteFile (const std::string & name, std::span<const Byte> bytes) override;

private:
    std::shared_ptr<IDiskFileIo>  m_io;
    std::string                   m_folder;
};
