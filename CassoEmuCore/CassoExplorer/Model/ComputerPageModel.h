#pragma once

#include "Pch.h"

#include "CassoExplorer/Model/DriveTestConnections.h"
#include "CassoExplorer/Model/DriveTestTreeModel.h"

class DiagnosticStore;





////////////////////////////////////////////////////////////////////////////////
//
//  ComputerDriveOption
//
//  One entry of a position's drop-down: a drive with its current place, or
//  New drive.
//
////////////////////////////////////////////////////////////////////////////////

struct ComputerDriveOption
{
    std::string   driveId;
    std::wstring  text;
    bool          isNewDrive = false;
};





////////////////////////////////////////////////////////////////////////////////
//
//  ComputerDriveRow
//
//  One drive position of a computer. A built-in position has no options, and
//  builtInText is the text of its row. Any other has the drives that fit it,
//  and the one attached there is selected; selectedIndex is -1 for an empty
//  position.
//
////////////////////////////////////////////////////////////////////////////////

struct ComputerDriveRow
{
    DrivePosition                     position;
    std::wstring                      positionText;
    bool                              isBuiltIn     = false;
    std::wstring                      builtInText;
    std::string                       driveId;
    std::vector<ComputerDriveOption>  options;
    int                               selectedIndex = -1;
    std::wstring                      kindText;
    DriveHealth                       health        = DriveHealth::Untested;
    std::wstring                      lastTestText;
};





////////////////////////////////////////////////////////////////////////////////
//
//  ComputerOption
//
//  One entry of the computer picker: another known computer of the model, or
//  New computer.
//
////////////////////////////////////////////////////////////////////////////////

struct ComputerOption
{
    std::string   computerId;
    std::wstring  text;
    bool          isNewComputer = false;
};





////////////////////////////////////////////////////////////////////////////////
//
//  ComputerPickResult
//
//  What a pick changed. selectDriveId is the drive the tree should select
//  afterward, and empty for none.
//
////////////////////////////////////////////////////////////////////////////////

struct ComputerPickResult
{
    bool         isChanged = false;
    std::string  selectDriveId;
};





////////////////////////////////////////////////////////////////////////////////
//
//  ComputerPageModel
//
//  A computer's page as data: its label, model, connection, and last seen
//  time, one row for each drive position, and the entries of the computer
//  picker. A position's rows are the positions a connection reported and
//  the positions of the drives attached to the computer.
//
////////////////////////////////////////////////////////////////////////////////

class ComputerPageModel
{
public:
    void  Set (const DiagnosticCatalogData       & catalog,
               const std::string                 & computerId,
               const std::string                 & connectedLink,
               const std::vector<DetectedPosition> & detected,
               const DriveRunsByDrive            & runs);

    bool  IsValid () const { return m_isValid; }

    const std::string                   & GetComputerId       () const { return m_computerId; }
    const std::string                   & GetLabel            () const { return m_label; }
    const std::wstring                  & GetModelText        () const { return m_modelText; }
    const std::wstring                  & GetConnectionText   () const { return m_connectionText; }
    const std::wstring                  & GetLastSeenText     () const { return m_lastSeenText; }
    const std::vector<ComputerDriveRow> & GetRows             () const { return m_rows; }
    bool                                  IsConnected         () const { return m_isConnected; }
    bool                                  HasComputerPicker   () const { return m_isConnected; }
    const std::vector<ComputerOption>   & GetComputerOptions  () const { return m_computerOptions; }

    //  The effect of choosing a drive-menu entry at a position: the drive
    //  moves there, or a new drive labeled by the position is made and moved
    //  there. The drive that was there is left not attached. Choosing the
    //  drive already there changes nothing.
    static HRESULT  PickDrive (DiagnosticStore            & store,
                               const std::string          & computerId,
                               const DrivePosition        & position,
                               const ComputerDriveOption  & option,
                               ComputerPickResult         & outResult);

    //  The effect of choosing a computer-picker entry: the connection takes
    //  that computer, or a new one.
    static HRESULT  PickComputer (DriveTestConnections  & connections,
                                  const std::string     & link,
                                  const ComputerOption  & option,
                                  const std::string     & now,
                                  std::string           & outComputerId);

    static std::wstring  GetDriveOptionText (const DiagnosticCatalogData & catalog, const DriveChoice & choice);

private:
    static constexpr const wchar_t  * kNewDriveText    = L"New drive...";
    static constexpr const wchar_t  * kNewComputerText = L"New computer...";

    void  AddRows (const DiagnosticCatalogData        & catalog,
                   const std::vector<DetectedPosition> & detected,
                   const DriveRunsByDrive             & runs);

    static DriveKind  GetNewDriveKind (const DrivePosition & position);

    std::string                   m_computerId;
    std::string                   m_label;
    std::wstring                  m_modelText;
    std::wstring                  m_connectionText;
    std::wstring                  m_lastSeenText;
    std::vector<ComputerDriveRow> m_rows;
    std::vector<ComputerOption>   m_computerOptions;
    bool                          m_isValid     = false;
    bool                          m_isConnected = false;
};
