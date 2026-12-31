#pragma once

#include "Pch.h"

#include "CassoLink/Diagnostics/DriveAssignment.h"

class DiagnosticStore;





////////////////////////////////////////////////////////////////////////////////
//
//  DriveTestLinkInfo
//
//  What the drive test needs of one CassoLink connection: its name, the text
//  the CassoLink tree displays for it, the model its Apple reported, and the
//  drives that Apple reported. isReady is false until the Apple has replied.
//  displayText has the open port in place of "any port", as "Serial (COM3)".
//  When it is empty, the name is displayed.
//
////////////////////////////////////////////////////////////////////////////////

struct DriveTestLinkInfo
{
    std::string                    link;
    std::string                    displayText;
    std::string                    model;
    bool                           isReady    = false;
    bool                           isEmulated = false;
    std::vector<DetectedPosition>  positions;
};





////////////////////////////////////////////////////////////////////////////////
//
//  DriveTestConnections
//
//  Which CassoLink connection is which computer. A connection that is ready
//  is matched to a computer of its model that no other connection uses, with
//  the drives at the positions it reported, and the computer is marked
//  connected. When a connection goes away, its computer is not connected
//  and its drives are not detected. The changes are saved to the store.
//
////////////////////////////////////////////////////////////////////////////////

class DriveTestConnections
{
public:
    explicit DriveTestConnections (DiagnosticStore & store);

    static constexpr Byte  kDiskSlot       = 6;
    static constexpr Byte  kFirstDrive     = 1;
    static constexpr Byte  kSecondDrive    = 2;
    static constexpr Byte  kFirstDriveBit  = 0x01;
    static constexpr Byte  kSecondDriveBit = 0x02;

    HRESULT  Sync           (const std::vector<DriveTestLinkInfo> & links, const std::string & now, bool & outChanged);
    HRESULT  UseComputer    (const std::string & link, const std::string & computerId, const std::string & now);
    HRESULT  CreateComputer (const std::string & link, const std::string & now, std::string & outComputerId);

    //  Marks each connected computer's drives detected at the positions its
    //  Apple reported, and not at any other. Call it after a drive is moved:
    //  the Apple reports positions only when it connects.
    void     UpdateDetected ();

    //  No connections, for an example catalog in the store, until EndExample.
    //  Then the ones from before are there again.
    void     StartExample   ();
    void     EndExample     ();

    std::set<std::string>          GetConnectedComputerIds () const;

    //  The connection of each connected computer, by the computer's id.
    std::map<std::string, std::string>  GetLinksByComputer () const;

    std::string                    FindLinkOfComputer      (const std::string & computerId) const;

    //  The displayed text of a connection, or of the connection that has a
    //  computer. It is the connection's name when no other text was reported.
    std::string                    GetLinkText             (const std::string & link) const;
    std::string                    FindLinkTextOfComputer  (const std::string & computerId) const;

    //  The displayed text of the connection of each connected computer, by
    //  the computer's id.
    std::map<std::string, std::string>  GetLinkTextsByComputer () const;

    std::string                    FindComputerOfLink      (const std::string & link) const;
    std::vector<DetectedPosition>  GetPositionsOfComputer  (const std::string & computerId) const;

    //  The positions an Apple of this model reports for its drive map, whose
    //  bit 0 is drive 1 and bit 1 is drive 2. A //c has its built-in drive and
    //  an external one on its IWM. Any other model has slot 6.
    static std::vector<DetectedPosition>  GetDetectedPositions (const std::string & model, DriveController controller, Byte driveMap);

    //  A connection's name in few words: its COM port, as "COM3", or its TCP
    //  or UDP port, as "port 6502". A name with neither is returned as it is.
    static std::string  GetShortLinkText (const std::string & link);

    //  The drive number a position has on its controller: 1 for built in, 2
    //  for external, and the drive number of a slot position.
    static int  GetDriveNumber (const DrivePosition & position);

    //  The slot of a position's controller: 6 for a built-in or external
    //  drive, which has no slot in its position.
    static Byte  GetSlotNumber (const DrivePosition & position);

private:
    struct Active
    {
        std::string                    computerId;
        std::string                    model;
        std::vector<DetectedPosition>  positions;
        bool                           isEmulated = false;
    };

    static bool  IsSamePositions (const std::vector<DetectedPosition> & a, const std::vector<DetectedPosition> & b);

    std::string  FindFreeComputer (const std::string & model, bool isEmulated, const std::string & exceptLink) const;
    HRESULT      Attach           (const DriveTestLinkInfo & info, const std::string & now);
    void         Detach           (const std::string & link, const std::string & now);

    DiagnosticStore                     & m_store;
    std::map<std::string, Active>         m_active;
    std::map<std::string, std::string>    m_linkText;
    std::map<std::string, Active>         m_savedActive;         // the connections, during an example
    std::map<std::string, std::string>    m_savedLinkText;
};
