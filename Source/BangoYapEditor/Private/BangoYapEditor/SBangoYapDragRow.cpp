#include "SBangoYapDragRow.h"

#include "BangoYapEditorStyle.h"
#include "BangoYapGraphNodeAccess.h"
#include "Framework/Application/SlateApplication.h"
#include "Rendering/DrawElements.h"
#include "SGraphNode.h"
#include "SGraphPanel.h"
#include "Widgets/Layout/SDPIScaler.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/SNullWidget.h"
#include "Widgets/SOverlay.h"
#include "Styling/AppStyle.h"
#include "Styling/CoreStyle.h"
#include "Widgets/Images/SImage.h"
#include "Widgets/Layout/SBorder.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/Text/STextBlock.h"

FBangoYapDropPlace SBangoYapDragRow::PickedPlace;

namespace BangoYapDragRowPrivate
{
	/** The row whose half the pointer's over picked PickedPlace (so leaving it unpicks it). */
	static TWeakPtr<SBangoYapDragRow> Picker;

	/**
	 * The trash beside a dragged row: dropping that row on it removes it (OnTrash). It takes only its own row's drag;
	 * over it, no place is picked (no gap lights), and it goes red.
	 */
	class SBangoYapTrashTarget : public SCompoundWidget
	{
	public:
		SLATE_BEGIN_ARGS(SBangoYapTrashTarget) {}
			SLATE_ARGUMENT(TWeakPtr<SBangoYapDragRow>, Row)
			SLATE_ARGUMENT(TFunction<void()>, OnTrash)
		SLATE_END_ARGS()

		void Construct(const FArguments& InArgs)
		{
			Row = InArgs._Row;
			OnTrash = InArgs._OnTrash;
			ChildSlot
			[
				SNew(SBox)
				.WidthOverride(SBangoYapDragRow::TrashSize)
				.HeightOverride(SBangoYapDragRow::TrashSize)
				.ToolTipText(NSLOCTEXT("BangoYapDragRow", "Trash", "Drop here to remove it"))
				[
					SNew(SBorder)
					.BorderImage(FBangoYapEditorStyle::GetBrush(FBangoYapEditorStyle::Box_SolidWhite_Rounded))
					.BorderBackgroundColor_Lambda([this]() { return FSlateColor(bOver ? BangoYapColor::Red : BangoYapColor::DarkGray); })
					.HAlign(HAlign_Center)
					.VAlign(VAlign_Center)
					.Padding(0)
					[
						SNew(SImage)
						.Image(FAppStyle::GetBrush("Icons.Delete"))
						.DesiredSizeOverride(FVector2D(20, 20))
						.ColorAndOpacity_Lambda([this]() { return FSlateColor(bOver ? FLinearColor::White : BangoYapColor::LightGray); })
					]
				]
			];
		}

		virtual void OnDragEnter(const FGeometry& MyGeometry, const FDragDropEvent& DragDropEvent) override
		{
			bOver = IsOwnRows(DragDropEvent);
		}

		virtual void OnDragLeave(const FDragDropEvent& DragDropEvent) override
		{
			bOver = false;
		}

		virtual FReply OnDragOver(const FGeometry& MyGeometry, const FDragDropEvent& DragDropEvent) override
		{
			if (!IsOwnRows(DragDropEvent))
			{
				return FReply::Unhandled();
			}
			bOver = true;
			SBangoYapDragRow::ClearDropPlace();
			Picker.Reset();
			return FReply::Handled();
		}

		virtual FReply OnDrop(const FGeometry& MyGeometry, const FDragDropEvent& DragDropEvent) override
		{
			bOver = false;
			if (!IsOwnRows(DragDropEvent))
			{
				return FReply::Unhandled();
			}
			SBangoYapDragRow::ClearDropPlace();
			Picker.Reset();
			// Kept alive while the node is drawn again (the row, and this, go).
			const TSharedRef<SWidget> Self = AsShared();
			if (OnTrash)
			{
				OnTrash();
			}
			return FReply::Handled();
		}

