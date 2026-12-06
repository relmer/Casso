#include "Pch.h"
#include "Ui/DiskInspector/Blocks/BlockMapFrames.h"
#include "Ui/DiskInspector/Blocks/BlockMapGrid.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





////////////////////////////////////////////////////////////////////////////////
//
//  BlockMapFramesTests
//
//  The outlines block mode's map draws around a volume inside another, on
//  a grid of ten columns of ten-pixel blocks, and the opacity of a label
//  as the pointer nears it.
//
////////////////////////////////////////////////////////////////////////////////

TEST_CLASS (BlockMapFramesTests)
{
public:

    static constexpr uint32_t  kBlocks   = 100;
    static constexpr int       kColumns  = 10;
    static constexpr double    kBlockPx  = 10.0;
    static constexpr float     kNearPx   = 40.0f;

    static void AssertPoint (const DxuiPointF & point, float x, float y)
    {
        Assert::AreEqual (x, point.x);
        Assert::AreEqual (y, point.y);
    }


    static void AssertEdge (const BlockMapFrames::Edge & edge, float left, float right, float y)
    {
        Assert::AreEqual (left,  edge.left);
        Assert::AreEqual (right, edge.right);
        Assert::AreEqual (y,     edge.y);
    }


    TEST_METHOD (OneRow_IsOneRectangle)
    {
        BlockMapGrid                         grid (kBlocks, kColumns, kBlockPx);
        vector<vector<DxuiPointF>>           outlines;
        vector<BlockMapFrames::Edge>         edges;



        BlockMapFrames::GetOutlines (grid, 12, 15, outlines, edges);

        Assert::AreEqual ((size_t) 1, outlines.size());
        Assert::AreEqual ((size_t) 4, outlines[0].size());
        AssertPoint (outlines[0][0], 19.5f,  9.5f);
        AssertPoint (outlines[0][1], 59.5f,  9.5f);
        AssertPoint (outlines[0][2], 59.5f, 19.5f);
        AssertPoint (outlines[0][3], 19.5f, 19.5f);
        Assert::AreEqual ((size_t) 1, edges.size());
        AssertEdge (edges[0], 19.5f, 59.5f, 9.5f);
    }


    TEST_METHOD (TwoRowsWithNoColumnInCommon_AreTwoRectangles)
    {
        BlockMapGrid                         grid (kBlocks, kColumns, kBlockPx);
        vector<vector<DxuiPointF>>           outlines;
        vector<BlockMapFrames::Edge>         edges;



        BlockMapFrames::GetOutlines (grid, 17, 22, outlines, edges);

        Assert::AreEqual ((size_t) 2, outlines.size());
        AssertPoint (outlines[0][0], 69.5f,  9.5f);
        AssertPoint (outlines[0][2], 99.5f, 19.5f);
        AssertPoint (outlines[1][0],  0.5f, 19.5f);
        AssertPoint (outlines[1][2], 29.5f, 29.5f);
        Assert::AreEqual ((size_t) 2, edges.size());
        AssertEdge (edges[0], 69.5f, 99.5f,  9.5f);
        AssertEdge (edges[1],  0.5f, 29.5f, 19.5f);
    }


    TEST_METHOD (SeveralRows_AreSteppedAtBothEnds)
    {
        BlockMapGrid                         grid (kBlocks, kColumns, kBlockPx);
        vector<vector<DxuiPointF>>           outlines;
        vector<BlockMapFrames::Edge>         edges;



        BlockMapFrames::GetOutlines (grid, 13, 45, outlines, edges);

        Assert::AreEqual ((size_t) 1, outlines.size());
        Assert::AreEqual ((size_t) 8, outlines[0].size());
        AssertPoint (outlines[0][0], 29.5f,  9.5f);
        AssertPoint (outlines[0][1], 99.5f,  9.5f);
        AssertPoint (outlines[0][2], 99.5f, 39.5f);
        AssertPoint (outlines[0][3], 59.5f, 39.5f);
        AssertPoint (outlines[0][4], 59.5f, 49.5f);
        AssertPoint (outlines[0][5],  0.5f, 49.5f);
        AssertPoint (outlines[0][6],  0.5f, 19.5f);
        AssertPoint (outlines[0][7], 29.5f, 19.5f);
        Assert::AreEqual ((size_t) 2, edges.size());
        AssertEdge (edges[0], 29.5f, 99.5f,  9.5f);
        AssertEdge (edges[1],  0.5f, 29.5f, 19.5f);
    }


    TEST_METHOD (WholeRows_AreOneRectangleInsideTheGrid)
    {
        BlockMapGrid                         grid (kBlocks, kColumns, kBlockPx);
        vector<vector<DxuiPointF>>           outlines;
        vector<BlockMapFrames::Edge>         edges;



        BlockMapFrames::GetOutlines (grid, 0, 29, outlines, edges);

        Assert::AreEqual ((size_t) 1, outlines.size());
        Assert::AreEqual ((size_t) 4, outlines[0].size());
        AssertPoint (outlines[0][0],  0.5f,  0.5f);
        AssertPoint (outlines[0][1], 99.5f,  0.5f);
        AssertPoint (outlines[0][2], 99.5f, 29.5f);
        AssertPoint (outlines[0][3],  0.5f, 29.5f);
    }


    TEST_METHOD (LabelAlpha_FadesNearThePointer)
    {
        BlockMapFrames::Box  label = { 100.0f, 100.0f, 200.0f, 120.0f };



        Assert::AreEqual (BlockMapFrames::kFadedAlpha, BlockMapFrames::GetLabelAlpha (label, { 150, 110 }, kNearPx));
        Assert::AreEqual (1.0f,                        BlockMapFrames::GetLabelAlpha (label, { 150, 200 }, kNearPx));
        Assert::AreEqual (1.0f,                        BlockMapFrames::GetLabelAlpha (label, { INT_MIN, INT_MIN }, kNearPx));
        Assert::AreEqual (BlockMapFrames::kFadedAlpha + (1.0f - BlockMapFrames::kFadedAlpha) / 2.0f,
                          BlockMapFrames::GetLabelAlpha (label, { 220, 110 }, kNearPx), 0.0001f);
    }
};
