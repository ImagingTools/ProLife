#include <prolifegql/CCollectionExportControllerComp.h>
#include <GeneratedFiles/prolifesdl/SDL/1.0/CPP/CollectionExport.h>


// Qt includes
#include <QtCore/QDateTime>
#include <QtCore/QJsonObject>

// ACF includes
#include <ilog/CMessageContainer.h>

// ImtCore includes
#include <imtauth/CUserInfo.h>
#include <imtauth/IUserRecentAction.h>
#include <imtgql/IGqlContext.h>
#include <imtservergql/imtservergql.h>


namespace prolifegql
{


// protected methods

// reimplemented (sdl::V1_0::prolife::CCollectionExportGqlHandlerCompBase)

sdl::V1_0::prolife::CCollectionExportPayload CCollectionExportControllerComp::OnExportCollection(
			const sdl::V1_0::prolife::CExportCollectionGqlRequest& exportCollectionRequest,
			const ::imtgql::CGqlRequest& gqlRequest,
			QString& errorMessage) const
{
	sdl::V1_0::prolife::CCollectionExportPayload retVal;

	sdl::V1_0::prolife::ExportCollectionRequestArguments arguments = exportCollectionRequest.GetRequestedArguments();
	if (!arguments.input){
		errorMessage = QString("Unable to export the collection. Error: Input is missing");
		SendErrorMessage(0, errorMessage, "CCollectionExportControllerComp");

		return retVal;
	}

	const sdl::V1_0::prolife::CCollectionExportInput& input = *arguments.input;

	QByteArray collectionId;
	if (input.collectionId){
		collectionId = *input.collectionId;
	}

	QByteArray formatId;
	if (input.format){
		formatId = input.format->toUtf8();
	}

	prolifedata::CDocumentTableExporter::ExportFormat format;
	if (!prolifedata::CDocumentTableExporter::GetFormatFromId(formatId, format)){
		errorMessage = QString("Unable to export the collection '%1'. Error: Unknown format '%2'").arg(qPrintable(collectionId), qPrintable(formatId));
		SendErrorMessage(0, errorMessage, "CCollectionExportControllerComp");

		return retVal;
	}

	CollectionInfo collectionInfo;
	if (!FindCollection(collectionId, collectionInfo)){
		errorMessage = QString("Unable to export the collection '%1'. Error: The collection cannot be exported").arg(qPrintable(collectionId));
		SendErrorMessage(0, errorMessage, "CCollectionExportControllerComp");

		return retVal;
	}

	if (!CheckViewPermission(gqlRequest, collectionInfo)){
		errorMessage = QString("Unable to export the collection '%1'. Error: Access denied").arg(qPrintable(collectionId));
		SendWarningMessage(0, errorMessage, "CCollectionExportControllerComp");

		return retVal;
	}

	iprm::CParamsSet filterParams;
	if (!PrepareFilterParams(gqlRequest, collectionInfo, filterParams)){
		// without the access filters the user could get documents of other tenants or groups
		errorMessage = QString("Unable to export the collection '%1'. Error: The access filters could not be created").arg(qPrintable(collectionId));
		SendErrorMessage(0, errorMessage, "CCollectionExportControllerComp");

		return retVal;
	}

	const imtbase::IObjectCollection* collectionPtr = collectionInfo.providerPtr->GetExportCollection();
	if (collectionPtr == nullptr){
		errorMessage = QString("Unable to export the collection '%1'. Error: The collection cannot be exported").arg(qPrintable(collectionId));
		SendErrorMessage(0, errorMessage, "CCollectionExportControllerComp");

		return retVal;
	}

	const int maxRowCount = qMax(1, *m_maxRowCountAttrPtr);

	// one more than allowed, to know that the export was cut
	ilog::CMessageContainer readLog;
	imtbase::ICollectionInfo::Ids objectIds = collectionPtr->GetElementIds(0, maxRowCount + 1, &filterParams, &readLog);
	if (readLog.GetWorstCategory() >= istd::IInformationProvider::IC_ERROR){
		errorMessage = QString("Unable to export the collection '%1'. Error: The document selection could not be read").arg(qPrintable(collectionId));
		SendErrorMessage(0, errorMessage, "CCollectionExportControllerComp");

		return retVal;
	}

	const bool isTruncated = objectIds.count() > maxRowCount;
	if (isTruncated){
		objectIds = objectIds.mid(0, maxRowCount);
	}

	prolifedata::CDocumentTableExporter exporter;
	for (const QByteArray& objectId : std::as_const(objectIds)){
		QJsonObject document;
		if (!collectionInfo.providerPtr->GetDocumentJson(objectId, document)){
			errorMessage = QString("Unable to export the collection '%1'. Error: A selected document could not be read").arg(qPrintable(collectionId));
			SendErrorMessage(0, errorMessage, "CCollectionExportControllerComp");

			return retVal;
		}

		exporter.AddDocument(objectId, document);
	}

	const QByteArray fileData = exporter.CreateFile(format, QString::fromUtf8(collectionId));
	const QString fileName = QString("%1_%2.%3")
				.arg(QString::fromUtf8(collectionId), QDateTime::currentDateTime().toString("yyyy-MM-dd_HH-mm"), prolifedata::CDocumentTableExporter::GetFileExtension(format));

	retVal.fileName = fileName;
	retVal.mimeType = QString::fromUtf8(prolifedata::CDocumentTableExporter::GetMimeType(format));
	retVal.data = QString::fromLatin1(fileData.toBase64());
	retVal.rowCount = exporter.GetRowCount();
	retVal.isTruncated = isTruncated;

	RegisterUserAction(gqlRequest, collectionId, exporter.GetRowCount());

	SendInfoMessage(0, QString("Collection '%1' exported: %2 documents, format '%3'").arg(qPrintable(collectionId)).arg(exporter.GetRowCount()).arg(qPrintable(formatId)), "CCollectionExportControllerComp");

	return retVal;
}


// private methods

bool CCollectionExportControllerComp::FindCollection(const QByteArray& collectionId, CollectionInfo& collectionInfo) const
{
	if (collectionId == "Accounts"){
		collectionInfo.providerPtr = m_accountProviderCompPtr.IsValid() ? m_accountProviderCompPtr.GetPtr() : nullptr;
		collectionInfo.groupFilterPtr = m_accountGroupFilterCompPtr.IsValid() ? m_accountGroupFilterCompPtr.GetPtr() : nullptr;
		collectionInfo.hasGroups = true;
		collectionInfo.viewPermissionId = QByteArrayLiteral("/AccountManagement/View");
	}
	else if (collectionId == "Devices"){
		collectionInfo.providerPtr = m_deviceProviderCompPtr.IsValid() ? m_deviceProviderCompPtr.GetPtr() : nullptr;
		collectionInfo.groupFilterPtr = m_deviceGroupFilterCompPtr.IsValid() ? m_deviceGroupFilterCompPtr.GetPtr() : nullptr;
		collectionInfo.hasGroups = true;
		collectionInfo.viewPermissionId = QByteArrayLiteral("/SensorManagement/View");
	}
	else if (collectionId == "SoftwareProducts"){
		collectionInfo.providerPtr = m_softwareProviderCompPtr.IsValid() ? m_softwareProviderCompPtr.GetPtr() : nullptr;
		collectionInfo.groupFilterPtr = m_softwareGroupFilterCompPtr.IsValid() ? m_softwareGroupFilterCompPtr.GetPtr() : nullptr;
		collectionInfo.hasGroups = true;
		collectionInfo.viewPermissionId = QByteArrayLiteral("/LicenseManagement/View");
	}
	else if (collectionId == "Orders"){
		collectionInfo.providerPtr = m_orderProviderCompPtr.IsValid() ? m_orderProviderCompPtr.GetPtr() : nullptr;
		collectionInfo.groupFilterPtr = m_orderGroupFilterCompPtr.IsValid() ? m_orderGroupFilterCompPtr.GetPtr() : nullptr;
		collectionInfo.hasGroups = true;
		collectionInfo.viewPermissionId = QByteArrayLiteral("/OrderManagement/View");
	}
	else if (collectionId == "HardwareComponents"){
		collectionInfo.providerPtr = m_hardwareComponentProviderCompPtr.IsValid() ? m_hardwareComponentProviderCompPtr.GetPtr() : nullptr;
		collectionInfo.viewPermissionId = QByteArrayLiteral("/HardwareManagement/View");
	}
	else if (collectionId == "HardwareConfigurations"){
		collectionInfo.providerPtr = m_hardwareConfigurationProviderCompPtr.IsValid() ? m_hardwareConfigurationProviderCompPtr.GetPtr() : nullptr;
		collectionInfo.viewPermissionId = QByteArrayLiteral("/HardwareManagement/View");
	}

	return collectionInfo.providerPtr != nullptr;
}


bool CCollectionExportControllerComp::CheckViewPermission(const ::imtgql::CGqlRequest& gqlRequest, const CollectionInfo& collectionInfo) const
{
	const imtgql::IGqlContext* gqlContextPtr = gqlRequest.GetRequestContext();
	if (gqlContextPtr == nullptr){
		return false;
	}

	const imtauth::IUserInfo* userInfoPtr = gqlContextPtr->GetUserInfo();
	if (userInfoPtr == nullptr){
		return false;
	}

	if (userInfoPtr->IsAdmin()){
		return true;
	}

	if (!m_permissionCheckerCompPtr.IsValid() || collectionInfo.viewPermissionId.isEmpty()){
		return false;
	}

	return imtservergql::CheckPermissions(gqlRequest, m_permissionCheckerCompPtr.GetPtr(), {collectionInfo.viewPermissionId});
}


bool CCollectionExportControllerComp::PrepareFilterParams(
			const ::imtgql::CGqlRequest& gqlRequest,
			const CollectionInfo& collectionInfo,
			iprm::CParamsSet& filterParams) const
{
	// the selection params of the table (filter, sorting and the registered params), as in the list query
	const imtgql::CGqlParamObject* selectionParamsPtr = nullptr;
	const imtgql::CGqlParamObject* inputParamsPtr = gqlRequest.GetParamObject("input");
	if (inputParamsPtr != nullptr){
		selectionParamsPtr = inputParamsPtr->GetParamArgumentObjectPtr("selectionParams");
		if (selectionParamsPtr == nullptr){
			selectionParamsPtr = inputParamsPtr->GetParamArgumentObjectPtr("viewParams");
		}
	}

	// the access filters are created also without the selection params
	const imtgql::CGqlParamObject emptyParams;
	if (!collectionInfo.providerPtr->CreateExportFilterParams(gqlRequest, (selectionParamsPtr != nullptr) ? *selectionParamsPtr : emptyParams, filterParams)){
		return false;
	}

	// the list controller only warns if the group filter could not be created: the export does not run without it
	if (collectionInfo.hasGroups && filterParams.GetParameter("GroupFilter") == nullptr){
		if (collectionInfo.groupFilterPtr == nullptr){
			return false;
		}

		if (!collectionInfo.groupFilterPtr->JoinGroupFilterParam(gqlRequest, filterParams)){
			return false;
		}
	}

	return true;
}


void CCollectionExportControllerComp::RegisterUserAction(const ::imtgql::CGqlRequest& gqlRequest, const QByteArray& collectionId, int rowCount) const
{
	if (!m_userActionManagerCompPtr.IsValid()){
		return;
	}

	const imtgql::IGqlContext* gqlContextPtr = gqlRequest.GetRequestContext();
	if (gqlContextPtr == nullptr){
		return;
	}

	const imtauth::CIdentifiableUserInfo* userInfoPtr = dynamic_cast<const imtauth::CIdentifiableUserInfo*>(gqlContextPtr->GetUserInfo());
	if (userInfoPtr == nullptr){
		return;
	}

	imtauth::IUserRecentAction::UserInfo userInfo(userInfoPtr->GetObjectUuid(), userInfoPtr->GetName());
	imtauth::IUserRecentAction::ActionTypeInfo actionTypeInfo(
				QByteArrayLiteral("ExportCollection"),
				QStringLiteral("Export Table"),
				QString("%1 documents were exported").arg(rowCount));
	imtauth::IUserRecentAction::TargetInfo targetInfo(collectionId, collectionId, QString::fromUtf8(collectionId), collectionId, QString::fromUtf8(collectionId));

	m_userActionManagerCompPtr->CreateUserAction(userInfo, actionTypeInfo, targetInfo);
}


} // namespace prolifegql