	private:
		/** Whether the event's drag is of this trash's row. */
		bool IsOwnRows(const FDragDropEvent& DragDropEvent) const
		{
			const TSharedPtr<FBangoYapRowDragOp> Op = DragDropEvent.GetOperationAs<FBangoYapRowDragOp>();
			return Op.IsValid() && Row.IsValid() && Op->Source.Pin() == Row.Pin();
		}

		TWeakPtr<SBangoYapDragRow> Row;
		TFunction<void()> OnTrash;
		bool bOver = false;
	};
}

FBangoYapDropPlace FBangoYapRowDragOp::GetSourcePlace() const
{
	FBangoYapDropPlace Place;
	Place.Kind = (uint8)Kind;
	Place.Entry = Entry;
	Place.Index = Kind == EKind::Statement ? Index : 0;
	Place.Node = Node.Pin().Get();
	return Place;
}

TSharedRef<FBangoYapRowDragOp> FBangoYapRowDragOp::New(EKind InKind, int32 InEntry, int32 InIndex, const TSharedPtr<SGraphNode>& InNode, const FText& InLabel,
	const TSharedPtr<SWidget>& InVisual)
{
	TSharedRef<FBangoYapRowDragOp> Op = MakeShared<FBangoYapRowDragOp>();
	Op->Kind = InKind;
	Op->Entry = InEntry;
	Op->Index = InIndex;
	Op->Node = InNode;
	Op->Label = InLabel;
	Op->Visual = InVisual;
	if (InNode.IsValid())
	{
		if (const TSharedPtr<SGraphPanel> Panel = InNode->GetOwnerPanel())
		{
			Op->Zoom = Panel->GetZoomAmount();
		}
	}
	// A closed hand while it's dragged (an open one over the grab handles).
	Op->MouseCursor = EMouseCursor::GrabHandClosed;
	Op->Construct();
	return Op;
}

void FBangoYapRowDragOp::OnDrop(bool bDropWasHandled, const FPointerEvent& MouseEvent)
{
	if (const TSharedPtr<SBangoYapDragRow> Row = Source.Pin())
	{
		Row->SetDragging(false);
	}
	SBangoYapDragRow::ClearDropPlace();
	FDragDropOperation::OnDrop(bDropWasHandled, MouseEvent);
}

TSharedPtr<SWidget> FBangoYapRowDragOp::GetDefaultDecorator() const
{
	const TSharedRef<SWidget> LabelWidget = SNew(SBorder)
		.BorderImage(FAppStyle::GetBrush("Graph.ConnectorFeedback.Border"))
		.Padding(FMargin(6, 3))
		[
			SNew(STextBlock)
			.Text(Label)
			.Font(FCoreStyle::GetDefaultFontStyle("Regular", 9))
		];
	if (!Visual.IsValid())
	{
		return LabelWidget;
	}

	// The row's copy, at the graph's zoom, half see-through.
	return SNew(SDPIScaler)
		.DPIScale(Zoom)
		[
			SNew(SBorder)
			.BorderImage(FAppStyle::GetBrush("Graph.Node.Body"))
			.Padding(4)
			.RenderOpacity(0.7f)
			[
				Visual.ToSharedRef()
			]
		];
}

