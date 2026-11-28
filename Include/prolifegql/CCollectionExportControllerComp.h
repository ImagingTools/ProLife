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
#include <GeneratedFiles/prolifesdl/SDL/1.0/CPP/CollectionExport_fwd.h>


namespace prolifegql
{


/**
	Export of a table to a CSV or XLSX file (GraphQL query ExportCollection).

	Every document of the collection that matches the filter of the table is one row; the columns
	are all the fields of the documents, in the JSON form in which the documents are stored in the
	database (see prolifedata::CDocumentTableExporter).

	The exportable tables and the permission needed to export each of them:
	Accounts (/AccountManagement/View), Devices (/SensorManagement/View),
	SoftwareProducts (/LicenseManagement/View), Orders (/OrderManagement/View),
	HardwareComponents and HardwareConfigurations (/HardwareManagement/View).
	Users without the permission to see all items get the group filter of the collection,
	as in the list query of the table.
*/
class CCollectionExportControllerComp: public sdl::V1_0::prolife::CCollectionExportGqlHandlerCompBase
{
public:
	typedef sdl::V1_0::prolife::CCollectionExportGqlHandlerCompBase BaseClass;

	I_BEGIN_COMPONENT(CCollectionExportControllerComp)
		I_ASSIGN(m_accountCollectionCompPtr, "AccountCollection", "Collection of the table 'Accounts'", false, "AccountCollection");
		I_ASSIGN(m_deviceCollectionCompPtr, "DeviceCollection", "Collection of the table 'Devices'", false, "DeviceCollection");
		I_ASSIGN(m_softwareCollectionCompPtr, "SoftwareCollection", "Collection of the table 'SoftwareProducts'", false, "SoftwareCollection");
		I_ASSIGN(m_orderCollectionCompPtr, "OrderCollection", "Collection of the table 'Orders'", false, "OrderCollection");
		I_ASSIGN(m_hardwareComponentCollectionCompPtr, "HardwareComponentCollection", "Collection of the table 'HardwareComponents'", false, "HardwareComponentCollection");
		I_ASSIGN(m_hardwareConfigurationCollectionCompPtr, "HardwareConfigurationCollection", "Collection of the table 'HardwareConfigurations'", false, "HardwareConfigurationCollection");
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
		imtbase::IObjectCollection* collectionPtr = nullptr;
		prolifedata::IGroupFilterParamJoiner* groupFilterPtr = nullptr;
		// the documents of the collection belong to user groups: export only with the group filter
		bool hasGroups = false;
		QByteArray viewPermissionId;
	};

	bool FindCollection(const QByteArray& collectionId, CollectionInfo& collectionInfo) const;
	bool CheckViewPermission(const ::imtgql::CGqlRequest& gqlRequest, const CollectionInfo& collectionInfo) const;
	bool PrepareFilterParams(
				const sdl::V1_0::prolife::CCollectionExportInput& input,
				const ::imtgql::CGqlRequest& gqlRequest,
				const CollectionInfo& collectionInfo,
				iprm::CParamsSet& filterParams) const;

	/**
		Get a document in the JSON form it is stored in the database.
	*/
	bool GetDocumentJson(const imtbase::IObjectCollection& collection, const QByteArray& objectId, QJsonObject& document) const;

	void RegisterUserAction(const ::imtgql::CGqlRequest& gqlRequest, const QByteArray& collectionId, int rowCount) const;

private:
	I_REF(imtbase::IObjectCollection, m_accountCollectionCompPtr);
	I_REF(imtbase::IObjectCollection, m_deviceCollectionCompPtr);
	I_REF(imtbase::IObjectCollection, m_softwareCollectionCompPtr);
	I_REF(imtbase::IObjectCollection, m_orderCollectionCompPtr);
	I_REF(imtbase::IObjectCollection, m_hardwareComponentCollectionCompPtr);
	I_REF(imtbase::IObjectCollection, m_hardwareConfigurationCollectionCompPtr);
	I_REF(prolifedata::IGroupFilterParamJoiner, m_accountGroupFilterCompPtr);
	I_REF(prolifedata::IGroupFilterParamJoiner, m_deviceGroupFilterCompPtr);
	I_REF(prolifedata::IGroupFilterParamJoiner, m_softwareGroupFilterCompPtr);
	I_REF(prolifedata::IGroupFilterParamJoiner, m_orderGroupFilterCompPtr);
	I_REF(imtauth::IPermissionChecker, m_permissionCheckerCompPtr);
	I_REF(imtauth::IUserActionManager, m_userActionManagerCompPtr);
	I_ATTR(int, m_maxRowCountAttrPtr);
};


} // namespace prolifegql


