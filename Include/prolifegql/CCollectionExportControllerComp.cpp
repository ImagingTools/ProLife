#include <prolifegql/CCollectionExportControllerComp.h>
#include <GeneratedFiles/prolifesdl/SDL/1.0/CPP/CollectionExport.h>

#include <algorithm>

// Qt includes
#include <QtCore/QDateTime>
#include <QtCore/QJsonObject>
#include <QtCore/QSet>

// ACF includes
#include <istd/TDelPtr.h>

// ImtCore includes
#include <imtauth/CUserInfo.h>
#include <imtauth/IUserRecentAction.h>
#include <imtbase/CComplexCollectionFilter.h>
#include <imtbase/IObjectCollectionIterator.h>
#include <imtdb/CSqlDatabaseDocumentDelegateCompBase.h>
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

	const ICollectionExportProvider::Columns availableColumns = collectionInfo.providerPtr->GetExportColumns(gqlRequest, errorMessage);
	if (!errorMessage.isEmpty()){
		return retVal;
	}

	ICollectionExportProvider::Columns columns = availableColumns;
	if (input.columnIds){
		columns.clear();
		QSet<QByteArray> selectedIds;
		for (const QByteArray& id : input.columnIds->ToList()){
			const auto column = std::find_if(availableColumns.cbegin(), availableColumns.cend(), [&id](const auto& entry){ return entry.first == id; });
			if (column == availableColumns.cend() || selectedIds.contains(id)){
				errorMessage = QStringLiteral("An export column is unavailable or repeated");
				return retVal;
			}
			columns.append(*column);
			selectedIds.insert(id);
		}
	}
	if (columns.isEmpty()){
		errorMessage = QStringLiteral("No visible columns to export");
		return retVal;
	}

	const auto readRow = collectionInfo.providerPtr->CreateExportRowReader(gqlRequest, collectionId + "List", columns, errorMessage);
	if (!readRow){
		return retVal;
	}

	QStringList headings;
	for (const auto& column : columns){
		headings.append(column.second);
	}
	prolifedata::CDocumentTableExporter exporter(headings);
	bool isTruncated = false;
	if (!ReadDocuments(*collectionPtr, filterParams, columns, readRow, exporter, isTruncated)){
		errorMessage = QString("Unable to export the collection '%1'. Error: The document selection could not be read").arg(qPrintable(collectionId));
		SendErrorMessage(0, errorMessage, "CCollectionExportControllerComp");

		return retVal;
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

bool CCollectionExportControllerComp::ReadDocuments(
			const imtbase::IObjectCollection& collection,
			const iprm::IParamsSet& filterParams,
			const ICollectionExportProvider::Columns& columns,
			const ICollectionExportProvider::RowReader& readRow,
			prolifedata::CDocumentTableExporter& exporter,
			bool& isTruncated) const
{
	imtbase::CComplexCollectionFilter exportFilter;
	const auto* tableFilterPtr = dynamic_cast<const imtbase::IComplexCollectionFilter*>(filterParams.GetParameter("ComplexFilter"));
	if (tableFilterPtr != nullptr && !exportFilter.CopyFrom(*tableFilterPtr)){
		return false;
	}

	// Keep the table's sort order and make ties stable across pages.
	const QByteArray& idColumn = imtdb::CSqlDatabaseDocumentDelegateCompBase::s_documentIdColumn;
	const auto* idFieldPtr = exportFilter.GetEditableFieldInfo(idColumn);
	if (idFieldPtr == nullptr || !(idFieldPtr->metaInfo.flags & imtbase::IComplexCollectionFilter::SO_SORT) ||
				idFieldPtr->metaInfo.sortingOrder == imtbase::IComplexCollectionFilter::SO_NO_ORDER){
		auto fields = exportFilter.GetFields();
		imtbase::IComplexCollectionFilter::FieldInfo idField(idColumn);
		idField.metaInfo.flags = imtbase::IComplexCollectionFilter::SO_SORT;
		idField.metaInfo.sortingOrder = imtbase::IComplexCollectionFilter::SO_ASC;
		fields.append(idField);
		exportFilter.SetFields(fields);
	}

	iprm::CParamsSet selectionParams;
	selectionParams.SetSlaveSet(&filterParams);
	selectionParams.SetEditableParameter("ComplexFilter", &exportFilter);

	const int maxRowCount = qMax(1, *m_maxRowCountAttrPtr);
	constexpr int pageSize = 4096;
	QSet<QByteArray> exportedIds;
	int offset = 0;
	while (true){
		// Read one more distinct document to tell whether the result was truncated.
		const int count = qMin(maxRowCount - exporter.GetRowCount(), pageSize - 1) + 1;
		istd::TDelPtr<imtbase::IObjectCollectionIterator> iteratorPtr(
					collection.CreateObjectCollectionIterator(QByteArray(), offset, count, &selectionParams));
		if (iteratorPtr == nullptr || iteratorPtr->GetElementsCount() < 0){
			return false;
		}

		int rowsRead = 0;
		while (iteratorPtr->Next()){
			++rowsRead;
			const QByteArray objectId = iteratorPtr->GetObjectId();
			if (objectId.isEmpty()){
				return false;
			}

			// A join in the table selection can return the same document several times.
			if (exportedIds.contains(objectId)){
				continue;
			}
			QJsonObject row;
			QString rowError;
			if (!readRow(*iteratorPtr, row, rowError)){
				// The collection list skips items it cannot represent.
				SendWarningMessage(0, rowError);
				continue;
			}
			if (exporter.GetRowCount() == maxRowCount){
				isTruncated = true;
				return true;
			}

			QList<QJsonValue> values;
			for (const auto& column : columns){
				const QJsonValue value = row.value(QString::fromUtf8(column.first));
				values.append(value.isObject() ? value.toObject().value(QStringLiteral("name")) : value);
			}
			exporter.AddRow(values);
			exportedIds.insert(objectId);
		}

		offset += rowsRead;
		if (rowsRead < count || offset >= iteratorPtr->GetElementsCount()){
			return true;
		}
	}
}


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


