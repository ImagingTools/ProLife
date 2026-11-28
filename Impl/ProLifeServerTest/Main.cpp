// ImtCore includes
#include <imtcore/CApplicationRunner.h>
#include <imtcore/CImtCoreAuthorizableServerInitializer.h>
#include <imtcore/CImtCoreBaseInitializer.h>
#include <imtcore/CImtCoreDeskInitializer.h>
#include <imtcore/CImtCoreLicInitializer.h>
#include <imtcore/CImtCoreAuthInitializer.h>
#include <imtlic/IProductInfo.h>

// ProLife includes
#include <GeneratedFiles/ProLifeServerTest/CProLifeServerTest.h>
#include "../ProLifeServer/ProLifeFeatures.h"
#include "../ProLifeServer/SensitiveLogMasking.h"


static void InitializeProLifeServerTestResources()
{
#ifdef WEB_COMPILE
	Q_INIT_RESOURCE(prolifeqmlWeb);
#endif

	Q_INIT_RESOURCE(prolifestyle);
	Q_INIT_RESOURCE(prolifeqml);
	Q_INIT_RESOURCE(ProLifeLoc);

	InitializeImtCoreAuthorizableServer();
	ImtCoreInitDeskSqlResources();

	// AI assistant: SQL scripts of the configurations, API catalog and knowledge of ImtCore and ProLife
	Q_INIT_RESOURCE(imtassistdb);
	Q_INIT_RESOURCE(imtassistgql);
	Q_INIT_RESOURCE(ProLifeServerTest);

	ImtCoreInitStyleResources();
	ImtCoreInitAuthStyleResources();
	ImtCoreInitLicStyleResources();
}


int main(int argc, char *argv[])
{
	prolife::InstallSensitiveLogMasking();

	InitializeProLifeServerTestResources();

	CProLifeServerTest instance;
	auto* productInfoPtr = instance.GetInterface<imtlic::IProductInfo>();
	if (productInfoPtr != nullptr) {
		prolife::FillProduct(*productInfoPtr);
	}

	return imtcore::CApplicationRunner::Run(argc, argv, instance);
}

