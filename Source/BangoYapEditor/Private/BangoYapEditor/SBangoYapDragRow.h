#pragma once

#include "CoreMinimal.h"
#include "Input/DragAndDrop.h"
#include "Widgets/SCompoundWidget.h"

class SGraphNode;
class SBangoYapDragRow;
class UEdGraphNode;

/**
 * A place a dragged row could go: a line or option before Index in entry Entry (Statement), or an entry before entry
 * Entry (Entry; Index unused). Two rows' gaps that stand for the same place have the same key (the gap below line 2 is
 * the gap above line 3), so the place the pointer picks lights up whichever row's gap shows it.
 */
struct FBangoYapDropPlace
{
	uint8 Kind = 0;
	int32 Entry = INDEX_NONE;
	int32 Index = 0;
	/** The node it's in (a line can be dropped into another Speech node). */
	const void* Node = nullptr;

	bool IsSet() const { return Entry != INDEX_NONE; }
	bool operator==(const FBangoYapDropPlace& Other) const { return Kind == Other.Kind && Entry == Other.Entry && Index == Other.Index && Node == Other.Node; }
};

/**
 * Dragging a row of a Speech's or Prompt's rows area: a line or option (a statement, within its entry or into another
 * entry drawn in its row) or a whole entry (to another place in the list, above the default); either within the node
 * it came from or into another node of the same command (BangoScripts request 12).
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
	/** The node it came from. */
	TWeakPtr<SGraphNode> Node;
	/** What the decorator under the pointer says ("Move line"). */
	FText Label;
	/** A copy of the row, drawn under the pointer while it's dragged (half see-through, at the graph's zoom); null: just the label. */
	TSharedPtr<SWidget> Visual;
	/** The graph's zoom when the drag began, so the copy is the size of the row it came from. */
	float Zoom = 1.0f;
	/** The row being dragged: a drop gap in its place until the drag ends. */
	TWeakPtr<SBangoYapDragRow> Source;

	/** The command of the node it came from (Speech, Prompt). */
	FString NodeCommand;
	/** Whether it can be dropped into another node of the same command. */
	bool bCanLeaveNode = false;
	/**
	 * Moves it into another node, ToNode (the drop target's GraphNode): a statement to before ToIndex in entry
	 * ToEntry, an entry to become entry ToEntry (ToIndex unused). One undoable change, wires and all (the source
	 * node's MoveEntryStatementToNode or MoveEntryToNode). False, with why, if it's refused.
	 */
	TFunction<bool(UEdGraphNode* ToNode, int32 ToEntry, int32 ToIndex, FString& OutError)> MoveToNode;

	/**
	 * Set by the row it's over, for its CanDrop and OnDrop: whether that row is in the node it came from. Places in
	 * another node are new places (Entry and Index count in that node).
	 */
	mutable bool bOverSourceNode = true;

	/** Where it is now: dropping it there changes nothing. */
	FBangoYapDropPlace GetSourcePlace() const;

	static TSharedRef<FBangoYapRowDragOp> New(EKind InKind, int32 InEntry, int32 InIndex, const TSharedPtr<SGraphNode>& InNode, const FText& InLabel,
		const TSharedPtr<SWidget>& InVisual = nullptr);

	virtual TSharedPtr<SWidget> GetDefaultDecorator() const override;
	/** The drag ended (dropped somewhere, or let go of where nothing takes it): the row comes back. */
	virtual void OnDrop(bool bDropWasHandled, const FPointerEvent& MouseEvent) override;
};

/**
 * A row that can be dragged (from any part of it that doesn't take the click itself, or its grab handle) and dropped
 * on. While a drag of its node's rows is going:
 * - the dragged row is a drop gap in its place (dropping there changes nothing);
 * - every other place it could go shows a drop gap (each row shows the one above it, and the last row of a list the
 *   one below it too, so a place between two rows shows once);
 * - the place the pointer picks (the top or bottom half of the row it's over) has its gap brighter. Nothing moves.
 * A click on it selects the node.
 */
class SBangoYapDragRow : public SCompoundWidget
{
public:
	/** Moves the dragged row into another node (see FBangoYapRowDragOp::MoveToNode). */
	using FMoveToNode = TFunction<bool(UEdGraphNode* ToNode, int32 ToEntry, int32 ToIndex, FString& OutError)>;
	/** Whether a drag can be dropped above (or below) this row. */
	using FCanDrop = TFunction<bool(const FBangoYapRowDragOp& Op, bool bAbove)>;
	/** It's dropped: above this row (its top half) or below it. */
	using FOnDrop = TFunction<void(const FBangoYapRowDragOp& Op, bool bAbove)>;
	/** Makes the copy of the row shown under the pointer while it's dragged. */
	using FMakeVisual = TFunction<TSharedRef<SWidget>()>;

