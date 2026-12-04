#pragma once


// ACF includes
#include <icomp/TModelCompWrap.h>
#include <icomp/TMakeComponentWrap.h>

// ProLife includes
#include <prolifedata/CCustomerInfo.h>
#include <prolifegql/COrderCollectionControllerComp.h>
#include <prolifegql/CDeviceCollectionControllerComp.h>
#include <prolifegql/CSoftwareProductCollectionControllerComp.h>
#include <prolifegql/CDeviceControllerComp.h>
#include <prolifegql/CDeviceChangeGeneratorComp.h>
#include <prolifegql/CLicenseChangeGeneratorComp.h>
#include <prolifegql/COrderChangeGeneratorComp.h>
#include <prolifegql/CHardwareBindingChangeGeneratorComp.h>
#include <prolifegql/CCustomerCollectionControllerComp.h>
#include <prolifegql/CHardwareComponentCollectionControllerComp.h>
#include <prolifegql/CHardwareConfigurationCollectionControllerComp.h>
#include <prolifegql/CHardwareComponentCollectionDocumentServiceComp.h>
#include <prolifegql/CHardwareConfigurationCollectionDocumentServiceComp.h>
#include <prolifegql/CHardwareComponentDocumentValidatorComp.h>
#include <prolifegql/CHardwareConfigurationDocumentValidatorComp.h>
#include <prolifegql/CHardwareCatalogDocumentNameProviderComp.h>
#include <prolifegql/CHardwareComponentReferenceCleanerComp.h>
#include <prolifegql/CCompanyReferenceCleanerComp.h>
#include <prolifegql/CLicenseImportConverterComp.h>
#include <prolifegql/CDeviceControllerComp.h>
#include <prolifegql/CCustomerChangeGeneratorComp.h>
#include <prolifegql/CDeviceMetaInfoDelegateComp.h>
#include <prolifegql/CSoftwareMetaInfoDelegateComp.h>
#include <prolifegql/COrderMetaInfoDelegateComp.h>
#include <prolifegql/CCustomerMetaInfoDelegateComp.h>
#include <prolifegql/CHardwareBindingMetaInfoDelegateComp.h>
#include <prolifegql/CGroupFilterParamJoinerComp.h>
#include <prolifegql/CWorkspaceControllerComp.h>
#include <prolifegql/CSoftwareControllerComp.h>
#include <prolifegql/CDeviceCollectionDocumentServiceComp.h>
#include <prolifegql/CSelectableItemInfoProviderComp.h>
#include <prolifegql/CCollectionExportControllerComp.h>


/**
	ProLifeGql package
*/
namespace ProLifeGqlPck
{


typedef prolifegql::COrderCollectionControllerComp OrderCollectionController;
typedef prolifegql::CDeviceCollectionControllerComp DeviceCollectionController;
typedef prolifegql::CSoftwareProductCollectionControllerComp SoftwareProductCollectionController;
typedef prolifegql::CDeviceChangeGeneratorComp DeviceChangeGenerator;
typedef prolifegql::CLicenseChangeGeneratorComp LicenseChangeGenerator;
typedef prolifegql::COrderChangeGeneratorComp OrderChangeGenerator;
typedef prolifegql::CHardwareBindingChangeGeneratorComp HardwareBindingChangeGenerator;
typedef prolifegql::CCustomerCollectionControllerComp CustomerCollectionController;
typedef prolifegql::CHardwareComponentCollectionControllerComp HardwareComponentCollectionController;
typedef prolifegql::CHardwareConfigurationCollectionControllerComp HardwareConfigurationCollectionController;
typedef prolifegql::CHardwareComponentCollectionDocumentServiceComp HardwareComponentCollectionDocumentService;
typedef prolifegql::CHardwareConfigurationCollectionDocumentServiceComp HardwareConfigurationCollectionDocumentService;
typedef prolifegql::CHardwareComponentDocumentValidatorComp HardwareComponentDocumentValidator;
typedef prolifegql::CHardwareConfigurationDocumentValidatorComp HardwareConfigurationDocumentValidator;
typedef prolifegql::CHardwareCatalogDocumentNameProviderComp HardwareCatalogDocumentNameProvider;
typedef prolifegql::CHardwareComponentReferenceCleanerComp HardwareComponentReferenceCleaner;
typedef prolifegql::CCompanyReferenceCleanerComp CompanyReferenceCleaner;
typedef prolifegql::CLicenseImportConverterComp LicenseImportConverter;
typedef icomp::TModelCompWrap<
			icomp::TMakeComponentWrap<
						prolifedata::CCustomerInfo,
						prolifedata::ICustomerInfo,
						imtaccount::ICompanyInfo,
						iser::IObject,
						iser::ISerializable,
						istd::IChangeable>> CustomerInfo;
typedef prolifegql::CDeviceControllerComp DeviceController;
typedef prolifegql::CCustomerChangeGeneratorComp CustomerChangeGenerator;
typedef prolifegql::CDeviceMetaInfoDelegateComp DeviceMetaInfoDelegate;
typedef prolifegql::CSoftwareMetaInfoDelegateComp SoftwareMetaInfoDelegate;
typedef prolifegql::COrderMetaInfoDelegateComp OrderMetaInfoDelegate;
typedef prolifegql::CCustomerMetaInfoDelegateComp CustomerMetaInfoDelegate;
typedef prolifegql::CHardwareBindingMetaInfoDelegateComp HardwareBindingMetaInfoDelegate;
typedef prolifegql::CGroupFilterParamJoinerComp GroupFilterParamJoiner;
typedef prolifegql::CWorkspaceControllerComp WorkspaceController;
typedef prolifegql::CSoftwareControllerComp SoftwareController;
typedef prolifegql::CDeviceCollectionDocumentServiceComp DeviceCollectionDocumentService;
typedef prolifegql::CSelectableItemInfoProviderComp SelectableItemInfoProvider;
typedef prolifegql::CCollectionExportControllerComp CollectionExportController;


} // namespace ImtLicenseGqlPck