TSharedRef<SWidget> SBangoYapDragRow::MakeGrip(const TWeakPtr<SWidget>& Owner, const FText& ToolTipText, bool bFullHeight,
	const TSharedPtr<SWidget>& Middle, float MiddleSize)
{
	const auto MakeGripImage = []()
	{
		return SNew(SImage)
			.Image(FAppStyle::GetBrush("Icons.DragHandle"))
			.DesiredSizeOverride(FVector2D(16, 16))
			.ColorAndOpacity(BangoYapColor::LightGray);
	};
	const bool bHasMiddle = bFullHeight && Middle.IsValid();

	TSharedRef<SWidget> Grip = MakeGripImage();
	if (bHasMiddle)
	{
		// A grip in the middle of the top third and of the bottom third; the middle (Middle's room) left to it.
		Grip = SNew(SVerticalBox)
			+ SVerticalBox::Slot()
			.FillHeight(1.0f)
			.HAlign(HAlign_Center)
			.VAlign(VAlign_Center)
			[
				MakeGripImage()
			]
			+ SVerticalBox::Slot()
			.AutoHeight()
			[
				SNew(SBox)
				.HeightOverride(MiddleSize)
			]
			+ SVerticalBox::Slot()
			.FillHeight(1.0f)
			.HAlign(HAlign_Center)
			.VAlign(VAlign_Center)
			[
				MakeGripImage()
			];
	}
	if (bFullHeight)
	{
		// A bar the controls' height, in their dark grey (Yap's control buttons'), the grip (or grips) on it.
		Grip = SNew(SBorder)
			.BorderImage(FBangoYapEditorStyle::GetBrush(FBangoYapEditorStyle::Box_SolidWhite_Rounded))
			.BorderBackgroundColor(BangoYapColor::DarkGray)
			.HAlign(bHasMiddle ? HAlign_Fill : HAlign_Center)
			.VAlign(bHasMiddle ? VAlign_Fill : VAlign_Center)
			.Padding(0)
			[
				Grip
			];
	}

	// A full-height bar is as wide as its slot (the controls' button size); just the grip is GripWidth.
	const TSharedRef<SWidget> Handle = SNew(SBox)
		.WidthOverride(bFullHeight ? FOptionalSize() : FOptionalSize(GripWidth))
		.HAlign(bFullHeight ? HAlign_Fill : HAlign_Center)
		.VAlign(bFullHeight ? VAlign_Fill : VAlign_Center)
		.Cursor(EMouseCursor::GrabHand)
		.ToolTipText(ToolTipText)
		.Visibility_Lambda([Owner]()
		{
			const TSharedPtr<SWidget> Pinned = Owner.Pin();
			return Pinned.IsValid() && BangoYapGraphNodeAccess::IsOwningNodeSelected(Pinned) ? EVisibility::Visible : EVisibility::Hidden;
		})
		[
			Grip
		];
	if (!bHasMiddle)
	{
		return Handle;
	}
	// Middle over the bar's middle.
	return SNew(SOverlay)
		+ SOverlay::Slot()
		[
			Handle
		]
		+ SOverlay::Slot()
		.HAlign(HAlign_Center)
		.VAlign(VAlign_Center)
		[
			SNew(SBox)
			.HeightOverride(MiddleSize)
			.Cursor(EMouseCursor::Default)
			[
				Middle.ToSharedRef()
			]
		];
}

