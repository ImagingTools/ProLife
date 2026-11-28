#include "CImportDataActionTest.h"


// Qt includes
#include <QtCore/QJsonArray>
#include <QtCore/QJsonObject>
#include <QtCore/QUuid>

// ACF includes
#include <icomp/TSimComponentWrap.h>
#include <itest/CStandardTestExecutor.h>

// ImtCore includes
#include <imtauth/CUserInfo.h>
#include <imtbase/imtbase.h>
#include <imtdb/IDocumentActionJournal.h>
#include <imtgql/CGqlContext.h>
#include <imtgql/CGqlRequest.h>
#include <imtgql/IGqlRequestHandler.h>

// ProLife includes
#include <prolifegql/CImportDataActionComp.h>


using namespace imtassist;
using namespace prolifegql;


namespace
{


const QByteArray s_userId = "alice";
const QByteArray s_tenantId = "tenant-a";
const QByteArray s_productId = "ProLife";

const QByteArrayList s_allPermissions = {
	"/OrderManagement/Edit/Add",
	"/OrderManagement/Edit/Change/Products",
	"/AccountManagement/Edit/Add",
	"/AccountManagement/Edit/Change/Name",
	"/AccountManagement/Edit/Change/Email",
	"/AccountManagement/Edit/Change/Description",
	"/AccountManagement/Edit/Change/CompanyAddress",
	"/SensorManagement/Edit/Add",
	"/SensorManagement/Edit/Change/MacAddress",
	"/SensorManagement/Edit/Change/Description",
	"/SensorManagement/Bind",
	"/LicenseManagement/Edit/Add",
	"/LicenseManagement/Edit/Change/Expiration",
	"/ProductManagement/Edit/Add",
	"/HardwareManagement/Edit/Add",
	"/LicenseDefinitionManagement/Edit/Add"};


QJsonValue ToJson(const imtgql::CGqlParamObject& object)
{
	QJsonObject retVal;
	for (const QByteArray& paramId: object.GetParamIds()){
		const QString key = QString::fromUtf8(paramId);
		if (object.IsObjectList(paramId)){
			QJsonArray array;
			for (const imtgql::CGqlParamObject* itemPtr: object.GetParamArgumentObjectPtrList(paramId)){
				array.append((itemPtr != nullptr) ? ToJson(*itemPtr) : QJsonValue());
			}

			retVal[key] = array;
		}
		else if (object.IsObject(paramId)){
			const imtgql::CGqlParamObject* itemPtr = object.GetParamArgumentObjectPtr(paramId);
			retVal[key] = (itemPtr != nullptr) ? ToJson(*itemPtr) : QJsonValue();
		}
		else{
			retVal[key] = QJsonValue::fromVariant(object.GetParamArgumentValue(paramId));
		}
	}

	return retVal;
}


QString Fold(const QString& text)
{
	return text.toCaseFolded();
}


/**
	In-memory fake of the GraphQL API of ProLife: the commands the import uses, with the semantics the
	import relies on (customer from the order, isNew order lines, complete product list of OrderUpdate).
*/
class CFakeProLifeComp: public icomp::CComponentBase, virtual public imtgql::IGqlRequestHandler
{
public:
	typedef icomp::CComponentBase BaseClass;

	I_BEGIN_COMPONENT(CFakeProLifeComp);
		I_REGISTER_INTERFACE(imtgql::IGqlRequestHandler);
	I_END_COMPONENT;

	struct Call
	{
		QByteArray commandId;
		QByteArray documentActionId;
		QJsonObject input;
	};

	// reimplemented (imtgql::IGqlRequestHandler)
	virtual bool IsRequestSupported(const imtgql::CGqlRequest& gqlRequest) const override
	{
		static const QByteArrayList s_commands = {
			"AccountsList", "AccountItem", "AccountAdd", "AccountUpdate",
			"OrdersList", "OrderItem", "OrderAdd", "OrderUpdate",
			"DevicesList", "DeviceItem", "DeviceUpdate", "GetDeviceBinding", "UpdateDeviceBinding",
			"SoftwareProductsList", "SoftwareProductItem", "SoftwareProductUpdate",
			"ProductsList", "ProductAdd", "HardwareConfigurationsList", "AddHardwareConfiguration", "LicensesList", "LicenseAdd"};

		return s_commands.contains(gqlRequest.GetCommandId());
	}

	virtual QJsonObject CreateResponse(const imtgql::CGqlRequest& gqlRequest, QString& errorMessage) const override
	{
		const QByteArray commandId = gqlRequest.GetCommandId();
		const imtgql::CGqlParamObject* inputPtr = gqlRequest.GetParamObject("input");
		const QJsonObject input = (inputPtr != nullptr) ? ToJson(*inputPtr).toObject() : QJsonObject();
		const imtgql::IGqlContext* contextPtr = gqlRequest.GetRequestContext();

		Call call;
		call.commandId = commandId;
		call.documentActionId = (contextPtr != nullptr) ? contextPtr->GetHeaders().value(imtbase::s_documentActionHeaderId) : QByteArray();
		call.input = input;
		calls.append(call);

		if (refusedCommands.contains(commandId)){
			errorMessage = QStringLiteral("Refused");

			return QJsonObject();
		}

		QJsonObject payload = const_cast<CFakeProLifeComp*>(this)->Execute(commandId, input);

		QJsonObject data;
		data[QString::fromUtf8(commandId)] = payload;

		QJsonObject retVal;
		retVal["data"] = data;

		return retVal;
	}

