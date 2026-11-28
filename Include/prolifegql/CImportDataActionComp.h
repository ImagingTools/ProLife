#pragma once


// Qt includes
#include <QtCore/QJsonArray>
#include <QtCore/QJsonObject>
#include <QtCore/QMap>

// ImtCore includes
#include <imtassistgql/CGqlAssistantActionCompBase.h>


namespace prolifegql
{


/**
	Changing assistant action \c prolife.importData: imports customers, devices and licenses from another
	system (an ERP, a spreadsheet) in one confirmed step. It is meant for an AI client (e.g. Claude over MCP)
	that reads the data of the other system, maps it to the fields of this action and calls it in batches.

	Records are matched by their natural keys: accounts by Customer-ID, devices by serial number (the MAC
	address must not belong to another device), licenses by license number. A matched record is updated with
	the given non-empty fields that differ, a missing one is created; an import never duplicates a record.

	Devices and licenses get their customer from an order, so the action keeps one import order per customer
	and source system (Delivery-ID \c IMP-<SOURCE>-<Customer-ID>, status Closed). New devices and licenses are
	created as new lines of that order; existing ones without an order are linked to it. A device or license
	that belongs to another customer keeps it and is reported.

	A model, configuration, software product or license type missing from the shared catalog is created as a
	placeholder named "[Imported] <name>", to be cleaned up in the catalog later.

	Everything is done by the GraphQL handlers of the application with the rights of the user, inside one
	document action of the journal: the whole import can be rolled back with \c changes.rollback.
	The preview carries a state token of the resolved plan: if data changed in the meantime, the apply is
	refused as stale.

	\ingroup prolifegql
*/
class CImportDataActionComp: public imtassistgql::CGqlAssistantActionCompBase
{
public:
	typedef imtassistgql::CGqlAssistantActionCompBase BaseClass;

	enum
	{
		/**
			Maximum number of customers, devices and licenses of one call together.
		*/
		MAX_RECORDS = 300,

		/**
			Page size of the catalog lists.
		*/
		CATALOG_PAGE_SIZE = 500,

		/**
			Maximum number of catalog pages read per list.
		*/
		MAX_CATALOG_PAGES = 20,

		/**
			Maximum number of rows of the preview that name single records.
		*/
		MAX_PREVIEW_ROWS = 60
	};

	I_BEGIN_COMPONENT(CImportDataActionComp);
		I_ASSIGN(m_orderDescriptionAttrPtr, "OrderDescription", "Description of the import orders; %1 is the source system", true, "Import from %1");
	I_END_COMPONENT;

	CImportDataActionComp();

	// reimplemented (imtassist::IAssistantAction)
	virtual QByteArray GetActionId() const override;
	virtual QString GetDescription() const override;
	virtual ActionKind GetActionKind() const override;
	virtual const imtassist::CParameterSchema& GetParameterSchema() const override;
	virtual const imtassist::CParameterSchema& GetResultSchema() const override;
	virtual bool CheckAccess(const imtassist::CAssistantRequestContext& context, const QJsonObject& parameters) const override;
	virtual ExecutionStatus PrepareChange(
				const imtassist::CAssistantRequestContext& context,
				const QJsonObject& parameters,
				ChangePreview& preview,
				QString& userError) override;
	virtual ExecutionStatus ApplyChange(
				const imtassist::CAssistantRequestContext& context,
				const QJsonObject& parameters,
				const QByteArray& stateToken,
				Result& result,
				QString& userError) override;

	/**
		Normalize a MAC address to lower case aa:bb:cc:dd:ee:ff; empty if it is not a MAC address.
	*/
	static QString NormalizeMacAddress(const QString& macAddress);

	/**
		Delivery-ID of the import order of a customer.
	*/
	static QString CreateImportOrderId(const QString& sourceSystem, const QString& customerId);

protected:
	/**
		Entry of the catalog: a product, a hardware configuration or a license type.
	*/
	struct CatalogEntry
	{
		QByteArray uuid;
		QString name;
		QByteArray businessId;
		/**
			Key of the product of a configuration or license type.
		*/
		QString productKey;
		bool isNew = false;
	};

