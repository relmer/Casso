#pragma once

#include "Pch.h"

#include "CassoLink/CassoLinkCodec.h"
#include "CassoLink/CassoLinkHost.h"
#include "CassoLink/Diagnostics/DiskRecoveryScan.h"
#include "CassoLink/Diagnostics/IDiskRecoveryLink.h"
#include "CassoLink/Diagnostics/TrackAngles.h"
#include "RecoveryTestTrack.h"





////////////////////////////////////////////////////////////////////////////////
//
//  FakeRecoveryLink
//
//  An Apple with a disk whose tracks are RecoveryTestTracks. A sector in
//  `failures` fails that many reads before it reads, and its captures have
//  a different bit dropped on each pass, or with isSameEdit the same one.
//  A track in `angles` has that angle from the track before it.
//
////////////////////////////////////////////////////////////////////////////////

class FakeRecoveryLink : public IDiskRecoveryLink
{
public:
    static constexpr int   kNeverReads = INT_MAX;
    static constexpr Byte  kResultBad  = 3;

    struct CaptureCall
    {
        int   position       = 0;
        bool  isRecalibrated = false;
    };

    std::map<std::pair<int, int>, int>  failures;
    std::map<int, TrackAngle>           angles;
    bool                                isSameEdit    = false;
    Byte                                failResult    = kResultBad;
    Byte                                error         = CassoLinkHost::kErrorNone;
    std::pair<int, int>                 badCrc        = { -1, -1 };
    HRESULT                             hrCapture     = S_OK;

    //  The error is returned after the first pass, as an empty drive's is.
    bool                                isErrorAfterTheRead = false;

    std::vector<std::vector<Byte>>      requests;
    std::vector<CaptureCall>            captures;
    int                                 cancels       = 0;


    static const RecoveryTestTrack  & GetTrack (int track)
    {
        static std::map<int, RecoveryTestTrack>  s_tracks;



        return s_tracks.try_emplace (track, track).first->second;
    }


    HRESULT  ReadDiskSectors (std::span<const Byte> request, const DiskReplyFn & reply, CassoLinkStatus & outStatus) override
    {
        int                                  first   = request[1];
        int                                  last    = request[2];
        int                                  retries = error == CassoLinkHost::kErrorNone ? request[3] : isErrorAfterTheRead ? 0 : -1;
        std::map<int, std::array<Byte, 16>>  results;



        requests.emplace_back (request.begin(), request.end());
        outStatus       = {};
        outStatus.error = error;
        m_isCanceled    = false;

        for (int retry = 0; retry <= retries; retry++)
        {
            for (int track = first; track <= last && !m_isCanceled; track++)
            {
                auto  & row = results.try_emplace (track, MakeUnread()).first->second;

                if (std::any_of (row.begin(), row.end(), [] (Byte each) { return each != 0; }))
                {
                    SendTrack (track, retry, row, reply);
                }
            }
        }

        return S_OK;
    }


    HRESULT  CancelDiskRead() override
    {
        cancels++;
        m_isCanceled = true;

        return S_OK;
    }


    HRESULT  CaptureDiskTrack (Byte, Byte position, bool isRecalibrated, std::vector<Byte> & outBytes, CassoLinkStatus & outStatus) override
    {
        static constexpr size_t  kStep = 613;

        int                        trackNumber = (position + 1) / 4;
        const RecoveryTestTrack  & track       = GetTrack (trackNumber);
        RecoveryTestTrack::Edits   passes[2];



        outStatus = {};

        for (RecoveryTestTrack::Edits & pass : passes)
        {
            size_t  at = isSameEdit ? 100 : 100 + (m_passes * kStep) % 2500;

            m_passes++;

            for (const auto & [place, count] : failures)
            {
                if (place.first == trackNumber && count > 0)
                {
                    pass.push_back ({ isSameEdit ? RecoveryTestTrack::EditKind::Flip : RecoveryTestTrack::EditKind::Drop, track.GetFieldAt (place.second) + at });
                }
            }
        }

        captures.push_back ({ position, isRecalibrated });
        outBytes = track.Capture (passes[0], passes[1]);

        return hrCapture;
    }


private:
    static std::array<Byte, 16>  MakeUnread()
    {
        std::array<Byte, 16>  row;



        row.fill (DiskRecoveryScan::kResultNotRead);

        return row;
    }


    void  SendTrack (int track, int retry, std::array<Byte, 16> & ioRow, const DiskReplyFn & reply)
    {
        CassoLinkPacket  packet;



        for (int sector = 0; sector < (int) ioRow.size(); sector++)
        {
            auto  failure = failures.find ({ track, sector });

            if (ioRow[(size_t) sector] == 0)
            {
                continue;
            }

            if (failure != failures.end() && failure->second > 0)
            {
                failure->second -= failure->second == kNeverReads ? 0 : 1;
                ioRow[(size_t) sector] = failResult;
                continue;
            }

            ioRow[(size_t) sector] = 0;
            SendPage (track, sector, reply);
        }

        packet.command = CassoLinkCodec::kDiskScanTrack;
        packet.payload.push_back ((Byte) track);
        packet.payload.insert (packet.payload.end(), ioRow.begin(), ioRow.end());
        packet.payload.push_back ((Byte) retry);
        packet.payload.resize    (packet.payload.size() + TrackAngle::kEncodedSize, TrackAngle::kNotTimed);

        if (retry == 0 && angles.contains (track))
        {
            angles.at (track).Encode (std::span<Byte> (packet.payload).last (TrackAngle::kEncodedSize));
        }

        reply (packet);
    }


    void  SendPage (int track, int sector, const DiskReplyFn & reply)
    {
        CassoLinkPacket                     packet;
        const SectorRecovery::SectorData  & data = GetTrack (track).GetData (sector);
        Word                                crc  = CassoLinkCodec::ComputeCrc (data);



        if (badCrc == std::pair (track, sector))
        {
            crc ^= 1;
        }

        packet.command = CassoLinkCodec::kDriveTestPage;
        packet.payload.push_back ((Byte) ((track << 4) | sector));
        packet.payload.insert (packet.payload.end(), data.begin(), data.end());
        packet.payload.push_back ((Byte) crc);
        packet.payload.push_back ((Byte) (crc >> 8));
        reply (packet);
    }


    size_t  m_passes     = 0;
    bool    m_isCanceled = false;
};
