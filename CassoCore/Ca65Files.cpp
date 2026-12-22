#include "Pch.h"

#include "Ca65Files.h"
#include "Ca65Context.h"
#include "Ca65ExprParser.h"
#include "Ca65MacroPackages.h"





////////////////////////////////////////////////////////////////////////////////
//
//  Ca65Files::Ca65Files
//
////////////////////////////////////////////////////////////////////////////////

Ca65Files::Ca65Files (Ca65Context & context, Ca65ExprParser & exprs) :
    m_context (context),
    m_exprs   (exprs)
{
}





////////////////////////////////////////////////////////////////////////////////
//
//  Ca65Files::OpenMain
//
////////////////////////////////////////////////////////////////////////////////

void Ca65Files::OpenMain (const std::string & text)
{
    Open ({}, text, false);
}





////////////////////////////////////////////////////////////////////////////////
//
//  Ca65Files::Open
//
////////////////////////////////////////////////////////////////////////////////

void Ca65Files::Open (const std::string & path, const std::string & text, bool isBuiltIn)
{
    Ca65Lexer::Source  source;



    source.file      = path;
    source.directory = isBuiltIn ? m_context.tokens.GetDirectory() : GetDirectory (path);
    source.text      = text;
    source.isBuiltIn = isBuiltIn;
    source.depth     = (int) m_context.tokens.GetFileDepth() + 1;

    m_context.tokens.PushFile (std::make_unique<Ca65Lexer> (std::move (source), m_context.features, m_context.lines, m_context.listing, m_context.diagnostics));
}





////////////////////////////////////////////////////////////////////////////////
//
//  Ca65Files::GetDirectory
//
//  The folder part of a path, with its separator.
//
////////////////////////////////////////////////////////////////////////////////

std::string Ca65Files::GetDirectory (const std::string & path)
{
    size_t  separator = path.find_last_of ("/\\");



    return separator != std::string::npos ? path.substr (0, separator + 1) : std::string();
}





////////////////////////////////////////////////////////////////////////////////
//
//  Ca65Files::IsAbsolute
//
////////////////////////////////////////////////////////////////////////////////

bool Ca65Files::IsAbsolute (const std::string & path)
{
    return path.starts_with ('/') || path.starts_with ('\\') || path.find (':') == 1;
}





////////////////////////////////////////////////////////////////////////////////
//
//  Ca65Files::Read
//
//  Looks in the folder of the file that includes this one, then the folder of
//  the main source, then the include folders.
//
////////////////////////////////////////////////////////////////////////////////

FileReadResult Ca65Files::Read (const std::string & name, bool isBinary, std::string & path) const
{
    FileReader                * reader    = m_context.options.fileReader;
    std::string                 directory = m_context.tokens.GetDirectory();
    std::vector<std::string>    folders;
    std::string                 baseDir;
    FileReadResult              attempt;
    FileReadResult              result;



    if (reader == nullptr)
    {
        result.error = "Files cannot be read here: " + name;
        return result;
    }

    if (!directory.empty())
    {
        folders.push_back (directory);
    }

    folders.push_back ("");

    for (const std::string & folder : isBinary ? m_context.options.ca65.binaryIncludeFolders : m_context.options.includeFolders)
    {
        folders.push_back (folder + "/");
    }

    for (const std::string & folder : folders)
    {
        path    = folder + name;
        baseDir = IsAbsolute (path) ? std::string() : m_context.options.baseDir;
        attempt = isBinary ? reader->ReadBinaryFile (path, baseDir) : reader->ReadFile (path, baseDir);

        if (attempt.success || folder == folders.front())
        {
            result = attempt;
        }

        if (attempt.success)
        {
            break;
        }
    }

    return result;
}





////////////////////////////////////////////////////////////////////////////////
//
//  Ca65Files::DescribeSearch
//
//  The end of an error about an included file.
//
////////////////////////////////////////////////////////////////////////////////