	struct CustomerRecord
	{
		QString customerId;
		QJsonObject input;
		QByteArray accountUuid;
		QString name;
		bool isNew = false;
		bool isInInput = false;
		QStringList changedFields;
		/**
			The account as read by AccountItem, for an update.
		*/
		QJsonObject existingItem;
	};

	struct OrderRecord
	{
		QString customerId;
		QString deliveryId;
		QByteArray orderUuid;
		bool isNew = false;
		QJsonObject existingItem;
	};

	struct DeviceRecord
	{
		QString serialNumber;
		QString macAddress;
		QString description;
		QString customerId;
		QString configurationKey;
		QByteArray deviceUuid;
		bool isNew = false;
		bool isLinkedToOrder = false;
		QStringList changedFields;
		QString note;
	};

	struct LicenseRecord
	{
		QString licenseNumber;
		QString customerId;
		QString licenseTypeKey;
		QString expiration;
		int seats = 1;
		QString deviceSerialNumber;
		QByteArray licenseUuid;
		bool isNew = false;
		bool isLinkedToOrder = false;
		QStringList changedFields;
		QString note;
	};

	struct BindingRecord
	{
		QString deviceSerialNumber;
		QByteArray deviceUuid;
		QString productKey;
		QByteArrayList existingLicenseUuids;
		QStringList newLicenseNumbers;
	};

	/**
		Resolved plan of an import.
	*/
	struct Plan
	{
		QString sourceSystem;
		QMap<QString, CatalogEntry> products;
		QMap<QString, CatalogEntry> configurations;
		QMap<QString, CatalogEntry> licenseTypes;
		QMap<QString, CustomerRecord> customers;
		QMap<QString, OrderRecord> orders;
		QList<DeviceRecord> devices;
		QList<LicenseRecord> licenses;
		QList<BindingRecord> bindings;

		QByteArray CreateStateToken() const;
		QByteArrayList GetRequiredPermissions() const;
		int GetOperationCount() const;
	};

	/**
		Validate the input and resolve it against the data of the application.
		\param userError	Error for the user; it may name the keys of the input, never data of other records.
		\return ES_SUCCEEDED, ES_ACCESS_DENIED or ES_FAILED (also for invalid input).
	*/
	ExecutionStatus ResolvePlan(
				const imtassist::CAssistantRequestContext& context,
				const QJsonObject& parameters,
				Plan& plan,
				QString& userError) const;

	void CreatePreview(const Plan& plan, ChangePreview& preview) const;

	/**
		Execute the plan. Stops at the first failed operation.
		\return Number of applied operations.
	*/
	int ExecutePlan(
				const imtassist::CAssistantRequestContext& context,
				Plan& plan,
				const QByteArray& documentActionId,
				QString& failedOperation) const;

	bool ReadList(
				const imtassist::CAssistantRequestContext& context,
				const QByteArray& command,
				const QByteArray& inputType,
				const QByteArray& itemFields,
				const QString& text,
				const QStringList& textFieldIds,
				int count,
				int offset,
				QJsonArray& items,
				QString& error) const;
	bool ReadCatalogList(
				const imtassist::CAssistantRequestContext& context,
				const QByteArray& command,
				const QByteArray& inputType,
				const QByteArray& itemFields,
				QJsonArray& items,
				QString& error) const;
	bool ReadItem(
				const imtassist::CAssistantRequestContext& context,
				const QByteArray& command,
				const QByteArray& inputType,
				const QByteArray& fields,
				const QByteArray& id,
				QJsonObject& item,
				QString& error) const;
	bool Mutate(
				const imtassist::CAssistantRequestContext& context,
				const QByteArray& command,
				const QByteArray& inputType,
				const QJsonObject& input,
				const QByteArray& documentActionId,
				QString& error) const;

private:
	I_TEXTATTR(m_orderDescriptionAttrPtr);

	imtassist::CParameterSchema m_parameterSchema;
	imtassist::CParameterSchema m_resultSchema;
};


} // namespace prolifegql