	QJsonObject Execute(const QByteArray& commandId, const QJsonObject& input)
	{
		const QString id = input.value("id").toString();
		const QJsonObject item = input.value("item").toObject();

		if (commandId == "AccountsList"){
			return List(accounts, input, [](const QJsonObject& account){ return account; });
		}

		if (commandId == "AccountItem"){
			return accounts.value(id);
		}

		if ((commandId == "AccountAdd") || (commandId == "AccountUpdate")){
			accounts[id] = item;

			return QJsonObject({{"id", id}});
		}

		if (commandId == "OrdersList"){
			return List(orders, input, [](const QJsonObject& order){ return order; });
		}

		if (commandId == "OrderItem"){
			QJsonObject order = orders.value(id);
			QJsonArray lines;
			for (auto iterator = devices.cbegin(); iterator != devices.cend(); ++iterator){
				if (iterator->value("orderId").toString() == id){
					lines.append(QJsonObject({{"id", iterator.key()}, {"categoryId", "Hardware"}, {"serialNumber", iterator->value("serialNumber")}}));
				}
			}

			for (auto iterator = licenses.cbegin(); iterator != licenses.cend(); ++iterator){
				if (iterator->value("orderUuid").toString() == id){
					lines.append(QJsonObject({{"id", iterator.key()}, {"categoryId", "Software"}, {"serialNumber", iterator->value("serialNumber")}}));
				}
			}

			order["orderProducts"] = lines;

			return order;
		}

		if ((commandId == "OrderAdd") || (commandId == "OrderUpdate")){
			QJsonObject order = item;
			const QJsonArray lines = order.take("orderProducts").toArray();
			orders[id] = order;

			// The product list is complete: products missing from it are taken out of the order
			QSet<QString> lineIds;
			for (const QJsonValue& value: lines){
				lineIds.insert(value.toObject().value("id").toString());
			}

			for (QJsonObject& device: devices){
				if ((device.value("orderId").toString() == id) && !lineIds.contains(device.value("id").toString())){
					device["orderId"] = QString();
				}
			}

			for (QJsonObject& license: licenses){
				if ((license.value("orderUuid").toString() == id) && !lineIds.contains(license.value("id").toString())){
					license["orderUuid"] = QString();
				}
			}

			for (const QJsonValue& value: lines){
				const QJsonObject line = value.toObject();
				const QString lineId = line.value("id").toString();
				const bool isNew = line.value("isNew").toBool();
				if (line.value("categoryId").toString() == "Hardware"){
					if (isNew){
						devices[lineId] = QJsonObject({
									{"id", lineId},
									{"name", line.value("serialNumber")},
									{"serialNumber", line.value("serialNumber")},
									{"macAddress", line.value("macAddress").toString()},
									{"deviceType", line.value("productUuid")},
									{"licenseName", line.value("licenseUuid")},
									{"description", QString()},
									{"orderId", id}});
					}
					else{
						devices[lineId]["orderId"] = id;
					}
				}
				else{
					if (isNew){
						const QDate expiration = QDate::fromString(line.value("expiration").toString(), "yyyy-MM-dd");
						licenses[lineId] = QJsonObject({
									{"id", lineId},
									{"serialNumber", line.value("serialNumber")},
									{"productId", line.value("productUuid")},
									{"licenseUuid", line.value("licenseUuid")},
									{"expiration", expiration.isValid() ? expiration.toString("dd.MM.yyyy") : QString()},
									{"isMultiple", line.value("isMultiple")},
									{"productCount", line.value("productCount")},
									{"orderUuid", id},
									{"customerId", QString()}});
					}
					else{
						licenses[lineId]["orderUuid"] = id;
					}
				}
			}

			return QJsonObject({{"id", id}});
		}

		if (commandId == "DevicesList"){
			return List(devices, input, [this](const QJsonObject& device){
				QJsonObject listItem = device;
				listItem["customerLink"] = CustomerLink(orders.value(device.value("orderId").toString()).value("customerId").toString());
				listItem["productUuid"] = device.value("deviceType");

				return listItem;
			});
		}

		if (commandId == "DeviceItem"){
			return devices.value(id);
		}

		if (commandId == "DeviceUpdate"){
			devices[id] = item;

			return QJsonObject({{"id", id}});
		}

		if (commandId == "GetDeviceBinding"){
			QJsonObject binding = bindings.value(id);
			binding["id"] = id;

			return binding;
		}

		if (commandId == "UpdateDeviceBinding"){
			const QString deviceId = input.value("deviceId").toString();
			bindings[deviceId] = QJsonObject({{"productUuid", item.value("productUuid")}, {"softwareIds", item.value("softwareIds")}});

			return QJsonObject({{"id", deviceId}});
		}

		if (commandId == "SoftwareProductsList"){
			return List(licenses, input, [this](const QJsonObject& license){
				QJsonObject listItem = license;
				const QString orderId = license.value("orderUuid").toString();
				listItem["customerLink"] = CustomerLink(orderId.isEmpty() ? license.value("customerId").toString() : orders.value(orderId).value("customerId").toString());
				listItem["productUuid"] = license.value("productId");
				for (auto iterator = bindings.cbegin(); iterator != bindings.cend(); ++iterator){
					if (iterator->value("softwareIds").toArray().contains(license.value("id"))){
						listItem["hardwareLink"] = QJsonObject({{"id", iterator.key()}, {"name", devices.value(iterator.key()).value("serialNumber")}});
					}
				}

				return listItem;
			});
		}

		if (commandId == "SoftwareProductItem"){
			return licenses.value(id);
		}

		if (commandId == "SoftwareProductUpdate"){
			licenses[id] = item;

			return QJsonObject({{"id", id}});
		}

		if (commandId == "ProductsList"){
			return List(products, input, [](const QJsonObject& product){ return product; });
		}

		if (commandId == "ProductAdd"){
			products[id] = item;

			return QJsonObject({{"id", id}});
		}

		if (commandId == "HardwareConfigurationsList"){
			return List(configurations, input, [](const QJsonObject& configuration){ return configuration; });
		}

		if (commandId == "AddHardwareConfiguration"){
			configurations[id] = item;

			return QJsonObject({{"id", id}});
		}

		if (commandId == "LicensesList"){
			return List(licenseTypes, input, [](const QJsonObject& licenseType){
				QJsonObject listItem = licenseType;
				listItem["productUuid"] = licenseType.value("productId");

				return listItem;
			});
		}

		if (commandId == "LicenseAdd"){
			licenseTypes[id] = item;

			return QJsonObject({{"id", id}});
		}

		return QJsonObject();
	}

	QJsonObject CustomerLink(const QString& accountId) const
	{
		if (accountId.isEmpty()){
			return QJsonObject();
		}

		return QJsonObject({{"id", accountId}, {"name", accounts.value(accountId).value("name")}});
	}

	template <typename Converter>
	QJsonObject List(const QMap<QString, QJsonObject>& collection, const QJsonObject& input, Converter converter) const
	{
		static const QMap<QString, QString> s_fieldKeys = {
			{"CustomerId", "customerId"},
			{"Name", "name"},
			{"SerialNumber", "serialNumber"},
			{"MacAddress", "macAddress"},
			{"OrderId", "orderId"}};

		const QJsonObject viewParams = input.value("viewParams").toObject();
		const QJsonObject textFilter = viewParams.value("filterModel").toObject().value("textFilter").toObject();
		const QString text = textFilter.value("text").toString();
		const int count = viewParams.value("count").toInt();
		const int offset = viewParams.value("offset").toInt();
		listRequests.append(qMakePair(text, count));

		QJsonArray items;
		int index = 0;
		for (auto iterator = collection.cbegin(); iterator != collection.cend(); ++iterator){
			QJsonObject listItem = converter(*iterator);
			listItem["id"] = iterator.key();

			bool isMatch = text.isEmpty();
			for (const QJsonValue& fieldId: textFilter.value("fieldIds").toArray()){
				QString fieldValue = listItem.value(s_fieldKeys.value(fieldId.toString())).toString();
				QString searched = text;
				if (fieldId.toString() == "MacAddress"){
					fieldValue.remove(':');
					searched.remove(':');
				}

				isMatch = isMatch || Fold(fieldValue).contains(Fold(searched));
			}

			if (!isMatch){
				continue;
			}

			if ((index >= offset) && (items.size() < count)){
				items.append(listItem);
			}

			++index;
		}

		return QJsonObject({{"items", items}});
	}

	int CountCalls(const QByteArray& commandId) const
	{
		int retVal = 0;
		for (const Call& call: calls){
			retVal += (call.commandId == commandId) ? 1 : 0;
		}

		return retVal;
	}