void SBangoYapDragRow::Construct(const FArguments& InArgs)
{
	bCanDrag = InArgs._bCanDrag;
	Kind = InArgs._Kind;
	Entry = InArgs._Entry;
	Index = InArgs._Index;
	StatementCount = InArgs._StatementCount;
	DragLabel = InArgs._DragLabel;
	CanDrop = InArgs._CanDrop;
	OnDropped = InArgs._OnDrop;
	MakeDragVisual = InArgs._MakeDragVisual;
	bGapAbove = InArgs._bGapAbove;
	ShowsDropPlace = InArgs._ShowsDropPlace;
	NodeCommand = InArgs._NodeCommand;
	bCanLeaveNode = InArgs._bCanLeaveNode;
	MoveToNode = InArgs._MoveToNode;
	OnTrash = InArgs._OnTrash;
	OnRightClick = InArgs._OnRightClick;

	const auto PlaceAbove = [this]() { const TSharedPtr<FBangoYapRowDragOp> Op = GetActiveDrag(); return Op.IsValid() ? GetPlace(*Op, true) : FBangoYapDropPlace(); };
	const auto PlaceBelow = [this]() { const TSharedPtr<FBangoYapRowDragOp> Op = GetActiveDrag(); return Op.IsValid() ? GetPlace(*Op, false) : FBangoYapDropPlace(); };
	const auto SourcePlace = [this]() { const TSharedPtr<FBangoYapRowDragOp> Op = GetActiveDrag(); return Op.IsValid() ? Op->GetSourcePlace() : FBangoYapDropPlace(); };

	// The space above (the first entry only), the row, and the space below it (each a gap row: its drop gap drawn
	// while a drag is going). While it's dragged, the row is hidden but keeps its size, and a drop gap fills it
	// (dropping there changes nothing).
	TSharedRef<SVerticalBox> Box = SNew(SVerticalBox);
	if (bGapAbove)
	{
		Box->AddSlot()
		.AutoHeight()
		[
			MakeDropGap([this]() { return ShowsGap(true); }, PlaceAbove)
		];
	}
	Box->AddSlot()
	.AutoHeight()
	[
		SNew(SOverlay)
		+ SOverlay::Slot()
		[
			SNew(SBox)
			.Visibility_Lambda([this]() { return bDragging ? EVisibility::Hidden : EVisibility::Visible; })
			[
				InArgs._Content.Widget
			]
		]
		+ SOverlay::Slot()
		[
			MakeDropGapFill([this]() { return bDragging; }, SourcePlace)
		]
		// While it's dragged, the trash, outside the node at its left (TrashGap from the row): dropping it there removes it.
		+ SOverlay::Slot()
		.HAlign(HAlign_Left)
		.VAlign(VAlign_Center)
		.Padding(-(TrashGap + TrashSize), 0, 0, 0)
		[
			OnTrash
				? StaticCastSharedRef<SWidget>(SNew(SBox)
					.Visibility_Lambda([this]() { return bDragging ? EVisibility::Visible : EVisibility::Collapsed; })
					[
						SNew(BangoYapDragRowPrivate::SBangoYapTrashTarget)
						.Row(SharedThis(this))
						.OnTrash(OnTrash)
					])
				: SNullWidget::NullWidget
		]
	];
	Box->AddSlot()
	.AutoHeight()
	[
		MakeGapRow(MakeDropGap([this]() { return ShowsGap(false); }, PlaceBelow), InArgs._GapBelow)
	];
	ChildSlot
	[
		Box
	];
}

TSharedRef<SWidget> SBangoYapDragRow::MakeGapRow(TSharedRef<SWidget> DropGap, const TSharedPtr<SWidget>& Content)
{
	if (!Content.IsValid())
	{
		return DropGap;
	}
	return SNew(SOverlay)
		+ SOverlay::Slot()
		[
			DropGap
		]
		+ SOverlay::Slot()
		[
			Content.ToSharedRef()
		];
}

TSharedRef<SWidget> SBangoYapDragRow::MakeDropGap(TFunction<bool()> IsShown, TFunction<FBangoYapDropPlace()> GetGapPlace)
{
	// Its space always kept; the gap drawn in its middle while it's shown.
	return SNew(SBox)
		.HeightOverride(RowGapSpace)
		.VAlign(VAlign_Center)
		.Visibility(EVisibility::HitTestInvisible)
		[
			MakeDropGapFill(MoveTemp(IsShown), MoveTemp(GetGapPlace), DropGapHeight)
		];
}

TSharedRef<SWidget> SBangoYapDragRow::MakeDropGapFill(TFunction<bool()> IsShown, TFunction<FBangoYapDropPlace()> GetGapPlace, float Height)
{
	TSharedRef<SBorder> Fill = SNew(SBorder)
		.BorderImage(FBangoYapEditorStyle::GetBrush(FBangoYapEditorStyle::Box_SolidWhite_Rounded))
		.BorderBackgroundColor_Lambda([GetGapPlace]()
		{
			// Brighter where the pointer picks.
			const bool bPicked = PickedPlace.IsSet() && GetGapPlace() == PickedPlace;
			return FSlateColor(BangoYapColor::LightBlue.CopyWithNewOpacity(bPicked ? 0.95f : 0.35f));
		})
		.Padding(0)
		.Visibility_Lambda([IsShown]() { return IsShown() ? EVisibility::HitTestInvisible : EVisibility::Hidden; });
	if (Height > 0.0f)
	{
		Fill->SetContent(SNew(SBox).HeightOverride(Height));
	}
	return Fill;
}

