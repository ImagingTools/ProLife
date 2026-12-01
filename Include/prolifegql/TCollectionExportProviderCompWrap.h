#pragma once


// Qt includes
#include <QtCore/QJsonDocument>

// ACF includes
#include <iser/ISerializable.h>
#include <iser/CJsonMemWriteArchive.h>

// ProLife includes
#include <prolifegql/ICollectionExportProvider.h>


namespace prolifegql
{


/**
	Implementation of ICollectionExportProvider for a controller of a list query
	(derived from imtservergql::CObjectCollectionControllerCompBase).
	The export filters are prepared by the same method as the filters of the list query (PrepareFilters).
*/
template <class Base>
class TCollectionExportProviderCompWrap:
			public Base,
			virtual public ICollectionExportProvider
{
public:
	typedef Base BaseClass;

	I_BEGIN_COMPONENT(TCollectionExportProviderCompWrap);
		I_REGISTER_INTERFACE(ICollectionExportProvider);
	I_END_COMPONENT;

	// reimplemented (prolifegql::ICollectionExportProvider)
	virtual const imtbase::IObjectCollection* GetExportCollection() const override;
	virtual bool CreateExportFilterParams(
				const imtgql::CGqlRequest& gqlRequest,
				const imtgql::CGqlParamObject& selectionParams,
				iprm::CParamsSet& filterParams) const override;
	virtual bool GetDocumentJson(const QByteArray& objectId, QJsonObject& document) const override;
};


// public methods

// reimplemented (prolifegql::ICollectionExportProvider)

template <class Base>
const imtbase::IObjectCollection* TCollectionExportProviderCompWrap<Base>::GetExportCollection() const
{
	return this->m_objectCollectionCompPtr.IsValid() ? this->m_objectCollectionCompPtr.GetPtr() : nullptr;
}


template <class Base>
bool TCollectionExportProviderCompWrap<Base>::CreateExportFilterParams(
			const imtgql::CGqlRequest& gqlRequest,
			const imtgql::CGqlParamObject& selectionParams,
			iprm::CParamsSet& filterParams) const
{
	this->PrepareFilters(gqlRequest, selectionParams, filterParams);

	// without the tenant filter the user could get the documents of other tenants
	const bool isTenantFilterEnabled = this->m_tenantFilterEnabledAttrPtr.IsValid() ? *this->m_tenantFilterEnabledAttrPtr : false;
	if (isTenantFilterEnabled && filterParams.GetParameter("TenantFilter") == nullptr){
		return false;
	}

	return true;
}


template <class Base>
bool TCollectionExportProviderCompWrap<Base>::GetDocumentJson(const QByteArray& objectId, QJsonObject& document) const
{
	const imtbase::IObjectCollection* collectionPtr = GetExportCollection();
	if (collectionPtr == nullptr){
		return false;
	}

	imtbase::IObjectCollection::DataPtr dataPtr;
	if (!collectionPtr->GetObjectData(objectId, dataPtr)){
		return false;
	}

	iser::ISerializable* serializablePtr = dynamic_cast<iser::ISerializable*>(dataPtr.GetPtr());
	if (serializablePtr == nullptr){
		return false;
	}

	// the JSON archive with the version info of the collection is the format of the "Document" column of the database
	iser::CJsonMemWriteArchive archive(this->m_versionInfoCompPtr.IsValid() ? this->m_versionInfoCompPtr.GetPtr() : nullptr, false);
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


} // namespace prolifegql