	QString FindId(const QMap<QString, QJsonObject>& collection, const QString& key, const QString& value) const
	{
		for (auto iterator = collection.cbegin(); iterator != collection.cend(); ++iterator){
			if (iterator->value(key).toString() == value){
				return iterator.key();
			}
		}

		return QString();
	}

	QMap<QString, QJsonObject> accounts;
	QMap<QString, QJsonObject> orders;
	QMap<QString, QJsonObject> devices;
	QMap<QString, QJsonObject> licenses;
	QMap<QString, QJsonObject> products;
	QMap<QString, QJsonObject> configurations;
	QMap<QString, QJsonObject> licenseTypes;
	QMap<QString, QJsonObject> bindings;
	QSet<QByteArray> refusedCommands;
	mutable QList<Call> calls;
	mutable QList<QPair<QString, int>> listRequests;
};


/**
	Document action journal of the test: records the begun and finished document actions.
*/
class CTestJournalComp: public icomp::CComponentBase, virtual public imtdb::IDocumentActionJournal
{
public:
	typedef icomp::CComponentBase BaseClass;

	I_BEGIN_COMPONENT(CTestJournalComp);
		I_REGISTER_INTERFACE(imtdb::IDocumentActionJournal);
	I_END_COMPONENT;

	// reimplemented (imtdb::IDocumentActionJournal)
	virtual QByteArray BeginDocumentAction(
				const QByteArray& tenantId,
				const QByteArray& /*ownerId*/,
				const QByteArray& /*origin*/,
				const QString& summary,
				const QByteArray& /*referenceId*/ = QByteArray()) override
	{
		DocumentActionInfo info;
		info.id = QUuid::createUuid().toByteArray(QUuid::WithoutBraces);
		info.tenantId = tenantId;
		info.summary = summary;
		info.state = DAS_APPLYING;
		documentActions.insert(info.id, info);

		return info.id;
	}

	virtual bool SetDocumentActionState(const QByteArray& /*tenantId*/, const QByteArray& documentActionId, DocumentActionState state) override
	{
		if (!documentActions.contains(documentActionId)){
			return false;
		}

		documentActions[documentActionId].state = state;

		return true;
	}

	virtual bool GetDocumentActionInfo(const QByteArray& /*tenantId*/, const QByteArray& documentActionId, DocumentActionInfo& info) const override
	{
		info = documentActions.value(documentActionId);

		return documentActions.contains(documentActionId);
	}

	virtual QList<DocumentActionInfo> GetDocumentActions(const QByteArray& /*tenantId*/, const QByteArray& /*ownerId*/, int /*maxCount*/) const override
	{
		return documentActions.values();
	}

	virtual bool GetEntries(const QByteArray& /*tenantId*/, const QByteArray& /*documentActionId*/, QList<Entry>& entries) const override
	{
		entries.clear();

		return true;
	}

	virtual bool GetDocumentState(const QByteArray& /*tableSchema*/, const QByteArray& /*tableName*/, const QByteArray& /*documentId*/, DocumentState& /*state*/) const override
	{
		return false;
	}

	QMap<QByteArray, DocumentActionInfo> documentActions;
};


typedef icomp::TSimSharedComponentPtr<CFakeProLifeComp> FakeProLife;
typedef icomp::TSimSharedComponentPtr<CTestJournalComp> TestJournal;
typedef icomp::TSimComponentWrap<CImportDataActionComp> ImportAction;


CAssistantRequestContext CreateContext(const QByteArrayList& permissions = s_allPermissions)
{
	imtauth::CUserInfo user;
	user.SetId(s_userId);
	user.SetName(QStringLiteral("Alice"));
	user.SetLocalPermissions(s_productId, permissions);

	istd::TUniqueInterfacePtr<imtgql::CGqlContext> gqlContextPtr(new imtgql::CGqlContext);
	gqlContextPtr->SetUserId(s_userId);
	gqlContextPtr->SetTenantId(s_tenantId);
	gqlContextPtr->SetProductId(s_productId);
	gqlContextPtr->SetTenantPermissions(permissions);
	gqlContextPtr->SetUserInfo(&user);

	CAssistantRequestContext retVal(s_userId, s_tenantId);
	retVal.SetTransportContext(istd::IChangeableSharedPtr(std::move(gqlContextPtr)));

	return retVal;
}


QJsonObject CreateCustomer(const QString& customerId, const QString& name, const QString& email = QString())
{
	QJsonObject retVal({{"customerId", customerId}, {"name", name}});
	if (!email.isEmpty()){
		retVal["email"] = email;
	}

	return retVal;
}


QJsonObject CreateDevice(const QString& serialNumber, const QString& model, const QString& customerId, const QString& macAddress = QString())
{
	QJsonObject retVal({{"serialNumber", serialNumber}, {"model", model}, {"customerId", customerId}});
	if (!macAddress.isEmpty()){
		retVal["macAddress"] = macAddress;
	}

	return retVal;
}


QJsonObject CreateLicense(const QString& licenseNumber, const QString& product, const QString& customerId, const QString& deviceSerialNumber = QString())
{
	QJsonObject retVal({{"licenseNumber", licenseNumber}, {"product", product}, {"customerId", customerId}});
	if (!deviceSerialNumber.isEmpty()){
		retVal["deviceSerialNumber"] = deviceSerialNumber;
	}

	return retVal;
}


QJsonObject CreateParameters(const QJsonArray& customers, const QJsonArray& devices = QJsonArray(), const QJsonArray& licenses = QJsonArray())
{
	QJsonObject retVal;
	retVal["sourceSystem"] = QStringLiteral("SAP");
	if (!customers.isEmpty()){
		retVal["customers"] = customers;
	}

	if (!devices.isEmpty()){
		retVal["devices"] = devices;
	}

	if (!licenses.isEmpty()){
		retVal["licenses"] = licenses;
	}

	return retVal;
}


QJsonObject CreateStandardParameters()
{
	QJsonObject license = CreateLicense("L-1", "Analyzer", "C-1", "SN-1");
	license["expiration"] = QStringLiteral("2027-12-31");
	license["seats"] = 3;

	return CreateParameters(
				{CreateCustomer("C-1", "Acme GmbH", "info@acme.example")},
				{CreateDevice("SN-1", "Sensor X", "C-1", "AA-BB-CC-DD-EE-01")},
				{license});
}


QString FindRow(const QJsonArray& rows, const QString& field)
{
	for (const QJsonValue& value: rows){
		if (value.toObject().value("field").toString() == field){
			return value.toObject().value("newValue").toString();
		}
	}

	return QString();
}


struct Fixture
{
	Fixture()
	{
		backend->InitComponent();
		journal->InitComponent();
		action.InsertMultiRef("RequestHandlers", backend);
		action.SetRef("DocumentActionJournal", journal);
		action.InitComponent();
	}

	IAssistantAction::ExecutionStatus Prepare(const QJsonObject& parameters, IAssistantAction::ChangePreview& preview, QString& error, const QByteArrayList& permissions = s_allPermissions)
	{
		return action.PrepareChange(CreateContext(permissions), parameters, preview, error);
	}

