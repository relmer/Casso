#pragma once

#include "Pch.h"

#include "CassoLink/CassoLinkHost.h"





////////////////////////////////////////////////////////////////////////////////
//
//  CassoLinkOfferFolder
//
//  An ICassoLinkFolder over another, with one disk image offered from memory:
//  the offered file is listed first and read from memory, and every other
//  request goes to the inner folder. A write of the offered file fails, so
//  nothing of the offer reaches the inner folder.
//
//  The offer is set on the window thread while the host reads it on the
//  link's thread, so both go through a lock.
//
////////////////////////////////////////////////////////////////////////////////

class CassoLinkOfferFolder : public ICassoLinkFolder
{
public:
    explicit CassoLinkOfferFolder (ICassoLinkFolder & inner) : m_inner (inner) {}

    void         Offer           (const std::string & fileName, std::vector<Byte> bytes);
    void         Withdraw        ();
    bool         IsOffering      () const;

    bool         IsOpen          () const override;
    std::string  GetPath         () const override;
    HRESULT      List            (std::vector<std::string> & outNames) override;
    bool         Exists          (const std::string & name) override;
    HRESULT      Read            (const std::string & name, std::vector<Byte> & outBytes) override;
    HRESULT      Write           (const std::string & name, const std::vector<Byte> & bytes) override;
    HRESULT      WriteAt         (const std::string & name, uint64_t offset, std::span<const Byte> bytes) override;
    HRESULT      ChangeDirectory (const std::string & name) override;
    std::string  GetPinnedName   () const override;

private:
    bool  IsOffered (const std::string & name) const;

    ICassoLinkFolder    & m_inner;
    mutable std::mutex    m_lock;
    std::string           m_fileName;
    std::vector<Byte>     m_bytes;
};
