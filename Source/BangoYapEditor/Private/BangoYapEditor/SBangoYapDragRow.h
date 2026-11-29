#pragma once

#include "CoreMinimal.h"
#include "Input/DragAndDrop.h"
#include "Widgets/SCompoundWidget.h"

class SGraphNode;

/**
 * Dragging a row of a Speech's or Prompt's rows area: a line or option (a statement, within its entry or into another
 * entry drawn in its row) or a whole entry (to another place in the list, above the default). Only within the node it
 * came from.
 */
class FBangoYapRowDragOp : public FDragDropOperation
{
public:
	DRAG_DROP_OPERATOR_TYPE(FBangoYapRowDragOp, FDragDropOperation)

	enum class EKind : uint8
	{
		Statement,
		Entry,
	};

	EKind Kind = EKind::Statement;
	/** The entry it came from (or that's dragged). */
	int32 Entry = 0;
	/** The statement, in its entry (Statement only). */
	int32 Index = 0;
	/** The node it came from: dropping is only allowed on rows of the same node. */
	TWeakPtr<SGraphNode> Node;
	/** What the decorator under the pointer says ("Move line"). */
	FText Label;

	static TSharedRef<FBangoYapRowDragOp> New(EKind InKind, int32 InEntry, int32 InIndex, const TSharedPtr<SGraphNode>& InNode, const FText& InLabel);

	virtual TSharedPtr<SWidget> GetDefaultDecorator() const override;
};

/**
 * A row that can be dragged (from any part of it that doesn't take the click itself: its background, the gaps between
 * its parts) and dropped on: while a row of the same node is dragged over it, a line at its top or bottom half shows
 * where it would go. A click on it selects the node.
 */
class SBangoYapDragRow : public SCompoundWidget
{
public:
	/** Whether a drag can be dropped on this row. */
	using FCanDrop = TFunction<bool(const FBangoYapRowDragOp& Op, bool bAbove)>;
	/** It's dropped: above this row (its top half) or below it. */
	using FOnDrop = TFunction<void(const FBangoYapRowDragOp& Op, bool bAbove)>;

	SLATE_BEGIN_ARGS(SBangoYapDragRow)
		: _bCanDrag(true)
		, _Kind(FBangoYapRowDragOp::EKind::Statement)
		, _Entry(0)
		, _Index(0)
	{}
		SLATE_DEFAULT_SLOT(FArguments, Content)
		/** Whether this row can be dragged (the default entry can't). */
		SLATE_ARGUMENT(bool, bCanDrag)
		SLATE_ARGUMENT(FBangoYapRowDragOp::EKind, Kind)
		SLATE_ARGUMENT(int32, Entry)
		SLATE_ARGUMENT(int32, Index)
		SLATE_ARGUMENT(FText, DragLabel)
		SLATE_ARGUMENT(FCanDrop, CanDrop)
		SLATE_ARGUMENT(FOnDrop, OnDrop)
	SLATE_END_ARGS()

	void Construct(const FArguments& InArgs);

	/** A grab handle's width (Icons.DragHandle, 16 px). */
	static constexpr float GripWidth = 14.0f;

	/**
	 * A grab handle for a row, to go in its controls outside the node: shown while the node Owner is in is selected
	 * (it keeps its room otherwise). It takes no clicks itself, so pressing it starts the row's drag; the pointer is a
	 * grabbing hand over it. bFullHeight: a dark bar as tall as its slot (put it in a slot that fills the height), the
	 * grip in its middle; otherwise just the grip.
	 */
	static TSharedRef<SWidget> MakeGrip(const TWeakPtr<SWidget>& Owner, const FText& ToolTipText, bool bFullHeight = false);

	virtual FReply OnMouseButtonDown(const FGeometry& MyGeometry, const FPointerEvent& MouseEvent) override;
	virtual FReply OnDragDetected(const FGeometry& MyGeometry, const FPointerEvent& MouseEvent) override;
	virtual void OnDragEnter(const FGeometry& MyGeometry, const FDragDropEvent& DragDropEvent) override;
	virtual FReply OnDragOver(const FGeometry& MyGeometry, const FDragDropEvent& DragDropEvent) override;
	virtual void OnDragLeave(const FDragDropEvent& DragDropEvent) override;
	virtual FReply OnDrop(const FGeometry& MyGeometry, const FDragDropEvent& DragDropEvent) override;
	virtual int32 OnPaint(const FPaintArgs& Args, const FGeometry& AllottedGeometry, const FSlateRect& MyCullingRect,
		FSlateWindowElementList& OutDrawElements, int32 LayerId, const FWidgetStyle& InWidgetStyle, bool bParentEnabled) const override;

private:
	/** The drag over this row, if it can be dropped here; sets bDropAbove. */
	TSharedPtr<FBangoYapRowDragOp> FindDroppable(const FGeometry& MyGeometry, const FDragDropEvent& DragDropEvent);

	bool bCanDrag = true;
	FBangoYapRowDragOp::EKind Kind = FBangoYapRowDragOp::EKind::Statement;
	int32 Entry = 0;
	int32 Index = 0;
	FText DragLabel;
	FCanDrop CanDrop;
	FOnDrop OnDropped;

	/** While a droppable drag is over it: where the line is drawn. */
	bool bDropHover = false;
	bool bDropAbove = false;
};