	SLATE_BEGIN_ARGS(SBangoYapDragRow)
		: _bCanDrag(true)
		, _Kind(FBangoYapRowDragOp::EKind::Statement)
		, _Entry(0)
		, _Index(0)
		, _StatementCount(0)
		, _bGapAbove(false)
		, _bCanLeaveNode(false)
	{}
		SLATE_DEFAULT_SLOT(FArguments, Content)
		/** Whether this row can be dragged (the default entry can't). */
		SLATE_ARGUMENT(bool, bCanDrag)
		SLATE_ARGUMENT(FBangoYapRowDragOp::EKind, Kind)
		SLATE_ARGUMENT(int32, Entry)
		SLATE_ARGUMENT(int32, Index)
		/** An entry's row: how many lines it holds (a line dropped on its bottom half goes after them). */
		SLATE_ARGUMENT(int32, StatementCount)
		SLATE_ARGUMENT(FText, DragLabel)
		SLATE_ARGUMENT(FCanDrop, CanDrop)
		SLATE_ARGUMENT(FOnDrop, OnDrop)
		SLATE_ARGUMENT(FMakeVisual, MakeDragVisual)
		/**
		 * It has a gap row above it too (the first of a list whose top has no gap row of its own: the first entry).
		 * Every row has one below it: the place after it (and before the next).
		 */
		SLATE_ARGUMENT(bool, bGapAbove)
		/** Which places it shows gaps for (default: wherever CanDrop takes it). */
		SLATE_ARGUMENT(FCanDrop, ShowsDropPlace)
		/** The command of the node it's in (Speech, Prompt): a drag from another node of the same command may come here, if it can leave its node. */
		SLATE_ARGUMENT(FString, NodeCommand)
		/** Whether this row, dragged, can go into another node of its command. */
		SLATE_ARGUMENT(bool, bCanLeaveNode)
		/** Moves this row into another node (unbound: it can't leave its node). */
		SLATE_ARGUMENT(FMoveToNode, MoveToNode)
		/** Drawn in the gap row below it (RowGapSpace tall, over its drop gap): a statement's insert here. */
		SLATE_ARGUMENT(TSharedPtr<SWidget>, GapBelow)
		/**
		 * Called as a right-click goes down on this row (or anything in it), before the node's menu opens, without
		 * taking the click: an entry's or a line's row tells the node what the menu is for (SetMenuTarget).
		 */
		SLATE_ARGUMENT(TFunction<void()>, OnRightClick)
		/** Removes this row: while it's dragged, a trash shows at its left, and dropping it there calls this (unbound: no trash). */
		SLATE_ARGUMENT(TFunction<void()>, OnTrash)
	SLATE_END_ARGS()

	void Construct(const FArguments& InArgs);

	/** A drop gap's height (drawn in the middle of its space, RowGapSpace). */
	static constexpr float DropGapHeight = 4.0f;
	/**
	 * The space kept above every row (and below the last of a list), drag or not: where its drop gap is drawn while a
	 * drag is going. Kept always, so nothing moves when a drag begins.
	 */
	static constexpr float RowGapSpace = 8.0f;

	/** Whether it's being dragged (its place, its own height, is a drop gap). */
	void SetDragging(bool bInDragging) { bDragging = bInDragging; }

	/**
	 * A drop gap that stands for Place, put anywhere in a row (an empty entry's, under its condition row, where its
	 * first line would go): its space (RowGapSpace) kept always; drawn while a drag of kind ForKind from Owner's node is
	 * going, brighter while Place is the place picked. It takes no drops itself: the row it's in picks Place for the
	 * pointer over it.
	 */
	static TSharedRef<SWidget> MakePlaceGap(const TWeakPtr<SWidget>& Owner, const FBangoYapDropPlace& Place, FBangoYapRowDragOp::EKind ForKind, const FString& NodeCommand);

	/** Whether Place is where Op's row is already (dropping there changes nothing): its gap isn't shown. */
	static bool IsSourcePlace(const FBangoYapRowDragOp& Op, const FBangoYapDropPlace& Place);

	/** Whether Op can come to a row of NodeCommand's node Node: from that node, or from another of its command if it can leave its own. */
	static bool CanComeTo(const FBangoYapRowDragOp& Op, const TSharedPtr<SGraphNode>& Node, const FString& NodeCommand);

	/** No place is picked any more (the drag ended). */
	static void ClearDropPlace() { PickedPlace = FBangoYapDropPlace(); }

	/** The trash shown beside a dragged row: its size, and the room between it and the row's left. */
	static constexpr float TrashSize = 32.0f;
	static constexpr float TrashGap = 40.0f;

	/** A grab handle's width (Icons.DragHandle, 16 px). */
	static constexpr float GripWidth = 14.0f;