	IAssistantAction::ExecutionStatus Import(const QJsonObject& parameters, IAssistantAction::Result& result, QString& error)
	{
		IAssistantAction::ChangePreview preview;
		const IAssistantAction::ExecutionStatus status = Prepare(parameters, preview, error);
		if (status != IAssistantAction::ES_SUCCEEDED){
			return status;
		}

		return action.ApplyChange(CreateContext(), parameters, preview.stateToken, result, error);
	}

	void AddAccount(const QString& id, const QString& customerId, const QString& name)
	{
		backend->accounts[id] = QJsonObject({{"id", id}, {"customerId", customerId}, {"name", name}, {"email", QString()}, {"isCustomer", true}});
	}

	void AddProduct(const QString& id, const QString& name, const QString& category)
	{
		backend->products[id] = QJsonObject({{"id", id}, {"name", name}, {"productName", name}, {"productId", id.toUpper()}, {"categoryId", category}});
	}

	FakeProLife backend;
	TestJournal journal;
	ImportAction action;
};


} // anonymous namespace


void CImportDataActionTest::testNormalizeMacAddress()
{
	QCOMPARE(CImportDataActionComp::NormalizeMacAddress("AA-BB-CC-DD-EE-FF"), QStringLiteral("aa:bb:cc:dd:ee:ff"));
	QCOMPARE(CImportDataActionComp::NormalizeMacAddress(" aabb.ccdd.eeff "), QStringLiteral("aa:bb:cc:dd:ee:ff"));
	QCOMPARE(CImportDataActionComp::NormalizeMacAddress("aa:bb:cc:dd:ee:f"), QString());
	QCOMPARE(CImportDataActionComp::NormalizeMacAddress("gg:bb:cc:dd:ee:ff"), QString());
}


void CImportDataActionTest::testCreateImportOrderId()
{
	QCOMPARE(CImportDataActionComp::CreateImportOrderId("SAP", "C-1"), QStringLiteral("IMP-SAP-C-1"));
	QCOMPARE(CImportDataActionComp::CreateImportOrderId(" Dynamics 365 / EU ", "4711"), QStringLiteral("IMP-DYNAMICS-365-EU-4711"));
}


void CImportDataActionTest::testNewImport_CreatesPlaceholdersAccountOrderDevicesLicensesAndBinding()
{
	Fixture fixture;
	const QJsonObject parameters = CreateStandardParameters();

	IAssistantAction::ChangePreview preview;
	QString error;
	QCOMPARE(fixture.Prepare(parameters, preview, error), IAssistantAction::ES_SUCCEEDED);
	QVERIFY(!preview.stateToken.isEmpty());
	QVERIFY(preview.summary.contains("customers 1 new"));
	QVERIFY(preview.summary.contains("devices 1 new"));
	QVERIFY(preview.summary.contains("licenses 1 new"));
	QCOMPARE(FindRow(preview.changes, "Customer C-1"), QStringLiteral("new: Acme GmbH"));
	QCOMPARE(FindRow(preview.changes, "Device SN-1"), QStringLiteral("new: [Imported] Sensor X / [Imported] Standard"));
	QCOMPARE(FindRow(preview.changes, "License L-1"), QStringLiteral("new: [Imported] Analyzer / [Imported] Standard"));
	QCOMPARE(FindRow(preview.changes, "Import order IMP-SAP-C-1"), QStringLiteral("new, Closed"));
	QVERIFY(preview.impact.contains("4 placeholders"));
	QVERIFY(fixture.backend->accounts.isEmpty());
	QCOMPARE(fixture.backend->CountCalls("AccountAdd"), 0);

	IAssistantAction::Result result;
	QCOMPARE(fixture.action.ApplyChange(CreateContext(), parameters, preview.stateToken, result, error), IAssistantAction::ES_SUCCEEDED);

	// Catalog placeholders
	QCOMPARE(fixture.backend->products.size(), 2);
	const QString modelId = fixture.backend->FindId(fixture.backend->products, "productName", "[Imported] Sensor X");
	const QString softwareId = fixture.backend->FindId(fixture.backend->products, "productName", "[Imported] Analyzer");
	QVERIFY(!modelId.isEmpty());
	QVERIFY(!softwareId.isEmpty());
	QCOMPARE(fixture.backend->products[modelId].value("categoryId").toString(), QStringLiteral("Hardware"));
	QCOMPARE(fixture.backend->products[softwareId].value("categoryId").toString(), QStringLiteral("Software"));
	QVERIFY(fixture.backend->products[modelId].value("productId").toString().startsWith("IMP-"));
	QCOMPARE(fixture.backend->configurations.size(), 1);
	const QJsonObject configuration = fixture.backend->configurations.first();
	QCOMPARE(configuration.value("name").toString(), QStringLiteral("[Imported] Standard"));
	QCOMPARE(configuration.value("productId").toString(), modelId);
	QCOMPARE(fixture.backend->licenseTypes.size(), 1);
	QCOMPARE(fixture.backend->licenseTypes.first().value("productId").toString(), softwareId);

	// Account and import order
	QCOMPARE(fixture.backend->accounts.size(), 1);
	const QJsonObject account = fixture.backend->accounts.first();
	QCOMPARE(account.value("customerId").toString(), QStringLiteral("C-1"));
	QCOMPARE(account.value("name").toString(), QStringLiteral("Acme GmbH"));
	QCOMPARE(account.value("email").toString(), QStringLiteral("info@acme.example"));
	QCOMPARE(account.value("isCustomer").toBool(), true);
	QCOMPARE(fixture.backend->orders.size(), 1);
	const QJsonObject order = fixture.backend->orders.first();
	QCOMPARE(order.value("orderId").toString(), QStringLiteral("IMP-SAP-C-1"));
	QCOMPARE(order.value("orderStatus").toString(), QStringLiteral("Closed"));
	QCOMPARE(order.value("customerId").toString(), account.value("id").toString());
	QCOMPARE(order.value("description").toString(), QStringLiteral("Import from SAP"));

	// Device and license in the order
	QCOMPARE(fixture.backend->devices.size(), 1);
	const QJsonObject device = fixture.backend->devices.first();
	QCOMPARE(device.value("serialNumber").toString(), QStringLiteral("SN-1"));
	QCOMPARE(device.value("macAddress").toString(), QStringLiteral("aa:bb:cc:dd:ee:01"));
	QCOMPARE(device.value("deviceType").toString(), modelId);
	QCOMPARE(device.value("licenseName").toString(), configuration.value("id").toString());
	QCOMPARE(device.value("orderId").toString(), order.value("id").toString());
	QCOMPARE(fixture.backend->licenses.size(), 1);
	const QJsonObject license = fixture.backend->licenses.first();
	QCOMPARE(license.value("productId").toString(), softwareId);
	QCOMPARE(license.value("expiration").toString(), QStringLiteral("31.12.2027"));
	QCOMPARE(license.value("productCount").toInt(), 3);
	QCOMPARE(license.value("isMultiple").toBool(), true);
	QCOMPARE(license.value("orderUuid").toString(), order.value("id").toString());

	// Binding
	const QJsonObject binding = fixture.backend->bindings.value(device.value("id").toString());
	QCOMPARE(binding.value("productUuid").toString(), softwareId);
	QCOMPARE(binding.value("softwareIds").toArray(), QJsonArray({license.value("id")}));

	QCOMPARE(result.data.value("createdCustomers").toInt(), 1);
	QCOMPARE(result.data.value("createdDevices").toInt(), 1);
	QCOMPARE(result.data.value("createdLicenses").toInt(), 1);
	QCOMPARE(result.data.value("createdCatalogEntries").toInt(), 4);
	QCOMPARE(result.data.value("appliedOperations").toInt(), result.data.value("totalOperations").toInt());
	QVERIFY(fixture.action.GetResultSchema().Validate(result.data));
}