bool SBangoYapDragRow::CanComeTo(const FBangoYapRowDragOp& Op, const TSharedPtr<SGraphNode>& Node, const FString& InNodeCommand)
{
	if (!Node.IsValid())
	{
		return false;
	}
	const TSharedPtr<SGraphNode> SourceNode = Op.Node.Pin();
	Op.bOverSourceNode = SourceNode == Node;
	return Op.bOverSourceNode || (Op.bCanLeaveNode && !InNodeCommand.IsEmpty() && Op.NodeCommand == InNodeCommand);
}

bool SBangoYapDragRow::IsSourcePlace(const FBangoYapRowDragOp& Op, const FBangoYapDropPlace& Place)
{
	// Right above the dragged row, or right below it: either way it stays where it is.
	const FBangoYapDropPlace Source = Op.GetSourcePlace();
	if (Place.Kind != Source.Kind || Place.Node != Source.Node || !Place.IsSet())
	{
		return false;
	}
	if (Op.Kind == FBangoYapRowDragOp::EKind::Statement)
	{
		return Place.Entry == Source.Entry && (Place.Index == Source.Index || Place.Index == Source.Index + 1);
	}
	return Place.Entry == Source.Entry || Place.Entry == Source.Entry + 1;
}

TSharedRef<SWidget> SBangoYapDragRow::MakePlaceGap(const TWeakPtr<SWidget>& Owner, const FBangoYapDropPlace& InPlace, FBangoYapRowDragOp::EKind ForKind, const FString& InNodeCommand)
{
	// The drag going on now, if it's of ForKind and may come to Owner's node.
	const auto IsShown = [Owner, ForKind, InNodeCommand, InPlace]()
	{
		if (!FSlateApplication::Get().IsDragDropping())
		{
			return false;
		}
		const TSharedPtr<FDragDropOperation> Dragging = FSlateApplication::Get().GetDragDroppingContent();
		if (!Dragging.IsValid() || !Dragging->IsOfType<FBangoYapRowDragOp>())
		{
			return false;
		}
		const TSharedPtr<FBangoYapRowDragOp> Op = StaticCastSharedPtr<FBangoYapRowDragOp>(Dragging);
		const TSharedPtr<SWidget> Pinned = Owner.Pin();
		const TSharedPtr<SGraphNode> Node = Pinned.IsValid() ? BangoYapGraphNodeAccess::FindOwningNode(Pinned) : nullptr;
		FBangoYapDropPlace Place = InPlace;
		Place.Node = Node.Get();
		return Op->Kind == ForKind && CanComeTo(*Op, Node, InNodeCommand) && !IsSourcePlace(*Op, Place);
	};
	// The place, in Owner's node.
	const auto GetGapPlace = [Owner, InPlace]()
	{
		FBangoYapDropPlace Place = InPlace;
		const TSharedPtr<SWidget> Pinned = Owner.Pin();
		Place.Node = Pinned.IsValid() ? BangoYapGraphNodeAccess::FindOwningNode(Pinned).Get() : nullptr;
		return Place;
	};

	return MakeDropGap(IsShown, GetGapPlace);
}

FBangoYapDropPlace SBangoYapDragRow::GetPlace(const FBangoYapRowDragOp& Op, bool bAbove) const
{
	FBangoYapDropPlace Place;
	Place.Kind = (uint8)Op.Kind;
	Place.Node = BangoYapGraphNodeAccess::FindOwningNode(SharedThis(this)).Get();
	if (Op.Kind == FBangoYapRowDragOp::EKind::Statement)
	{
		if (Kind == FBangoYapRowDragOp::EKind::Statement)
		{
			// Before this line, or after it.
			Place.Entry = Entry;
			Place.Index = bAbove ? Index : Index + 1;
		}
		else
		{
			// An entry's: first in it, or last.
			Place.Entry = Entry;
			Place.Index = bAbove ? 0 : StatementCount;
		}
	}
	else if (Kind == FBangoYapRowDragOp::EKind::Entry)
	{
		// Before this entry, or after it.
		Place.Entry = bAbove ? Entry : Entry + 1;
	}
	return Place; // a line's row has no place for an entry: unset
}

