#pragma once


// ACF includes
#include <iprm/CParamsSet.h>

// ImtCore includes
#include <imtbase/IObjectCollection.h>
#include <imtauth/IPermissionChecker.h>
#include <imtauth/IUserActionManager.h>

// ProLife includes
#include <prolifedata/IGroupFilterParamJoiner.h>
#include <prolifedata/CDocumentTableExporter.h>
#include <prolifegql/ICollectionExportProvider.h>
#include <GeneratedFiles/prolifesdl/SDL/1.0/CPP/CollectionExport_fwd.h>


namespace prolifegql
{


/**
	Export of a table to a CSV or XLSX file (GraphQL query ExportCollection).

	Every document that matches the table's filters is one row. The columns and values are
	taken from the collection's table representation.

	The exportable tables and the permission needed to export each of them:
	Accounts (/AccountManagement/View), Devices (/SensorManagement/View),
	SoftwareProducts (/LicenseManagement/View), Orders (/OrderManagement/View),
	HardwareComponents and HardwareConfigurations (/HardwareManagement/View).
	The documents are selected by the controller of the list query of the table (ICollectionExportProvider):
	the tenant and sharing filter, the group filter, the fixed filters of the collection (e.g. only the customers),
	the filter and sorting of the table and its selection params are the same as in the list query.
	Users without the permission to see all items always get the group filter of the collection.
*/
class CCollectionExportControllerComp: public sdl::V1_0::prolife::CCollectionExportGqlHandlerCompBase
{
public:
	typedef sdl::V1_0::prolife::CCollectionExportGqlHandlerCompBase BaseClass;

	I_BEGIN_COMPONENT(CCollectionExportControllerComp)
		I_ASSIGN(m_accountProviderCompPtr, "AccountCollectionController", "List controller of the table 'Accounts'", false, "AccountCollectionController");
		I_ASSIGN(m_deviceProviderCompPtr, "DeviceCollectionController", "List controller of the table 'Devices'", false, "DeviceCollectionController");
		I_ASSIGN(m_softwareProviderCompPtr, "SoftwareCollectionController", "List controller of the table 'SoftwareProducts'", false, "SoftwareCollectionController");
		I_ASSIGN(m_orderProviderCompPtr, "OrderCollectionController", "List controller of the table 'Orders'", false, "OrderCollectionController");
		I_ASSIGN(m_hardwareComponentProviderCompPtr, "HardwareComponentCollectionController", "List controller of the table 'HardwareComponents'", false, "HardwareComponentCollectionController");
		I_ASSIGN(m_hardwareConfigurationProviderCompPtr, "HardwareConfigurationCollectionController", "List controller of the table 'HardwareConfigurations'", false, "HardwareConfigurationCollectionController");
		I_ASSIGN(m_accountGroupFilterCompPtr, "AccountGroupFilterParamJoiner", "Group filter of the accounts", false, "AccountGroupFilterParamJoiner");
		I_ASSIGN(m_deviceGroupFilterCompPtr, "DeviceGroupFilterParamJoiner", "Group filter of the devices", false, "DeviceGroupFilterParamJoiner");
		I_ASSIGN(m_softwareGroupFilterCompPtr, "SoftwareGroupFilterParamJoiner", "Group filter of the software products", false, "SoftwareGroupFilterParamJoiner");
		I_ASSIGN(m_orderGroupFilterCompPtr, "OrderGroupFilterParamJoiner", "Group filter of the orders", false, "OrderGroupFilterParamJoiner");
		I_ASSIGN(m_permissionCheckerCompPtr, "ExportPermissionChecker", "Checker of the view permissions of the exported tables", true, "ExportPermissionChecker");
		I_ASSIGN(m_userActionManagerCompPtr, "UserActionManager", "Records the export as an action of the user", false, "UserActionManager");
		I_ASSIGN(m_maxRowCountAttrPtr, "MaxRowCount", "Maximum number of documents in one export", true, 100000);
	I_END_COMPONENT

protected:
	// reimplemented (sdl::V1_0::prolife::CCollectionExportGqlHandlerCompBase)
	virtual sdl::V1_0::prolife::CCollectionExportPayload OnExportCollection(
				const sdl::V1_0::prolife::CExportCollectionGqlRequest& exportCollectionRequest,
				const ::imtgql::CGqlRequest& gqlRequest,
				QString& errorMessage) const override;

private:
	struct CollectionInfo
	{
		const ICollectionExportProvider* providerPtr = nullptr;
		prolifedata::IGroupFilterParamJoiner* groupFilterPtr = nullptr;
		// the documents of the collection belong to user groups: export only with the group filter
		bool hasGroups = false;
		QByteArray viewPermissionId;
	};

	bool FindCollection(const QByteArray& collectionId, CollectionInfo& collectionInfo) const;
	bool ReadDocuments(
				const imtbase::IObjectCollection& collection,
				const iprm::IParamsSet& filterParams,
				const ICollectionExportProvider::Columns& columns,
				const ICollectionExportProvider::RowReader& readRow,
				prolifedata::CDocumentTableExporter& exporter,
				bool& isTruncated) const;
	bool CheckViewPermission(const ::imtgql::CGqlRequest& gqlRequest, const CollectionInfo& collectionInfo) const;
	bool PrepareFilterParams(
				const ::imtgql::CGqlRequest& gqlRequest,
				const CollectionInfo& collectionInfo,
				iprm::CParamsSet& filterParams) const;

	void RegisterUserAction(const ::imtgql::CGqlRequest& gqlRequest, const QByteArray& collectionId, int rowCount) const;

private:
	I_REF(ICollectionExportProvider, m_accountProviderCompPtr);
	I_REF(ICollectionExportProvider, m_deviceProviderCompPtr);
	I_REF(ICollectionExportProvider, m_softwareProviderCompPtr);
	I_REF(ICollectionExportProvider, m_orderProviderCompPtr);
	I_REF(ICollectionExportProvider, m_hardwareComponentProviderCompPtr);
	I_REF(ICollectionExportProvider, m_hardwareConfigurationProviderCompPtr);
	I_REF(prolifedata::IGroupFilterParamJoiner, m_accountGroupFilterCompPtr);
	I_REF(prolifedata::IGroupFilterParamJoiner, m_deviceGroupFilterCompPtr);
	I_REF(prolifedata::IGroupFilterParamJoiner, m_softwareGroupFilterCompPtr);
	I_REF(prolifedata::IGroupFilterParamJoiner, m_orderGroupFilterCompPtr);
	I_REF(imtauth::IPermissionChecker, m_permissionCheckerCompPtr);
	I_REF(imtauth::IUserActionManager, m_userActionManagerCompPtr);
	I_ATTR(int, m_maxRowCountAttrPtr);
};


} // namespace prolifegql


