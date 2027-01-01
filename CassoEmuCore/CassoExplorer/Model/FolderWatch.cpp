#include "Pch.h"

#include "CassoExplorer/Model/FolderWatch.h"





////////////////////////////////////////////////////////////////////////////////
//
//  FolderWatch::FolderWatch
//
////////////////////////////////////////////////////////////////////////////////

FolderWatch::FolderWatch (IFolderWatcher & watcher)
    : m_watcher (watcher)
{
    std::lock_guard<std::mutex>  guard (s_watchesLock);



    s_watches.push_back (this);
}





////////////////////////////////////////////////////////////////////////////////
//
//  FolderWatch::~FolderWatch
//
////////////////////////////////////////////////////////////////////////////////

FolderWatch::~FolderWatch()
{
    std::lock_guard<std::mutex>  guard (s_watchesLock);



    std::erase (s_watches, this);
    StopAll();
}





////////////////////////////////////////////////////////////////////////////////
//
//  FolderWatch::Normalize
//
////////////////////////////////////////////////////////////////////////////////

std::wstring FolderWatch::Normalize (const std::wstring & directory)
{
    std::wstring  result = directory;



    std::transform (result.begin(), result.end(), result.begin(), towlower);

    //  A trailing separator names the same directory, and a watch on one
    //  spelling would not match the other.
    while (result.size() > 3 && (result.back() == L'\\' || result.back() == L'/'))
    {
        result.pop_back();
    }

    return result;
}





////////////////////////////////////////////////////////////////////////////////
//
//  FolderWatch::SetOnChanged
//
////////////////////////////////////////////////////////////////////////////////

void FolderWatch::SetOnChanged (std::function<void()> onChanged)
{
    m_onChanged = std::move (onChanged);
}





////////////////////////////////////////////////////////////////////////////////
//
//  FolderWatch::SetWatched
//
////////////////////////////////////////////////////////////////////////////////

void FolderWatch::SetWatched (const std::vector<std::wstring> & directories)
{
    std::lock_guard<std::mutex>  guard (s_watchesLock);
    std::vector<std::wstring>    wanted;



    for (const std::wstring & directory : directories)
    {
        std::wstring  normalized = Normalize (directory);

        if (!normalized.empty()
            && std::find (wanted.begin(), wanted.end(), normalized) == wanted.end())
        {
            wanted.push_back (normalized);
        }
    }

    m_wanted = std::move (wanted);
    ApplyWatches();
}





////////////////////////////////////////////////////////////////////////////////
//
//  FolderWatch::ApplyWatches
//
//  The folders to watch, less the paused ones, compared with those watched.
//  A paused folder that isn't watched yet waits for the pause to end, since a
//  new watch can open it.
//
////////////////////////////////////////////////////////////////////////////////