void CImportDataActionTest::testNewImport_AllWritesInOneDocumentAction()
{
	Fixture fixture;
	IAssistantAction::Result result;
	QString error;
	QCOMPARE(fixture.Import(CreateStandardParameters(), result, error), IAssistantAction::ES_SUCCEEDED);

	QCOMPARE(fixture.journal->documentActions.size(), 1);
	const imtdb::IDocumentActionJournal::DocumentActionInfo info = fixture.journal->documentActions.first();
	QCOMPARE(info.state, imtdb::IDocumentActionJournal::DAS_APPLIED);
	QCOMPARE(info.tenantId, s_tenantId);
	QCOMPARE(result.data.value("documentActionId").toString().toUtf8(), info.id);
	QVERIFY(result.text.contains("changes.rollback"));

	static const QByteArrayList s_writes = {"ProductAdd", "AddHardwareConfiguration", "LicenseAdd", "AccountAdd", "AccountUpdate", "OrderAdd", "OrderUpdate", "DeviceUpdate", "SoftwareProductUpdate", "UpdateDeviceBinding"};
	int writeCount = 0;
	for (const CFakeProLifeComp::Call& call: fixture.backend->calls){
		if (s_writes.contains(call.commandId)){
			++writeCount;
			QCOMPARE(call.documentActionId, info.id);
		}
		else{
			QVERIFY2(call.documentActionId.isEmpty(), call.commandId.constData());
		}
	}

	QCOMPARE(writeCount, result.data.value("totalOperations").toInt());
	QCOMPARE(writeCount, 7);
}


void CImportDataActionTest::testReimport_SameData_NothingToChange()
{
	Fixture fixture;
	IAssistantAction::Result result;
	QString error;
	QCOMPARE(fixture.Import(CreateStandardParameters(), result, error), IAssistantAction::ES_SUCCEEDED);

	IAssistantAction::ChangePreview preview;
	QCOMPARE(fixture.Prepare(CreateStandardParameters(), preview, error), IAssistantAction::ES_FAILED);
	QVERIFY(error.contains("up to date"));
	QCOMPARE(fixture.backend->products.size(), 2);
	QCOMPARE(fixture.backend->accounts.size(), 1);
	QCOMPARE(fixture.backend->devices.size(), 1);
	QCOMPARE(fixture.backend->licenses.size(), 1);
	QCOMPARE(fixture.backend->orders.size(), 1);
}


void CImportDataActionTest::testReimport_ChangedFields_UpdatesWithoutDuplicates()
{
	Fixture fixture;
	IAssistantAction::Result result;
	QString error;
	QCOMPARE(fixture.Import(CreateStandardParameters(), result, error), IAssistantAction::ES_SUCCEEDED);
	const QString orderId = fixture.backend->orders.firstKey();

	QJsonObject parameters = CreateStandardParameters();
	QJsonArray customers = parameters["customers"].toArray();
	customers[0] = CreateCustomer("C-1", "Acme GmbH", "service@acme.example");
	parameters["customers"] = customers;
	QJsonArray devices = parameters["devices"].toArray();
	QJsonObject device = devices[0].toObject();
	device["serialNumber"] = QStringLiteral("sn-1"); // case of the key does not matter
	device["description"] = QStringLiteral("Hall 3");
	devices[0] = device;
	parameters["devices"] = devices;
	QJsonArray licenses = parameters["licenses"].toArray();
	QJsonObject license = licenses[0].toObject();
	license["expiration"] = QStringLiteral("2028-06-30");
	license.remove("deviceSerialNumber");
	licenses[0] = license;
	parameters["licenses"] = licenses;

	IAssistantAction::ChangePreview preview;
	QCOMPARE(fixture.Prepare(parameters, preview, error), IAssistantAction::ES_SUCCEEDED);
	QCOMPARE(FindRow(preview.changes, "Customer C-1"), QStringLiteral("update: email"));
	QCOMPARE(FindRow(preview.changes, "Device sn-1"), QStringLiteral("update: description"));
	QCOMPARE(FindRow(preview.changes, "License L-1"), QStringLiteral("update: expiration"));
	QVERIFY(FindRow(preview.changes, "Import order IMP-SAP-C-1").isEmpty());

	QCOMPARE(fixture.action.ApplyChange(CreateContext(), parameters, preview.stateToken, result, error), IAssistantAction::ES_SUCCEEDED);
	QCOMPARE(fixture.backend->accounts.size(), 1);
	QCOMPARE(fixture.backend->accounts.first().value("email").toString(), QStringLiteral("service@acme.example"));
	QCOMPARE(fixture.backend->accounts.first().value("name").toString(), QStringLiteral("Acme GmbH"));
	QCOMPARE(fixture.backend->devices.size(), 1);
	QCOMPARE(fixture.backend->devices.first().value("description").toString(), QStringLiteral("Hall 3"));
	QCOMPARE(fixture.backend->devices.first().value("orderId").toString(), orderId);
	QCOMPARE(fixture.backend->licenses.size(), 1);
	QCOMPARE(fixture.backend->licenses.first().value("expiration").toString(), QStringLiteral("30.06.2028"));
	QCOMPARE(fixture.backend->licenses.first().value("orderUuid").toString(), orderId);
	QCOMPARE(fixture.backend->products.size(), 2);
	QCOMPARE(result.data.value("updatedCustomers").toInt(), 1);
	QCOMPARE(result.data.value("updatedDevices").toInt(), 1);
	QCOMPARE(result.data.value("updatedLicenses").toInt(), 1);
	QCOMPARE(result.data.value("createdCatalogEntries").toInt(), 0);
}


void CImportDataActionTest::testReimport_NewDevice_AddsLineToExistingImportOrder()
{
	Fixture fixture;
	IAssistantAction::Result result;
	QString error;
	QCOMPARE(fixture.Import(CreateStandardParameters(), result, error), IAssistantAction::ES_SUCCEEDED);
	const QString orderId = fixture.backend->orders.firstKey();

	// Second batch: an existing customer by Customer-ID only, and a new device of the same model
	QCOMPARE(fixture.Import(CreateParameters({}, {CreateDevice("SN-2", "sensor x", "C-1")}), result, error), IAssistantAction::ES_SUCCEEDED);
	QCOMPARE(fixture.backend->orders.size(), 1);
	QCOMPARE(fixture.backend->devices.size(), 2);
	QCOMPARE(fixture.backend->products.size(), 2);
	QCOMPARE(fixture.backend->configurations.size(), 1);
	for (const QJsonObject& device: std::as_const(fixture.backend->devices)){
		QCOMPARE(device.value("orderId").toString(), orderId);
	}

	// The existing lines are kept in the complete product list of the update
	QCOMPARE(fixture.backend->CountCalls("OrderUpdate"), 1);
	QCOMPARE(fixture.backend->licenses.first().value("orderUuid").toString(), orderId);
}


