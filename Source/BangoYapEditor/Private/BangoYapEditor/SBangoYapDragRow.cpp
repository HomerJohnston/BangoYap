#include "SBangoYapDragRow.h"

#include "BangoYapEditorStyle.h"
#include "BangoYapGraphNodeAccess.h"
#include "Framework/Application/SlateApplication.h"
#include "Rendering/DrawElements.h"
#include "SGraphNode.h"
#include "SGraphPanel.h"
#include "Widgets/Layout/SDPIScaler.h"
#include "Widgets/SBoxPanel.h"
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
}

FBangoYapDropPlace FBangoYapRowDragOp::GetSourcePlace() const
{
	FBangoYapDropPlace Place;
	Place.Kind = (uint8)Kind;
	Place.Entry = Entry;
	Place.Index = Kind == EKind::Statement ? Index : 0;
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

TSharedRef<SWidget> SBangoYapDragRow::MakeGrip(const TWeakPtr<SWidget>& Owner, const FText& ToolTipText, bool bFullHeight)
{
	TSharedRef<SWidget> Grip = SNew(SImage)
		.Image(FAppStyle::GetBrush("Icons.DragHandle"))
		.DesiredSizeOverride(FVector2D(16, 16))
		.ColorAndOpacity(BangoYapColor::LightGray);

	if (bFullHeight)
	{
		// A bar the controls' height, in their dark grey (Yap's control buttons'), the grip in its middle.
		Grip = SNew(SBorder)
			.BorderImage(FBangoYapEditorStyle::GetBrush(FBangoYapEditorStyle::Box_SolidWhite_Rounded))
			.BorderBackgroundColor(BangoYapColor::DarkGray)
			.HAlign(HAlign_Center)
			.VAlign(VAlign_Center)
			.Padding(0)
			[
				Grip
			];
	}

	return SNew(SBox)
		.WidthOverride(GripWidth)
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
	bLastInList = InArgs._bLastInList;
	ShowsDropPlace = InArgs._ShowsDropPlace;

	const auto PlaceAbove = [this]() { const TSharedPtr<FBangoYapRowDragOp> Op = GetActiveDrag(); return Op.IsValid() ? GetPlace(*Op, true) : FBangoYapDropPlace(); };
	const auto PlaceBelow = [this]() { const TSharedPtr<FBangoYapRowDragOp> Op = GetActiveDrag(); return Op.IsValid() ? GetPlace(*Op, false) : FBangoYapDropPlace(); };
	const auto SourcePlace = [this]() { const TSharedPtr<FBangoYapRowDragOp> Op = GetActiveDrag(); return Op.IsValid() ? Op->GetSourcePlace() : FBangoYapDropPlace(); };

	// The gap above, the row (a gap in its place while it's dragged), the gap below.
	ChildSlot
	[
		SNew(SVerticalBox)
		+ SVerticalBox::Slot()
		.AutoHeight()
		[
			MakeDropGap([this]() { return ShowsGap(true); }, PlaceAbove)
		]
		+ SVerticalBox::Slot()
		.AutoHeight()
		[
			SNew(SBox)
			.Visibility_Lambda([this]() { return bDragging ? EVisibility::Collapsed : EVisibility::Visible; })
			[
				InArgs._Content.Widget
			]
		]
		+ SVerticalBox::Slot()
		.AutoHeight()
		[
			MakeDropGap([this]() { return bDragging; }, SourcePlace)
		]
		+ SVerticalBox::Slot()
		.AutoHeight()
		[
			MakeDropGap([this]() { return ShowsGap(false); }, PlaceBelow)
		]
	];
}

TSharedRef<SWidget> SBangoYapDragRow::MakeDropGap(TFunction<bool()> IsShown, TFunction<FBangoYapDropPlace()> GetGapPlace)
{
	return SNew(SBorder)
		.BorderImage(FBangoYapEditorStyle::GetBrush(FBangoYapEditorStyle::Box_SolidWhite_Rounded))
		.BorderBackgroundColor_Lambda([GetGapPlace]()
		{
			// Brighter where the pointer picks.
			const bool bPicked = PickedPlace.IsSet() && GetGapPlace() == PickedPlace;
			return FSlateColor(BangoYapColor::LightBlue.CopyWithNewOpacity(bPicked ? 0.95f : 0.35f));
		})
		.Padding(0)
		.Visibility_Lambda([IsShown]() { return IsShown() ? EVisibility::HitTestInvisible : EVisibility::Collapsed; })
		[
			SNew(SBox)
			.HeightOverride(DropGapHeight)
		];
}

FBangoYapDropPlace SBangoYapDragRow::GetPlace(const FBangoYapRowDragOp& Op, bool bAbove) const
{
	FBangoYapDropPlace Place;
	Place.Kind = (uint8)Op.Kind;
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
	const TSharedPtr<SGraphNode> Node = BangoYapGraphNodeAccess::FindOwningNode(SharedThis(this));
	return Node.IsValid() && Op.Node.Pin() == Node;
}

bool SBangoYapDragRow::ShowsGap(bool bAbove) const
{
	const TSharedPtr<FBangoYapRowDragOp> Op = GetActiveDrag();
	return Op.IsValid() && ShowsGapFor(*Op, bAbove);
}

bool SBangoYapDragRow::ShowsGapFor(const FBangoYapRowDragOp& Op, bool bAbove) const
{
	if (bDragging || (!bAbove && !bLastInList))
	{
		return false; // the dragged row shows its own gap; the place below a row is the next row's above
	}
	if (!GetPlace(Op, bAbove).IsSet())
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
	const float GapAbove = ShowsGapFor(*Op, true) ? DropGapHeight : 0.0f;
	const float GapBelow = ShowsGapFor(*Op, false) ? DropGapHeight : 0.0f;
	const float ContentHeight = MyGeometry.GetLocalSize().Y - GapAbove - GapBelow;
	bOutAbove = (Local.Y - GapAbove) < ContentHeight * 0.5f;
	if (!CanDrop(*Op, bOutAbove))
	{
		return false;
	}
	OutPlace = GetPlace(*Op, bOutAbove);
	return OutPlace.IsSet();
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
