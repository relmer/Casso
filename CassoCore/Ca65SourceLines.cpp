#include "Pch.h"

#include "Ca65SourceLines.h"





////////////////////////////////////////////////////////////////////////////////
//
//  Ca65SourceLines::Add
//
////////////////////////////////////////////////////////////////////////////////

int Ca65SourceLines::Add (const Line & line)
{
    m_lines.push_back (line);

    return (int) m_lines.size() - 1;
}





////////////////////////////////////////////////////////////////////////////////
//
//  Ca65SourceLines::Get
//
//  Returns an empty line for an unset position, so an error raised before the
//  first line is read can be reported.
//
////////////////////////////////////////////////////////////////////////////////

const Ca65SourceLines::Line & Ca65SourceLines::Get (int index) const
{
    static const Line  s_kNoLine;
    bool               isValid = index >= 0 && index < GetCount();



    return isValid ? m_lines[(size_t) index] : s_kNoLine;
}





////////////////////////////////////////////////////////////////////////////////
//
//  Ca65SourceLines::GetFileName
//
////////////////////////////////////////////////////////////////////////////////

std::string Ca65SourceLines::GetFileName (const std::string & file)
{
    static constexpr const char  * kPackageExtension = ".mac";



    return file.starts_with (kPackagePrefix) ? file.substr (kPackagePrefix.size()) + kPackageExtension : file;
}