	/**
	 * A grab handle for a row, to go in its controls outside the node: shown while the node Owner is in is selected
	 * (it keeps its room otherwise). It takes no clicks itself, so pressing it starts the row's drag; the pointer is a
	 * grabbing hand over it. bFullHeight: a dark bar as tall and wide as its slot (put it in a slot that fills the
	 * height, in a box the controls' button size wide), the grip in its middle; otherwise just the grip.
	 * Middle (a full-height bar's only): a widget on the bar's middle (MiddleSize tall), a grip in each of the
	 * thirds above and below it, which still start the drag. Middle is shown whenever the grab handle's holder is
	 * (not only while the node is selected), and takes its own clicks.
	 */
	static TSharedRef<SWidget> MakeGrip(const TWeakPtr<SWidget>& Owner, const FText& ToolTipText, bool bFullHeight = false,
		const TSharedPtr<SWidget>& Middle = nullptr, float MiddleSize = 16.0f);

	virtual FReply OnPreviewMouseButtonDown(const FGeometry& MyGeometry, const FPointerEvent& MouseEvent) override;
	virtual FReply OnMouseButtonDown(const FGeometry& MyGeometry, const FPointerEvent& MouseEvent) override;
	virtual FReply OnDragDetected(const FGeometry& MyGeometry, const FPointerEvent& MouseEvent) override;
	virtual FReply OnDragOver(const FGeometry& MyGeometry, const FDragDropEvent& DragDropEvent) override;
	virtual void OnDragLeave(const FDragDropEvent& DragDropEvent) override;
	virtual FReply OnDrop(const FGeometry& MyGeometry, const FDragDropEvent& DragDropEvent) override;

private:
	/** The place above (or below) this row, for this drag. */
	FBangoYapDropPlace GetPlace(const FBangoYapRowDragOp& Op, bool bAbove) const;
	/** The drag going on now, if it's one of this node's rows (for drawing: Slate ends the drag before it sends the drop, so the drop's own handlers use the event's drag, with IsThisNodes). */
	TSharedPtr<FBangoYapRowDragOp> GetActiveDrag() const;
	/** The event's drag, if it's one of this node's rows. */
	TSharedPtr<FBangoYapRowDragOp> GetEventDrag(const FDragDropEvent& DragDropEvent) const;
	/** Whether Op may come to this row (from its node, or another of its command if it can leave its own); sets Op.bOverSourceNode. */
	bool IsThisNodes(const FBangoYapRowDragOp& Op) const;
	/** Whether a gap shows above (or below) it now (for Op). */
	bool ShowsGap(bool bAbove) const;
	bool ShowsGapFor(const FBangoYapRowDragOp& Op, bool bAbove) const;
	/** Whether this row stops a drag over it going on to the row around it: a row stops drags of its own kind (a line's row every line drag), even where it takes none, so a line next to the dragged one doesn't hand it to its entry. */
	bool StopsDrag(const FDragDropEvent& DragDropEvent) const;
	/** Whether a drop above (or below) it, under the pointer, picks a place: its own (it's the dragged row), or one it takes. */
	bool PickPlace(const FGeometry& MyGeometry, const FDragDropEvent& DragDropEvent, FBangoYapDropPlace& OutPlace, bool& bOutAbove) const;
	/** A drop gap in its kept space (RowGapSpace): drawn while IsShown, brighter while GetGapPlace is the place picked. */
	static TSharedRef<SWidget> MakeDropGap(TFunction<bool()> IsShown, TFunction<FBangoYapDropPlace()> GetGapPlace);
	/** A gap row: its drop gap, with Content (if any) over it. */
	static TSharedRef<SWidget> MakeGapRow(TSharedRef<SWidget> DropGap, const TSharedPtr<SWidget>& Content);
	/** The drop gap itself: Height tall (0: as tall as its slot, filling the dragged row's place); hidden, but keeping its size, while not shown. */
	static TSharedRef<SWidget> MakeDropGapFill(TFunction<bool()> IsShown, TFunction<FBangoYapDropPlace()> GetGapPlace, float Height = 0.0f);

	bool bCanDrag = true;
	FBangoYapRowDragOp::EKind Kind = FBangoYapRowDragOp::EKind::Statement;
	int32 Entry = 0;
	int32 Index = 0;
	int32 StatementCount = 0;
	FText DragLabel;
	FCanDrop CanDrop;
	FOnDrop OnDropped;
	FMakeVisual MakeDragVisual;
	bool bGapAbove = false;
	FCanDrop ShowsDropPlace;
	FString NodeCommand;
	bool bCanLeaveNode = false;
	FMoveToNode MoveToNode;
	TFunction<void()> OnTrash;
	TFunction<void()> OnRightClick;

	/** While it's dragged. */
	bool bDragging = false;

	/** The place the pointer picks now (its gap is brighter); unset when it's over no place. */
	static FBangoYapDropPlace PickedPlace;
};
