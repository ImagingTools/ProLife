#include <prolifegql/CCollectionExportControllerComp.h>
#include <GeneratedFiles/prolifesdl/SDL/1.0/CPP/CollectionExport.h>


// Qt includes
#include <QtCore/QDateTime>
#include <QtCore/QJsonDocument>
#include <QtCore/QJsonObject>

// ACF includes
#include <iser/ISerializable.h>
#include <iser/CJsonMemWriteArchive.h>

// ImtCore includes
#include <imtauth/CUserInfo.h>
#include <imtauth/IUserRecentAction.h>
#include <imtgql/IGqlContext.h>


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
	if (!PrepareFilterParams(input, gqlRequest, collectionInfo, filterParams)){
		// without the group filter the user could get documents of other groups
		errorMessage = QString("Unable to export the collection '%1'. Error: The group filter could not be created").arg(qPrintable(collectionId));
		SendErrorMessage(0, errorMessage, "CCollectionExportControllerComp");

		return retVal;
	}

	imtbase::IObjectCollection* collectionPtr = collectionInfo.collectionPtr;

	const int maxRowCount = qMax(1, *m_maxRowCountAttrPtr);

	// one more than allowed, to know that the export was cut
	imtbase::ICollectionInfo::Ids objectIds = collectionPtr->GetElementIds(0, maxRowCount + 1, &filterParams);
	const bool isTruncated = objectIds.count() > maxRowCount;
	if (isTruncated){
		objectIds = objectIds.mid(0, maxRowCount);
	}

	prolifedata::CDocumentTableExporter exporter;
	for (const QByteArray& objectId : std::as_const(objectIds)){
		QJsonObject document;
		if (!GetDocumentJson(*collectionPtr, objectId, document)){
			SendWarningMessage(0, QString("Document '%1' of the collection '%2' could not be read and is left out of the export").arg(qPrintable(objectId), qPrintable(collectionId)), "CCollectionExportControllerComp");

			continue;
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
		collectionInfo.collectionPtr = m_accountCollectionCompPtr.IsValid() ? m_accountCollectionCompPtr.GetPtr() : nullptr;
		collectionInfo.groupFilterPtr = m_accountGroupFilterCompPtr.IsValid() ? m_accountGroupFilterCompPtr.GetPtr() : nullptr;
		collectionInfo.hasGroups = true;
		collectionInfo.viewPermissionId = QByteArrayLiteral("/AccountManagement/View");
	}
	else if (collectionId == "Devices"){
		collectionInfo.collectionPtr = m_deviceCollectionCompPtr.IsValid() ? m_deviceCollectionCompPtr.GetPtr() : nullptr;
		collectionInfo.groupFilterPtr = m_deviceGroupFilterCompPtr.IsValid() ? m_deviceGroupFilterCompPtr.GetPtr() : nullptr;
		collectionInfo.hasGroups = true;
		collectionInfo.viewPermissionId = QByteArrayLiteral("/SensorManagement/View");
	}
	else if (collectionId == "SoftwareProducts"){
		collectionInfo.collectionPtr = m_softwareCollectionCompPtr.IsValid() ? m_softwareCollectionCompPtr.GetPtr() : nullptr;
		collectionInfo.groupFilterPtr = m_softwareGroupFilterCompPtr.IsValid() ? m_softwareGroupFilterCompPtr.GetPtr() : nullptr;
		collectionInfo.hasGroups = true;
		collectionInfo.viewPermissionId = QByteArrayLiteral("/LicenseManagement/View");
	}
	else if (collectionId == "Orders"){
		collectionInfo.collectionPtr = m_orderCollectionCompPtr.IsValid() ? m_orderCollectionCompPtr.GetPtr() : nullptr;
		collectionInfo.groupFilterPtr = m_orderGroupFilterCompPtr.IsValid() ? m_orderGroupFilterCompPtr.GetPtr() : nullptr;
		collectionInfo.hasGroups = true;
		collectionInfo.viewPermissionId = QByteArrayLiteral("/OrderManagement/View");
	}
	else if (collectionId == "HardwareComponents"){
		collectionInfo.collectionPtr = m_hardwareComponentCollectionCompPtr.IsValid() ? m_hardwareComponentCollectionCompPtr.GetPtr() : nullptr;
		collectionInfo.viewPermissionId = QByteArrayLiteral("/HardwareManagement/View");
	}
	else if (collectionId == "HardwareConfigurations"){
		collectionInfo.collectionPtr = m_hardwareConfigurationCollectionCompPtr.IsValid() ? m_hardwareConfigurationCollectionCompPtr.GetPtr() : nullptr;
		collectionInfo.viewPermissionId = QByteArrayLiteral("/HardwareManagement/View");
	}

	return collectionInfo.collectionPtr != nullptr;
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

	QByteArrayList permissions;
	permissions << collectionInfo.viewPermissionId;

	return m_permissionCheckerCompPtr->CheckPermission(userInfoPtr->GetPermissions(), permissions);
}


bool CCollectionExportControllerComp::PrepareFilterParams(
			const sdl::V1_0::prolife::CCollectionExportInput& /*input*/,
			const ::imtgql::CGqlRequest& gqlRequest,
			const CollectionInfo& collectionInfo,
			iprm::CParamsSet& filterParams) const
{
	// the same restriction to the groups of the user as in the list query of the table
	if (collectionInfo.hasGroups){
		if (collectionInfo.groupFilterPtr == nullptr){
			return false;
		}

		if (!collectionInfo.groupFilterPtr->JoinGroupFilterParam(gqlRequest, filterParams)){
			return false;
		}
	}

	// TODO: apply the filter and sorting of the table (input.viewParams->filterModel) as the list query does:
	// convert the SDL ComplexCollectionFilter to imtbase::CComplexCollectionFilter and set it as "ComplexFilter".
	// Until then the export contains all documents of the collection that the user may see.

	return true;
}


bool CCollectionExportControllerComp::GetDocumentJson(const imtbase::IObjectCollection& collection, const QByteArray& objectId, QJsonObject& document) const
{
	imtbase::IObjectCollection::DataPtr dataPtr;
	if (!collection.GetObjectData(objectId, dataPtr)){
		return false;
	}

	iser::ISerializable* serializablePtr = dynamic_cast<iser::ISerializable*>(dataPtr.GetPtr());
	if (serializablePtr == nullptr){
		return false;
	}

	// the JSON archive is the format of the "Document" column of the database
	iser::CJsonMemWriteArchive archive(nullptr, false);
	if (!serializablePtr->Serialize(archive)){
		return false;
	}

	QJsonParseError parseError;
	QJsonDocument jsonDocument = QJsonDocument::fromJson(archive.GetData(), &parseError);
	if (parseError.error != QJsonParseError::NoError || !jsonDocument.isObject()){
		return false;
	}

	document = jsonDocument.object();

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