void CImportDataActionTest::testExistingCatalog_IsUsedCaseInsensitive()
{
	Fixture fixture;
	fixture.AddProduct("m1", "Sensor X", "Hardware");
	fixture.AddProduct("s1", "Analyzer", "Software");
	fixture.AddProduct("s2", "Sensor X", "Software");
	fixture.backend->configurations["c1"] = QJsonObject({{"id", "c1"}, {"name", "Basic"}, {"productId", "m1"}});
	fixture.backend->configurations["c2"] = QJsonObject({{"id", "c2"}, {"name", "Other model"}, {"productId", "m2"}});
	fixture.backend->licenseTypes["t1"] = QJsonObject({{"id", "t1"}, {"licenseName", "Pro"}, {"productId", "s1"}});
	fixture.backend->licenseTypes["t2"] = QJsonObject({{"id", "t2"}, {"licenseName", "Basic"}, {"productId", "s1"}});

	QJsonObject license = CreateLicense("L-1", "ANALYZER", "C-1");
	license["licenseType"] = QStringLiteral("pro");
	const QJsonObject parameters = CreateParameters({CreateCustomer("C-1", "Acme GmbH")}, {CreateDevice("SN-1", "sensor  x", "C-1")}, {license});

	IAssistantAction::Result result;
	QString error;
	QCOMPARE(fixture.Import(parameters, result, error), IAssistantAction::ES_SUCCEEDED);
	QCOMPARE(fixture.backend->products.size(), 3);
	QCOMPARE(fixture.backend->configurations.size(), 2);
	QCOMPARE(fixture.backend->licenseTypes.size(), 2);
	QCOMPARE(fixture.backend->devices.first().value("deviceType").toString(), QStringLiteral("m1"));
	QCOMPARE(fixture.backend->devices.first().value("licenseName").toString(), QStringLiteral("c1"));
	QCOMPARE(fixture.backend->licenses.first().value("productId").toString(), QStringLiteral("s1"));
	QCOMPARE(fixture.backend->licenses.first().value("licenseUuid").toString(), QStringLiteral("t1"));
	QCOMPARE(fixture.backend->CountCalls("ProductAdd"), 0);
}


void CImportDataActionTest::testExistingPlaceholder_IsReused()
{
	Fixture fixture;
	fixture.AddProduct("m1", "[Imported] Sensor X", "Hardware");
	fixture.backend->configurations["c1"] = QJsonObject({{"id", "c1"}, {"name", "[Imported] Standard"}, {"productId", "m1"}});
	fixture.backend->configurations["c2"] = QJsonObject({{"id", "c2"}, {"name", "Special"}, {"productId", "m1"}});

	IAssistantAction::Result result;
	QString error;
	QCOMPARE(fixture.Import(CreateParameters({CreateCustomer("C-1", "Acme GmbH")}, {CreateDevice("SN-1", "Sensor X", "C-1")}), result, error), IAssistantAction::ES_SUCCEEDED);
	QCOMPARE(fixture.backend->products.size(), 1);
	QCOMPARE(fixture.backend->configurations.size(), 2);
	QCOMPARE(fixture.backend->devices.first().value("licenseName").toString(), QStringLiteral("c1"));
}


void CImportDataActionTest::testAmbiguousLicenseType_CreatesStandardPlaceholder()
{
	Fixture fixture;
	fixture.AddProduct("s1", "Analyzer", "Software");
	fixture.backend->licenseTypes["t1"] = QJsonObject({{"id", "t1"}, {"licenseName", "Pro"}, {"productId", "s1"}});
	fixture.backend->licenseTypes["t2"] = QJsonObject({{"id", "t2"}, {"licenseName", "Basic"}, {"productId", "s1"}});

	IAssistantAction::ChangePreview preview;
	QString error;
	const QJsonObject parameters = CreateParameters({CreateCustomer("C-1", "Acme GmbH")}, {}, {CreateLicense("L-1", "Analyzer", "C-1"), CreateLicense("L-2", "Analyzer", "C-1")});
	QCOMPARE(fixture.Prepare(parameters, preview, error), IAssistantAction::ES_SUCCEEDED);
	QCOMPARE(FindRow(preview.changes, "License type"), QStringLiteral("[Imported] Standard (Analyzer)"));

	IAssistantAction::Result result;
	QCOMPARE(fixture.action.ApplyChange(CreateContext(), parameters, preview.stateToken, result, error), IAssistantAction::ES_SUCCEEDED);
	QCOMPARE(fixture.backend->licenseTypes.size(), 3);
	QCOMPARE(fixture.backend->CountCalls("LicenseAdd"), 1);
}


void CImportDataActionTest::testExistingDeviceWithoutOrder_IsLinked()
{
	Fixture fixture;
	fixture.AddAccount("a1", "C-1", "Acme GmbH");
	fixture.backend->devices["d1"] = QJsonObject({{"id", "d1"}, {"serialNumber", "SN-1"}, {"macAddress", ""}, {"orderId", ""}, {"description", ""}});

	IAssistantAction::ChangePreview preview;
	QString error;
	const QJsonObject parameters = CreateParameters({}, {CreateDevice("SN-1", "Unknown model", "C-1")});
	QCOMPARE(fixture.Prepare(parameters, preview, error), IAssistantAction::ES_SUCCEEDED);
	QCOMPARE(FindRow(preview.changes, "Device SN-1"), QStringLiteral("update: link to the import order"));

	IAssistantAction::Result result;
	QCOMPARE(fixture.action.ApplyChange(CreateContext(), parameters, preview.stateToken, result, error), IAssistantAction::ES_SUCCEEDED);
	QCOMPARE(fixture.backend->devices.size(), 1);
	QCOMPARE(fixture.backend->devices["d1"].value("orderId").toString(), fixture.backend->orders.firstKey());
	QCOMPARE(fixture.backend->orders.first().value("customerId").toString(), QStringLiteral("a1"));

	// The model of an existing device is not resolved: no placeholder
	QVERIFY(fixture.backend->products.isEmpty());
}


