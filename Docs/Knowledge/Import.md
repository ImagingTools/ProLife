# Importing data from another system

Customers that move to ProLife bring their data from other systems: an ERP (SAP, Microsoft Dynamics, ...), a CRM,
a spreadsheet. The format is different for every customer, so there is no fixed import file. Instead the action
`prolife.importData` takes customers, devices and licenses in a fixed shape, and the AI client (the assistant of
ProLife, or Claude or another agent of the customer over MCP) maps the source data to it.

## Workflow for the assistant

1. Ask the user for the source data (an export as CSV, Excel or JSON, a database view) and for the name of the
   source system, e.g. "SAP". Use the same name for every batch of one source: it is part of the Delivery-ID of the
   import orders.
2. Look at the data and agree the mapping with the user before importing, especially:
   - which column is the customer number (Customer-ID), the serial number, the MAC address, the license number;
   - which column names the hardware model and the software product, and whether a configuration or license
     type is given;
   - the date format of expiration dates (convert to `yyyy-MM-dd`).
3. Read the catalog (`ProductsList`, `HardwareConfigurationsList`, `LicensesList`) and compare the model and product
   names of the source with it. Names are compared without case and extra spaces. Map a source name to the name
   of an existing catalog entry where the user confirms it is the same thing (e.g. "SX-200" → "Sensor X 200");
   otherwise a placeholder is created.
4. Import in batches of at most 300 records (customers, devices and licenses together). Send the customers of a
   batch's devices and licenses in the same or an earlier batch.
5. Show the user the preview of every batch: new and updated records, the placeholders for the catalog and the
   notes. Apply only after the user confirmed.
6. After the import, tell the user the document action of every batch (it can be rolled back) and the placeholders
   that should be cleaned up in the catalog.

## Fields

| Record | Field | Meaning |
|---|---|---|
| customer | `customerId` (required) | Customer number in the source system; stored as Customer-ID. The key to find the account again |
| customer | `name` (required) | Name of the account; unique in ProLife |
| customer | `email`, `description`, `companyName`, `country`, `city`, `postalCode`, `street`, `website` | Optional |
| device | `serialNumber` (required) | Serial number; unique. The key to find the device again |
| device | `macAddress` | MAC address in any common notation (`AA-BB-..`, `aabb.ccdd..`); stored as `aa:bb:cc:dd:ee:ff`; unique |
| device | `model` (required) | Name of the hardware model |
| device | `configuration` | Name of the hardware configuration of the model |
| device | `customerId` (required) | Customer-ID of the owner |
| device | `description` | Optional |
| license | `licenseNumber` (required) | License number (Software-ID); unique. The key to find the license again |
| license | `product` (required) | Name of the software product |
| license | `licenseType` | Name of the license type of the product |
| license | `customerId` (required) | Customer-ID of the owner |
| license | `expiration` | `yyyy-MM-dd`; empty for unlimited |
| license | `seats` | Number of seats; more than 1 makes a license for several seats |
| license | `deviceSerialNumber` | Device the license is bound to; all licenses of a device must be of one software product |

## What the import does

- **Matching:** accounts by Customer-ID (exact), devices by serial number and licenses by license number (without
  case). A found record is updated with the given non-empty fields that differ; a missing one is created. An import
  never creates a second record with the same key, so a batch can be sent again: if nothing changed, the action
  answers that everything is up to date.
- **Customer of devices and licenses:** in ProLife a device or license gets its customer from its order. The import
  keeps one import order per customer and source system: Delivery-ID `IMP-<SOURCE>-<Customer-ID>`, status Closed,
  description "Import from <source>". New devices and licenses are created as new lines of that order; existing ones
  without an order are linked to it.
- **Records of another customer:** an existing device or license that already belongs to another customer keeps it.
  The preview names it in a note; move it in the client if that is wanted.
- **Catalog placeholders:** a model, configuration, software product or license type that is not in the catalog is
  created as "[Imported] <name>" (an empty configuration "[Imported] Standard" if none is given and the model has not
  exactly one). The catalog is shared by all organizations, so this needs the permissions to add products, hardware
  configurations and license definitions. Rename or merge the placeholders in the catalog later; an import that finds
  "[Imported] <name>" uses it again. Existing devices and licenses keep their model and product.
- **Not changed by an import:** the model, configuration and product of existing devices and licenses, the seats
  of existing licenses, licenses bound to another device, orders other than the import orders.
- **One step, one rollback:** all writes of a batch are one document action. If a write fails, the import stops;
  the error tells how many changes were applied. Roll the document action back with `changes.rollback` or fix
  the cause and send the batch again.

## Permissions

The user needs the permissions of the changes in the batch, e.g. `/AccountManagement/Edit/Add`,
`/OrderManagement/Edit/Add`, `/SensorManagement/Edit/Add`, `/LicenseManagement/Edit/Add`, the field permissions
of updated fields, `/SensorManagement/Bind` for bindings, and the catalog permissions for placeholders. The
preview lists the missing ones. Over MCP the user also needs `/Administration/Assistant/UseMcp`.

The import sees only the records the user may see. A device or license of the organization that the user may not
see is not found; creating it again is refused by the server because the key is unique.
