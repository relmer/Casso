#pragma once

#include "Pch.h"

#include "Ui/DiskInspector/Components/InspectorStatusBar.h"
#include "Ui/DiskInspector/InspectorText.h"

class BlockInspectorModel;
struct BlockEditState;





////////////////////////////////////////////////////////////////////////////////
//
//  BlockInspectorState
//
//  What block mode's window draws from the model: its title, the edit
//  controls' state and the status band's left end.
//
////////////////////////////////////////////////////////////////////////////////

class BlockInspectorState
{
public:
    struct TitleParts
    {
        std::wstring  fileName;
        bool          isPartName    = false;      // fileName is a card partition's name, as "Partition 2: GAMES", not a file's
        std::wstring  otherName;                  // the image compared with; empty outside a comparison
        std::wstring  note;                       // at the end, such as that the file can't be read
        bool          hasEdits      = false;      // the image has unsaved changes
        bool          hasOtherEdits = false;      // and the image compared with
    };

    static std::wstring                          BuildTitle        (const TitleParts & parts, vector<size_t> & outMarks);
    static BlockEditState                        BuildEditState    (const BlockInspectorModel & model, bool isBusy, bool isEditing, const std::wstring & note);
    static vector<InspectorStatusBar::LeadItem>  BuildLead         (const BlockInspectorModel & model, bool isBusy, const vector<SummaryChip> & chips, const std::wstring & selectionLine);

private:
    static constexpr const wchar_t *  kpszTitlePrefix = L"Block inspector - ";

    static void  AppendName (std::wstring & ioTitle, const std::wstring & name, bool isQuotable, bool hasEdits, vector<size_t> & ioMarks);
};
