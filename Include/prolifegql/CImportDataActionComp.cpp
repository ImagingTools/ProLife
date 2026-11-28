#include <prolifegql/CImportDataActionComp.h>


// Qt includes
#include <QtCore/QCryptographicHash>
#include <QtCore/QDate>
#include <QtCore/QJsonDocument>
#include <QtCore/QRegularExpression>
#include <QtCore/QSet>
#include <QtCore/QUuid>


namespace prolifegql
{


namespace
{


const QString s_hardwareCategory = QStringLiteral("Hardware");
const QString s_softwareCategory = QStringLiteral("Software");
const QString s_importedPrefix = QStringLiteral("[Imported] ");
const QString s_defaultEntryName = QStringLiteral("Standard");
const QString s_logCategory = QStringLiteral("AssistantImport");

const QByteArray s_orderAddPermission = QByteArrayLiteral("/OrderManagement/Edit/Add");
const QByteArray s_accountAddPermission = QByteArrayLiteral("/AccountManagement/Edit/Add");

const QStringList s_accountFields = {
	QStringLiteral("name"),
	QStringLiteral("email"),
	QStringLiteral("description"),
	QStringLiteral("companyName"),
	QStringLiteral("country"),
	QStringLiteral("city"),
	QStringLiteral("postalCode"),
	QStringLiteral("street"),
	QStringLiteral("website")};

const QByteArray s_accountItemFields = "id name customerId description email companyName country city postalCode street groups website isCustomer isManufacturer isSupplier";
const QByteArray s_orderItemFields = "id name description orderId purchaseId customerId orderStatus orderProducts { id productUuid licenseUuid categoryId serialNumber macAddress expiration isMultiple productCount } customerRoles { customerId roleType }";
const QByteArray s_deviceItemFields = "id name description macAddress serialNumber deviceType orderId licenseName project productionStatus internalUse";
const QByteArray s_licenseItemFields = "id productId serialNumber project orderUuid licenseUuid expiration internalUse isMultiple productCount parentInstanceId customerId";


QString Normalize(const QString& text)
{
	return text.simplified().toCaseFolded();
}


QString GetString(const QJsonObject& object, const QString& key)
{
	return object.value(key).toString().trimmed();
}


QString GetId(const QJsonObject& object, const QString& key)
{
	return object.value(key).toObject().value(QStringLiteral("id")).toString();
}


QByteArray CreateBusinessId(const QString& key)
{
	return "IMP-" + QCryptographicHash::hash(key.toUtf8(), QCryptographicHash::Sha256).toHex().left(12).toUpper();
}


QString CreatePlaceholderName(const QString& name)
{
	if (Normalize(name).startsWith(Normalize(s_importedPrefix))){
		return name.simplified();
	}

	return s_importedPrefix + name.simplified();
}


QString ConvertExpirationToItemFormat(const QString& isoDate)
{
	const QDate date = QDate::fromString(isoDate, QStringLiteral("yyyy-MM-dd"));

	return date.isValid() ? date.toString(QStringLiteral("dd.MM.yyyy")) : QString();
}


imtassist::CParameterSchema::Field CreateField(
			const QString& name,
			imtassist::CParameterSchema::FieldType type,
			bool isRequired,
			const QString& description,
			int maxLength = 200)
{
	imtassist::CParameterSchema::Field field;
	field.name = name;
	field.type = type;
	field.isRequired = isRequired;
	field.description = description;
	field.maxLength = maxLength;

	return field;
}


/**
	Find the catalog items with a name, first the exact name, then the placeholder name.
*/
QJsonArray FindByName(const QJsonArray& items, const QString& name, const QStringList& nameKeys)
{
	for (const QString& searchedName: {name, CreatePlaceholderName(name)}){
		QJsonArray found;
		for (const QJsonValue& value: items){
			const QJsonObject item = value.toObject();
			for (const QString& key: nameKeys){
				if (!GetString(item, key).isEmpty() && (Normalize(GetString(item, key)) == Normalize(searchedName))){
					found.append(item);

					break;
				}
			}
		}

		if (!found.isEmpty()){
			return found;
		}
	}

	return QJsonArray();
}


QString GetItemName(const QJsonObject& item, const QStringList& nameKeys)
{
	for (const QString& key: nameKeys){
		if (!GetString(item, key).isEmpty()){
			return GetString(item, key);
		}
	}

	return QString();
}


} // anonymous namespace


CImportDataActionComp::CImportDataActionComp()
	:m_parameterSchema("prolife.importData.parameters", 1),
	m_resultSchema("prolife.importData.result", 1)
{
	typedef imtassist::CParameterSchema Schema;

	std::shared_ptr<Schema> customerSchemaPtr = std::make_shared<Schema>("prolife.importData.customer", 1);
	customerSchemaPtr->AddField(CreateField("customerId", Schema::FT_STRING, true, "Customer number in the source system; stored as Customer-ID and used to find the account again.", 64));
	customerSchemaPtr->AddField(CreateField("name", Schema::FT_STRING, true, "Name of the account; must be unique."));
	customerSchemaPtr->AddField(CreateField("email", Schema::FT_STRING, false, "E-mail address."));
	customerSchemaPtr->AddField(CreateField("description", Schema::FT_STRING, false, "Description.", 2000));
	customerSchemaPtr->AddField(CreateField("companyName", Schema::FT_STRING, false, "Company name of the address."));
	customerSchemaPtr->AddField(CreateField("country", Schema::FT_STRING, false, "Country."));
	customerSchemaPtr->AddField(CreateField("city", Schema::FT_STRING, false, "City."));
	customerSchemaPtr->AddField(CreateField("postalCode", Schema::FT_STRING, false, "Postal code.", 32));
	customerSchemaPtr->AddField(CreateField("street", Schema::FT_STRING, false, "Street and house number."));
	customerSchemaPtr->AddField(CreateField("website", Schema::FT_STRING, false, "Website."));

	std::shared_ptr<Schema> deviceSchemaPtr = std::make_shared<Schema>("prolife.importData.device", 1);
	deviceSchemaPtr->AddField(CreateField("serialNumber", Schema::FT_STRING, true, "Serial number of the device; unique, used to find the device again.", 128));
	deviceSchemaPtr->AddField(CreateField("macAddress", Schema::FT_STRING, false, "MAC address, e.g. aa:bb:cc:dd:ee:ff; unique.", 32));
	deviceSchemaPtr->AddField(CreateField("model", Schema::FT_STRING, true, "Name of the hardware model. A model missing from the catalog is created as \"[Imported] <model>\"."));
	deviceSchemaPtr->AddField(CreateField("configuration", Schema::FT_STRING, false, "Name of the hardware configuration of the model. Empty: the only configuration of the model or \"[Imported] Standard\"."));
	deviceSchemaPtr->AddField(CreateField("customerId", Schema::FT_STRING, true, "Customer-ID of the owner: of an account of this import or an existing one.", 64));
	deviceSchemaPtr->AddField(CreateField("description", Schema::FT_STRING, false, "Description.", 2000));

	std::shared_ptr<Schema> licenseSchemaPtr = std::make_shared<Schema>("prolife.importData.license", 1);
	licenseSchemaPtr->AddField(CreateField("licenseNumber", Schema::FT_STRING, true, "License number (Software-ID); unique, used to find the license again.", 128));
	licenseSchemaPtr->AddField(CreateField("product", Schema::FT_STRING, true, "Name of the software product. A product missing from the catalog is created as \"[Imported] <product>\"."));
	licenseSchemaPtr->AddField(CreateField("licenseType", Schema::FT_STRING, false, "Name of the license type of the product. Empty: the only license type of the product or \"[Imported] Standard\"."));
	licenseSchemaPtr->AddField(CreateField("customerId", Schema::FT_STRING, true, "Customer-ID of the owner: of an account of this import or an existing one.", 64));
	Schema::Field expirationField = CreateField("expiration", Schema::FT_STRING, false, "Expiration date yyyy-MM-dd; empty or missing for unlimited.", 10);
	expirationField.pattern = QStringLiteral("^([0-9]{4}-[0-9]{2}-[0-9]{2})?$");
	licenseSchemaPtr->AddField(expirationField);
	Schema::Field seatsField = CreateField("seats", Schema::FT_INTEGER, false, "Number of seats; more than 1 creates a license for several seats. Default 1.");
	seatsField.minValue = 1;
	seatsField.maxValue = 100000;
	licenseSchemaPtr->AddField(seatsField);
	licenseSchemaPtr->AddField(CreateField("deviceSerialNumber", Schema::FT_STRING, false, "Serial number of the device the license is bound to: of this import or an existing one.", 128));

	m_parameterSchema.AddField(CreateField("sourceSystem", Schema::FT_STRING, true, "Name of the source system, e.g. \"SAP\"; part of the Delivery-ID of the import orders. Use the same name for every batch of one source.", 64));

	Schema::Field customersField = CreateField("customers", Schema::FT_OBJECT_LIST, false, "Customer accounts.");
	customersField.itemSchemaPtr = customerSchemaPtr;
	customersField.maxItems = MAX_RECORDS;
	m_parameterSchema.AddField(customersField);

	Schema::Field devicesField = CreateField("devices", Schema::FT_OBJECT_LIST, false, "Devices (hardware).");
	devicesField.itemSchemaPtr = deviceSchemaPtr;
	devicesField.maxItems = MAX_RECORDS;
	m_parameterSchema.AddField(devicesField);

	Schema::Field licensesField = CreateField("licenses", Schema::FT_OBJECT_LIST, false, "Software licenses.");
	licensesField.itemSchemaPtr = licenseSchemaPtr;
	licensesField.maxItems = MAX_RECORDS;
	m_parameterSchema.AddField(licensesField);

	m_resultSchema.AddId("documentActionId", false);
	m_resultSchema.AddInteger("appliedOperations", true, 0, 100000);
	m_resultSchema.AddInteger("totalOperations", true, 0, 100000);
	m_resultSchema.AddInteger("createdCustomers", true, 0, MAX_RECORDS);
	m_resultSchema.AddInteger("updatedCustomers", true, 0, MAX_RECORDS);
	m_resultSchema.AddInteger("createdDevices", true, 0, MAX_RECORDS);
	m_resultSchema.AddInteger("updatedDevices", true, 0, MAX_RECORDS);
	m_resultSchema.AddInteger("createdLicenses", true, 0, MAX_RECORDS);
	m_resultSchema.AddInteger("updatedLicenses", true, 0, MAX_RECORDS);
	m_resultSchema.AddInteger("createdCatalogEntries", true, 0, 4 * MAX_RECORDS);
}


// reimplemented (imtassist::IAssistantAction)

QByteArray CImportDataActionComp::GetActionId() const
{
	return "prolife.importData";
}


QString CImportDataActionComp::GetDescription() const
{
	return QStringLiteral(
				"Import customers, devices and licenses from another system (ERP, spreadsheet). "
				"Map the source data to the fields; send at most %1 records per call and repeat for larger data. "
				"Records are matched by Customer-ID, serial number and license number: existing ones are updated, never duplicated, "
				"so a batch can be sent again. Devices and licenses are linked to their customer by an import order per customer. "
				"Unknown models and software products are created as \"[Imported] <name>\" placeholders in the catalog. "
				"The user confirms the preview; the whole batch can be rolled back with changes.rollback.").arg(int(MAX_RECORDS));
}


imtassist::IAssistantAction::ActionKind CImportDataActionComp::GetActionKind() const
{
	return AK_CHANGE;
}


const imtassist::CParameterSchema& CImportDataActionComp::GetParameterSchema() const
{
	return m_parameterSchema;
}


const imtassist::CParameterSchema& CImportDataActionComp::GetResultSchema() const
{
	return m_resultSchema;
}


bool CImportDataActionComp::CheckAccess(const imtassist::CAssistantRequestContext& context, const QJsonObject& /*parameters*/) const
{
	// The permissions of the single changes are checked with the plan
	return HasPermission(context, s_orderAddPermission) || HasPermission(context, s_accountAddPermission);
}


imtassist::IAssistantAction::ExecutionStatus CImportDataActionComp::PrepareChange(
			const imtassist::CAssistantRequestContext& context,
			const QJsonObject& parameters,
			ChangePreview& preview,
			QString& userError)
{
	Plan plan;
	const ExecutionStatus status = ResolvePlan(context, parameters, plan, userError);
	if (status != ES_SUCCEEDED){
		return status;
	}

	CreatePreview(plan, preview);
	preview.stateToken = plan.CreateStateToken();

	return ES_SUCCEEDED;
}


imtassist::IAssistantAction::ExecutionStatus CImportDataActionComp::ApplyChange(
			const imtassist::CAssistantRequestContext& context,
			const QJsonObject& parameters,
			const QByteArray& stateToken,
			Result& result,
			QString& userError)
{
	Plan plan;
	const ExecutionStatus status = ResolvePlan(context, parameters, plan, userError);
	if (status != ES_SUCCEEDED){
		return status;
	}

	if (plan.CreateStateToken() != stateToken){
		return ES_STALE;
	}

	const int totalCount = plan.GetOperationCount();

	QByteArray documentActionId;
	if (!BeginDocumentAction(context, QStringLiteral("Import from %1").arg(plan.sourceSystem), documentActionId)){
		userError = QStringLiteral("The import could not be recorded for a rollback; nothing was changed.");

		return ES_FAILED;
	}

	QString failedOperation;
	const int appliedCount = ExecutePlan(context, plan, documentActionId, failedOperation);
	FinishDocumentAction(context, documentActionId, appliedCount, totalCount);

	const QString rollbackHint = documentActionId.isEmpty()
				? QString()
				: QStringLiteral(" Document action %1 (changes.rollback).").arg(QString::fromUtf8(documentActionId));

	if (appliedCount < totalCount){
		SendWarningMessage(0, QStringLiteral("Assistant action '%1' stopped after %2 of %3 operations").arg(QString::fromUtf8(GetActionId())).arg(appliedCount).arg(totalCount), s_logCategory);
		userError = QStringLiteral("The import stopped at: %1. %2 of %3 changes were applied.%4 Fix the cause and send the batch again, or roll the applied changes back.")
					.arg(failedOperation)
					.arg(appliedCount)
					.arg(totalCount)
					.arg(rollbackHint);

		return ES_FAILED;
	}

	int createdCustomers = 0;
	int updatedCustomers = 0;
	for (const CustomerRecord& customer: plan.customers){
		createdCustomers += customer.isNew ? 1 : 0;
		updatedCustomers += (!customer.isNew && !customer.changedFields.isEmpty()) ? 1 : 0;
	}

	int createdDevices = 0;
	int updatedDevices = 0;
	for (const DeviceRecord& device: plan.devices){
		createdDevices += device.isNew ? 1 : 0;
		updatedDevices += (!device.isNew && (!device.changedFields.isEmpty() || device.isLinkedToOrder)) ? 1 : 0;
	}

	int createdLicenses = 0;
	int updatedLicenses = 0;
	for (const LicenseRecord& license: plan.licenses){
		createdLicenses += license.isNew ? 1 : 0;
		updatedLicenses += (!license.isNew && (!license.changedFields.isEmpty() || license.isLinkedToOrder)) ? 1 : 0;
	}

	int createdCatalogEntries = 0;
	for (const QMap<QString, CatalogEntry>* entriesPtr: {&plan.products, &plan.configurations, &plan.licenseTypes}){
		for (const CatalogEntry& entry: *entriesPtr){
			createdCatalogEntries += entry.isNew ? 1 : 0;
		}
	}

	result.data["appliedOperations"] = appliedCount;
	result.data["totalOperations"] = totalCount;
	result.data["createdCustomers"] = createdCustomers;
	result.data["updatedCustomers"] = updatedCustomers;
	result.data["createdDevices"] = createdDevices;
	result.data["updatedDevices"] = updatedDevices;
	result.data["createdLicenses"] = createdLicenses;
	result.data["updatedLicenses"] = updatedLicenses;
	result.data["createdCatalogEntries"] = createdCatalogEntries;
	if (!documentActionId.isEmpty()){
		result.data["documentActionId"] = QString::fromUtf8(documentActionId);
	}

	result.text = QStringLiteral("Imported from %1: %2 changes.%3").arg(plan.sourceSystem).arg(appliedCount).arg(rollbackHint);

	return ES_SUCCEEDED;
}


QString CImportDataActionComp::NormalizeMacAddress(const QString& macAddress)
{
	QString hexDigits = macAddress.trimmed().toLower();
	hexDigits.remove(QLatin1Char(':'));
	hexDigits.remove(QLatin1Char('-'));
	hexDigits.remove(QLatin1Char('.'));

	static const QRegularExpression s_hexExpression(QStringLiteral("^[0-9a-f]{12}$"));
	if (!s_hexExpression.match(hexDigits).hasMatch()){
		return QString();
	}

	QStringList parts;
	for (int index = 0; index < hexDigits.size(); index += 2){
		parts.append(hexDigits.mid(index, 2));
	}

	return parts.join(QLatin1Char(':'));
}


QString CImportDataActionComp::CreateImportOrderId(const QString& sourceSystem, const QString& customerId)
{
	QString source = sourceSystem.simplified().toUpper();
	static const QRegularExpression s_otherCharacters(QStringLiteral("[^A-Z0-9]+"));
	source.replace(s_otherCharacters, QStringLiteral("-"));
	source = source.left(32);

	return QStringLiteral("IMP-%1-%2").arg(source, customerId);
}


// protected methods

QByteArray CImportDataActionComp::Plan::CreateStateToken() const
{
	// Everything that decides what is written, without the IDs that are created at the apply
	QJsonObject state;
	state["sourceSystem"] = sourceSystem;

	auto addEntries = [&state](const QString& key, const QMap<QString, CatalogEntry>& entries)
	{
		QJsonArray array;
		for (auto iterator = entries.cbegin(); iterator != entries.cend(); ++iterator){
			QJsonObject entry;
			entry["key"] = iterator.key();
			entry["uuid"] = iterator->isNew ? QString() : QString::fromUtf8(iterator->uuid);
			entry["name"] = iterator->name;
			array.append(entry);
		}

		state[key] = array;
	};

	addEntries("products", products);
	addEntries("configurations", configurations);
	addEntries("licenseTypes", licenseTypes);

	QJsonArray customerArray;
	for (const CustomerRecord& customer: customers){
		QJsonObject object;
		object["customerId"] = customer.customerId;
		object["uuid"] = customer.isNew ? QString() : QString::fromUtf8(customer.accountUuid);
		object["changed"] = QJsonArray::fromStringList(customer.changedFields);
		object["input"] = customer.input;
		object["existing"] = customer.existingItem;
		customerArray.append(object);
	}

	state["customers"] = customerArray;

	QJsonArray orderArray;
	for (const OrderRecord& order: orders){
		QJsonObject object;
		object["deliveryId"] = order.deliveryId;
		object["uuid"] = order.isNew ? QString() : QString::fromUtf8(order.orderUuid);
		object["existing"] = order.existingItem;
		orderArray.append(object);
	}

	state["orders"] = orderArray;

	QJsonArray deviceArray;
	for (const DeviceRecord& device: devices){
		QJsonObject object;
		object["serialNumber"] = device.serialNumber;
		object["macAddress"] = device.macAddress;
		object["description"] = device.description;
		object["customerId"] = device.customerId;
		object["configuration"] = device.configurationKey;
		object["uuid"] = device.isNew ? QString() : QString::fromUtf8(device.deviceUuid);
		object["linked"] = device.isLinkedToOrder;
		object["changed"] = QJsonArray::fromStringList(device.changedFields);
		object["note"] = device.note;
		deviceArray.append(object);
	}

	state["devices"] = deviceArray;

	QJsonArray licenseArray;
	for (const LicenseRecord& license: licenses){
		QJsonObject object;
		object["licenseNumber"] = license.licenseNumber;
		object["customerId"] = license.customerId;
		object["licenseType"] = license.licenseTypeKey;
		object["expiration"] = license.expiration;
		object["seats"] = license.seats;
		object["uuid"] = license.isNew ? QString() : QString::fromUtf8(license.licenseUuid);
		object["linked"] = license.isLinkedToOrder;
		object["changed"] = QJsonArray::fromStringList(license.changedFields);
		object["note"] = license.note;
		licenseArray.append(object);
	}

	state["licenses"] = licenseArray;

	QJsonArray bindingArray;
	for (const BindingRecord& binding: bindings){
		QJsonObject object;
		object["device"] = binding.deviceSerialNumber;
		object["uuid"] = QString::fromUtf8(binding.deviceUuid);
		object["product"] = binding.productKey;
		QJsonArray existingArray;
		for (const QByteArray& licenseUuid: binding.existingLicenseUuids){
			existingArray.append(QString::fromUtf8(licenseUuid));
		}

		object["existing"] = existingArray;
		object["new"] = QJsonArray::fromStringList(binding.newLicenseNumbers);
		bindingArray.append(object);
	}

	state["bindings"] = bindingArray;

	return QCryptographicHash::hash(QJsonDocument(state).toJson(QJsonDocument::Compact), QCryptographicHash::Sha256).toHex();
}


QByteArrayList CImportDataActionComp::Plan::GetRequiredPermissions() const
{
	QByteArrayList retVal;
	auto require = [&retVal](const QByteArray& permission)
	{
		if (!retVal.contains(permission)){
			retVal.append(permission);
		}
	};

	for (const CatalogEntry& entry: products){
		if (entry.isNew){
			require("/ProductManagement/Edit/Add");
		}
	}

	for (const CatalogEntry& entry: configurations){
		if (entry.isNew){
			require("/HardwareManagement/Edit/Add");
		}
	}

	for (const CatalogEntry& entry: licenseTypes){
		if (entry.isNew){
			require("/LicenseDefinitionManagement/Edit/Add");
		}
	}

	for (const CustomerRecord& customer: customers){
		if (customer.isNew){
			require(s_accountAddPermission);

			continue;
		}

		for (const QString& field: customer.changedFields){
			if ((field == QStringLiteral("name")) || (field == QStringLiteral("website"))){
				require("/AccountManagement/Edit/Change/Name");
			}
			else if (field == QStringLiteral("email")){
				require("/AccountManagement/Edit/Change/Email");
			}
			else if (field == QStringLiteral("description")){
				require("/AccountManagement/Edit/Change/Description");
			}
			else{
				require("/AccountManagement/Edit/Change/CompanyAddress");
			}
		}
	}

	for (const OrderRecord& order: orders){
		require(order.isNew ? s_orderAddPermission : QByteArrayLiteral("/OrderManagement/Edit/Change/Products"));
	}

	for (const DeviceRecord& device: devices){
		if (device.isNew){
			require("/SensorManagement/Edit/Add");
		}

		for (const QString& field: device.changedFields){
			require((field == QStringLiteral("macAddress")) ? QByteArrayLiteral("/SensorManagement/Edit/Change/MacAddress") : QByteArrayLiteral("/SensorManagement/Edit/Change/Description"));
		}
	}

	for (const LicenseRecord& license: licenses){
		if (license.isNew){
			require("/LicenseManagement/Edit/Add");
		}

		if (!license.changedFields.isEmpty()){
			require("/LicenseManagement/Edit/Change/Expiration");
		}
	}

	if (!bindings.isEmpty()){
		require("/SensorManagement/Bind");
	}

	return retVal;
}


int CImportDataActionComp::Plan::GetOperationCount() const
{
	int retVal = 0;
	for (const QMap<QString, CatalogEntry>* entriesPtr: {&products, &configurations, &licenseTypes}){
		for (const CatalogEntry& entry: *entriesPtr){
			retVal += entry.isNew ? 1 : 0;
		}
	}

	for (const CustomerRecord& customer: customers){
		retVal += (customer.isNew || !customer.changedFields.isEmpty()) ? 1 : 0;
	}

	retVal += orders.size();

	for (const DeviceRecord& device: devices){
		retVal += device.changedFields.isEmpty() ? 0 : 1;
	}

	for (const LicenseRecord& license: licenses){
		retVal += license.changedFields.isEmpty() ? 0 : 1;
	}

	retVal += bindings.size();

	return retVal;
}


imtassist::IAssistantAction::ExecutionStatus CImportDataActionComp::ResolvePlan(
			const imtassist::CAssistantRequestContext& context,
			const QJsonObject& parameters,
			Plan& plan,
			QString& userError) const
{
	plan = Plan();
	plan.sourceSystem = GetString(parameters, QStringLiteral("sourceSystem"));
	if (CreateImportOrderId(plan.sourceSystem, QString()) == QStringLiteral("IMP--")){
		userError = QStringLiteral("The source system needs letters or digits.");

		return ES_FAILED;
	}

	const QJsonArray customerInputs = parameters.value(QStringLiteral("customers")).toArray();
	const QJsonArray deviceInputs = parameters.value(QStringLiteral("devices")).toArray();
	const QJsonArray licenseInputs = parameters.value(QStringLiteral("licenses")).toArray();
	const int recordCount = customerInputs.size() + deviceInputs.size() + licenseInputs.size();
	if (recordCount == 0){
		userError = QStringLiteral("Nothing to import: give customers, devices or licenses.");

		return ES_FAILED;
	}

	if (recordCount > MAX_RECORDS){
		userError = QStringLiteral("At most %1 records per call; split the data into batches.").arg(int(MAX_RECORDS));

		return ES_FAILED;
	}

	QString error;
	auto failRead = [this, &userError, &error](const QString& what)
	{
		SendWarningMessage(0, QStringLiteral("Assistant action 'prolife.importData': %1 could not be read: %2").arg(what, error), s_logCategory);
		userError = QStringLiteral("The %1 could not be read.").arg(what);

		return ES_FAILED;
	};

	// Input: duplicates and references
	QSet<QString> newAccountNames;
	for (const QJsonValue& value: customerInputs){
		const QJsonObject input = value.toObject();
		CustomerRecord customer;
		customer.customerId = GetString(input, QStringLiteral("customerId"));
		customer.name = GetString(input, QStringLiteral("name"));
		customer.isInInput = true;
		for (const QString& field: s_accountFields){
			const QString fieldValue = GetString(input, field);
			if (!fieldValue.isEmpty()){
				customer.input[field] = fieldValue;
			}
		}

		if (customer.customerId.isEmpty() || customer.name.isEmpty()){
			userError = QStringLiteral("Every customer needs a Customer-ID and a name.");

			return ES_FAILED;
		}

		if (plan.customers.contains(customer.customerId)){
			userError = QStringLiteral("The Customer-ID '%1' is given twice.").arg(customer.customerId);

			return ES_FAILED;
		}

		plan.customers.insert(customer.customerId, customer);
	}

	QMap<QString, int> deviceIndexBySerialNumber;
	QSet<QString> macAddresses;
	for (const QJsonValue& value: deviceInputs){
		const QJsonObject input = value.toObject();
		DeviceRecord device;
		device.serialNumber = GetString(input, QStringLiteral("serialNumber"));
		device.description = GetString(input, QStringLiteral("description"));
		device.customerId = GetString(input, QStringLiteral("customerId"));

		const QString macInput = GetString(input, QStringLiteral("macAddress"));
		if (!macInput.isEmpty()){
			device.macAddress = NormalizeMacAddress(macInput);
			if (device.macAddress.isEmpty()){
				userError = QStringLiteral("The MAC address of the device '%1' is not valid.").arg(device.serialNumber);

				return ES_FAILED;
			}

			if (macAddresses.contains(device.macAddress)){
				userError = QStringLiteral("The MAC address of the device '%1' is given for another device too.").arg(device.serialNumber);

				return ES_FAILED;
			}

			macAddresses.insert(device.macAddress);
		}

		if (device.serialNumber.isEmpty() || device.customerId.isEmpty() || GetString(input, QStringLiteral("model")).isEmpty()){
			userError = QStringLiteral("Every device needs a serial number, a model and a Customer-ID.");

			return ES_FAILED;
		}

		if (deviceIndexBySerialNumber.contains(Normalize(device.serialNumber))){
			userError = QStringLiteral("The device '%1' is given twice.").arg(device.serialNumber);

			return ES_FAILED;
		}

		deviceIndexBySerialNumber.insert(Normalize(device.serialNumber), plan.devices.size());
		plan.devices.append(device);
	}

	QSet<QString> licenseNumbers;
	for (const QJsonValue& value: licenseInputs){
		const QJsonObject input = value.toObject();
		LicenseRecord license;
		license.licenseNumber = GetString(input, QStringLiteral("licenseNumber"));
		license.customerId = GetString(input, QStringLiteral("customerId"));
		license.expiration = GetString(input, QStringLiteral("expiration"));
		license.seats = input.contains(QStringLiteral("seats")) ? input.value(QStringLiteral("seats")).toInt() : 1;
		license.deviceSerialNumber = GetString(input, QStringLiteral("deviceSerialNumber"));

		if (license.licenseNumber.isEmpty() || license.customerId.isEmpty() || GetString(input, QStringLiteral("product")).isEmpty()){
			userError = QStringLiteral("Every license needs a license number, a product and a Customer-ID.");

			return ES_FAILED;
		}

		if (!license.expiration.isEmpty() && ConvertExpirationToItemFormat(license.expiration).isEmpty()){
			userError = QStringLiteral("The expiration date of the license '%1' is not a valid date yyyy-MM-dd.").arg(license.licenseNumber);

			return ES_FAILED;
		}

		if (license.seats < 1){
			userError = QStringLiteral("The license '%1' needs at least one seat.").arg(license.licenseNumber);

			return ES_FAILED;
		}

		if (licenseNumbers.contains(Normalize(license.licenseNumber))){
			userError = QStringLiteral("The license '%1' is given twice.").arg(license.licenseNumber);

			return ES_FAILED;
		}

		licenseNumbers.insert(Normalize(license.licenseNumber));
		plan.licenses.append(license);
	}

	for (const DeviceRecord& device: std::as_const(plan.devices)){
		if (!plan.customers.contains(device.customerId)){
			CustomerRecord customer;
			customer.customerId = device.customerId;
			plan.customers.insert(customer.customerId, customer);
		}
	}

	for (const LicenseRecord& license: std::as_const(plan.licenses)){
		if (!plan.customers.contains(license.customerId)){
			CustomerRecord customer;
			customer.customerId = license.customerId;
			plan.customers.insert(customer.customerId, customer);
		}
	}

	// Accounts
	for (CustomerRecord& customer: plan.customers){
		QJsonArray items;
		if (!ReadList(context, "AccountsList", "AccountsListInput", "id customerId name", customer.customerId, {QStringLiteral("CustomerId")}, 50, 0, items, error)){
			return failRead(QStringLiteral("accounts"));
		}

		QJsonArray matches;
		for (const QJsonValue& value: std::as_const(items)){
			if (GetString(value.toObject(), QStringLiteral("customerId")) == customer.customerId){
				matches.append(value);
			}
		}

		if (matches.size() > 1){
			userError = QStringLiteral("Several accounts have the Customer-ID '%1'.").arg(customer.customerId);

			return ES_FAILED;
		}

		if (matches.isEmpty()){
			if (!customer.isInInput){
				userError = QStringLiteral("No account has the Customer-ID '%1'; add the customer to the import.").arg(customer.customerId);

				return ES_FAILED;
			}

			customer.isNew = true;
		}
		else{
			customer.accountUuid = GetString(matches.first().toObject(), QStringLiteral("id")).toUtf8();
			if (!customer.isInInput){
				customer.name = GetString(matches.first().toObject(), QStringLiteral("name"));

				continue;
			}

			if (!ReadItem(context, "AccountItem", "InputId", s_accountItemFields, customer.accountUuid, customer.existingItem, error)){
				return failRead(QStringLiteral("account"));
			}

			for (const QString& field: s_accountFields){
				if (customer.input.contains(field) && (customer.input.value(field).toString() != GetString(customer.existingItem, field))){
					customer.changedFields.append(field);
				}
			}
		}

		// The name of an account is unique
		if (customer.isNew || customer.changedFields.contains(QStringLiteral("name"))){
			if (newAccountNames.contains(Normalize(customer.name))){
				userError = QStringLiteral("The account name '%1' is given twice.").arg(customer.name);

				return ES_FAILED;
			}

			newAccountNames.insert(Normalize(customer.name));

			QJsonArray namedItems;
			if (!ReadList(context, "AccountsList", "AccountsListInput", "id customerId name", customer.name, {QStringLiteral("Name")}, 50, 0, namedItems, error)){
				return failRead(QStringLiteral("accounts"));
			}

			for (const QJsonValue& value: std::as_const(namedItems)){
				const QJsonObject item = value.toObject();
				if ((Normalize(GetString(item, QStringLiteral("name"))) == Normalize(customer.name)) && (GetString(item, QStringLiteral("id")).toUtf8() != customer.accountUuid)){
					userError = QStringLiteral("Another account is already named '%1' (Customer-ID '%2'). Give the customer another name or the Customer-ID of that account.")
								.arg(customer.name, GetString(item, QStringLiteral("customerId")));

					return ES_FAILED;
				}
			}
		}
	}

	// Catalog: only for new devices and licenses
	QJsonArray catalogProducts;
	QJsonArray catalogConfigurations;
	QJsonArray catalogLicenseTypes;
	bool isCatalogRead = false;
	auto readCatalog = [&]() -> bool
	{
		if (isCatalogRead){
			return true;
		}

		isCatalogRead = true;

		return ReadCatalogList(context, "ProductsList", "ProductsListInput", "id productName name productId categoryId", catalogProducts, error) &&
					ReadCatalogList(context, "HardwareConfigurationsList", "HardwareConfigurationsListInput", "id name configurationId productId", catalogConfigurations, error) &&
					ReadCatalogList(context, "LicensesList", "LicensesListInput", "id licenseName licenseId productUuid", catalogLicenseTypes, error);
	};

	auto resolveProduct = [&](const QString& category, const QString& name, QString& productKey) -> bool
	{
		QJsonArray candidates;
		for (const QJsonValue& value: std::as_const(catalogProducts)){
			if (GetString(value.toObject(), QStringLiteral("categoryId")) == category){
				candidates.append(value);
			}
		}

		const QStringList nameKeys = {QStringLiteral("productName"), QStringLiteral("name")};
		const QJsonArray found = FindByName(candidates, name, nameKeys);
		if (found.size() > 1){
			userError = QStringLiteral("Several %1 products of the catalog are named '%2'.").arg(category.toLower(), name);

			return false;
		}

		CatalogEntry entry;
		if (found.isEmpty()){
			entry.name = CreatePlaceholderName(name);
			entry.isNew = true;
		}
		else{
			entry.uuid = GetString(found.first().toObject(), QStringLiteral("id")).toUtf8();
			entry.name = GetItemName(found.first().toObject(), nameKeys);
		}

		productKey = category + QLatin1Char('\n') + Normalize(entry.name);
		if (entry.isNew){
			entry.businessId = CreateBusinessId(productKey);
		}

		if (!plan.products.contains(productKey)){
			plan.products.insert(productKey, entry);
		}

		return true;
	};

	auto resolveEntry = [&](
				const QString& productKey,
				const QString& name,
				const QJsonArray& catalogItems,
				const QString& productField,
				const QString& nameField,
				const QString& kind,
				QMap<QString, CatalogEntry>& entries,
				QString& entryKey) -> bool
	{
		const CatalogEntry& product = plan.products[productKey];
		QJsonArray candidates;
		if (!product.isNew){
			for (const QJsonValue& value: catalogItems){
				if (GetString(value.toObject(), productField).toUtf8() == product.uuid){
					candidates.append(value);
				}
			}
		}

		QJsonArray found;
		if (!name.isEmpty()){
			found = FindByName(candidates, name, {nameField});
		}
		else if (candidates.size() == 1){
			found = candidates;
		}
		else{
			found = FindByName(candidates, CreatePlaceholderName(s_defaultEntryName), {nameField});
		}

		if (found.size() > 1){
			userError = QStringLiteral("Several %1s of '%2' are named '%3'.").arg(kind, product.name, name.isEmpty() ? CreatePlaceholderName(s_defaultEntryName) : name);

			return false;
		}

		CatalogEntry entry;
		entry.productKey = productKey;
		if (found.isEmpty()){
			entry.name = CreatePlaceholderName(name.isEmpty() ? s_defaultEntryName : name);
			entry.isNew = true;
		}
		else{
			entry.uuid = GetString(found.first().toObject(), QStringLiteral("id")).toUtf8();
			entry.name = GetString(found.first().toObject(), nameField);
		}

		entryKey = productKey + QLatin1Char('\n') + Normalize(entry.name);
		if (entry.isNew){
			entry.businessId = CreateBusinessId(entryKey);
		}

		if (!entries.contains(entryKey)){
			entries.insert(entryKey, entry);
		}

		return true;
	};

	auto getAccountUuid = [&plan](const QString& customerId)
	{
		return plan.customers.value(customerId).accountUuid;
	};

	// Devices
	for (int index = 0; index < plan.devices.size(); ++index){
		DeviceRecord& device = plan.devices[index];
		const QJsonObject input = deviceInputs.at(index).toObject();

		QJsonArray items;
		if (!ReadList(context, "DevicesList", "DevicesListInput", "id serialNumber macAddress productUuid customerLink { id name }", device.serialNumber, {QStringLiteral("SerialNumber")}, 50, 0, items, error)){
			return failRead(QStringLiteral("devices"));
		}

		QJsonObject existing;
		for (const QJsonValue& value: std::as_const(items)){
			if (Normalize(GetString(value.toObject(), QStringLiteral("serialNumber"))) == Normalize(device.serialNumber)){
				if (!existing.isEmpty()){
					userError = QStringLiteral("Several devices have the serial number '%1'.").arg(device.serialNumber);

					return ES_FAILED;
				}

				existing = value.toObject();
			}
		}

		device.deviceUuid = GetString(existing, QStringLiteral("id")).toUtf8();

		if (!device.macAddress.isEmpty()){
			QJsonArray macItems;
			if (!ReadList(context, "DevicesList", "DevicesListInput", "id serialNumber macAddress", device.macAddress, {QStringLiteral("MacAddress")}, 50, 0, macItems, error)){
				return failRead(QStringLiteral("devices"));
			}

			for (const QJsonValue& value: std::as_const(macItems)){
				const QJsonObject item = value.toObject();
				if ((NormalizeMacAddress(GetString(item, QStringLiteral("macAddress"))) == device.macAddress) && (GetString(item, QStringLiteral("id")).toUtf8() != device.deviceUuid)){
					userError = QStringLiteral("The MAC address of the device '%1' belongs to the device '%2'.").arg(device.serialNumber, GetString(item, QStringLiteral("serialNumber")));

					return ES_FAILED;
				}
			}
		}

		if (existing.isEmpty()){
			device.isNew = true;
			if (!readCatalog()){
				return failRead(QStringLiteral("catalog"));
			}

			QString productKey;
			if (!resolveProduct(s_hardwareCategory, GetString(input, QStringLiteral("model")), productKey) ||
						!resolveEntry(productKey, GetString(input, QStringLiteral("configuration")), catalogConfigurations, QStringLiteral("productId"), QStringLiteral("name"), QStringLiteral("configuration"), plan.configurations, device.configurationKey)){
				return ES_FAILED;
			}

			if (!device.description.isEmpty()){
				device.changedFields.append(QStringLiteral("description"));
			}

			continue;
		}

		QJsonObject item;
		if (!ReadItem(context, "DeviceItem", "InputId", s_deviceItemFields, device.deviceUuid, item, error)){
			return failRead(QStringLiteral("device"));
		}

		const QByteArray currentCustomerUuid = GetId(existing, QStringLiteral("customerLink")).toUtf8();
		if (GetString(item, QStringLiteral("orderId")).isEmpty()){
			device.isLinkedToOrder = true;
		}
		else if (currentCustomerUuid != getAccountUuid(device.customerId)){
			device.note = QStringLiteral("stays with its customer '%1'").arg(existing.value(QStringLiteral("customerLink")).toObject().value(QStringLiteral("name")).toString());
		}

		if (!device.macAddress.isEmpty() && (NormalizeMacAddress(GetString(item, QStringLiteral("macAddress"))) != device.macAddress)){
			device.changedFields.append(QStringLiteral("macAddress"));
		}

		if (!device.description.isEmpty() && (device.description != GetString(item, QStringLiteral("description")))){
			device.changedFields.append(QStringLiteral("description"));
		}
	}

	// Licenses
	QMap<QString, int> bindingIndexByDevice;
	for (int index = 0; index < plan.licenses.size(); ++index){
		LicenseRecord& license = plan.licenses[index];
		const QJsonObject input = licenseInputs.at(index).toObject();

		QJsonArray items;
		if (!ReadList(context, "SoftwareProductsList", "SoftwareProductsListInput", "id serialNumber productUuid customerLink { id name } hardwareLink { id name }", license.licenseNumber, {QStringLiteral("SerialNumber")}, 50, 0, items, error)){
			return failRead(QStringLiteral("licenses"));
		}

		QJsonObject existing;
		for (const QJsonValue& value: std::as_const(items)){
			if (Normalize(GetString(value.toObject(), QStringLiteral("serialNumber"))) == Normalize(license.licenseNumber)){
				if (!existing.isEmpty()){
					userError = QStringLiteral("Several licenses have the number '%1'.").arg(license.licenseNumber);

					return ES_FAILED;
				}

				existing = value.toObject();
			}
		}

		QString productRef;
		if (existing.isEmpty()){
			license.isNew = true;
			if (!readCatalog()){
				return failRead(QStringLiteral("catalog"));
			}

			QString productKey;
			if (!resolveProduct(s_softwareCategory, GetString(input, QStringLiteral("product")), productKey) ||
						!resolveEntry(productKey, GetString(input, QStringLiteral("licenseType")), catalogLicenseTypes, QStringLiteral("productUuid"), QStringLiteral("licenseName"), QStringLiteral("license type"), plan.licenseTypes, license.licenseTypeKey)){
				return ES_FAILED;
			}

			const CatalogEntry& product = plan.products[productKey];
			productRef = product.isNew ? (QStringLiteral("key:") + productKey) : (QStringLiteral("uuid:") + QString::fromUtf8(product.uuid));
		}
		else{
			license.licenseUuid = GetString(existing, QStringLiteral("id")).toUtf8();
			productRef = QStringLiteral("uuid:") + GetString(existing, QStringLiteral("productUuid"));

			QJsonObject item;
			if (!ReadItem(context, "SoftwareProductItem", "InputId", s_licenseItemFields, license.licenseUuid, item, error)){
				return failRead(QStringLiteral("license"));
			}

			const QByteArray accountUuid = getAccountUuid(license.customerId);
			const QByteArray directCustomerUuid = GetString(item, QStringLiteral("customerId")).toUtf8();
			if (GetString(item, QStringLiteral("orderUuid")).isEmpty() && (directCustomerUuid.isEmpty() || (directCustomerUuid == accountUuid))){
				license.isLinkedToOrder = true;
			}
			else if (GetId(existing, QStringLiteral("customerLink")).toUtf8() != accountUuid){
				license.note = QStringLiteral("stays with its customer '%1'").arg(existing.value(QStringLiteral("customerLink")).toObject().value(QStringLiteral("name")).toString());
			}

			if (!license.expiration.isEmpty() && (ConvertExpirationToItemFormat(license.expiration) != GetString(item, QStringLiteral("expiration")))){
				license.changedFields.append(QStringLiteral("expiration"));
			}
		}

		if (license.deviceSerialNumber.isEmpty()){
			continue;
		}

		// Binding to a device of the import or an existing one
		const QString deviceKey = Normalize(license.deviceSerialNumber);
		QByteArray deviceUuid;
		bool isNewDevice = false;
		if (deviceIndexBySerialNumber.contains(deviceKey)){
			const DeviceRecord& device = plan.devices.at(deviceIndexBySerialNumber.value(deviceKey));
			deviceUuid = device.deviceUuid;
			isNewDevice = device.isNew;
		}
		else{
			QJsonArray deviceItems;
			if (!ReadList(context, "DevicesList", "DevicesListInput", "id serialNumber", license.deviceSerialNumber, {QStringLiteral("SerialNumber")}, 50, 0, deviceItems, error)){
				return failRead(QStringLiteral("devices"));
			}

			for (const QJsonValue& value: std::as_const(deviceItems)){
				if (Normalize(GetString(value.toObject(), QStringLiteral("serialNumber"))) == deviceKey){
					deviceUuid = GetString(value.toObject(), QStringLiteral("id")).toUtf8();
				}
			}

			if (deviceUuid.isEmpty()){
				userError = QStringLiteral("The device '%1' of the license '%2' was not found; add it to the import.").arg(license.deviceSerialNumber, license.licenseNumber);

				return ES_FAILED;
			}
		}

		const QString boundDeviceUuid = GetId(existing, QStringLiteral("hardwareLink"));
		if (!boundDeviceUuid.isEmpty()){
			if (isNewDevice || (boundDeviceUuid.toUtf8() != deviceUuid)){
				license.note = QStringLiteral("is bound to the device '%1' and stays bound").arg(existing.value(QStringLiteral("hardwareLink")).toObject().value(QStringLiteral("name")).toString());
			}

			continue;
		}

		if (!bindingIndexByDevice.contains(deviceKey)){
			BindingRecord binding;
			binding.deviceSerialNumber = license.deviceSerialNumber;
			binding.deviceUuid = isNewDevice ? QByteArray() : deviceUuid;
			if (!isNewDevice){
				QJsonObject bindingItem;
				if (!ReadItem(context, "GetDeviceBinding", "GetDeviceBindingInput", "id productUuid softwareIds", deviceUuid, bindingItem, error)){
					return failRead(QStringLiteral("device binding"));
				}

				for (const QJsonValue& value: bindingItem.value(QStringLiteral("softwareIds")).toArray()){
					binding.existingLicenseUuids.append(value.toString().toUtf8());
				}

				if (!binding.existingLicenseUuids.isEmpty()){
					binding.productKey = QStringLiteral("uuid:") + GetString(bindingItem, QStringLiteral("productUuid"));
				}
			}

			bindingIndexByDevice.insert(deviceKey, plan.bindings.size());
			plan.bindings.append(binding);
		}

		BindingRecord& binding = plan.bindings[bindingIndexByDevice.value(deviceKey)];
		if (!binding.productKey.isEmpty() && (binding.productKey != productRef)){
			userError = QStringLiteral("The licenses bound to the device '%1' must all be of one software product; the license '%2' is of another.").arg(license.deviceSerialNumber, license.licenseNumber);

			return ES_FAILED;
		}

		binding.productKey = productRef;
		binding.newLicenseNumbers.append(license.licenseNumber);
	}

	// Import orders: one per customer with new or unlinked devices and licenses
	QSet<QString> orderCustomers;
	for (const DeviceRecord& device: std::as_const(plan.devices)){
		if (device.isNew || device.isLinkedToOrder){
			orderCustomers.insert(device.customerId);
		}
	}

	for (const LicenseRecord& license: std::as_const(plan.licenses)){
		if (license.isNew || license.isLinkedToOrder){
			orderCustomers.insert(license.customerId);
		}
	}

	for (const QString& customerId: std::as_const(orderCustomers)){
		OrderRecord order;
		order.customerId = customerId;
		order.deliveryId = CreateImportOrderId(plan.sourceSystem, customerId);

		QJsonArray items;
		if (!ReadList(context, "OrdersList", "OrdersListInput", "id orderId", order.deliveryId, {QStringLiteral("OrderId")}, 50, 0, items, error)){
			return failRead(QStringLiteral("orders"));
		}

		for (const QJsonValue& value: std::as_const(items)){
			if (GetString(value.toObject(), QStringLiteral("orderId")) == order.deliveryId){
				order.orderUuid = GetString(value.toObject(), QStringLiteral("id")).toUtf8();
			}
		}

		if (order.orderUuid.isEmpty()){
			order.isNew = true;
		}
		else{
			if (!ReadItem(context, "OrderItem", "InputId", s_orderItemFields, order.orderUuid, order.existingItem, error)){
				return failRead(QStringLiteral("import order"));
			}

			if (GetString(order.existingItem, QStringLiteral("customerId")).toUtf8() != getAccountUuid(customerId)){
				userError = QStringLiteral("The order '%1' belongs to another customer; it cannot be used as the import order.").arg(order.deliveryId);

				return ES_FAILED;
			}
		}

		plan.orders.insert(customerId, order);
	}

	if (plan.GetOperationCount() == 0){
		userError = QStringLiteral("Nothing to change: all records are up to date.");

		return ES_FAILED;
	}

	QByteArrayList missingPermissions;
	for (const QByteArray& permission: plan.GetRequiredPermissions()){
		if (!HasPermission(context, permission)){
			missingPermissions.append(permission);
		}
	}

	if (!missingPermissions.isEmpty()){
		userError = QStringLiteral("The import needs permissions the user does not have: %1").arg(QString::fromUtf8(missingPermissions.join(", ")));

		return ES_ACCESS_DENIED;
	}

	return ES_SUCCEEDED;
}


void CImportDataActionComp::CreatePreview(const Plan& plan, ChangePreview& preview) const
{
	QJsonArray rows;
	int hiddenRows = 0;
	auto addRow = [&rows, &hiddenRows](const QString& field, const QString& oldValue, const QString& newValue)
	{
		if (rows.size() >= MAX_PREVIEW_ROWS){
			++hiddenRows;

			return;
		}

		QJsonObject row;
		row["field"] = field;
		row["oldValue"] = oldValue;
		row["newValue"] = newValue;
		rows.append(row);
	};

	int newCatalogEntries = 0;
	for (const CatalogEntry& entry: plan.products){
		if (entry.isNew){
			++newCatalogEntries;
			addRow(QStringLiteral("Catalog product"), QString(), entry.name);
		}
	}

	for (const CatalogEntry& entry: plan.configurations){
		if (entry.isNew){
			++newCatalogEntries;
			addRow(QStringLiteral("Hardware configuration"), QString(), QStringLiteral("%1 (%2)").arg(entry.name, plan.products.value(entry.productKey).name));
		}
	}

	for (const CatalogEntry& entry: plan.licenseTypes){
		if (entry.isNew){
			++newCatalogEntries;
			addRow(QStringLiteral("License type"), QString(), QStringLiteral("%1 (%2)").arg(entry.name, plan.products.value(entry.productKey).name));
		}
	}

	int newCustomers = 0;
	int changedCustomers = 0;
	for (const CustomerRecord& customer: plan.customers){
		if (customer.isNew){
			++newCustomers;
			addRow(QStringLiteral("Customer %1").arg(customer.customerId), QString(), QStringLiteral("new: %1").arg(customer.name));
		}
		else if (!customer.changedFields.isEmpty()){
			++changedCustomers;
			addRow(QStringLiteral("Customer %1").arg(customer.customerId), GetString(customer.existingItem, QStringLiteral("name")), QStringLiteral("update: %1").arg(customer.changedFields.join(", ")));
		}
	}

	for (const OrderRecord& order: plan.orders){
		addRow(QStringLiteral("Import order %1").arg(order.deliveryId), order.isNew ? QString() : QStringLiteral("exists"), order.isNew ? QStringLiteral("new, Closed") : QStringLiteral("add lines"));
	}

	int newDevices = 0;
	int changedDevices = 0;
	int notes = 0;
	for (const DeviceRecord& device: plan.devices){
		const QString field = QStringLiteral("Device %1").arg(device.serialNumber);
		if (device.isNew){
			++newDevices;
			const CatalogEntry configuration = plan.configurations.value(device.configurationKey);
			addRow(field, QString(), QStringLiteral("new: %1 / %2").arg(plan.products.value(configuration.productKey).name, configuration.name));
		}
		else if (!device.changedFields.isEmpty() || device.isLinkedToOrder){
			++changedDevices;
			QStringList changes = device.changedFields;
			if (device.isLinkedToOrder){
				changes.append(QStringLiteral("link to the import order"));
			}

			addRow(field, QString(), QStringLiteral("update: %1").arg(changes.join(", ")));
		}

		if (!device.note.isEmpty()){
			++notes;
			addRow(field, QString(), device.note);
		}
	}

	int newLicenses = 0;
	int changedLicenses = 0;
	for (const LicenseRecord& license: plan.licenses){
		const QString field = QStringLiteral("License %1").arg(license.licenseNumber);
		if (license.isNew){
			++newLicenses;
			const CatalogEntry licenseType = plan.licenseTypes.value(license.licenseTypeKey);
			addRow(field, QString(), QStringLiteral("new: %1 / %2").arg(plan.products.value(licenseType.productKey).name, licenseType.name));
		}
		else if (!license.changedFields.isEmpty() || license.isLinkedToOrder){
			++changedLicenses;
			QStringList changes = license.changedFields;
			if (license.isLinkedToOrder){
				changes.append(QStringLiteral("link to the import order"));
			}

			addRow(field, QString(), QStringLiteral("update: %1").arg(changes.join(", ")));
		}

		if (!license.note.isEmpty()){
			++notes;
			addRow(field, QString(), license.note);
		}
	}

	for (const BindingRecord& binding: plan.bindings){
		addRow(QStringLiteral("Device %1").arg(binding.deviceSerialNumber), QStringLiteral("%1 licenses").arg(binding.existingLicenseUuids.size()), QStringLiteral("bind %1").arg(binding.newLicenseNumbers.join(", ")));
	}

	if (hiddenRows > 0){
		QJsonObject row;
		row["field"] = QStringLiteral("...");
		row["oldValue"] = QString();
		row["newValue"] = QStringLiteral("%1 more").arg(hiddenRows);
		rows.append(row);
	}

	preview.summary = QStringLiteral("Import from %1: customers %2 new, %3 updated; devices %4 new, %5 updated; licenses %6 new, %7 updated")
				.arg(plan.sourceSystem)
				.arg(newCustomers)
				.arg(changedCustomers)
				.arg(newDevices)
				.arg(changedDevices)
				.arg(newLicenses)
				.arg(changedLicenses);
	preview.targetLabel = plan.sourceSystem;
	preview.changes = rows;

	QStringList impact;
	impact.append(QStringLiteral("%1 changes in one document action; the whole import can be rolled back with changes.rollback.").arg(plan.GetOperationCount()));
	if (newCatalogEntries > 0){
		impact.append(QStringLiteral("%1 placeholders \"[Imported] ...\" are added to the catalog, which all organizations share; rename or merge them in the catalog later.").arg(newCatalogEntries));
	}

	if (notes > 0){
		impact.append(QStringLiteral("%1 records are kept as they are; see the notes.").arg(notes));
	}

	preview.impact = impact.join(QLatin1Char(' '));
}


int CImportDataActionComp::ExecutePlan(
			const imtassist::CAssistantRequestContext& context,
			Plan& plan,
			const QByteArray& documentActionId,
			QString& failedOperation) const
{
	auto createUuid = []()
	{
		return QUuid::createUuid().toString(QUuid::WithoutBraces).toUtf8();
	};

	// IDs of the new records
	for (QMap<QString, CatalogEntry>* entriesPtr: {&plan.products, &plan.configurations, &plan.licenseTypes}){
		for (CatalogEntry& entry: *entriesPtr){
			if (entry.isNew){
				entry.uuid = createUuid();
			}
		}
	}

	for (CustomerRecord& customer: plan.customers){
		if (customer.isNew){
			customer.accountUuid = createUuid();
		}
	}

	for (OrderRecord& order: plan.orders){
		if (order.isNew){
			order.orderUuid = createUuid();
		}
	}

	QMap<QString, QByteArray> deviceUuids;
	for (DeviceRecord& device: plan.devices){
		if (device.isNew){
			device.deviceUuid = createUuid();
		}

		deviceUuids.insert(Normalize(device.serialNumber), device.deviceUuid);
	}

	QMap<QString, QByteArray> licenseUuids;
	for (LicenseRecord& license: plan.licenses){
		if (license.isNew){
			license.licenseUuid = createUuid();
		}

		licenseUuids.insert(Normalize(license.licenseNumber), license.licenseUuid);
	}

	int appliedCount = 0;
	QString error;
	auto mutate = [&](const QByteArray& command, const QByteArray& inputType, const QByteArray& id, const QJsonObject& item, const QString& operation)
	{
		QJsonObject input;
		input["id"] = QString::fromUtf8(id);
		input["item"] = item;
		if (!Mutate(context, command, inputType, input, documentActionId, error)){
			SendWarningMessage(0, QStringLiteral("Assistant action 'prolife.importData': %1").arg(error), s_logCategory);
			failedOperation = operation;

			return false;
		}

		++appliedCount;

		return true;
	};

	// Catalog placeholders
	for (auto iterator = plan.products.cbegin(); iterator != plan.products.cend(); ++iterator){
		const CatalogEntry& entry = iterator.value();
		if (!entry.isNew){
			continue;
		}

		QJsonObject item;
		item["id"] = QString::fromUtf8(entry.uuid);
		item["name"] = entry.name;
		item["productName"] = entry.name;
		item["productId"] = QString::fromUtf8(entry.businessId);
		item["categoryId"] = iterator.key().section(QLatin1Char('\n'), 0, 0);
		item["description"] = QStringLiteral("Created by the import from %1").arg(plan.sourceSystem);
		if (!mutate("ProductAdd", "ProductDataInput", entry.uuid, item, QStringLiteral("catalog product '%1'").arg(entry.name))){
			return appliedCount;
		}
	}

	for (const CatalogEntry& entry: std::as_const(plan.configurations)){
		if (!entry.isNew){
			continue;
		}

		QJsonObject item;
		item["id"] = QString::fromUtf8(entry.uuid);
		item["configurationId"] = QString::fromUtf8(entry.businessId);
		item["name"] = entry.name;
		item["description"] = QStringLiteral("Created by the import from %1").arg(plan.sourceSystem);
		item["productId"] = QString::fromUtf8(plan.products.value(entry.productKey).uuid);
		item["componentIds"] = QJsonArray();
		if (!mutate("AddHardwareConfiguration", "HardwareConfigurationDataInput", entry.uuid, item, QStringLiteral("hardware configuration '%1'").arg(entry.name))){
			return appliedCount;
		}
	}

	for (const CatalogEntry& entry: std::as_const(plan.licenseTypes)){
		if (!entry.isNew){
			continue;
		}

		QJsonObject item;
		item["id"] = QString::fromUtf8(entry.uuid);
		item["licenseId"] = QString::fromUtf8(entry.businessId);
		item["licenseName"] = entry.name;
		item["description"] = QStringLiteral("Created by the import from %1").arg(plan.sourceSystem);
		item["productId"] = QString::fromUtf8(plan.products.value(entry.productKey).uuid);
		if (!mutate("LicenseAdd", "LicenseDataInput", entry.uuid, item, QStringLiteral("license type '%1'").arg(entry.name))){
			return appliedCount;
		}
	}

	// Accounts
	for (const CustomerRecord& customer: std::as_const(plan.customers)){
		if (customer.isNew){
			QJsonObject item = customer.input;
			item["id"] = QString::fromUtf8(customer.accountUuid);
			item["customerId"] = customer.customerId;
			item["isCustomer"] = true;
			if (!mutate("AccountAdd", "AccountDataInput", customer.accountUuid, item, QStringLiteral("customer '%1'").arg(customer.customerId))){
				return appliedCount;
			}
		}
		else if (!customer.changedFields.isEmpty()){
			QJsonObject item = customer.existingItem;
			item["id"] = QString::fromUtf8(customer.accountUuid);
			for (const QString& field: customer.changedFields){
				item[field] = customer.input.value(field);
			}

			if (!mutate("AccountUpdate", "AccountDataInput", customer.accountUuid, item, QStringLiteral("customer '%1'").arg(customer.customerId))){
				return appliedCount;
			}
		}
	}

	// Import orders with the new and the unlinked devices and licenses
	const QString orderDescription = (*m_orderDescriptionAttrPtr).arg(plan.sourceSystem);
	for (const OrderRecord& order: std::as_const(plan.orders)){
		QJsonArray lines;
		for (const QJsonValue& value: order.existingItem.value(QStringLiteral("orderProducts")).toArray()){
			QJsonObject line = value.toObject();
			line["isNew"] = false;
			lines.append(line);
		}

		for (const DeviceRecord& device: std::as_const(plan.devices)){
			if (device.customerId != order.customerId){
				continue;
			}

			QJsonObject line;
			line["id"] = QString::fromUtf8(device.deviceUuid);
			line["categoryId"] = s_hardwareCategory;
			if (device.isNew){
				const CatalogEntry configuration = plan.configurations.value(device.configurationKey);
				line["productUuid"] = QString::fromUtf8(plan.products.value(configuration.productKey).uuid);
				line["licenseUuid"] = QString::fromUtf8(configuration.uuid);
				line["serialNumber"] = device.serialNumber;
				if (!device.macAddress.isEmpty()){
					line["macAddress"] = device.macAddress;
				}

				line["isNew"] = true;
				lines.append(line);
			}
			else if (device.isLinkedToOrder){
				line["isNew"] = false;
				lines.append(line);
			}
		}

		for (const LicenseRecord& license: std::as_const(plan.licenses)){
			if (license.customerId != order.customerId){
				continue;
			}

			QJsonObject line;
			line["id"] = QString::fromUtf8(license.licenseUuid);
			line["categoryId"] = s_softwareCategory;
			if (license.isNew){
				const CatalogEntry licenseType = plan.licenseTypes.value(license.licenseTypeKey);
				line["productUuid"] = QString::fromUtf8(plan.products.value(licenseType.productKey).uuid);
				line["licenseUuid"] = QString::fromUtf8(licenseType.uuid);
				line["serialNumber"] = license.licenseNumber;
				line["expiration"] = license.expiration;
				line["isMultiple"] = license.seats > 1;
				line["productCount"] = license.seats;
				line["isNew"] = true;
				lines.append(line);
			}
			else if (license.isLinkedToOrder){
				line["isNew"] = false;
				lines.append(line);
			}
		}

		QJsonObject item;
		if (order.isNew){
			const QString customerId = QString::fromUtf8(plan.customers.value(order.customerId).accountUuid);
			QJsonObject role;
			role["customerId"] = customerId;
			role["roleType"] = QStringLiteral("OrderingParty");

			item["id"] = QString::fromUtf8(order.orderUuid);
			item["name"] = orderDescription;
			item["description"] = orderDescription;
			item["orderId"] = order.deliveryId;
			item["customerId"] = customerId;
			item["orderStatus"] = QStringLiteral("Closed");
			item["customerRoles"] = QJsonArray{role};
		}
		else{
			item = order.existingItem;
		}

		item["orderProducts"] = lines;
		if (!mutate(order.isNew ? "OrderAdd" : "OrderUpdate", "OrderDataInput", order.orderUuid, item, QStringLiteral("import order '%1'").arg(order.deliveryId))){
			return appliedCount;
		}
	}

	// Changed fields; read again because the orders changed the records
	for (const DeviceRecord& device: std::as_const(plan.devices)){
		if (device.changedFields.isEmpty()){
			continue;
		}

		const QString operation = QStringLiteral("device '%1'").arg(device.serialNumber);
		QJsonObject item;
		if (!ReadItem(context, "DeviceItem", "InputId", s_deviceItemFields, device.deviceUuid, item, error)){
			SendWarningMessage(0, QStringLiteral("Assistant action 'prolife.importData': %1").arg(error), s_logCategory);
			failedOperation = operation;

			return appliedCount;
		}

		if (device.changedFields.contains(QStringLiteral("macAddress"))){
			item["macAddress"] = device.macAddress;
		}

		if (device.changedFields.contains(QStringLiteral("description"))){
			item["description"] = device.description;
		}

		if (!mutate("DeviceUpdate", "DeviceDataInput", device.deviceUuid, item, operation)){
			return appliedCount;
		}
	}

	for (const LicenseRecord& license: std::as_const(plan.licenses)){
		if (license.changedFields.isEmpty()){
			continue;
		}

		const QString operation = QStringLiteral("license '%1'").arg(license.licenseNumber);
		QJsonObject item;
		if (!ReadItem(context, "SoftwareProductItem", "InputId", s_licenseItemFields, license.licenseUuid, item, error)){
			SendWarningMessage(0, QStringLiteral("Assistant action 'prolife.importData': %1").arg(error), s_logCategory);
			failedOperation = operation;

			return appliedCount;
		}

		item["expiration"] = ConvertExpirationToItemFormat(license.expiration);
		if (!mutate("SoftwareProductUpdate", "SoftwareProductDataInput", license.licenseUuid, item, operation)){
			return appliedCount;
		}
	}

	// Bindings
	for (const BindingRecord& binding: std::as_const(plan.bindings)){
		const QByteArray deviceUuid = deviceUuids.value(Normalize(binding.deviceSerialNumber), binding.deviceUuid);
		QByteArray productUuid;
		if (binding.productKey.startsWith(QStringLiteral("uuid:"))){
			productUuid = binding.productKey.mid(5).toUtf8();
		}
		else{
			productUuid = plan.products.value(binding.productKey.mid(4)).uuid;
		}

		QJsonArray softwareIds;
		for (const QByteArray& licenseUuid: binding.existingLicenseUuids){
			softwareIds.append(QString::fromUtf8(licenseUuid));
		}

		for (const QString& licenseNumber: binding.newLicenseNumbers){
			softwareIds.append(QString::fromUtf8(licenseUuids.value(Normalize(licenseNumber))));
		}

		QJsonObject item;
		item["id"] = QString::fromUtf8(deviceUuid);
		item["productUuid"] = QString::fromUtf8(productUuid);
		item["softwareIds"] = softwareIds;

		QJsonObject input;
		input["deviceId"] = QString::fromUtf8(deviceUuid);
		input["item"] = item;
		if (!Mutate(context, "UpdateDeviceBinding", "DeviceBindingInput", input, documentActionId, error)){
			SendWarningMessage(0, QStringLiteral("Assistant action 'prolife.importData': %1").arg(error), s_logCategory);
			failedOperation = QStringLiteral("binding of the device '%1'").arg(binding.deviceSerialNumber);

			return appliedCount;
		}

		++appliedCount;
	}

	return appliedCount;
}


bool CImportDataActionComp::ReadList(
			const imtassist::CAssistantRequestContext& context,
			const QByteArray& command,
			const QByteArray& inputType,
			const QByteArray& itemFields,
			const QString& text,
			const QStringList& textFieldIds,
			int count,
			int offset,
			QJsonArray& items,
			QString& error) const
{
	QJsonObject viewParams;
	viewParams["count"] = count;
	viewParams["offset"] = offset;
	if (!text.isEmpty()){
		QJsonObject textFilter;
		textFilter["text"] = text;
		textFilter["fieldIds"] = QJsonArray::fromStringList(textFieldIds);

		QJsonObject filterModel;
		filterModel["textFilter"] = textFilter;
		viewParams["filterModel"] = filterModel;
	}

	QJsonObject input;
	input["viewParams"] = viewParams;

	QJsonObject variables;
	variables["input"] = input;

	const QByteArray query = "query AssistantImportList($input: " + inputType + ") { " + command + "(input: $input) { items { " + itemFields + " } } }";

	QJsonObject data;
	if (!ExecuteGql(context, query, variables, data, error)){
		return false;
	}

	items = data.value(QStringLiteral("items")).toArray();

	return true;
}


bool CImportDataActionComp::ReadCatalogList(
			const imtassist::CAssistantRequestContext& context,
			const QByteArray& command,
			const QByteArray& inputType,
			const QByteArray& itemFields,
			QJsonArray& items,
			QString& error) const
{
	items = QJsonArray();
	for (int page = 0; page < MAX_CATALOG_PAGES; ++page){
		QJsonArray pageItems;
		if (!ReadList(context, command, inputType, itemFields, QString(), QStringList(), CATALOG_PAGE_SIZE, page * CATALOG_PAGE_SIZE, pageItems, error)){
			return false;
		}

		for (const QJsonValue& value: std::as_const(pageItems)){
			items.append(value);
		}

		if (pageItems.size() < CATALOG_PAGE_SIZE){
			return true;
		}
	}

	// A larger catalog would be matched incompletely and get duplicate placeholders
	error = QStringLiteral("The list '%1' has more entries than can be read").arg(QString::fromUtf8(command));

	return false;
}


bool CImportDataActionComp::ReadItem(
			const imtassist::CAssistantRequestContext& context,
			const QByteArray& command,
			const QByteArray& inputType,
			const QByteArray& fields,
			const QByteArray& id,
			QJsonObject& item,
			QString& error) const
{
	QJsonObject input;
	input["id"] = QString::fromUtf8(id);

	QJsonObject variables;
	variables["input"] = input;

	const QByteArray query = "query AssistantImportRead($input: " + inputType + ") { " + command + "(input: $input) { " + fields + " } }";
	if (!ExecuteGql(context, query, variables, item, error)){
		return false;
	}

	if (item.contains(QStringLiteral("id")) && (item.value(QStringLiteral("id")).toString().toUtf8() != id)){
		error = QStringLiteral("The command '%1' returned another object").arg(QString::fromUtf8(command));

		return false;
	}

	return true;
}


bool CImportDataActionComp::Mutate(
			const imtassist::CAssistantRequestContext& context,
			const QByteArray& command,
			const QByteArray& inputType,
			const QJsonObject& input,
			const QByteArray& documentActionId,
			QString& error) const
{
	QJsonObject variables;
	variables["input"] = input;

	const QByteArray query = "mutation AssistantImport($input: " + inputType + ") { " + command + "(input: $input) { id } }";

	QJsonObject data;

	return ExecuteGql(context, query, variables, data, error, documentActionId);
}


} // namespace prolifegql