TSharedPtr<FBangoYapRowDragOp> SBangoYapDragRow::GetActiveDrag() const
{
	if (!FSlateApplication::Get().IsDragDropping())
	{
		return nullptr;
	}
	const TSharedPtr<FDragDropOperation> Dragging = FSlateApplication::Get().GetDragDroppingContent();
	if (!Dragging.IsValid() || !Dragging->IsOfType<FBangoYapRowDragOp>())
	{
		return nullptr;
	}
	const TSharedPtr<FBangoYapRowDragOp> Op = StaticCastSharedPtr<FBangoYapRowDragOp>(Dragging);
	return IsThisNodes(*Op) ? Op : nullptr;
}

TSharedPtr<FBangoYapRowDragOp> SBangoYapDragRow::GetEventDrag(const FDragDropEvent& DragDropEvent) const
{
	const TSharedPtr<FBangoYapRowDragOp> Op = DragDropEvent.GetOperationAs<FBangoYapRowDragOp>();
	return Op.IsValid() && IsThisNodes(*Op) ? Op : nullptr;
}

bool SBangoYapDragRow::IsThisNodes(const FBangoYapRowDragOp& Op) const
{
	return CanComeTo(Op, BangoYapGraphNodeAccess::FindOwningNode(SharedThis(this)), NodeCommand);
}

bool SBangoYapDragRow::ShowsGap(bool bAbove) const
{
	const TSharedPtr<FBangoYapRowDragOp> Op = GetActiveDrag();
	return Op.IsValid() && ShowsGapFor(*Op, bAbove);
}

bool SBangoYapDragRow::ShowsGapFor(const FBangoYapRowDragOp& Op, bool bAbove) const
{
	if (bDragging || (bAbove && !bGapAbove))
	{
		return false; // the dragged row shows its own gap (its fill); a row has a gap above only if it's the first entry
	}
	const FBangoYapDropPlace Place = GetPlace(Op, bAbove);
	if (!Place.IsSet() || IsSourcePlace(Op, Place))
	{
		return false;
	}
	const FCanDrop& Shows = ShowsDropPlace ? ShowsDropPlace : CanDrop;
	return Shows && Shows(Op, bAbove);
}

bool SBangoYapDragRow::PickPlace(const FGeometry& MyGeometry, const FDragDropEvent& DragDropEvent, FBangoYapDropPlace& OutPlace, bool& bOutAbove) const
{
	// The event's drag (during the drop, Slate has already ended it, so GetActiveDrag can't be used here).
	const TSharedPtr<FBangoYapRowDragOp> Op = GetEventDrag(DragDropEvent);
	if (!Op.IsValid())
	{
		return false; // not ours, or another node's
	}
	if (bDragging)
	{
		// Over the dragged row's own gap: where it is (dropping changes nothing).
		OutPlace = Op->GetSourcePlace();
		bOutAbove = true;
		return true;
	}
	if (!CanDrop)
	{
		return false;
	}
	// The top or bottom half of its content (the gaps it shows left out).
	const FVector2f Local = MyGeometry.AbsoluteToLocal(DragDropEvent.GetScreenSpacePosition());
	const float GapAbove = bGapAbove ? RowGapSpace : 0.0f;
	const float GapBelow = RowGapSpace;
	const float ContentHeight = MyGeometry.GetLocalSize().Y - GapAbove - GapBelow;
	bOutAbove = (Local.Y - GapAbove) < ContentHeight * 0.5f;
	if (!CanDrop(*Op, bOutAbove))
	{
		return false;
	}
	OutPlace = GetPlace(*Op, bOutAbove);
	return OutPlace.IsSet();
}

FReply SBangoYapDragRow::OnPreviewMouseButtonDown(const FGeometry& MyGeometry, const FPointerEvent& MouseEvent)
{
	// Seen on the way down, outermost first (the node clears its menu target, then an entry's row sets it, then a
	// line's row in it): the innermost row under the pointer is what's kept. A part taking the click doesn't hide it.
	if (MouseEvent.GetEffectingButton() == EKeys::RightMouseButton && OnRightClick)
	{
		OnRightClick();
	}
	return FReply::Unhandled();
}

