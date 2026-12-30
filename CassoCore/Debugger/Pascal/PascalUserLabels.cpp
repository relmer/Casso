#include "Pch.h"

#include "Debugger/Pascal/PascalUserLabels.h"





static constexpr const char  * s_kpszKinds[] = { "procedure", "variable", "field" };

static_assert (std::size (s_kpszKinds) == (size_t) UserLabel::Kind::Count_);





////////////////////////////////////////////////////////////////////////////////
//
//  UserLabel::GetKindText
//
////////////////////////////////////////////////////////////////////////////////

const char * UserLabel::GetKindText (Kind kind)
{
    return s_kpszKinds[(size_t) kind];
}





////////////////////////////////////////////////////////////////////////////////
//
//  UserLabel::FindKind
//
////////////////////////////////////////////////////////////////////////////////

std::optional<UserLabel::Kind> UserLabel::FindKind (std::string_view text)
{
    auto  found = std::ranges::find_if (s_kpszKinds, [text] (const char * kind) { return text == kind; });



    return (found != std::end (s_kpszKinds)) ? std::optional<Kind> ((Kind) (found - std::begin (s_kpszKinds))) : std::nullopt;
}





////////////////////////////////////////////////////////////////////////////////
//
//  PascalUserLabels::Set
//
////////////////////////////////////////////////////////////////////////////////

void PascalUserLabels::Set (const std::string & codeHash, const UserLabel & label)
{
    std::vector<UserLabel>  & labels = m_labels[codeHash];
    auto                      found  = std::ranges::find_if (labels, [&label] (const UserLabel & each) { return each.IsSameTarget (label); });



    if (found != labels.end())
    {
        *found = label;
        return;
    }

    labels.push_back (label);
}





////////////////////////////////////////////////////////////////////////////////
//
//  PascalUserLabels::Remove
//
////////////////////////////////////////////////////////////////////////////////

bool PascalUserLabels::Remove (const std::string & codeHash, const UserLabel & target)
{
    auto    file  = m_labels.find (codeHash);
    size_t  count = 0;



    if (file == m_labels.end())
    {
        return false;
    }

    count = std::erase_if (file->second, [&target] (const UserLabel & each) { return each.IsSameTarget (target); });

    if (file->second.empty())
    {
        m_labels.erase (file);
    }

    return count > 0;
}





////////////////////////////////////////////////////////////////////////////////
//
//  PascalUserLabels::Find
//
////////////////////////////////////////////////////////////////////////////////

const std::vector<UserLabel> & PascalUserLabels::Find (const std::string & codeHash) const
{
    static const std::vector<UserLabel>  s_none;
    auto                                 found = m_labels.find (codeHash);



    return (found != m_labels.end()) ? found->second : s_none;
}





////////////////////////////////////////////////////////////////////////////////
//
//  PascalUserLabels::Find
//
////////////////////////////////////////////////////////////////////////////////

const UserLabel * PascalUserLabels::Find (const std::string & codeHash, const UserLabel & target) const
{
    const std::vector<UserLabel>  & labels = Find (codeHash);
    auto                            found  = std::ranges::find_if (labels, [&target] (const UserLabel & each) { return each.IsSameTarget (target); });



    return (found != labels.end()) ? &*found : nullptr;
}
