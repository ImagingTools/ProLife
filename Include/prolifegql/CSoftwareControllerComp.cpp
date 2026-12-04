#include <prolifegql/CSoftwareControllerComp.h>
#include <GeneratedFiles/prolifesdl/SDL/1.0/CPP/Licenses.h>


// Qt includes
#include <QJsonDocument>
#include <QJsonObject>

// ACF includes
#include <istd/TDelPtr.h>
#include <iprm/CIdParam.h>
#include <iprm/CTextParam.h>
#include <iprm/TParamsPtr.h>

// ImtCore includes
#include <imtbase/CObjectLink.h>
#include <imtlic/IProductInfo.h>
#include <imtgql/imtgql.h>
#include <imtservergql/DocumentSharing.h>

// ProLife includes
#include <prolifedata/prolifedata.h>
#include <prolifedata/ICustomerInfo.h>
#include <prolifedata/COrderedIdentifiableSoftwareInstanceInfo.h>
#include <prolifedata/CSplitInAction.h>
#include <prolifedata/CSplitOutAction.h>
#include <prolifedata/CRevokeInAction.h>
#include <prolifedata/CRevokeOutAction.h>


namespace prolifegql
{


sdl::V1_0::prolife::CSplitLicensePayload CSoftwareControllerComp::OnSplitLicense(
			const sdl::V1_0::prolife::CSplitLicenseGqlRequest& splitLicenseRequest,
			const ::imtgql::CGqlRequest& gqlRequest,
			QString& errorMessage) const
{
	sdl::V1_0::prolife::CSplitLicensePayload retVal;
	retVal.ok = false;

	if (!m_softwareProductCollectionCompPtr.IsValid()){
		errorMessage = QString("Unable to split license. Error: Software product collection is not set");
		retVal.message = errorMessage;
		return retVal;
	}

	if (!m_accountCollectionCompPtr.IsValid()){
		errorMessage = QString("Unable to split license. Error: Account collection is not set");
		retVal.message = errorMessage;
		return retVal;
	}

	if (!m_softwareInfoFactCompPtr.IsValid()){
		errorMessage = QString("Unable to split license. Error: Software factory is not set");
		retVal.message = errorMessage;
		return retVal;
	}

	sdl::V1_0::prolife::SplitLicenseRequestArguments inputArguments = splitLicenseRequest.GetRequestedArguments();
	if (!inputArguments.input){
		errorMessage = QString("Unable to split license. Error: Invalid input arguments");
		retVal.message = errorMessage;
		return retVal;
	}

	sdl::V1_0::prolife::CSplitLicenseInput& input = *inputArguments.input;

	// Validate input
	if (!input.licenseId){
		errorMessage = QString("Unable to split license. Error: License ID is missing");
		retVal.ok = false;
		retVal.message = errorMessage;
		return retVal;
	}

	if (!input.licenseCount){
		errorMessage = QString("Unable to split license. Error: License count is missing");
		retVal.ok = false;
		retVal.message = errorMessage;
		return retVal;
	}

	if (!input.accountId){
		errorMessage = QString("Unable to split license. Error: Account ID is missing");
		retVal.ok = false;
		retVal.message = errorMessage;
		return retVal;
	}

	QByteArray licenseId = *input.licenseId;
	int licenseCount = *input.licenseCount;
	QByteArray accountId = *input.accountId;
	QByteArray targetLicenseId = input.targetLicenseId ? *input.targetLicenseId : QByteArray();

	// Splitting creates licenses of the own organization, so only its own licenses are split
	if (		!CheckAccess(gqlRequest, *m_softwareProductCollectionCompPtr, {licenseId, targetLicenseId}, imtauth::IDocumentShareInfo::DAL_OWNER, errorMessage) ||
				!CheckAccess(gqlRequest, *m_accountCollectionCompPtr, {accountId}, imtauth::IDocumentShareInfo::DAL_VIEW, errorMessage)){
		retVal.message = errorMessage;
		return retVal;
	}

	// Validate license count
	if (licenseCount <= 0){
		errorMessage = QString("Unable to split license. Error: License count must be greater than 0");
		retVal.ok = false;
		retVal.message = errorMessage;
		return retVal;
	}

	// Get the original license
	imtbase::IObjectCollection::DataPtr dataPtr;
	if (!m_softwareProductCollectionCompPtr->GetObjectData(licenseId, dataPtr)){
		errorMessage = QString("Unable to split license. Error: License not found with ID '%1'").arg(QString::fromUtf8(licenseId));
		retVal.ok = false;
		retVal.message = errorMessage;
		return retVal;
	}

	prolifedata::COrderedIdentifiableSoftwareInstanceInfo* originalSoftwarePtr = dynamic_cast<prolifedata::COrderedIdentifiableSoftwareInstanceInfo*>(dataPtr.GetPtr());
	if (originalSoftwarePtr == nullptr){
		errorMessage = QString("Unable to split license. Error: Invalid software instance");
		retVal.ok = false;
		retVal.message = errorMessage;
		return retVal;
	}

	// Check if license supports multiple products (can be split)
	if (!originalSoftwarePtr->IsMultiProduct()){
		errorMessage = QString("Unable to split license. Error: License does not support multiple products");
		retVal.ok = false;
		retVal.message = errorMessage;
		return retVal;
	}

	// Check if there are enough licenses to split
	int originalCount = originalSoftwarePtr->GetProductCount();
	if (licenseCount > originalCount){
		errorMessage = QString("Unable to split license. Error: License count to split (%1) must be less than available count (%2)").arg(licenseCount).arg(originalCount);
		retVal.ok = false;
		retVal.message = errorMessage;
		return retVal;
	}

	// Verify account exists
	imtbase::IObjectCollection::DataPtr accountDataPtr;
	if (!m_accountCollectionCompPtr->GetObjectData(accountId, accountDataPtr)){
		errorMessage = QString("Unable to split license. Error: Account not found with ID '%1'").arg(QString::fromUtf8(accountId));
		retVal.ok = false;
		retVal.message = errorMessage;
		return retVal;
	}

	QByteArray newLicenseId;
	prolifedata::COrderedIdentifiableSoftwareInstanceInfo* targetSoftwarePtr = nullptr;
	bool isTransferMode = !targetLicenseId.isEmpty();

	if (isTransferMode){
		// Transfer mode: add licenses to existing child license
		imtbase::IObjectCollection::DataPtr targetDataPtr;
		if (!m_softwareProductCollectionCompPtr->GetObjectData(targetLicenseId, targetDataPtr)){
			errorMessage = QString("Unable to split license. Error: Target license not found with ID '%1'").arg(QString::fromUtf8(targetLicenseId));
			retVal.ok = false;
			retVal.message = errorMessage;
			return retVal;
		}

		targetSoftwarePtr = dynamic_cast<prolifedata::COrderedIdentifiableSoftwareInstanceInfo*>(targetDataPtr.GetPtr());
		if (targetSoftwarePtr == nullptr){
			errorMessage = QString("Unable to split license. Error: Invalid target license");
			retVal.ok = false;
			retVal.message = errorMessage;
			return retVal;
		}

		// Verify target is a child of the source license
		QByteArray targetParentId = targetSoftwarePtr->GetParentInstanceId();
		if (targetParentId != licenseId){
			errorMessage = QString("Unable to split license. Error: Target license is not a child of source license");
			retVal.ok = false;
			retVal.message = errorMessage;
			return retVal;
		}

		// Verify target belongs to the correct account
		QByteArray targetAccountId = targetSoftwarePtr->GetCustomerId();
		if (targetAccountId != accountId){
			errorMessage = QString("Unable to split license. Error: Target license belongs to different account");
			retVal.ok = false;
			retVal.message = errorMessage;
			return retVal;
		}

		// Add licenses to target
		int targetCurrentCount = targetSoftwarePtr->GetProductCount();
		targetSoftwarePtr->SetProductCount(targetCurrentCount + licenseCount);

		if (!m_softwareProductCollectionCompPtr->SetObjectData(targetLicenseId, *targetSoftwarePtr)){
			errorMessage = QString("Unable to split license. Error: Failed to update target license");
			retVal.message = errorMessage;
			return retVal;
		}

		newLicenseId = targetLicenseId;
	}
	else {
		// Create mode: create new child license
		istd::TUniqueInterfacePtr<imtlic::IProductInstanceInfo> newSoftwareInstancePtr = m_softwareInfoFactCompPtr.CreateInstance();
		if (!newSoftwareInstancePtr.IsValid()){
			errorMessage = QString("Unable to split license. Error: Failed to create new software instance");
			retVal.ok = false;
			retVal.message = errorMessage;
			return retVal;
		}

		prolifedata::COrderedIdentifiableSoftwareInstanceInfo* newSoftwarePtr = dynamic_cast<prolifedata::COrderedIdentifiableSoftwareInstanceInfo*>(newSoftwareInstancePtr.GetPtr());
		if (newSoftwarePtr == nullptr){
			errorMessage = QString("Unable to split license. Error: Failed to cast new software instance");
			retVal.ok = false;
			retVal.message = errorMessage;
			return retVal;
		}

		QByteArray productId = originalSoftwarePtr->GetProductId();

		// Copy properties from original license
		if (!newSoftwarePtr->CopyFrom(*originalSoftwarePtr)){
			errorMessage = QString("Unable to split license. Error: Failed to copy software");
			retVal.ok = false;
			retVal.message = errorMessage;
			return retVal;
		}

		// Generate new UUID for the split license
		newLicenseId = QUuid::createUuid().toString(QUuid::WithoutBraces).toUtf8();
		newSoftwarePtr->SetObjectUuid(newLicenseId);

		newSoftwarePtr->SetupProductInstance(productId, "", accountId);
		newSoftwarePtr->SetProductCount(licenseCount);

		// Generate hierarchical serial number: parent "A" -> child "A-1", "A-2", etc.
		// Find next available index by checking existing serial numbers to avoid duplicates
		QString parentSerialNumber = QString::fromUtf8(originalSoftwarePtr->GetSerialNumber());
		int childIndex = 1;

		imtbase::IComplexCollectionFilter::FieldFilter fieldFilter;
		fieldFilter.fieldId = "ParentInstanceId";
		fieldFilter.filterValue = licenseId;
	
		imtbase::CComplexCollectionFilter complexFilter;
		complexFilter.AddFieldFilter(fieldFilter);
	
		iprm::CParamsSet filterParam;
		filterParam.SetEditableParameter("ComplexFilter", &complexFilter);

		// Get all existing children to find maximum index used
		QByteArrayList childIds = m_softwareProductCollectionCompPtr->GetElementIds(0, -1, &filterParam);
		int maxIndex = 0;
		
		for (const QByteArray& childId : childIds){
			imtbase::IObjectCollection::DataPtr existingChildDataPtr;
			if (m_softwareProductCollectionCompPtr->GetObjectData(childId, existingChildDataPtr)){
				prolifedata::COrderedIdentifiableSoftwareInstanceInfo* existingChildPtr = 
					dynamic_cast<prolifedata::COrderedIdentifiableSoftwareInstanceInfo*>(existingChildDataPtr.GetPtr());
				if (existingChildPtr){
					QString existingSerial = QString::fromUtf8(existingChildPtr->GetSerialNumber());
					// Extract index from serial number (e.g., "A-3" -> 3)
					QString expectedPrefix = parentSerialNumber.isEmpty() ? "" : parentSerialNumber + "-";
					if (existingSerial.startsWith(expectedPrefix)){
						QString indexPart = existingSerial.mid(expectedPrefix.length());
						bool ok;
						int index = indexPart.toInt(&ok);
						if (ok && index > maxIndex){
							maxIndex = index;
						}
					}
				}
			}
		}
		
		childIndex = maxIndex + 1;

		QString newSerialNumber = parentSerialNumber.isEmpty() ? QString::number(childIndex) : QString("%1-%2").arg(parentSerialNumber).arg(childIndex);
		newSoftwarePtr->SetSerialNumber(newSerialNumber.toUtf8());

		newSoftwarePtr->SetOrderId("");
		newSoftwarePtr->SetParentInstanceId(licenseId);

		// Add the new software instance to the collection
		// The split license belongs to the tenant of the source license, which is the tenant of the request
		istd::TDelPtr<imtbase::IOperationContext> operationContextPtr(imtservergql::CreateRequestOperationContext(gqlRequest));
		QByteArray result = m_softwareProductCollectionCompPtr->InsertNewObject("SoftwareProduct", "", "", newSoftwareInstancePtr.GetPtr(), newLicenseId, nullptr, nullptr, operationContextPtr.GetPtr());
		if (result.isEmpty()){
			errorMessage = QString("Unable to split license. Error: Failed to add new license to collection");
			retVal.message = errorMessage;
			return retVal;
		}
	}

	// Update the original license count
	int remainingCount = originalCount - licenseCount;
	originalSoftwarePtr->SetProductCount(remainingCount);

	// Update original software
	if (!m_softwareProductCollectionCompPtr->SetObjectData(licenseId, *originalSoftwarePtr)){
		errorMessage = QString("Unable to split license. Error: Failed to update software");
		retVal.message = errorMessage;
		return retVal;
	}

	retVal.ok = true;
	if (isTransferMode){
		retVal.message = QString("Licenses transferred successfully to existing license ID: %1").arg(QString::fromUtf8(newLicenseId));
	}
	else {
		retVal.message = QString("License split successfully. New license ID: %1").arg(QString::fromUtf8(newLicenseId));
	}

	if (m_userActionManagerCompPtr.IsValid()){
		imtauth::IUserRecentAction::UserInfo userInfo = GetUserInfoFromContext(gqlRequest);

		QString name = m_softwareProductCollectionCompPtr->GetElementInfo(licenseId, imtbase::ICollectionInfo::ElementInfoType::EIT_NAME).toString();

		imtauth::IUserRecentAction::TargetInfo splitOutTargetInfo(licenseId, "SoftwareProduct", "Software Product", "SoftwareProducts", name);
		imtauth::IUserRecentAction::ActionTypeInfo splitOutActionTypeInfo("SplitOut", "Split from license", "Split licenses to another license");

		iser::ISerializableSharedPtr splitOutSerializableSharedPtr(new prolifedata::CSplitOutAction(newLicenseId, originalCount, licenseCount));

		m_userActionManagerCompPtr->CreateUserAction(userInfo, splitOutActionTypeInfo, splitOutTargetInfo, splitOutSerializableSharedPtr);

		name = m_softwareProductCollectionCompPtr->GetElementInfo(newLicenseId, imtbase::ICollectionInfo::ElementInfoType::EIT_NAME).toString();

		imtauth::IUserRecentAction::TargetInfo splitInTargetInfo(newLicenseId, "SoftwareProduct", "Software Product", "SoftwareProducts", name);
		imtauth::IUserRecentAction::ActionTypeInfo splitInActionTypeInfo("SplitIn", "Split into license", "New license from split");

		iser::ISerializableSharedPtr splitInSerializableSharedPtr(new prolifedata::CSplitInAction(licenseId, remainingCount));

		m_userActionManagerCompPtr->CreateUserAction(userInfo, splitInActionTypeInfo, splitInTargetInfo, splitInSerializableSharedPtr);
	}

	return retVal;
}


sdl::V1_0::prolife::CChildLicensesListPayload CSoftwareControllerComp::OnChildLicensesList(
			const sdl::V1_0::prolife::CChildLicensesListGqlRequest& childLicensesRequest,
			const ::imtgql::CGqlRequest& gqlRequest,
			QString& errorMessage) const
{
	sdl::V1_0::prolife::CChildLicensesListPayload retVal;
	retVal.ok = false;

	if (!m_softwareProductCollectionCompPtr.IsValid()){
		errorMessage = QString("Unable to get child licenses. Error: Software product collection is not set");
		retVal.message = errorMessage;
		return retVal;
	}

	sdl::V1_0::prolife::ChildLicensesListRequestArguments inputArguments = childLicensesRequest.GetRequestedArguments();
	if (!inputArguments.input){
		errorMessage = QString("Unable to get child licenses. Error: Invalid input arguments");
		retVal.message = errorMessage;
		return retVal;
	}

	sdl::V1_0::prolife::CChildLicensesListInput& input = *inputArguments.input;

	if (!input.parentLicenseId){
		errorMessage = QString("Unable to get child licenses. Error: Parent license ID is missing");
		retVal.message = errorMessage;
		return retVal;
	}

	QByteArray parentLicenseId = *input.parentLicenseId;

	if (!CheckAccess(gqlRequest, *m_softwareProductCollectionCompPtr, {parentLicenseId}, imtauth::IDocumentShareInfo::DAL_VIEW, errorMessage)){
		retVal.message = errorMessage;
		return retVal;
	}

	imtbase::IComplexCollectionFilter::FieldFilter fieldFilter;
	fieldFilter.fieldId = "ParentInstanceId";
	fieldFilter.filterValue = parentLicenseId;

	imtbase::CComplexCollectionFilter complexFilter;
	complexFilter.AddFieldFilter(fieldFilter);

	iprm::CParamsSet filterParam;
	filterParam.SetEditableParameter("ComplexFilter", &complexFilter);

	// Get all objects from collection and filter by ParentInstanceId
	QByteArrayList allIds = m_softwareProductCollectionCompPtr->GetElementIds(0, -1, &filterParam);

	QList<sdl::V1_0::prolife::CChildLicenseItem> childItems;

	for (const QByteArray& id : std::as_const(allIds)){
		imtbase::IObjectCollection::DataPtr dataPtr;
		if (!m_softwareProductCollectionCompPtr->GetObjectData(id, dataPtr)){
			continue;
		}

		prolifedata::COrderedIdentifiableSoftwareInstanceInfo* softwarePtr = 
			dynamic_cast<prolifedata::COrderedIdentifiableSoftwareInstanceInfo*>(dataPtr.GetPtr());
		
		if (softwarePtr == nullptr){
			continue;
		}

		// Check if this license has the specified parent
		QByteArray currentParentId = softwarePtr->GetParentInstanceId();
		if (currentParentId != parentLicenseId){
			continue;
		}

		sdl::V1_0::prolife::CChildLicenseItem item;

		item.id = id;
		item.productCount = softwarePtr->GetProductCount();

		// Get account ID
		QByteArray customerId = softwarePtr->GetCustomerId();
		if (!customerId.isEmpty()){
			item.accountId = customerId;

			// Try to get account name
			if (m_accountCollectionCompPtr.IsValid()){
				imtbase::IObjectCollection::DataPtr accountDataPtr;
				if (m_accountCollectionCompPtr->GetObjectData(customerId, accountDataPtr)){
					const prolifedata::ICustomerInfo* accountPtr = dynamic_cast<const prolifedata::ICustomerInfo*>(accountDataPtr.GetPtr());
					if (accountPtr != nullptr){
						item.accountName = accountPtr->GetName();
					}
				}
			}
		}

		// Calculate bound and available counts
		int boundCount = 0;
		if (m_hardwareBindingCollectionCompPtr.IsValid()){
			imtbase::IComplexCollectionFilter::FieldFilter arrayFieldFilter;
			arrayFieldFilter.fieldId = "SoftwareIds";
			arrayFieldFilter.filterValue = QVariantList({id});
			arrayFieldFilter.filterOperation = imtbase::IComplexCollectionFilter::FieldOperation::FO_ARRAY_HAS_ANY;

			imtbase::CComplexCollectionFilter arrayComplexFilter;
			arrayComplexFilter.AddFieldFilter(arrayFieldFilter);

			iprm::CParamsSet arrayFilterParam;
			arrayFilterParam.SetEditableParameter("ComplexFilter", &arrayComplexFilter);

			QByteArrayList hardwareBindingIds = m_hardwareBindingCollectionCompPtr->GetElementIds(0, -1, &arrayFilterParam);
			boundCount = hardwareBindingIds.size();
		}
		
		int totalCount = softwarePtr->GetProductCount();
		item.boundCount = boundCount;
		item.availableCount = totalCount - boundCount;
		
		// Check if bound to hardware
		QByteArray serialNumber = softwarePtr->GetSerialNumber();
		item.softwareId = serialNumber;

		childItems.append(item);
	}

	retVal.items.Emplace().FromList(childItems);
	retVal.ok = true;
	retVal.message = QString("Found %1 child license(s)").arg(childItems.size());

	return retVal;
}


sdl::V1_0::prolife::CRevokeLicensePayload CSoftwareControllerComp::OnRevokeLicense(
			const sdl::V1_0::prolife::CRevokeLicenseGqlRequest& revokeLicenseRequest,
			const ::imtgql::CGqlRequest& gqlRequest,
			QString& errorMessage) const
{
	sdl::V1_0::prolife::CRevokeLicensePayload retVal;
	retVal.ok = false;

	if (!m_softwareProductCollectionCompPtr.IsValid()){
		errorMessage = QString("Unable to revoke license. Error: Software product collection is not set");
		retVal.message = errorMessage;
		return retVal;
	}

	sdl::V1_0::prolife::RevokeLicenseRequestArguments inputArguments = revokeLicenseRequest.GetRequestedArguments();
	if (!inputArguments.input){
		errorMessage = QString("Unable to revoke license. Error: Invalid input arguments");
		retVal.message = errorMessage;
		return retVal;
	}

	sdl::V1_0::prolife::CRevokeLicenseInput& input = *inputArguments.input;

	if (!input.childLicenseId){
		errorMessage = QString("Unable to revoke license. Error: Child license ID is missing");
		retVal.message = errorMessage;
		return retVal;
	}

	if (!input.revokeCount){
		errorMessage = QString("Unable to revoke license. Error: Revoke count is missing");
		retVal.message = errorMessage;
		return retVal;
	}

	QByteArray childLicenseId = *input.childLicenseId;
	int revokeCount = *input.revokeCount;

	if (!CheckAccess(gqlRequest, *m_softwareProductCollectionCompPtr, {childLicenseId}, imtauth::IDocumentShareInfo::DAL_OWNER, errorMessage)){
		retVal.message = errorMessage;
		return retVal;
	}

	if (revokeCount <= 0){
		errorMessage = QString("Unable to revoke license. Error: Revoke count must be greater than 0");
		retVal.message = errorMessage;
		return retVal;
	}

	// Get the child license
	imtbase::IObjectCollection::DataPtr childDataPtr;
	if (!m_softwareProductCollectionCompPtr->GetObjectData(childLicenseId, childDataPtr)){
		errorMessage = QString("Unable to revoke license. Error: Child license not found with ID '%1'").arg(QString::fromUtf8(childLicenseId));
		retVal.message = errorMessage;
		return retVal;
	}

	prolifedata::COrderedIdentifiableSoftwareInstanceInfo* childSoftwarePtr = 
		dynamic_cast<prolifedata::COrderedIdentifiableSoftwareInstanceInfo*>(childDataPtr.GetPtr());
	
	if (childSoftwarePtr == nullptr){
		errorMessage = QString("Unable to revoke license. Error: Invalid child software instance");
		retVal.message = errorMessage;
		return retVal;
	}

	// Calculate how many licenses are bound to hardware
	int boundCount = 0;
	if (m_hardwareBindingCollectionCompPtr.IsValid()){
		imtbase::IComplexCollectionFilter::FieldFilter arrayFieldFilter;
		arrayFieldFilter.fieldId = "SoftwareIds";
		arrayFieldFilter.filterValue = QVariantList({childLicenseId});
		arrayFieldFilter.filterOperation = imtbase::IComplexCollectionFilter::FieldOperation::FO_ARRAY_HAS_ANY;

		imtbase::CComplexCollectionFilter arrayComplexFilter;
		arrayComplexFilter.AddFieldFilter(arrayFieldFilter);

		iprm::CParamsSet arrayFilterParam;
		arrayFilterParam.SetEditableParameter("ComplexFilter", &arrayComplexFilter);

		QByteArrayList hardwareBindingIds = m_hardwareBindingCollectionCompPtr->GetElementIds(0, -1, &arrayFilterParam);
		boundCount = hardwareBindingIds.size();
	}

	int currentChildCount = childSoftwarePtr->GetProductCount();
	int availableCount = currentChildCount - boundCount;

	// Check if we can revoke the requested count
	if (revokeCount > availableCount){
		errorMessage = QString("Unable to revoke license. Error: Revoke count (%1) exceeds available count (%2). %3 licenses are bound to hardware.").arg(revokeCount).arg(availableCount).arg(boundCount);
		retVal.message = errorMessage;
		return retVal;
	}

	// Get parent license ID
	QByteArray parentLicenseId = childSoftwarePtr->GetParentInstanceId();
	if (parentLicenseId.isEmpty()){
		errorMessage = QString("Unable to revoke license. Error: Child license has no parent");
		retVal.message = errorMessage;
		return retVal;
	}

	// Get parent license
	imtbase::IObjectCollection::DataPtr parentDataPtr;
	if (!m_softwareProductCollectionCompPtr->GetObjectData(parentLicenseId, parentDataPtr)){
		errorMessage = QString("Unable to revoke license. Error: Parent license not found with ID '%1'").arg(QString::fromUtf8(parentLicenseId));
		retVal.message = errorMessage;
		return retVal;
	}

	prolifedata::COrderedIdentifiableSoftwareInstanceInfo* parentSoftwarePtr = 
		dynamic_cast<prolifedata::COrderedIdentifiableSoftwareInstanceInfo*>(parentDataPtr.GetPtr());
	
	if (parentSoftwarePtr == nullptr){
		errorMessage = QString("Unable to revoke license. Error: Invalid parent software instance");
		retVal.message = errorMessage;
		return retVal;
	}

	// Update parent license count
	int currentParentCount = parentSoftwarePtr->GetProductCount();
	parentSoftwarePtr->SetProductCount(currentParentCount + revokeCount);
	
	if (!m_softwareProductCollectionCompPtr->SetObjectData(parentLicenseId, *parentSoftwarePtr)){
		errorMessage = QString("Unable to revoke license. Error: Failed to update parent license");
		retVal.message = errorMessage;
		return retVal;
	}

	// Update or delete child license
	// Check if child has its own children
	bool hasGrandchildren = false;
	imtbase::IComplexCollectionFilter::FieldFilter grandchildFilter;
	grandchildFilter.fieldId = "ParentInstanceId";
	grandchildFilter.filterValue = childLicenseId;
	
	imtbase::CComplexCollectionFilter grandchildComplexFilter;
	grandchildComplexFilter.AddFieldFilter(grandchildFilter);
	
	iprm::CParamsSet grandchildFilterParam;
	grandchildFilterParam.SetEditableParameter("ComplexFilter", &grandchildComplexFilter);
	
	int grandchildCount = m_softwareProductCollectionCompPtr->GetElementsCount(&grandchildFilterParam);
	hasGrandchildren = (grandchildCount > 0);
	
	// Only delete if revoking all available licenses AND no licenses are bound AND no children exist
	if (revokeCount == availableCount && boundCount == 0 && !hasGrandchildren){
		// Remove child license entirely (no licenses left and no children)
		if (!m_softwareProductCollectionCompPtr->RemoveElements({childLicenseId})){
			errorMessage = QString("Unable to revoke license. Error: Failed to remove child license");
			retVal.message = errorMessage;
			// Try to rollback parent update
			parentSoftwarePtr->SetProductCount(currentParentCount);
			if (!m_softwareProductCollectionCompPtr->SetObjectData(parentLicenseId, *parentSoftwarePtr)){
				errorMessage += QString(". CRITICAL: Rollback failed - parent license count may be inconsistent");
				retVal.message = errorMessage;
			}
			return retVal;
		}
		retVal.message = QString("License revoked successfully. Child license removed.");
	}
	else {
		// Update child license count (either some available left, or some are bound, or has children)
		childSoftwarePtr->SetProductCount(currentChildCount - revokeCount);
		
		if (!m_softwareProductCollectionCompPtr->SetObjectData(childLicenseId, *childSoftwarePtr)){
			errorMessage = QString("Unable to revoke license. Error: Failed to update child license");
			retVal.message = errorMessage;
			// Try to rollback parent update
			parentSoftwarePtr->SetProductCount(currentParentCount);
			if (!m_softwareProductCollectionCompPtr->SetObjectData(parentLicenseId, *parentSoftwarePtr)){
				errorMessage += QString(". CRITICAL: Rollback failed - parent license count may be inconsistent");
				retVal.message = errorMessage;
			}
			return retVal;
		}
		
		if (hasGrandchildren && currentChildCount - revokeCount == 0){
			retVal.message = QString("License revoked successfully. %1 license(s) returned to parent. Child license kept with 0 available (has sub-licenses).").arg(revokeCount);
		}
		else {
			retVal.message = QString("License revoked successfully. %1 license(s) returned to parent.").arg(revokeCount);
		}
	}

	retVal.ok = true;

	// Record the revoke operation as user actions (following the split pattern)
	if (m_userActionManagerCompPtr.IsValid()){
		imtauth::IUserRecentAction::UserInfo userInfo = GetUserInfoFromContext(gqlRequest);

		// RevokeOut action - from child license (licenses leaving)
		QString childName = m_softwareProductCollectionCompPtr->GetElementInfo(childLicenseId, imtbase::ICollectionInfo::ElementInfoType::EIT_NAME).toString();

		imtauth::IUserRecentAction::TargetInfo revokeOutTargetInfo(childLicenseId, "SoftwareProduct", "Software Product", "SoftwareProducts", childName);
		imtauth::IUserRecentAction::ActionTypeInfo revokeOutActionTypeInfo("RevokeOut", "Revoke from license", "Revoke licenses to parent license");

		iser::ISerializableSharedPtr revokeOutSerializableSharedPtr(new prolifedata::CRevokeOutAction(parentLicenseId, currentChildCount, revokeCount));

		m_userActionManagerCompPtr->CreateUserAction(userInfo, revokeOutActionTypeInfo, revokeOutTargetInfo, revokeOutSerializableSharedPtr);

		// RevokeIn action - to parent license (licenses returning)
		QString parentName = m_softwareProductCollectionCompPtr->GetElementInfo(parentLicenseId, imtbase::ICollectionInfo::ElementInfoType::EIT_NAME).toString();

		imtauth::IUserRecentAction::TargetInfo revokeInTargetInfo(parentLicenseId, "SoftwareProduct", "Software Product", "SoftwareProducts", parentName);
		imtauth::IUserRecentAction::ActionTypeInfo revokeInActionTypeInfo("RevokeIn", "Revoke into license", "Licenses returned from child");

		int newParentCount = currentParentCount + revokeCount;
		iser::ISerializableSharedPtr revokeInSerializableSharedPtr(new prolifedata::CRevokeInAction(childLicenseId, newParentCount));

		m_userActionManagerCompPtr->CreateUserAction(userInfo, revokeInActionTypeInfo, revokeInTargetInfo, revokeInSerializableSharedPtr);
	}
	
	return retVal;
}


// Helper method to extract user info from GQL request context
imtauth::IUserRecentAction::UserInfo CSoftwareControllerComp::GetUserInfoFromContext(const ::imtgql::CGqlRequest& gqlRequest) const
{
	imtauth::IUserRecentAction::UserInfo userInfo;

	const imtgql::IGqlContext* gqlContextPtr = gqlRequest.GetRequestContext();
	if (gqlContextPtr != nullptr){
		userInfo.id = gqlContextPtr->GetUserId();

		const imtauth::IUserInfo* userInfoPtr = gqlContextPtr->GetUserInfo();
		if (userInfoPtr != nullptr){
			userInfo.name = userInfoPtr->GetName();
		}
	}

	return userInfo;
}



bool CSoftwareControllerComp::CheckAccess(
			const imtgql::CGqlRequest& gqlRequest,
			const imtbase::IObjectCollection& collection,
			const QByteArrayList& objectIds,
			imtauth::IDocumentShareInfo::AccessLevel accessLevel,
			QString& errorMessage) const
{
	if (imtservergql::HasObjectAccess(collection, m_documentShareManagerCompPtr.GetPtr(), gqlRequest, objectIds, accessLevel)){
		return true;
	}

	// The objects of other organizations are reported as missing, not as forbidden
	errorMessage = accessLevel == imtauth::IDocumentShareInfo::DAL_VIEW
				? QStringLiteral("Object does not exist")
				: QStringLiteral("Object does not exist or the organization may not change it");

	return false;
}

} // namespace prolifegql


