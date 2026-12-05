#pragma once


#include <functional>

// Qt includes
#include <QtCore/QJsonObject>

// ACF includes
#include <istd/IPolymorphic.h>
#include <iprm/CParamsSet.h>

// ImtCore includes
#include <imtbase/IObjectCollection.h>
#include <imtgql/CGqlRequest.h>
#include <imtgql/CGqlParamObject.h>


namespace prolifegql
{


/**
	Access to the documents of a table for the export (see CCollectionExportControllerComp).
	It is provided by the controller of the list query of the table, so the export selects
	the same documents as the list query.
*/
class ICollectionExportProvider: virtual public istd::IPolymorphic
{
public:
	using Columns = QList<QPair<QByteArray, QString>>;
	using RowReader = std::function<bool(const imtbase::IObjectCollectionIterator&, QJsonObject&, QString&)>;

	virtual Columns GetExportColumns(const imtgql::CGqlRequest& gqlRequest, QString& errorMessage) const = 0;
	virtual RowReader CreateExportRowReader(
				const imtgql::CGqlRequest& gqlRequest,
				const QByteArray& listCommandId,
				const Columns& columns,
				QString& errorMessage) const = 0;

	/**
		Get the collection of the table.
	*/
	virtual const imtbase::IObjectCollection* GetExportCollection() const = 0;

	/**
		Create the filter params of the export in the same way as for the list query of the table:
		tenant and sharing filter, group filter, fixed filters of the collection, filter and sorting
		of the table and the registered selection params (with their field mappings).
		\param selectionParams	the selection params or the view params sent by the table
	*/
	virtual bool CreateExportFilterParams(
				const imtgql::CGqlRequest& gqlRequest,
				const imtgql::CGqlParamObject& selectionParams,
				iprm::CParamsSet& filterParams) const = 0;
};


} // namespace prolifegql


