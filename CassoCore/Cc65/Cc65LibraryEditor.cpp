#include "Pch.h"

#include "Cc65/Cc65LibraryEditor.h"
#include "Cc65/Cc65ByteWriter.h"
#include "Cc65/Cc65ObjectReader.h"





////////////////////////////////////////////////////////////////////////////////
//
//  Cc65LibraryEditor::TryRead
//
////////////////////////////////////////////////////////////////////////////////

bool Cc65LibraryEditor::TryRead (std::span<const Byte> data, std::string & error)
{
    Cc65LibraryReader::Index  index;
    bool                      isRead = Cc65LibraryReader::TryReadIndex (data, index, error);



    m_flags = index.flags;
    m_modules.clear();
    m_newBytes.clear();

    for (const Cc65LibraryReader::Module & entry : index.modules)
    {
        Cc65Object             object;
        Module                 module;
        std::span<const Byte>  bytes = data.subspan (entry.offset, entry.size);

        isRead = isRead && Cc65LibraryReader::TryReadModule (data, entry, object, error);

        module.title    = entry.title;
        module.flags    = entry.flags;
        module.modified = entry.modified;
        module.bytes.assign (bytes.begin(), bytes.end());
        module.exports  = GetExports (object);

        m_modules.push_back (std::move (module));
    }

    if (!isRead)
    {
        m_modules.clear();
    }

    return isRead;
}





////////////////////////////////////////////////////////////////////////////////
//
//  Cc65LibraryEditor::TryAdd
//
//  A module with the same title is replaced, at its place in the index.
//
////////////////////////////////////////////////////////////////////////////////

bool Cc65LibraryEditor::TryAdd (const std::string & title, uint32_t modified, std::span<const Byte> data, std::string & error)
{
    Cc65Object                     object;
    Module                         module;
    std::vector<Module>::iterator  found  = std::ranges::find (m_modules, title, &Module::title);
    bool                           isRead = Cc65ObjectReader::TryRead (data, object, error);



    if (isRead)
    {
        module.title     = title;
        module.modified  = modified;
        module.exports   = GetExports (object);
        module.newOffset = m_newBytes.size();
        module.bytes.assign (data.begin(), data.end());

        m_newBytes.insert (m_newBytes.end(), data.begin(), data.end());

        if (found != m_modules.end())
        {
            *found = std::move (module);
        }
        else
        {
            m_modules.push_back (std::move (module));
        }
    }

    return isRead;
}





////////////////////////////////////////////////////////////////////////////////
//
//  Cc65LibraryEditor::TryRemove
//
////////////////////////////////////////////////////////////////////////////////

bool Cc65LibraryEditor::TryRemove (const std::string & title)
{
    std::vector<Module>::iterator  found   = std::ranges::find (m_modules, title, &Module::title);
    bool                           isFound = found != m_modules.end();



    if (isFound)
    {
        m_modules.erase (found);
    }

    return isFound;
}





////////////////////////////////////////////////////////////////////////////////
//
//  Cc65LibraryEditor::Find
//
////////////////////////////////////////////////////////////////////////////////

const Cc65LibraryEditor::Module * Cc65LibraryEditor::Find (const std::string & title) const
{
    std::vector<Module>::const_iterator  found = std::ranges::find (m_modules, title, &Module::title);



    return found != m_modules.end() ? &*found : nullptr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  Cc65LibraryEditor::FindDuplicates
//
//  One entry for each module after the first one with the symbol.
//
////////////////////////////////////////////////////////////////////////////////

std::vector<Cc65LibraryEditor::Duplicate> Cc65LibraryEditor::FindDuplicates() const
{
    std::unordered_map<std::string, const Module *>  exporters;
    std::vector<Duplicate>                           duplicates;



    for (const Module & module : m_modules)
    {
        for (const std::string & symbol : module.exports)
        {
            auto [first, isNew] = exporters.emplace (symbol, &module);

            if (!isNew)
            {
                duplicates.push_back ({ symbol, first->second->title, module.title });
            }
        }
    }

    return duplicates;
}





////////////////////////////////////////////////////////////////////////////////
//
//  Cc65LibraryEditor::Write
//
////////////////////////////////////////////////////////////////////////////////

std::vector<Byte> Cc65LibraryEditor::Write() const
{
    constexpr uint16_t     kIsInNewFile = 0x0001;     // ar65 uses this flag only while it runs
    Cc65ByteWriter         writer;
    std::vector<uint32_t>  offsets;
    size_t                 indexField   = 0;
    size_t                 i            = 0;



    writer.Write32 (Cc65Format::kLibraryMagic);
    writer.Write16 (Cc65Format::kLibraryVersion);
    writer.Write16 (m_flags);

    indexField = writer.GetPosition();

    writer.Write32    (0);
    writer.WriteBytes (m_newBytes);

    for (const Module & module : m_modules)
    {
        if (module.newOffset.has_value())
        {
            offsets.push_back ((uint32_t) (Cc65Format::kLibraryHeader + *module.newOffset));
        }
        else
        {
            offsets.push_back ((uint32_t) writer.GetPosition());
            writer.WriteBytes (module.bytes);
        }
    }

    writer.Patch32  (indexField, (uint32_t) writer.GetPosition());
    writer.WriteVar ((uint32_t) m_modules.size());

    for (i = 0; i < m_modules.size(); i++)
    {
        const Module & module = m_modules[i];

        writer.WriteString (module.title);
        writer.Write16     (module.flags & ~kIsInNewFile);
        writer.Write32     (module.modified);
        writer.Write32     (offsets[i]);
        writer.Write32     ((uint32_t) module.bytes.size());
    }

    return writer.GetBytes();
}





////////////////////////////////////////////////////////////////////////////////
//
//  Cc65LibraryEditor::GetExports
//
////////////////////////////////////////////////////////////////////////////////

std::vector<std::string> Cc65LibraryEditor::GetExports (const Cc65Object & object)
{
    std::vector<std::string>  exports;



    for (const Cc65Symbol & symbol : object.exports)
    {
        exports.push_back (object.GetString (symbol.name));
    }

    return exports;
}
