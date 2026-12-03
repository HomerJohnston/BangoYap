#include "BangoYap/BangoYapModule.h"

#include "BangoYapCommands.h"
#include "BangoYapEntities.h"
#include "BangoYap/BangoYapSettings.h"

void FBangoYapModule::StartupModule()
{
	BangoYap::RegisterCommands();
	BangoYap::RegisterDefines();
	BangoYap::RegisterEntityNames();
}

void FBangoYapModule::ShutdownModule()
{
	// Bango commands can't be removed; defines can.
	BangoYap::UnregisterDefines();
	BangoYap::UnregisterEntityNames();
}

IMPLEMENT_MODULE(FBangoYapModule, BangoYap)