std::string Ca65Files::DescribeSearch (const std::string & name) const
{
    bool         isSearched = !IsAbsolute (name);
    std::string  folders    = "the folder of the source";



    for (const std::string & folder : m_context.options.includeFolders)
    {
        folders += ", " + folder;
    }

    return isSearched ? " (folders searched: " + folders + "; CC65_HOME sets the folder of a cc65 installation)" : std::string();
}





////////////////////////////////////////////////////////////////////////////////
//
//  Ca65Files::Include
//
////////////////////////////////////////////////////////////////////////////////

void Ca65Files::Include()
{
    Ca65TokenStream  & tokens = m_context.tokens;
    std::string        path;
    FileReadResult     file;



    if (!tokens.TryExpect (Ca65TokenKind::String, "a file name in quotes"))
    {
        tokens.SkipToEndOfLine();
        return;
    }

    if (tokens.GetFileDepth() >= kMaxDepth)
    {
        tokens.ReportHere ("Includes are nested too deeply: " + tokens.Current().text);
        tokens.SkipToEndOfLine();
        return;
    }

    file = Read (tokens.Current().text, false, path);

    if (file.success)
    {
        m_context.files.push_back ({ path, file.size, file.modified });
        Open (path, file.contents, false);
    }
    else
    {
        tokens.ReportHere (file.error + DescribeSearch (tokens.Current().text));
        tokens.SkipToEndOfLine();
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  Ca65Files::IncludeBinary
//
//  .incbin "file", start, count
//
////////////////////////////////////////////////////////////////////////////////

void Ca65Files::IncludeBinary()
{
    Ca65TokenStream      & tokens   = m_context.tokens;
    Ca65Position           position = tokens.Current().position;
    std::string            name     = tokens.Current().text;
    std::string            path;
    FileReadResult         file;
    std::vector<Byte>      bytes;
    std::optional<int32_t> count;
    int32_t                start    = 0;
    int64_t                size     = 0;



    if (!tokens.TryExpect (Ca65TokenKind::String, "a file name in quotes"))
    {
        tokens.SkipToEndOfLine();
        return;
    }

    tokens.Advance();

    if (tokens.TryAccept (Ca65TokenKind::Comma))
    {
        start = m_exprs.ParseConstant();

        if (tokens.TryAccept (Ca65TokenKind::Comma))
        {
            count = m_exprs.ParseConstant();
        }
    }

    file = Read (name, true, path);
    size = (int64_t) file.contents.size();

    if (file.success)
    {
        m_context.files.push_back ({ path, file.size, file.modified });
    }

    if (!count.has_value() || *count < 0)
    {
        count = (int32_t) (size - start);
    }

    if (!file.success)
    {
        m_context.diagnostics.AddError (position, file.error);
    }
    else if (start < 0 || start > size)
    {
        m_context.diagnostics.AddError (position, std::format ("The start is outside the file, which has {} bytes: {}", size, name));
    }
    else if ((int64_t) start + *count > size)
    {
        m_context.diagnostics.AddError (position, std::format ("The file has {} bytes after the start, not {}: {}", size - start, *count, name));
    }
    else
    {
        bytes.assign (file.contents.begin() + start, file.contents.begin() + start + *count);
        m_context.segments.EmitBytes (bytes);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  Ca65Files::AddMacroPackage
//
////////////////////////////////////////////////////////////////////////////////

void Ca65Files::AddMacroPackage()
{
    Ca65TokenStream    & tokens = m_context.tokens;
    std::string          name   = tokens.Current().text;
    const std::string  * text   = Ca65MacroPackages::Find (name);
    std::string          path;



    if (!tokens.TryExpect (Ca65TokenKind::Identifier, "a macro package"))
    {
        tokens.SkipToEndOfLine();
    }
    else if (text == nullptr)
    {
        m_context.Refuse (Ca65Construct::MacroPackage, ".macpack " + name);
        tokens.Advance();
    }
    else
    {
        path = std::string (Ca65SourceLines::kPackagePrefix) + name;
        m_context.files.push_back ({ path, (uint32_t) text->size(), 0 });
        Open (path, *text, true);
    }
}
