#pragma once


// ACF includes
#include <icomp/CComponentBase.h>
#include <iqt/iqt.h>

// ImtCore includes
#include <imtgql/IGqlContext.h>
#include <GeneratedFiles/imtbasesdl/SDL/1.0/CPP/ImtCollection.h>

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

	I_BEGIN_BASE_COMPONENT(TCollectionExportProviderCompWrap);
		I_REGISTER_INTERFACE(ICollectionExportProvider);
	I_END_COMPONENT;

	// reimplemented (prolifegql::ICollectionExportProvider)
	virtual Columns GetExportColumns(const imtgql::CGqlRequest& gqlRequest, QString& errorMessage) const override;
	virtual RowReader CreateExportRowReader(
				const imtgql::CGqlRequest& gqlRequest,
				const QByteArray& listCommandId,
				const Columns& columns,
				QString& errorMessage) const override;
	virtual const imtbase::IObjectCollection* GetExportCollection() const override;
	virtual bool CreateExportFilterParams(
				const imtgql::CGqlRequest& gqlRequest,
				const imtgql::CGqlParamObject& selectionParams,
				iprm::CParamsSet& filterParams) const override;
};


// public methods

// reimplemented (prolifegql::ICollectionExportProvider)

template <class Base>
ICollectionExportProvider::Columns TCollectionExportProviderCompWrap<Base>::GetExportColumns(
			const imtgql::CGqlRequest& gqlRequest, QString& errorMessage) const
{
	using namespace sdl::V1_0::imtbase;
	const CGetCollectionHeadersGqlRequest headersRequest(gqlRequest, true);
	const CGetCollectionHeadersPayload payload = this->OnGetCollectionHeaders(headersRequest, gqlRequest, errorMessage);
	Columns columns;
	if (payload.headers){
		for (const CHeaderInfo& header : payload.headers->ToList()){
			if (header.id && header.name){
				columns.append(qMakePair(*header.id, *header.name));
			}
		}
	}

	return columns;
}


template <class Base>
ICollectionExportProvider::RowReader TCollectionExportProviderCompWrap<Base>::CreateExportRowReader(
			const imtgql::CGqlRequest& gqlRequest,
			const QByteArray& listCommandId,
			const Columns& columns,
			QString& errorMessage) const
{
	imtgql::CGqlRequest listRequest(gqlRequest);
	listRequest.SetCommandId(listCommandId);
	listRequest.SetParams(imtgql::CGqlParamObject());

	imtgql::CGqlFieldObject fields;
	for (const auto& column : columns){
		fields.InsertField(column.first);
	}
	const bool softwareStatus = listCommandId == "SoftwareProductsList" && fields.GetFieldIds().contains("status");
	if (softwareStatus){
		fields.InsertField("inUse");
		fields.InsertField("isPaired");
	}
	listRequest.AddField("items", fields);

	const auto setup = this->CreateGqlItemSetupContext(listRequest, errorMessage);
	if (!setup || !errorMessage.isEmpty()){
		return {};
	}

	const auto translate = [this, &gqlRequest](const QByteArray& source){
		const auto* contextPtr = gqlRequest.GetRequestContext();
		return contextPtr != nullptr && this->m_translationManagerCompPtr.IsValid()
			? iqt::GetTranslation(this->m_translationManagerCompPtr.GetPtr(), source, contextPtr->GetLanguageId(), QByteArrayLiteral("TableExportController"))
			: QString::fromUtf8(source);
	};
	const auto inUse = softwareStatus ? translate("In use") : QString();
	const auto paired = softwareStatus ? translate("Paired") : QString();
	const auto notPaired = softwareStatus ? translate("Not paired") : QString();

	return [this, listRequest, setup, softwareStatus, inUse, paired, notPaired](
				const imtbase::IObjectCollectionIterator& iterator, QJsonObject& row, QString& rowError){
		if (!this->SetupGqlItemWithContext(listRequest, setup, row, &iterator, rowError)){
			return false;
		}
		if (softwareStatus){
			const QString bindingStatus = row.value(QStringLiteral("isPaired")).toBool() ? paired : notPaired;
			row.insert(QStringLiteral("status"), row.value(QStringLiteral("inUse")).toBool() ? inUse : bindingStatus);
		}

		return true;
	};
}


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


} // namespace prolifegql