void FolderWatch::ApplyWatches()
{
    std::vector<std::wstring>  wanted;
    std::vector<std::wstring>  kept;
    size_t                     i = 0;



    std::copy_if (m_wanted.begin(), m_wanted.end(), std::back_inserter (wanted), [this] (const std::wstring & directory)
    {
        return !IsPaused (directory) || (IsWatched (directory) && !m_watcher.HasOpenHandle (directory));
    });

    //  Gone: watched before, not listed now.
    for (i = 0; i < m_watched.size(); i++)
    {
        if (std::find (wanted.begin(), wanted.end(), m_watched[i]) == wanted.end())
        {
            m_watcher.Unwatch (m_watched[i]);
        }
        else
        {
            kept.push_back (m_watched[i]);
        }
    }

    m_watched = std::move (kept);

    //  Every folder listed now. Watch does nothing for one already watched,
    //  and it watches again one the watcher dropped when it was deleted or
    //  could not be opened. One that cannot be watched is left unrecorded, and
    //  the next call watches it if it can.
    for (const std::wstring & directory : wanted)
    {
        bool  recorded = IsWatched (directory);

        if (m_watcher.Watch (directory, [this] (const std::wstring & changed, const std::vector<FolderChange> & changes) { Record (changed, changes); }) && !recorded)
        {
            m_watched.push_back (directory);
        }
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  FolderWatch::IsWatched
//
////////////////////////////////////////////////////////////////////////////////

bool FolderWatch::IsWatched (const std::wstring & directory) const
{
    return std::find (m_watched.begin(), m_watched.end(), directory) != m_watched.end();
}





////////////////////////////////////////////////////////////////////////////////
//
//  FolderWatch::IsPaused
//
//  Whether a paused path is the folder or a folder above it.
//
////////////////////////////////////////////////////////////////////////////////

bool FolderWatch::IsPaused (const std::wstring & directory)
{
    return std::any_of (s_paused.begin(), s_paused.end(), [&] (const std::wstring & path)
    {
        return directory.starts_with (path)
            && (directory.size() == path.size() || path.back() == L'\\' || directory[path.size()] == L'\\');
    });
}





////////////////////////////////////////////////////////////////////////////////
//
//  FolderWatch::AddPause
//
////////////////////////////////////////////////////////////////////////////////

void FolderWatch::AddPause (const std::vector<std::wstring> & paths)
{
    std::lock_guard<std::mutex>  guard (s_watchesLock);



    for (const std::wstring & path : paths)
    {
        std::wstring  normalized = Normalize (path);

        if (!normalized.empty())
        {
            s_paused.push_back (normalized);
        }
    }

    for (FolderWatch * watch : s_watches)
    {
        watch->ApplyWatches();
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  FolderWatch::RemovePause
//
//  The watcher reports no change made in a folder while it is paused, so
//  TakeChanged returns each one next.
//
////////////////////////////////////////////////////////////////////////////////

void FolderWatch::RemovePause (const std::vector<std::wstring> & paths)
{
    std::lock_guard<std::mutex>  guard (s_watchesLock);



    for (const std::wstring & path : paths)
    {
        auto  found = std::find (s_paused.begin(), s_paused.end(), Normalize (path));

        if (found != s_paused.end())
        {
            s_paused.erase (found);
        }
    }

    for (FolderWatch * watch : s_watches)
    {
        std::vector<std::wstring>  resumed;

        for (const std::wstring & directory : watch->m_wanted)
        {
            if (!watch->IsWatched (directory) && !IsPaused (directory))
            {
                resumed.push_back (directory);
            }
        }

        watch->ApplyWatches();

        for (const std::wstring & directory : resumed)
        {
            watch->Record (directory, { FolderChange() });
        }
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  FolderWatch::Record
//
//  Runs on the watcher's thread: notes the changes and wakes the owner.
//
////////////////////////////////////////////////////////////////////////////////

void FolderWatch::Record (const std::wstring & directory, const std::vector<FolderChange> & changes)
{
    {
        std::lock_guard<std::mutex>  held  (m_lock);
        auto                         found = m_changed.try_emplace (directory, directory).first;

        for (const FolderChange & change : changes)
        {
            found->second.Merge (change);
        }
    }

    if (m_onChanged)
    {
        m_onChanged();
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  FolderWatch::TakeChanged
//
////////////////////////////////////////////////////////////////////////////////

bool FolderWatch::TakeChanged (std::vector<FolderChanges> & outChanges)
{
    std::map<std::wstring, FolderChanges>  taken;



    {
        std::lock_guard<std::mutex>  held (m_lock);

        taken.swap (m_changed);
    }

    outChanges.clear();

    for (auto & [directory, changes] : taken)
    {
        outChanges.push_back (std::move (changes));
    }

    return !outChanges.empty();
}





////////////////////////////////////////////////////////////////////////////////
//
//  FolderWatch::StopAll
//
////////////////////////////////////////////////////////////////////////////////

void FolderWatch::StopAll()
{
    for (const std::wstring & directory : m_watched)
    {
        m_watcher.Unwatch (directory);
    }

    m_watched.clear();
}
