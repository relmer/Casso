#include "Pch.h"

#include "CassoExplorer/Model/ImageSectorsTarget.h"
#include "CassoExplorer/Model/DiskImageBackup.h"
#include "CassoExplorer/Model/DiskOperations.h"
#include "Core/TextEncoding.h"





////////////////////////////////////////////////////////////////////////////////
//
//  ImageSectorsTarget::ImageSectorsTarget
//
////////////////////////////////////////////////////////////////////////////////

ImageSectorsTarget::ImageSectorsTarget (DiskOperations & operations, std::string image, GetNowFn getNow) :
    m_operations (operations),
    m_image      (std::move (image)),
    m_getNow     (std::move (getNow))
{
}





////////////////////////////////////////////////////////////////////////////////
//
//  ImageSectorsTarget::IsSameFile
//
//  Reads the image again and compares every sector. An image that can't be
//  read isn't the same.
//
////////////////////////////////////////////////////////////////////////////////

bool ImageSectorsTarget::IsSameFile (std::span<const Byte> sectors)
{
    std::vector<Byte>       current;
    DiskOperations::Result  result = m_operations.ReadRawSectors (m_image, current);



    return result.Succeeded() && std::equal (current.begin(), current.end(), sectors.begin(), sectors.end());
}





////////////////////////////////////////////////////////////////////////////////
//
//  ImageSectorsTarget::Write
//
//  The image is copied beside itself before its first write. Nothing is
//  written when the copy can't be saved.
//
////////////////////////////////////////////////////////////////////////////////

IRosterWriteTarget::Outcome ImageSectorsTarget::Write (std::span<const Byte> sectors)
{
    HRESULT                 hr      = S_OK;
    DiskOperations::Result  result;
    Outcome                 outcome;



    if (!m_backedUp)
    {
        hr = DiskImageBackup::Save (m_operations.GetFileIo(), m_image, m_getNow());
        CHRF (hr, outcome.message = std::format (L"The disk wasn't changed: a backup copy of it couldn't be saved ({:#010x}).", (unsigned) hr));

        m_backedUp = true;
    }

    result            = m_operations.WriteSectors (m_image, std::vector<Byte> (sectors.begin(), sectors.end()));
    outcome.succeeded = result.Succeeded();
    outcome.message   = TextEncoding::NarrowToWide (result.message);

Error:
    return outcome;
}





