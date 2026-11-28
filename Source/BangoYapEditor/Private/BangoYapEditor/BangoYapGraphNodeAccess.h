#pragma once

#include "CoreMinimal.h"

class SWidget;
class SGraphNode;

/**
 * Reaching the graph node a decorator's widget is in. A decorator isn't told whether its node is selected, so a widget
 * walks up its parents to the node (an SGraphNode) and asks the node's graph panel. As Yap's node does: the row
 * controls select their node when clicked, and stay shown while it's selected.
 */
namespace BangoYapGraphNodeAccess
{
	/** The graph node Widget is in, or null (not in a graph: a preview, a test). */
	TSharedPtr<SGraphNode> FindOwningNode(const TSharedPtr<const SWidget>& Widget);

	/** Whether the graph node Widget is in is selected (false outside a graph). */
	bool IsOwningNodeSelected(const TSharedPtr<const SWidget>& Widget);

	/** Selects the graph node Widget is in, alone, unless it's selected already (so a selection of several stays). */
	void SelectOwningNode(const TSharedPtr<const SWidget>& Widget);
}
