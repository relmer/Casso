#include "Pch.h"

#include "CassoLink/CassoLinkOfferFolder.h"





////////////////////////////////////////////////////////////////////////////////
//
//  CassoLinkOfferFolder::Offer
//
//  Replaces any earlier offer.
//
////////////////////////////////////////////////////////////////////////////////

void CassoLinkOfferFolder::Offer (const std::string & fileName, std::vector<Byte> bytes)
{
    std::lock_guard<std::mutex>  lock (m_lock);



    m_fileName = fileName;
    m_bytes    = std::move (bytes);
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoLinkOfferFolder::Withdraw
//
////////////////////////////////////////////////////////////////////////////////

void CassoLinkOfferFolder::Withdraw()
{
    std::lock_guard<std::mutex>  lock (m_lock);



    m_fileName.clear();
    m_bytes.clear();
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoLinkOfferFolder::IsOffering
//
////////////////////////////////////////////////////////////////////////////////

bool CassoLinkOfferFolder::IsOffering() const
{
    std::lock_guard<std::mutex>  lock (m_lock);



    return !m_fileName.empty();
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoLinkOfferFolder::IsOpen
//
//  An offer is served even with no inner folder open, as when Casso
//  Explorer's tab is on This PC.
//
////////////////////////////////////////////////////////////////////////////////

bool CassoLinkOfferFolder::IsOpen() const
{
    return IsOffering() || m_inner.IsOpen();
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoLinkOfferFolder::GetPath
//
////////////////////////////////////////////////////////////////////////////////

std::string CassoLinkOfferFolder::GetPath() const
{
    return m_inner.IsOpen() ? m_inner.GetPath() : std::string();
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoLinkOfferFolder::List
//
//  The offered file first, then the inner folder's names, less any with the
//  offered file's name.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT CassoLinkOfferFolder::List (std::vector<std::string> & outNames)
{
    HRESULT                   hr        = S_OK;
    std::string               offered   = GetPinnedName();
    bool                      innerOpen = m_inner.IsOpen();
    std::vector<std::string>  inner;



    outNames.clear();

    if (!offered.empty())
    {
        outNames.push_back (offered);
    }

    BAIL_OUT_IF (!innerOpen, S_OK);

    hr = m_inner.List (inner);
    CHR (hr);

    for (const std::string & name : inner)
    {
        if (offered.empty() || _stricmp (name.c_str(), offered.c_str()) != 0)
        {
            outNames.push_back (name);
        }
    }

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoLinkOfferFolder::Exists
//
////////////////////////////////////////////////////////////////////////////////

bool CassoLinkOfferFolder::Exists (const std::string & name)
{
    bool  offered = false;



    {
        std::lock_guard<std::mutex>  lock (m_lock);

        offered = IsOffered (name);
    }

    return offered || (m_inner.IsOpen() && m_inner.Exists (name));
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoLinkOfferFolder::Read
//
////////////////////////////////////////////////////////////////////////////////

HRESULT CassoLinkOfferFolder::Read (const std::string & name, std::vector<Byte> & outBytes)
{
    HRESULT  hr      = S_OK;
    bool     offered = false;



    {
        std::lock_guard<std::mutex>  lock (m_lock);

        offered = IsOffered (name);

        if (offered)
        {
            outBytes = m_bytes;
        }
    }

    BAIL_OUT_IF (offered, S_OK);

    hr = m_inner.Read (name, outBytes);
    CHR (hr);

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoLinkOfferFolder::Write
//
//  The offered file is read-only, so a put of it fails instead of writing
//  it to the inner folder.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT CassoLinkOfferFolder::Write (const std::string & name, const std::vector<Byte> & bytes)
{
    HRESULT  hr      = S_OK;
    bool     offered = false;



    {
        std::lock_guard<std::mutex>  lock (m_lock);

        offered = IsOffered (name);
    }

    CBREx (!offered, HRESULT_FROM_WIN32 (ERROR_ACCESS_DENIED));

    hr = m_inner.Write (name, bytes);
    CHR (hr);

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoLinkOfferFolder::WriteAt
//
////////////////////////////////////////////////////////////////////////////////

HRESULT CassoLinkOfferFolder::WriteAt (const std::string & name, uint64_t offset, std::span<const Byte> bytes)
{
    HRESULT  hr      = S_OK;
    bool     offered = false;



    {
        std::lock_guard<std::mutex>  lock (m_lock);

        offered = IsOffered (name);
    }

    CBREx (!offered, HRESULT_FROM_WIN32 (ERROR_ACCESS_DENIED));

    hr = m_inner.WriteAt (name, offset, bytes);
    CHR (hr);

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoLinkOfferFolder::ChangeDirectory
//
////////////////////////////////////////////////////////////////////////////////

HRESULT CassoLinkOfferFolder::ChangeDirectory (const std::string & name)
{
    return m_inner.ChangeDirectory (name);
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoLinkOfferFolder::GetPinnedName
//
//  The offered file, or the inner folder's pinned name with none offered.
//
////////////////////////////////////////////////////////////////////////////////

std::string CassoLinkOfferFolder::GetPinnedName() const
{
    std::string  pinned;



    {
        std::lock_guard<std::mutex>  lock (m_lock);

        pinned = m_fileName;
    }

    if (pinned.empty())
    {
        pinned = m_inner.GetPinnedName();
    }

    return pinned;
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoLinkOfferFolder::IsOffered
//
//  Whether the name is the offered file's, without regard to case. Called
//  with the lock taken.
//
////////////////////////////////////////////////////////////////////////////////

bool CassoLinkOfferFolder::IsOffered (const std::string & name) const
{
    return !m_fileName.empty() && _stricmp (name.c_str(), m_fileName.c_str()) == 0;
}