FReply SBangoYapDragRow::OnMouseButtonDown(const FGeometry& MyGeometry, const FPointerEvent& MouseEvent)
{
	// Only clicks its parts didn't take reach here (buttons, text boxes take theirs). Taking it stops the graph from
	// dragging the node from a row: a row drags itself; the node is dragged by its title and header.
	if (bCanDrag && MouseEvent.GetEffectingButton() == EKeys::LeftMouseButton)
	{
		BangoYapGraphNodeAccess::SelectOwningNode(SharedThis(this));
		return FReply::Handled().DetectDrag(SharedThis(this), EKeys::LeftMouseButton);
	}
	return FReply::Unhandled();
}

FReply SBangoYapDragRow::OnDragDetected(const FGeometry& MyGeometry, const FPointerEvent& MouseEvent)
{
	if (!bCanDrag)
	{
		return FReply::Unhandled();
	}
	const TSharedPtr<SGraphNode> Node = BangoYapGraphNodeAccess::FindOwningNode(SharedThis(this));
	const TSharedPtr<SWidget> Visual = MakeDragVisual ? TSharedPtr<SWidget>(MakeDragVisual()) : nullptr;
	const TSharedRef<FBangoYapRowDragOp> Op = FBangoYapRowDragOp::New(Kind, Entry, Index, Node, DragLabel, Visual);
	Op->Source = SharedThis(this);
	Op->NodeCommand = NodeCommand;
	Op->bCanLeaveNode = bCanLeaveNode && (bool)MoveToNode;
	Op->MoveToNode = MoveToNode;
	bDragging = true;
	return FReply::Handled().BeginDragDrop(Op);
}

bool SBangoYapDragRow::StopsDrag(const FDragDropEvent& DragDropEvent) const
{
	const TSharedPtr<FBangoYapRowDragOp> Op = GetEventDrag(DragDropEvent);
	return Op.IsValid() && Op->Kind == Kind;
}

FReply SBangoYapDragRow::OnDragOver(const FGeometry& MyGeometry, const FDragDropEvent& DragDropEvent)
{
	using namespace BangoYapDragRowPrivate;

	FBangoYapDropPlace Place;
	bool bAbove = false;
	if (PickPlace(MyGeometry, DragDropEvent, Place, bAbove))
	{
		PickedPlace = Place;
		Picker = SharedThis(this);
		return FReply::Handled();
	}
	// A row of the dragged one's kind: nothing's picked here, and it goes no further.
	if (StopsDrag(DragDropEvent))
	{
		ClearDropPlace();
		Picker.Reset();
		return FReply::Handled();
	}
	// Not here: the entry around it may take it (innermost first); if nothing does, nothing's picked.
	if (Picker.Pin().Get() == this)
	{
		ClearDropPlace();
		Picker.Reset();
	}
	return FReply::Unhandled();
}

void SBangoYapDragRow::OnDragLeave(const FDragDropEvent& DragDropEvent)
{
	using namespace BangoYapDragRowPrivate;

	if (Picker.Pin().Get() == this)
	{
		ClearDropPlace();
		Picker.Reset();
	}
}

FReply SBangoYapDragRow::OnDrop(const FGeometry& MyGeometry, const FDragDropEvent& DragDropEvent)
{
	FBangoYapDropPlace Place;
	bool bAbove = false;
	const bool bPicked = PickPlace(MyGeometry, DragDropEvent, Place, bAbove);
	ClearDropPlace();
	BangoYapDragRowPrivate::Picker.Reset();
	if (!bPicked)
	{
		// A row of the dragged one's kind takes the drop as nothing, so it doesn't go on to the entry around it.
		return StopsDrag(DragDropEvent) ? FReply::Handled() : FReply::Unhandled();
	}
	const TSharedPtr<FBangoYapRowDragOp> Op = GetEventDrag(DragDropEvent);
	if (!Op.IsValid() || bDragging || Place == Op->GetSourcePlace() || !OnDropped)
	{
		return FReply::Handled(); // where it is already: nothing changes
	}
	// Kept alive while the node is drawn again.
	const TSharedRef<SWidget> Self = AsShared();
	OnDropped(*Op, bAbove);
	return FReply::Handled();
}
