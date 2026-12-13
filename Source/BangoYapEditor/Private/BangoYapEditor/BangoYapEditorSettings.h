#pragma once

#include "CoreMinimal.h"
#include "Engine/DeveloperSettings.h"
#include "BangoYapEditorSettings.generated.h"

/**
 * BangoYap's editor preferences (Editor Preferences > Plugins > BangoYap Editor), kept per user and per project.
 */
UCLASS(Config = EditorPerProjectUserSettings, meta = (DisplayName = "BangoYap Editor"))
class UBangoYapEditorSettings : public UDeveloperSettings
{
	GENERATED_BODY()

public:
	virtual FName GetContainerName() const override { return TEXT("Editor"); }
	virtual FName GetCategoryName() const override { return TEXT("Plugins"); }

	/**
	 * Zoomed out to Medium detail or further (zoom -3 and out), draw Speech and Prompts rows plainly: the speaker, text
	 * and time bar as plain boxes, the slot and condition as plain text, and the parts only for editing (Say if / Skip
	 * if, progression and flag toggles, empty jump tags, + Line) left out. Off: the rows are drawn in full at every zoom
	 * (BangoScripts' cached node images may make that cheap enough). Further out still (zoom -6 and out), BangoScripts
	 * draws the node as a summary either way. Takes effect straight away.
	 */
	UPROPERTY(Config, EditAnywhere, Category = "Graph", meta = (DisplayName = "Simplify Rows When Zoomed Out"))
	bool bSimplifyRowsWhenZoomedOut = true;

	/** The setting, read live. */
	static bool SimplifiesRowsWhenZoomedOut();

	/**
	 * IsZoomedOut (a decorator context's), answering false while the setting is off. Asked each frame, so changing
	 * the setting takes effect without redrawing anything. Unbound stays unbound.
	 */
	static TFunction<bool()> WrapIsZoomedOut(TFunction<bool()> IsZoomedOut);
};