void CImportDataActionTest::testDeviceOfAnotherCustomer_IsKeptAndNoted()
{
	Fixture fixture;
	fixture.AddAccount("a1", "C-1", "Acme GmbH");
	fixture.AddAccount("a2", "C-2", "Other AG");
	fixture.backend->orders["o2"] = QJsonObject({{"id", "o2"}, {"orderId", "D-100"}, {"customerId", "a2"}});
	fixture.backend->devices["d1"] = QJsonObject({{"id", "d1"}, {"serialNumber", "SN-1"}, {"macAddress", ""}, {"orderId", "o2"}, {"description", ""}});

	IAssistantAction::ChangePreview preview;
	QString error;
	QJsonObject device = CreateDevice("SN-1", "Sensor X", "C-1");
	device["description"] = QStringLiteral("Hall 3");
	const QJsonObject parameters = CreateParameters({}, {device});
	QCOMPARE(fixture.Prepare(parameters, preview, error), IAssistantAction::ES_SUCCEEDED);
	QVERIFY(preview.impact.contains("1 records are kept"));
	bool hasNote = false;
	for (const QJsonValue& value: std::as_const(preview.changes)){
		hasNote = hasNote || (value.toObject().value("newValue").toString() == QStringLiteral("stays with its customer 'Other AG'"));
	}

	QVERIFY(hasNote);

	IAssistantAction::Result result;
	QCOMPARE(fixture.action.ApplyChange(CreateContext(), parameters, preview.stateToken, result, error), IAssistantAction::ES_SUCCEEDED);
	QCOMPARE(fixture.backend->devices["d1"].value("orderId").toString(), QStringLiteral("o2"));
	QCOMPARE(fixture.backend->devices["d1"].value("description").toString(), QStringLiteral("Hall 3"));
	QCOMPARE(fixture.backend->orders.size(), 1);
}


void CImportDataActionTest::testExistingCustomerNotInInput_IsUsed()
{
	Fixture fixture;
	fixture.AddAccount("a1", "C-1", "Acme GmbH");

	IAssistantAction::Result result;
	QString error;
	QCOMPARE(fixture.Import(CreateParameters({}, {CreateDevice("SN-1", "Sensor X", "C-1")}), result, error), IAssistantAction::ES_SUCCEEDED);
	QCOMPARE(fixture.backend->accounts.size(), 1);
	QCOMPARE(fixture.backend->CountCalls("AccountUpdate"), 0);
	QCOMPARE(fixture.backend->orders.first().value("customerId").toString(), QStringLiteral("a1"));
}


void CImportDataActionTest::testUnknownCustomerId_Refused()
{
	Fixture fixture;
	IAssistantAction::ChangePreview preview;
	QString error;
	QCOMPARE(fixture.Prepare(CreateParameters({}, {CreateDevice("SN-1", "Sensor X", "C-9")}), preview, error), IAssistantAction::ES_FAILED);
	QVERIFY(error.contains("C-9"));
	QVERIFY(fixture.backend->products.isEmpty());

	// The list filter finds "C-90" for "C-9"; only the exact Customer-ID matches
	fixture.AddAccount("a90", "C-90", "Ninety AG");
	QCOMPARE(fixture.Prepare(CreateParameters({}, {CreateDevice("SN-1", "Sensor X", "C-9")}), preview, error), IAssistantAction::ES_FAILED);
	QVERIFY(error.contains("C-9"));
}


void CImportDataActionTest::testDuplicateSerialNumber_Refused()
{
	Fixture fixture;
	IAssistantAction::ChangePreview preview;
	QString error;
	QCOMPARE(fixture.Prepare(CreateParameters({CreateCustomer("C-1", "Acme GmbH")}, {CreateDevice("SN-1", "Sensor X", "C-1"), CreateDevice("sn-1", "Sensor X", "C-1")}), preview, error), IAssistantAction::ES_FAILED);
	QVERIFY(error.contains("twice"));

	QCOMPARE(fixture.Prepare(CreateParameters({CreateCustomer("C-1", "Acme GmbH"), CreateCustomer("C-1", "Acme 2")}), preview, error), IAssistantAction::ES_FAILED);
	QVERIFY(error.contains("twice"));

	QCOMPARE(fixture.Prepare(CreateParameters({CreateCustomer("C-1", "Acme GmbH"), CreateCustomer("C-2", "acme gmbh")}), preview, error), IAssistantAction::ES_FAILED);
	QVERIFY(error.contains("twice"));
}


void CImportDataActionTest::testInvalidMacAddress_Refused()
{
	Fixture fixture;
	IAssistantAction::ChangePreview preview;
	QString error;
	QCOMPARE(fixture.Prepare(CreateParameters({CreateCustomer("C-1", "Acme GmbH")}, {CreateDevice("SN-1", "Sensor X", "C-1", "not a mac")}), preview, error), IAssistantAction::ES_FAILED);
	QVERIFY(error.contains("MAC"));

	QCOMPARE(fixture.Prepare(CreateParameters({CreateCustomer("C-1", "Acme GmbH")}, {CreateDevice("SN-1", "Sensor X", "C-1", "aa:bb:cc:dd:ee:ff"), CreateDevice("SN-2", "Sensor X", "C-1", "AA-BB-CC-DD-EE-FF")}), preview, error), IAssistantAction::ES_FAILED);
	QVERIFY(error.contains("another device"));
}


void CImportDataActionTest::testMacAddressOfAnotherDevice_Refused()
{
	Fixture fixture;
	fixture.backend->devices["d9"] = QJsonObject({{"id", "d9"}, {"serialNumber", "OTHER"}, {"macAddress", "aa:bb:cc:dd:ee:ff"}, {"orderId", ""}});

	IAssistantAction::ChangePreview preview;
	QString error;
	QCOMPARE(fixture.Prepare(CreateParameters({CreateCustomer("C-1", "Acme GmbH")}, {CreateDevice("SN-1", "Sensor X", "C-1", "AABBCCDDEEFF")}), preview, error), IAssistantAction::ES_FAILED);
	QVERIFY(error.contains("OTHER"));
}


void CImportDataActionTest::testInvalidExpiration_Refused()
{
	Fixture fixture;
	QJsonObject license = CreateLicense("L-1", "Analyzer", "C-1");
	license["expiration"] = QStringLiteral("2027-02-30");

	IAssistantAction::ChangePreview preview;
	QString error;
	QCOMPARE(fixture.Prepare(CreateParameters({CreateCustomer("C-1", "Acme GmbH")}, {}, {license}), preview, error), IAssistantAction::ES_FAILED);
	QVERIFY(error.contains("expiration"));
}


void CImportDataActionTest::testAccountNameOfAnotherAccount_Refused()
{
	Fixture fixture;
	fixture.AddAccount("a9", "C-9", "Acme GmbH");

	IAssistantAction::ChangePreview preview;
	QString error;
	QCOMPARE(fixture.Prepare(CreateParameters({CreateCustomer("C-1", "ACME GmbH")}), preview, error), IAssistantAction::ES_FAILED);
	QVERIFY(error.contains("C-9"));
}


void CImportDataActionTest::testImportOrderOfAnotherCustomer_Refused()
{
	Fixture fixture;
	fixture.AddAccount("a1", "C-1", "Acme GmbH");
	fixture.AddAccount("a2", "C-2", "Other AG");
	fixture.backend->orders["o2"] = QJsonObject({{"id", "o2"}, {"orderId", "IMP-SAP-C-1"}, {"customerId", "a2"}});

	IAssistantAction::ChangePreview preview;
	QString error;
	QCOMPARE(fixture.Prepare(CreateParameters({}, {CreateDevice("SN-1", "Sensor X", "C-1")}), preview, error), IAssistantAction::ES_FAILED);
	QVERIFY(error.contains("another customer"));
}


