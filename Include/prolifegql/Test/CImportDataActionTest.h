#pragma once


// Qt includes
#include <QtCore/QObject>
#include <QtTest/QtTest>


/**
	Tests of the assistant action prolife.importData against an in-memory fake of the ProLife GraphQL API.
*/
class CImportDataActionTest: public QObject
{
	Q_OBJECT

private Q_SLOTS:
	void testNormalizeMacAddress();
	void testCreateImportOrderId();
	void testNewImport_CreatesPlaceholdersAccountOrderDevicesLicensesAndBinding();
	void testNewImport_AllWritesInOneDocumentAction();
	void testReimport_SameData_NothingToChange();
	void testReimport_ChangedFields_UpdatesWithoutDuplicates();
	void testReimport_NewDevice_AddsLineToExistingImportOrder();
	void testExistingCatalog_IsUsedCaseInsensitive();
	void testExistingPlaceholder_IsReused();
	void testAmbiguousLicenseType_CreatesStandardPlaceholder();
	void testExistingDeviceWithoutOrder_IsLinked();
	void testDeviceOfAnotherCustomer_IsKeptAndNoted();
	void testExistingCustomerNotInInput_IsUsed();
	void testUnknownCustomerId_Refused();
	void testDuplicateSerialNumber_Refused();
	void testInvalidMacAddress_Refused();
	void testMacAddressOfAnotherDevice_Refused();
	void testInvalidExpiration_Refused();
	void testAccountNameOfAnotherAccount_Refused();
	void testImportOrderOfAnotherCustomer_Refused();
	void testBindingOfAnotherProduct_Refused();
	void testTooManyRecords_Refused();
	void testMissingCatalogPermission_AccessDenied();
	void testChangedData_Stale();
	void testFailedWrite_StopsAndReportsPartialImport();
	void testCheckAccess();
};


