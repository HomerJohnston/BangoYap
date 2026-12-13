#include "BangoYapEditorSettings.h"

#include UE_INLINE_GENERATED_CPP_BY_NAME(BangoYapEditorSettings)

bool UBangoYapEditorSettings::SimplifiesRowsWhenZoomedOut()
{
	const UBangoYapEditorSettings* Settings = GetDefault<UBangoYapEditorSettings>();
	return !Settings || Settings->bSimplifyRowsWhenZoomedOut;
}

TFunction<bool()> UBangoYapEditorSettings::WrapIsZoomedOut(TFunction<bool()> IsZoomedOut)
{
	if (!IsZoomedOut)
	{
		return nullptr;
	}
	return [IsZoomedOut = MoveTemp(IsZoomedOut)]()
	{
		return SimplifiesRowsWhenZoomedOut() && IsZoomedOut();
	};
}
