#pragma once

#include "Pch.h"

#include "CassoExplorer/Model/CauseChecklist.h"
#include "CassoExplorer/Window/DriveTestFormPane.h"
#include "CassoExplorer/Window/DriveTestServices.h"

class DriveTestTile;





////////////////////////////////////////////////////////////////////////////////
//
//  CauseChecklistPage
//
//  The checklist that finds out whether a drive or a disk is bad: a card with
//  the verdict so far, and a row for each step with a dot for its result. A step
//  to do has a Start button. When the other of the drive and the disk is the
//  suspect, a button under the steps opens its checklist.
//
//  Tab visits each Start button, and then that button.
//
////////////////////////////////////////////////////////////////////////////////

class CauseChecklistPage : public DriveTestFormPane
{
public:
    CauseChecklistPage (IDriveTestHost & host, DriveTestServices & services);

    using StartFn = std::function<void (const CauseTopic & topic, const CauseStep & step)>;

    void  SetOnStart (StartFn fn) { m_onStart = std::move (fn); }

    void  Open         (const CauseTopic & topic);
    void  Refresh      ();
    void  ApplyPending () override;

    const CauseTopic      & GetTopic       () const { return m_topic; }
    const CauseChecklist  & GetModel       () const { return m_model; }
    DxuiButton            * GetOtherButton () const { return m_other; }

    //  The Start button of a step, or null for a step without one.
    DxuiButton  * GetStartButton (size_t step) const { return m_rows[step].button; }

protected:
    void  CreateControls () override;
    void  PlaceControls  (int left, int right, int top) override;

private:
    struct Row
    {
        DxuiStatusDot  * dot    = nullptr;
        DxuiLabel      * text   = nullptr;
        DxuiButton     * button = nullptr;
    };

    std::vector<CauseDrive>  ListDrives () const;

    void  RunLater (std::function<void()> fn);
    int   PlaceRow (const Row & row, int left, int right, int top);

    DriveTestServices      & m_services;
    CauseTopic               m_topic;
    CauseChecklist           m_model;
    StartFn                  m_onStart;
    std::function<void()>    m_pending;
    std::vector<Row>         m_rows;
    DriveTestTile          * m_card    = nullptr;
    DxuiLabel              * m_detail  = nullptr;
    DxuiLabel              * m_heading = nullptr;
    DxuiLabel              * m_blocked = nullptr;
    DxuiButton             * m_other   = nullptr;
};
