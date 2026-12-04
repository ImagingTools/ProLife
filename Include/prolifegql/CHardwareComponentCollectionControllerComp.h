#pragma once


// ProLife includes
#include <prolifegql/TCollectionExportProviderCompWrap.h>
#include <prolifedata/IHardwareComponentInfo.h>
#include <GeneratedFiles/prolifesdl/SDL/1.0/CPP/HardwareComponents.h>


namespace prolifegql
{


/**
	GraphQL access to the catalog of hardware components (list, get, add, update).
*/
class CHardwareComponentCollectionControllerComp: public TCollectionExportProviderCompWrap<sdl::V1_0::prolife::CHardwareComponentCollectionControllerCompBase>
{
public:
	typedef TCollectionExportProviderCompWrap<sdl::V1_0::prolife::CHardwareComponentCollectionControllerCompBase> BaseClass;

	I_BEGIN_COMPONENT(CHardwareComponentCollectionControllerComp);
		I_ASSIGN(m_componentInfoFactCompPtr, "HardwareComponentFactory", "Factory of new hardware components", true, "HardwareComponentFactory");
		I_ASSIGN(m_companyCollectionCompPtr, "CompanyCollection", "Companies: the manufacturer and the suppliers of a component are checked against it and shown by name", true, "CompanyCollection");
	I_END_COMPONENT;

protected:
	/**
		A component has a part number and a name, and refers to existing vendors only.
	*/
	bool CheckComponent(const prolifedata::IHardwareComponentInfo& componentInfo, QString& errorMessage) const;

	// reimplemented (imtservergql::CObjectCollectionControllerCompBase)
	virtual QByteArray GetObjectTypeIdFromRequest(const imtgql::CGqlRequest& gqlRequest) const override;
	virtual QString GetObjectNameFromRequest(const imtgql::CGqlRequest& gqlRequest) const override;

	// reimplemented (sdl::V1_0::prolife::CHardwareComponentCollectionControllerCompBase)
	virtual bool CreateRepresentationFromObject(
				const imtbase::IObjectCollectionIterator& objectCollectionIterator,
				const sdl::V1_0::prolife::CHardwareComponentsListGqlRequest& listRequest,
				sdl::V1_0::prolife::CHardwareComponentItem& representationObject,
				QString& errorMessage) const override;
	virtual istd::IChangeableUniquePtr CreateObjectFromRepresentation(
				const sdl::V1_0::prolife::CHardwareComponentData& representation,
				QByteArray& newObjectId,
				QString& errorMessage) const override;
	virtual bool CreateRepresentationFromObject(
				const istd::IChangeable& data,
				const sdl::V1_0::prolife::CGetHardwareComponentItemGqlRequest& itemRequest,
				sdl::V1_0::prolife::CHardwareComponentData& representationPayload,
				QString& errorMessage) const override;
	virtual bool UpdateObjectFromRepresentationRequest(
				const ::imtgql::CGqlRequest& rawGqlRequest,
				const sdl::V1_0::prolife::CUpdateHardwareComponentGqlRequest& updateRequest,
				istd::IChangeable& object,
				QString& errorMessage) const override;

private:
	I_FACT(prolifedata::IHardwareComponentInfo, m_componentInfoFactCompPtr);
	I_REF(imtbase::IObjectCollection, m_companyCollectionCompPtr);
};


} // namespace prolifegql


