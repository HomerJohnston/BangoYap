#include "BangoYapGraphNodeAccess.h"

#include "EdGraph/EdGraphNode.h"
#include "SGraphNode.h"
#include "SGraphPanel.h"
#include "Widgets/SWidget.h"

namespace BangoYapGraphNodeAccessPrivate
{
	/** SGraphNode and the graph editor's node widgets made from it (Bango's is SBangoGraphNode). */
	bool IsGraphNodeWidget(const SWidget& Widget)
	{
		static const FName BangoGraphNodeType(TEXT("SBangoGraphNode"));
		static const FName GraphNodeType(TEXT("SGraphNode"));
		const FName Type = Widget.GetType();
		return Type == BangoGraphNodeType || Type == GraphNodeType;
	}
}

TSharedPtr<SGraphNode> BangoYapGraphNodeAccess::FindOwningNode(const TSharedPtr<const SWidget>& Widget)
{
	for (TSharedPtr<const SWidget> Current = Widget; Current.IsValid(); Current = Current->GetParentWidget())
	{
		if (BangoYapGraphNodeAccessPrivate::IsGraphNodeWidget(*Current))
		{
			return StaticCastSharedPtr<SGraphNode>(ConstCastSharedPtr<SWidget>(Current));
		}
	}
	return nullptr;
}

bool BangoYapGraphNodeAccess::IsOwningNodeSelected(const TSharedPtr<const SWidget>& Widget)
{
	const TSharedPtr<SGraphNode> Node = FindOwningNode(Widget);
	if (!Node.IsValid())
	{
		return false;
	}
	const TSharedPtr<SGraphPanel> Panel = Node->GetOwnerPanel();
	UEdGraphNode* GraphNode = Node->GetNodeObj();
	return Panel.IsValid() && GraphNode && Panel->SelectionManager.IsNodeSelected(GraphNode);
}

void BangoYapGraphNodeAccess::SelectOwningNode(const TSharedPtr<const SWidget>& Widget)
{
	const TSharedPtr<SGraphNode> Node = FindOwningNode(Widget);
	if (!Node.IsValid())
	{
		return;
	}
	const TSharedPtr<SGraphPanel> Panel = Node->GetOwnerPanel();
	UEdGraphNode* GraphNode = Node->GetNodeObj();
	if (Panel.IsValid() && GraphNode && !Panel->SelectionManager.IsNodeSelected(GraphNode))
	{
		Panel->SelectionManager.SelectSingleNode(GraphNode);
	}
}