void CImportDataActionTest::testBindingOfAnotherProduct_Refused()
{
	Fixture fixture;
	IAssistantAction::ChangePreview preview;
	QString error;
	const QJsonObject parameters = CreateParameters(
				{CreateCustomer("C-1", "Acme GmbH")},
				{CreateDevice("SN-1", "Sensor X", "C-1")},
				{CreateLicense("L-1", "Analyzer", "C-1", "SN-1"), CreateLicense("L-2", "Reporter", "C-1", "SN-1")});
	QCOMPARE(fixture.Prepare(parameters, preview, error), IAssistantAction::ES_FAILED);
	QVERIFY(error.contains("one software product"));

	// An existing device with licenses of another product
	fixture.AddProduct("s1", "Analyzer", "Software");
	fixture.backend->devices["d1"] = QJsonObject({{"id", "d1"}, {"serialNumber", "SN-7"}, {"macAddress", ""}, {"orderId", ""}});
	fixture.backend->bindings["d1"] = QJsonObject({{"productUuid", "s-other"}, {"softwareIds", QJsonArray({"x1"})}});
	QCOMPARE(fixture.Prepare(CreateParameters({CreateCustomer("C-1", "Acme GmbH")}, {}, {CreateLicense("L-1", "Analyzer", "C-1", "SN-7")}), preview, error), IAssistantAction::ES_FAILED);
	QVERIFY(error.contains("one software product"));

	fixture.backend->bindings["d1"] = QJsonObject({{"productUuid", "s1"}, {"softwareIds", QJsonArray({"x1"})}});
	QCOMPARE(fixture.Prepare(CreateParameters({CreateCustomer("C-1", "Acme GmbH")}, {}, {CreateLicense("L-1", "Analyzer", "C-1", "SN-7")}), preview, error), IAssistantAction::ES_SUCCEEDED);
	QCOMPARE(FindRow(preview.changes, "Device SN-7"), QStringLiteral("bind L-1"));
}


void CImportDataActionTest::testTooManyRecords_Refused()
{
	Fixture fixture;
	QJsonArray customers;
	for (int index = 0; index <= CImportDataActionComp::MAX_RECORDS; ++index){
		customers.append(CreateCustomer(QStringLiteral("C-%1").arg(index), QStringLiteral("Customer %1").arg(index)));
	}

	IAssistantAction::ChangePreview preview;
	QString error;
	QCOMPARE(fixture.Prepare(CreateParameters(customers), preview, error), IAssistantAction::ES_FAILED);
	QVERIFY(error.contains("batches"));
	QVERIFY(fixture.backend->calls.isEmpty());

	QCOMPARE(fixture.Prepare(CreateParameters({}), preview, error), IAssistantAction::ES_FAILED);
	QVERIFY(error.contains("Nothing to import"));
}


void CImportDataActionTest::testMissingCatalogPermission_AccessDenied()
{
	Fixture fixture;
	QByteArrayList permissions = s_allPermissions;
	permissions.removeAll("/ProductManagement/Edit/Add");

	IAssistantAction::ChangePreview preview;
	QString error;
	QCOMPARE(fixture.Prepare(CreateStandardParameters(), preview, error, permissions), IAssistantAction::ES_ACCESS_DENIED);
	QVERIFY(error.contains("/ProductManagement/Edit/Add"));

	// Without placeholders the catalog permission is not needed
	fixture.AddProduct("m1", "Sensor X", "Hardware");
	fixture.backend->configurations["c1"] = QJsonObject({{"id", "c1"}, {"name", "Basic"}, {"productId", "m1"}});
	QCOMPARE(fixture.Prepare(CreateParameters({CreateCustomer("C-1", "Acme GmbH")}, {CreateDevice("SN-1", "Sensor X", "C-1")}), preview, error, permissions), IAssistantAction::ES_SUCCEEDED);
}


void CImportDataActionTest::testChangedData_Stale()
{
	Fixture fixture;
	const QJsonObject parameters = CreateStandardParameters();
	IAssistantAction::ChangePreview preview;
	QString error;
	QCOMPARE(fixture.Prepare(parameters, preview, error), IAssistantAction::ES_SUCCEEDED);

	// Someone creates the model in the meantime
	fixture.AddProduct("m1", "Sensor X", "Hardware");

	IAssistantAction::Result result;
	QCOMPARE(fixture.action.ApplyChange(CreateContext(), parameters, preview.stateToken, result, error), IAssistantAction::ES_STALE);
	QCOMPARE(fixture.backend->products.size(), 1);
	QVERIFY(fixture.backend->accounts.isEmpty());
	QVERIFY(fixture.journal->documentActions.isEmpty());

	// An account changed in the meantime is not overwritten with the state of the preview
	Fixture updated;
	updated.AddAccount("a1", "C-1", "Acme GmbH");
	const QJsonObject updateParameters = CreateParameters({CreateCustomer("C-1", "Acme GmbH", "new@acme.example")});
	QCOMPARE(updated.Prepare(updateParameters, preview, error), IAssistantAction::ES_SUCCEEDED);
	updated.backend->accounts["a1"]["description"] = QStringLiteral("Edited by a colleague");
	QCOMPARE(updated.action.ApplyChange(CreateContext(), updateParameters, preview.stateToken, result, error), IAssistantAction::ES_STALE);
	QCOMPARE(updated.backend->accounts["a1"].value("email").toString(), QString());
}


void CImportDataActionTest::testFailedWrite_StopsAndReportsPartialImport()
{
	Fixture fixture;
	fixture.backend->refusedCommands.insert("OrderAdd");

	IAssistantAction::Result result;
	QString error;
	QCOMPARE(fixture.Import(CreateStandardParameters(), result, error), IAssistantAction::ES_FAILED);
	QVERIFY(error.contains("import order 'IMP-SAP-C-1'"));
	QVERIFY(error.contains("5 of 7"));
	QVERIFY(error.contains("changes.rollback"));
	QCOMPARE(fixture.backend->CountCalls("UpdateDeviceBinding"), 0);
	QCOMPARE(fixture.journal->documentActions.size(), 1);
	QVERIFY(fixture.journal->documentActions.first().state != imtdb::IDocumentActionJournal::DAS_APPLYING);
	QVERIFY(fixture.journal->documentActions.first().state != imtdb::IDocumentActionJournal::DAS_APPLIED);
}


void CImportDataActionTest::testCheckAccess()
{
	Fixture fixture;
	QVERIFY(fixture.action.CheckAccess(CreateContext({"/OrderManagement/Edit/Add"}), QJsonObject()));
	QVERIFY(fixture.action.CheckAccess(CreateContext({"/AccountManagement/Edit/Add"}), QJsonObject()));
	QVERIFY(!fixture.action.CheckAccess(CreateContext({"/SensorManagement/Edit/Add"}), QJsonObject()));
	QCOMPARE(fixture.action.GetActionKind(), IAssistantAction::AK_CHANGE);
	QCOMPARE(fixture.action.GetActionId(), QByteArray("prolife.importData"));
}


I_ADD_TEST(CImportDataActionTest);


