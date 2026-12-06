#include "Pch.h"

#include "Core/NumberFormat.h"
#include "Devices/Disk/Inspector/Blocks/BlockInspectorModel.h"
#include "Ui/DiskInspector/Blocks/BlockHeaderText.h"
#include "Ui/DiskInspector/Blocks/BlockHeaderView.h"
#include "Ui/DiskInspector/Blocks/BlockInspectorState.h"
#include "Ui/DiskInspector/InspectorText.h"





////////////////////////////////////////////////////////////////////////////////
//
//  BlockInspectorState::BuildTitle
//
//  "Block inspector - " and the file's name, or while comparing,
//  "Block inspector - Comparing <A> with <B>"; then a note, such as that
//  the file can't be read. A name with a space is in quotes. `outMarks` has
//  where a red dot goes after each name with pending edits.
//
////////////////////////////////////////////////////////////////////////////////

std::wstring BlockInspectorState::BuildTitle (const TitleParts & parts, vector<size_t> & outMarks)
{
    std::wstring  title = kpszTitlePrefix;



    outMarks.clear();

    if (!parts.otherName.empty())
    {
        title += L"Comparing ";
    }

    AppendName (title, parts.fileName, !parts.isPartName, parts.hasEdits, outMarks);

    if (!parts.otherName.empty())
    {
        title += L" with ";
        AppendName (title, parts.otherName, true, parts.hasOtherEdits, outMarks);
    }

    return title + parts.note;
}





////////////////////////////////////////////////////////////////////////////////
//
//  BlockInspectorState::AppendName
//
//  A file name with a space goes in quotes; a partition's name doesn't.
//  With edits, a dot follows the name; after a closing quote, a space
//  comes first, so the dot doesn't touch the quote.
//
////////////////////////////////////////////////////////////////////////////////

void BlockInspectorState::AppendName (std::wstring & ioTitle, const std::wstring & name, bool isQuotable, bool hasEdits, vector<size_t> & ioMarks)
{
    bool  isQuoted = isQuotable && name.find (L' ') != std::wstring::npos;



    ioTitle += isQuoted ? L"\"" + name + L"\"" : name;

    if (!hasEdits)
    {
        return;
    }

    if (isQuoted)
    {
        ioTitle += L" ";
    }

    ioMarks.push_back (ioTitle.size());
}





////////////////////////////////////////////////////////////////////////////////
//
//  BlockInspectorState::BuildEditState
//
//  The block pane's edit controls from the current block's pending edits.
//
////////////////////////////////////////////////////////////////////////////////

BlockEditState BlockInspectorState::BuildEditState (const BlockInspectorModel & model, bool isBusy, bool isEditing, const std::wstring & note)
{
    bool            isOpen = model.IsOpen() && !isBusy;
    uint32_t        block  = model.IsOpen() ? model.GetBlock() : 0;
    BlockEditState  state;



    for (int offset = 0; model.IsOpen() && offset < (int) BlockEditBuffer::kBlockBytes; offset++)
    {
        state.blockBytes += model.GetEdits().IsChanged (block, offset) ? 1 : 0;
    }

    state.canEdit   = isOpen;
    state.isEditing = isEditing;
    state.canUndo   = isOpen && state.blockBytes > 0;
    state.canImport = isOpen && model.GetEdits().IsEmpty();
    state.note      = note;

    return state;
}





////////////////////////////////////////////////////////////////////////////////
//
//  BlockInspectorState::BuildLead
//
//  The status band's left end: the count of unsaved blocks, the
//  comparison's result while comparing, the volume's chips from
//  InspectorText::BuildBlockChips, "Opening" while the file opens, and the
//  selection.
//
////////////////////////////////////////////////////////////////////////////////

vector<InspectorStatusBar::LeadItem> BlockInspectorState::BuildLead (const BlockInspectorModel & model, bool isBusy, const vector<SummaryChip> & chips, const std::wstring & selectionLine)
{
    using LeadKind = InspectorStatusBar::LeadKind;

    vector<InspectorStatusBar::LeadItem>  items;
    size_t                                differ  = 0;
    size_t                                unsaved = 0;



    if (!model.IsOpen())
    {
        items.push_back ({ L"Opening", LeadKind::Note });
        return items;
    }

    unsaved = model.CountUnsavedBlocks();

    if (unsaved > 0)
    {
        items.push_back ({ InspectorText::FormatCount ((int) unsaved, L"unsaved block", L"unsaved blocks"), LeadKind::Unsaved });
    }

    if (isBusy)
    {
        return items;
    }

    if (model.IsComparing())
    {
        differ = model.CountDifferent();
        items.push_back ({ differ == 0 ? std::wstring (L"No blocks differ") : differ == 1 ? std::wstring (L"1 block differs") : std::format (L"{} blocks differ", NumberFormat::FormatInteger (differ)),
                           LeadKind::Result });
    }

    for (const SummaryChip & chip : chips)
    {
        items.push_back ({ chip.text, chip.isBad ? LeadKind::BadChip : LeadKind::Chip });
    }

    items.push_back ({ selectionLine, LeadKind::Selection });

    return items;
}
