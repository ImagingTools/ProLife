# ProLifeApiPostman

Postman/Newman collection covering **every GraphQL field ProLife's own domain SDL exposes** (`Sdl\prolife\1.0\*.sdl`): Accounts, Orders, Sensors (Devices), Licenses (SoftwareProducts), Workspace dashboards, and DeviceCollectionDocumentService. One request/test per field, 43 fields total (IoT device fields were removed - see Known Limitations). Plus a multi-role permission-visibility scenario (folder `07`) covering `PagesData`, `GetCommands`, `GetProfile`, `GetSettings`/`SetSettings`/`GetStyleData`/`GetWebSocketUrl`, `Search` and `GetProductPermissions`; an order/product lifecycle scenario (folder `02`, see below); and a meta-info propagation scenario (folder `08`, see below).

Built by analogy with `Puma\Tests\TenantApiPostman` (collection structure, CI runner) and ProLife's own `Tests\DeskTicketApiPostman` (collection-level `apikey` auth, global pre-request/test scripts). Shared `imtauth` fields (`Authorization`, `CreateSuperuser`, `RoleAdd`, `UserAdd`) are used only as bootstrap/scenario-setup infrastructure here, never as their own dedicated coverage - Roles/Users/Groups are not domain fields being tested by this suite. Folder `08` creates its own roles/users from scratch rather than depending on any pre-seeded accounts (other than `su`); the CI runner restores `prolife_test` from a real, populated dev-environment export rather than an empty schema (see `Run-CiTests.ps1` below for why), but this suite's own tests don't depend on any of that pre-existing data - they only need the catalog/type records it happens to bring along.

## Contents

- `ProLifeApi.postman_collection.json` - main collection (Postman v2.1)
- `ProLifeApi-Dev.postman_environment.json` - environment template, defaults to `http://localhost:7778/ProLife` (a normally-running dev `ProLifeServer`)
- `Run-CiTests.ps1` - CI entry point: starts `PumaServerPgTest.exe` (restoring `puma_test` from a real backup first), restores `prolife_test` the same way, starts `ProLifeServerTest.exe` on port 17778, runs newman, tears both servers down in reverse order (mirrors `Puma\Tests\TenantApiPostman\Run-CiTests.ps1`)
- `prolife.backup` / `puma.backup` / `lisa.backup` - pg_dump custom-format backups (copies of `Tests\backend\backups\*.backup`, a real populated dev-environment export) restored into `prolife_test`/`puma_test`/`lisa_test` before every CI run. Not just the catalog needs this: `deviceTypeId`/`softwareCatalogProductId`/`licenseDefinitionId` (see Environment Variables below) reference catalog/type records that **no GraphQL mutation in this codebase can create** - an empty `prolife_test` can never make `DeviceAdd`/`SoftwareProductAdd` succeed. Restoring the real export also brings a working `su` account and hundreds of real Puma users/roles along for free, which is harmless here since this suite's own assertions fetch objects it just created by id rather than relying on exact list counts/positions.
- `package.json` - pins the `newman` devDependency

## Import (manual/Postman GUI use)

1. Import `ProLifeApi.postman_collection.json`.
2. Import `ProLifeApi-Dev.postman_environment.json`.
3. Select environment `ProLifeApi-Dev`.
4. Run folder `00 Bootstrap` first, then the rest in order (each folder mostly depends on ids created by the previous one).

## Required Environment Variables

- `baseUrl` (default `http://localhost:7778/ProLife`) / `productId` (`ProLife`)
- `suLogin` / `suPassword` - superuser credentials (default `su` / `1`)
- `deviceTypeId`, `softwareCatalogProductId`, `licenseDefinitionId` - these reference pre-existing catalog/type data (device type, software product catalog entry, license definition) that `DeviceAdd`/`SoftwareProductAdd` require. The defaults were mined from a real dev database export (`Tests\API\postman_collection.json`) - **replace them if the target database doesn't have matching records.**
- `decryptLicenseFileKey` - left blank by default; see the `DecryptLicenseFile` request's description for why.

Everything else (`accountId`, `orderId`, `deviceId`, `roleFullAccessId`, `fullAccessLogin`, ...) is populated automatically by earlier requests via `pm.environment.set`.

## Run Order

1. `00 Bootstrap` - ensures `su` exists and logs in (sets `token` used by every other request via collection-level auth).
2. `01 Accounts` -> `02 Orders` (includes the order/product lifecycle scenario, see below) -> `03 Devices` -> `04 Software Products - Licenses` -> `05 Device Document Service` -> `06 Workspace Dashboards` (read-only, run last so it sees seeded data).
3. `07 Multi-role Scenario - Pages, Commands, Profile` - creates 3 roles + 3 users from scratch (Full Access / Accounts Viewer / No Access, see below), switches the active `token` between them, and asserts `PagesData`/`GetCommands`/`GetProfile` visibility differs correctly per permission set. Re-authenticates as `su` at the end and covers the remaining app-level infra fields (`GetSettings`, `SetSettings`, `GetStyleData`, `GetWebSocketUrl`, `Search`, `GetProductPermissions`).
4. `08 Meta Info Propagation - Account & Order Field Sync` - verifies that renaming an Account, or changing an Order's delivery/purchase id, is immediately reflected in `DevicesList`/`SoftwareProductsList`/`OrdersList` for everything linked to them (see below).
5. `11 Permission Model - Product, Scopes, Client Permissions` - creates its own role + user + PAT and removes them again (see below).
6. `12 Document Sharing - Isolation Between Organizations` - creates four organizations with their owners, contracts and documents and checks what each organization may see and do with the shared documents (see below). Run `00 Bootstrap` and `00A Catalog` first so the device fixture has a type and a configuration.
7. `13 Delegated Access - Working in a Delegated Organization` - connects two organizations by a contract in which A gives B the account view; B gives it to a group, and a member of that group sees A as delegated, switches into A and holds exactly what A gave; the folder checks that ProLife serves that session (`GetPermissions`, `NotificationsSync`, the own account) while an account outside of A stays hidden. ProLife reads the account of the token from Puma on every request; when that read was refused, every request of the delegated organization was a 403 and the client signed out. Needs only `00 Bootstrap` before it.
8. `16 Contract Permissions - Four Organizations Exchange Permissions` - generated by `tools/contract-permissions-folder.js`. A, B, C and D sign one contract (links A-B, A-C, A-D, B-C) and give each other account permissions before it is concluded; every receiver gives them to a group of its own. The members of the groups work in their own sessions: their organization list, the account permissions they hold in each giving organization (exactly what was given), the accounts they read (those of that organization only) and the account they may change are checked, with the refusals pinned by their reason: giving without a link, a permission the giver does not hold, in the name of another party, choosing the groups of another party, entering before the conclusion, a party that gave nothing, a member outside the group. A taken back allocation and a party that leaves end the access of the open sessions at the next request, right after a read (Puma tells the product servers `OnContractsChanged`, their cached users are dropped); the other parties keep theirs. At the end A gives B and D the template of its role at once through the product server (`GiveContractPermissionsToMany`), D gives it to its group, and a change of the template (`SavePartyRole`: both allocations follow) changes the permissions of the open session of the delegate of D, emptied to nothing. Needs only `00 Bootstrap` before it.
9. `17 Contract Document Shares - Documents Shared Under Several Contracts` - generated by `tools/contract-shares-folder.js`. A is linked with B by two contracts K1 and K2 allowing to share documents, with C by K3 and with D by K4 not allowing it. Checked: the one request of the sharing dialog (`GetDocumentShareTargets`: the contracts with their numbers and names, the organizations of each, how many of the documents each pair has and, for one document, its share; refused for a document of another organization, no document, the superuser and nobody signed in); sharing under several contracts at once with `targetContractIds`, also with the same organization; all the shares of a request or none (a pair whose contract does not allow it, a contract of another pair, an unknown contract, a contract missing for an organization); the same pair twice and sharing again change the one share; the request naming one `contractId` or none; the receiver sees a document once with the highest level of its shares and lists them by contract; a revoked share leaves the other one; a replacing contract K5 is offered instead of K1 while the shares under K1 stay in force; the end of K3 takes the documents from C and keeps its shares out of force. `GetRelatedTenants` tells the contracts to share under (`sharingContracts`). Needs only `00 Bootstrap` before it.
10. `99 Cleanup` - best-effort removal of everything created (including the roles/users from folder `07` and the fixtures from folder `08`); CI mainly relies on the full DB reset instead.

## Order/Product Lifecycle Scenario (folder `02 Orders`)

Beyond plain `OrderAdd`/`OrderUpdate`/`OrdersList`/`OrderItem` CRUD, this folder also verifies the product-add/remove side effects on `Devices`/`SoftwareProducts` that `Tests\backend\postman_collection.json`'s `Modification Tests/Superuser/Orders` folder already covered for the legacy suite - traced against the live source (`COrderCollectionControllerComp.cpp`) rather than assumed:

- **Adding a new (`isNew: true`) `orderProducts` line auto-creates a real entity.** A `Software` line calls `CreateNewSoftware` (creates a `SoftwareProduct` with `orderUuid` set to the order); a `Hardware` line calls `CreateNewHardware` (creates a `Device` with `orderId` set). Verified by `OrderUpdate (Add new software product)` -> `SoftwareProductItem (Check new software linked to order)`, and `OrderUpdate (Replace with new hardware product)` -> `DeviceItem (Check new device linked to order)`.
- **A new device with both `macAddress` and `serialNumber` set is auto-marked `productionStatus: Finished`** (`CreateNewHardware`'s own logic, not a separate step) - verified in the same `DeviceItem` check above. This is the same mechanism `03 Devices`' plain `DeviceAdd` request relies on to get a `Finished` device without the server ever doing so automatically on its own.
- **Removing a product from the order (by omitting it from a subsequent `OrderUpdate`'s `orderProducts`) clears that entity's order link back to empty.** `COrderCollectionControllerComp::GenerateDifferences` diffs old vs. new `orderProducts` by id; anything dropped gets `UpdateOrderForHardware`/`UpdateOrderForSoftware(id, "")`. Verified twice: once for the software product dropped when the hardware line replaces it (`SoftwareProductItem (Check Order-ID cleared after replacement)`), and again for that same hardware device when it's later dropped in favour of pre-existing products (`DeviceItem (Check previously-added device now cleared)`) - confirming the clear-on-removal behaviour isn't a one-off fluke of the first case.
- **Linking an already-existing (`isNew: false`) product by id** (as opposed to creating a new one) also sets its order link, without recreating the entity - verified via two dedicated standalone fixtures (`Setup: DeviceAdd`/`Setup: SoftwareProductAdd (... for order re-link test)`, isolated from the shared `deviceId`/`softwareProductId` env vars used elsewhere in the collection to avoid cross-test interference) followed by `OrderUpdate (Link pre-existing products)` -> `DeviceItem`/`SoftwareProductItem (Check pre-existing ... now linked)`.

## Meta Info Propagation Scenario (folder `08`)

Covers the same behaviour `Tests\backend\postman_collection.json`'s `Updating meta info Tests` folder exercised for the legacy suite - a customer's own Account name, and an Order's delivery id (`orderId`) / purchase id (`purchaseId`), are never copied onto a linked `Device`/`SoftwareProduct`/`Order` at link time. They're resolved **live**, on every list query, by `CDeviceMetaInfoCreatorComp`/`CSoftwareMetaInfoCreatorComp`/`COrderMetaInfoCreatorComp` (each looks up the linked Order/Account fresh via `m_orderCollectionCompPtr`/`m_accountCollectionCompPtr` and writes the *current* name/id into the response's `customerLink`/`deliveryIdLink`/`purchaseIdLink` `ObjectLink` fields - `Sdl\prolife\1.0\Sensors.sdl`/`Licenses.sdl`'s list-item types, not the flat `DeviceData`/`SoftwareProductData` single-get types, which don't carry these fields at all). Traced against the live source rather than assumed - so a regression that broke this live-resolution (e.g. an accidental cache) would be caught by this scenario, not just a copy-paste-stale-data bug.

Sequence: create a standalone Account + Order + Device + SoftwareProduct (the latter two linked directly via their own settable `orderId`/`orderUuid` fields, not via `OrderUpdate`'s `orderProducts` mechanism, since only the meta-info read path is under test) -> confirm `DevicesList`/`SoftwareProductsList`/`OrdersList` show the account's current name and the order's current delivery/purchase id -> rename the Account -> re-check all three reflect the new name -> change the Order's delivery/purchase id -> re-check `DevicesList`/`SoftwareProductsList` reflect the new ids (per the user's request, `OrdersList` isn't re-checked for this part - its own `orderId`/`purchaseId` fields are read directly off the order's own record, not resolved via propagated meta-info, so there's nothing to propagate there). List queries use `filterModel: { sortingInfo: [{ fieldId: "timeStamp", sortingOrder: "DESC" }] }` with a small `count` to reliably surface the just-created/-updated item first without needing an id-based filter, mirroring the legacy suite's own approach.

**Pitfall found and fixed while writing this**: an `OrderUpdate` call that changes only the order's own `orderId`/`purchaseId` fields (not touching product links at all) must still explicitly re-list every currently-linked product in `orderProducts` (with `isNew: false`). `COrderCollectionControllerComp::GenerateDifferences` diffs against the order's *live* current-products collection (which includes anything linked via a direct `orderId`/`orderUuid` write, not just what a previous `OrderUpdate` call's `orderProducts` happened to contain) - passing `orderProducts: []` on such a call silently drops every linked product's order reference as an unintended side effect (confirmed empirically: an earlier draft of `OrderUpdate (Meta Info scenario - change delivery/purchase id)` did exactly this, and the following `DevicesList`/`SoftwareProductsList` checks caught it immediately - deliveryId/purchaseId came back empty instead of updated). This is worth knowing for any real client code too: a naive "patch just these two fields" Order update can silently unlink every device/software on the order if it doesn't preserve the full current product list.

## Multi-role Scenario (folder `07`)

Permission codes are the exact `FeatureId` strings declared in `Impl\ProLifeServer\ProLifeFeatures.xml`/`.h` and referenced by each page's `PagePermissions` list. ProLife's own product-specific pages (Accounts, Devices, Orders, SoftwareProducts, Tenants) are wired in `Partitura\ProLifeQmlVoce.arp\Pages.acc`; the generic base pages (Workspace, Search, Tickets, Administration) come from ImtCore's `Partitura\ImtGraphQlVoce.arp\PagesController.acc`. `RoleData.permissions` is a `;`-delimited string (confirmed against `Tests\backend\postman_collection.json`'s `RoleUpdate` example), not JSON or a GUID list.

| Actor | Granted permissions | Expected & observed `PagesData` pages |
|---|---|---|
| Full Access | `ViewWorkspace;ViewAccounts;ViewSensors;ViewOrders;ViewLicenses;ViewUsers;ViewRoles;ViewGroups` | Workspace, Devices, Accounts, Orders, SoftwareProducts, Administration, Search, Tickets (everything except Tenants, which needs `ViewOrganizations`) |
| Accounts Viewer | `ViewAccounts` | Accounts, Search, Tickets |
| No Access | *(empty)* | Search, Tickets only (both are ungated: Search's `PagePermissions` is `["*"]`, Tickets/`DeskPage` has no `PagePermissions` at all) |

**Important - the `productid` request header:** `PagesData` (unlike `GetProfile`/`GetCommands`) carries no `productId` argument in its GraphQL schema, so the server reads the active product from a `productid` HTTP header instead. Server side, `CGqlRepresentationDataControllerComp::CreateContextParams` pulls `productId` from the request's input argument *or* the `productid` header; the page filter in `CGuiElementModelRepresentationControllerComp::GetRepresentationFromDataModel` then only calls `userInfoParamPtr->GetPermissions(productId)` when `productId` is non-empty. If the header is missing, `productId` is empty, `GetPermissions` is never called, resolved permissions come back empty, and **every permission-gated page is hidden** - leaving only the two ungated pages (Search, Tickets). This is correct server behaviour (the real GUI client always sends the header); the collection reproduces it by injecting `productid: {{productId}}` on every request from the collection-level pre-request script. An earlier draft of this README mis-attributed the resulting "only Search/Tickets" symptom to a server permission-propagation bug - that was wrong; it was purely a missing header in the test.

`GetCommands(input:{typeId:"Devices"})` is cross-checked only as a monotonic comparison (Full Access element count >= the other two), since the exact command-to-permission mapping isn't confirmed from any source read for this suite. `GetProfile`'s `permissions[].id` list is cross-checked against the same expectations for each actor, as an independent verification path - `GetProfile` correctly reports `ViewAccounts`/`ViewSensors` etc. for these actors.

## Permission Model (folder `11`)

The actor holds `/SensorManagement/ViewSensors` and `/OrderManagement/ViewOrders` of ProLife and nothing else. Every check holds whatever direction the requirements in `ProLifeFeatures.h` are written in, so the folder does not have to change when they are.

- **The product of the server decides.** `DevicesList` is allowed although the request names another product (`productid: OtherProduct`), and without any `productid` header; `SoftwareProductsList` stays refused under `productid: OtherProduct`. `CAuthenticationManagerComp` takes the product from its own `FeatureContainer` and falls back to the header only where a server has no product (Puma).
- **PAT scopes match by the permission rule.** A token scoped by the bare id `ViewOrders` opens `OrdersList` for the role permission stored as `/OrderManagement/ViewOrders`, and keeps `DevicesList` closed.
- **`GetPermissions` tells the client what the server allows.** `DeviceAdd` is refused exactly when the list lacks `AddSensor`, and `AccountsList` exactly when it lacks both `ViewAccounts` and `ChangeCustomer` - whatever the requirements of the role permissions include. The product server adds those to the list it forwards from Puma (`CRemoteAuthorizationControllerComp`).

Each of these assertions was confirmed to fail against the previous behaviour (product taken from the header, exact scope match, `GetPermissions` without included permissions).

## Document Sharing (folder `12`)

The folder builds its own world: four organizations A, B, C, D, each with one owner, created by `su` with `CreateTenant(ownerId)`. A is related to B and to C through the real flow (connection code, connection request, a contract A sends and both sign); D is related to nobody. The owners work in their organization through `SelectTenant`, and every request names its actor with request-level auth (`shAToken`, `shBToken`, ...).

Every check of what an organization may see or do is paired with the organizations that must not:

- **Baseline** - each organization sees its own accounts and none of the others.
- **Refused shares** - to an unrelated organization, to the own organization, with an invalid access level, with an expiry in the past, by an organization that does not own the document, through the wrong collection, by `su` outside any organization.
- **Lists of the targets** - accounts (View to B, Edit to B and C), a device (B) and software (C): each target sees exactly its share with the right `sharingAccess`, the others see nothing. D never sees anything.
- **Scopes** (`sharingScope` header) - Outgoing of A, Incoming of B, Own of B without received documents.
- **By ID** - `AccountItem`, `DeviceItem`, `SoftwareProductItem`, `OpenDocument` of the device service and `GetElementMetaInfo` are refused to organizations without a share.
- **Writes** - a view share and no share refuse `AccountUpdate`; a target cannot remove the documents of the owner.
- **Meta info** - the target sees "Shared by", the owner "Shared with" all targets, a target never learns the other targets.
- **Revoke, decline, expiry, deletion** - each stops access in the list and by ID; only the owner revokes, only the target declines or accepts.
- **End of the relation** - after A leaves its contract with C at once (`GiveContractNotice` with `isImmediate`) the shares of C stop granting access and A cannot share with C again; the shares stay as the history of the contract, listed with `isEffective: false`. The related organizations are cached for 10 s, so the request waits 11 s.
- **An editing organization does not become an owner** - B edits A5 (shared for editing) and must still not own it: not in its Own scope, no view of the other targets, no further sharing, no removal; neither can C, the other editing target. Only A removes A5, which ends the shares.
- **The owner of an organization holds the whole product in it** - the owner of D, who has no role in D, gets every area from `GetPermissions` and the Accounts, Devices and SoftwareProducts pages from `PagesData`. A plain member keeps the permissions of its role only.
- **Names** - `GetObjectVisualStatus` names an account after its content for the owner and a target, and tells D nothing; a device stored without a name gets one from its content when it is opened (`GetOpenedDocumentList`), for the owner and for a target. `objectNames` of `ShareDocuments` is the name the target sees.
- **A plain member of B** - B allows the account permissions to its members (Tenants document service), creates a role and a group, adds a member and gives it the role (Users document service with `tenantId`). Without `/OrganizationManagement/Connections/View` the member reads the organizations B is related with (`GetRelatedTenants`: in force, since when), not those of A, and sees the documents shared with B. Only the owner of B restricts a share to a group: the member outside the group loses A7 in the list and by ID, gets it back once in the group, and the owner of B is never restricted.
- **The application announces sharing** - `GetApplicationInfo.documentSharingEnabled`.
- **Operations of ProLife on devices and licenses** - the binding of a device is read by the owner and a viewing target, changed by the owner only; license files, transfer counters, license transfers and transfer requests, child licenses, split and revoke are refused to a viewing target and to D as a missing object.
- **Orders refer to the own organization** - D cannot make an order for a customer of A, put a device of A into its order, or add a device or software into an order of A; a viewing target cannot put the shared device into an order either.

Each block was written against a defect found while testing sharing and failed before its fix: co-ownership after an edit, received devices hidden by the group visibility of ProLife, lists cached across a revoke, shares surviving the end of a relationship, members without the connection permission seeing nothing, an owner without permissions in its own organization, `<no name>` tabs, the missing `documentSharingEnabled`, device and license operations without any organization check (D could rebind a device of A), orders and products referring to documents of other organizations.

### Current status of folder 12

All assertions pass (whole collection 1731/1731 on 2026-10-21).

## Newman

```powershell
newman run ProLifeApi.postman_collection.json -e ProLifeApi-Dev.postman_environment.json --reporters cli,json --reporter-json-export run-report.json
```

## CI (`Run-CiTests.ps1`)

```powershell
powershell -ExecutionPolicy Bypass -File Run-CiTests.ps1
```

Starts a dedicated, isolated `ProLifeServerTest.exe` (see `Impl\ProLifeServerTest`, database `prolife_test`, HTTP port `17778`, WebSocket port `18778` - all `+10000` from ProLife's own production defaults, same convention Puma uses for `PumaServerPgTest`) so this suite never touches a real `prolife` database or collides with a running production `ProLifeServer`.

`ProLifeServerTest` itself talks to Puma over HTTP (`ProLifeServerTest.acc`'s `PumaHttpPort`), so the script brings it up first, in order:

1. `PumaServerPgTest.exe` (database `puma_test`, HTTP port `17788`) - restored from `puma.backup`.
2. `ProLifeServerTest.exe` (database `prolife_test`, HTTP port `17778`) - restored from `prolife.backup`, then its `PumaServer` FDW foreign-server definition is repointed at `puma_test` (see below) before the server starts.

Teardown stops both servers in reverse order. The Puma checkout is located via the `PUMADIR` environment variable (falling back to a `Puma` sibling of the ProLife checkout) - pass `-PumaRepoRoot` explicitly if your agent lays checkouts out differently.

After teardown the run also fails if any server log (`%TEMP%\{prolife,puma}_{stdout,stderr}_<PID>.log`) has a database error - `ServerLogCheck.ps1`, shared with the DeskTicket and PatToken runners. A server can answer every request correctly while it loses data behind them; the log is the only place that shows it.

### The `PumaServer` FDW foreign server

`prolife_test`'s `Roles`/`Users`/`UserGroups`/`UserSessions` tables are `postgres_fdw` **foreign tables**, all backed by a single foreign server literally named `PumaServer`. As restored from the dev export, that foreign server's `dbname` option is `puma` (the real, non-test database) - on a dev machine that also has a real local `puma` checkout, leaving this uncorrected means any query touching those tables would silently read (and, if the mapping allows, write) the developer's real data instead of `puma_test`. `Run-CiTests.ps1`'s `Repair-ProLifeForeignServers` runs `ALTER SERVER "PumaServer" OPTIONS (SET dbname 'puma_test')` immediately after every `prolife_test` restore to fix this.

## Notification center (`Notification_Center_ProLife.postman_collection.json`)

The notification center seen from ProLife: the inbox commands forwarded to Puma, the catalog the product server
answers itself and the ticket notifications of `CTicketNotificationProducerComp`. Creates its own users in Puma
(`pumaUrl`, default `http://localhost:7788/Puma`) and its own ticket.

- `01 Access` - an anonymous inbox is refused; a client may not send or withdraw through the product server.
- `02 Catalog` - the organization types and the ticket types with their messages, in English and Russian.
- `03 Forwarded inbox` - list, unread count, read (only the own), sync, acknowledgements, the notifications page and
  removal, all through ProLife.
- `04 Ticket notifications` - the assignee is told by the reporter; two comments make one notification with both,
  the writer is not told; a removed assignee loses the assignment, a new assignment is told again; a removed ticket
  withdraws its notifications.
- `05 Organizations` - a member of two organizations: a personal notification is seen in every organization, a
  notification of an organization only while working in it - in the panel, on the notifications page and in the unread
  count, all through ProLife.

ProLife sends the ticket notifications to Puma with the session of the user who made the change; nothing has to be
configured. A product server has no identity of its own yet (ImagingTools/ImtCore#1059).

## Token expiry (`ws/ws-token-expiry.js`)

The last steps of `Run-CiTests.ps1` start Puma again with short sessions (20 s token, 75 s session, through
`Puma/Tests/TenantApiPostman/ServerSettings.ps1` and the settings file of `PumaServerPgTest`, restored afterwards)
and run the suite twice, against ProLife started with its server token (`--mode token`) and without one
(`--mode notoken`, Puma with server tokens disabled). Each run is followed by `ws-session-security.js` of Puma,
checked at Puma and through ProLife. The suite reuses the harness of Puma (`--puma-dir`) and restarts Puma once.

Covered for a local (`Devices`) and a forwarded (`Tenants`) subscription: 401 and code `Unauthorized` for an
expired token; refresh, stop and start with the new token; a Puma restart with an expired token ends the forwarded
subscription as `Unauthorized` (the client refreshes on it) and a refresh restores the delivery; a sign-out at ProLife
closes the session at Puma at once, also for the tokens ProLife keeps; the end of the session ends the subscriptions.
With a server token, ProLife reports its token as valid again within seconds after the Puma restart (ImtCore#1166).

Before the expiry runs, `ws-access-change.js` of Puma checks at Puma and through ProLife that a changed role applies to the next request of a session and is told to it (`OnAccessChanged`); ProLife checks it with `/AccountManagement/View` and `AccountsList`.

With a server token, an established subscription lives on its expired token until its session ends; without one,
nothing confirms an expired token, so the subscriptions end as `Unauthorized` at the next check.

## WebSocket subscriptions (`ws/ws-subscriptions.js`)

Newman does not execute Postman WebSocket requests — it runs HTTP requests only —
so the subscription side cannot live in the collection. It is covered by a Node
runner speaking the same protocol as the client
(`ImtCore/Qml/imtguigql/SubscriptionManager.qml` and `CWebSocketServletComp`):

```
-> {"type":"connection_init"}                                    <- {"type":"connection_ack"}
-> {"id":..,"type":"start","headers":{..},"payload":{"data":Q}}  <- (silence on success)
                                                                 <- {"type":"data","id":..,"payload":{..}}
-> {"id":..,"type":"stop"}                                       <- {"type":"complete","id":..}
                                              refusals arrive as <- {"type":"error","id":..,"payload":[..]}
                                    plus unsolicited keep-alives <- {"type":"ka"}
```

`Run-CiTests.ps1` runs it right after newman against the same three live servers,
writing `junit-report-ws.xml` in the format TeamCity already consumes. Standalone:

```
npm install
node ws/ws-subscriptions.js --http http://localhost:17778/ProLife --ws ws://localhost:18778
```

Options: `--http`, `--ws`, `--env`, `--junit`, `--timeout`, `--grace`, `--su-login`,
`--su-password`, `--product-id`. `--grace` is how long a `start` has to stay unanswered
before it counts as accepted (default 2500 ms) — a successful registration is answered
with silence, so the absence of a refusal is the only acceptance signal on the wire.

### What it covers that the Puma suite cannot

A ProLife client subscribes to the ProLife server, which serves some collections
itself (`Devices`, `Orders`, the catalog) and forwards the rest to Puma (`Users`,
`Groups`, `Roles`, `Tenants`) or to Desk
(`Tickets`). Both halves of that routing decision are exercised here; the Puma
suite only ever sees requests that already arrived. A forwarder that passed the
command on **without** its input arguments, or that decided on the command alone
and claimed the local collections too, would look healthy from a single server.

Every subscription the QML client registers at startup is registered here in the
exact shape the client sends it, so a command list or a forwarding rule that
drifts away from the client is caught. The connection probe
(`PumaWsConnection`) additionally has to report the upstream
link as `Connected` — every forwarded case depends on that link, so a run against
a dead upstream fails instead of passing vacuously.

### Strictness

Every case asserts on the specific outcome, not on the presence of a frame. A
refusal is matched against the reason the server gives, so a case that stops
reaching the check it was written for — a malformed payload, a broken token —
fails instead of passing on whatever error came back. Notifications are matched
on `documentId` and `documentOperation` rather than counted. On top of that,
every inbound frame is audited against a running ledger of what the suite asked
for: an unknown frame type, an error nobody expected, a notification delivered to
an id holding no subscription, or a payload carrying another command's data fails
the final case even though no individual case looks for it. Cases whose
preconditions an earlier failure destroyed report "precondition not met" rather
than asserting against undefined state.

Beyond delivery, the suite pins the protocol behaviour that has broken in the
field: `stop` on a live subscription must answer `complete` **and** end delivery
— on the forwarding path that means the bridge also unbinds upstream, which is
the half that breaks — a repeated `stop` must not desynchronise the session, a
`start` with an empty subscription id must be refused, and an invalid token must
be refused as an authentication failure.

### Which collections have a document service

`ProLifeQmlVoce.arp/ProLifeServerBase.acc` registers exactly **one**
`CollectionDocumentServicePublisher`, with `CollectionId` = `Devices`. That is the
only collection ProLife serves through a document service of its own; `Orders`
and the rest are served by their own collection controllers, which do not publish
document-service notifications.

So the suite asserts `Devices` is accepted locally (this is what tells a correct
forwarder from one that claims every collection and sends it to Puma), and that
`Orders` is **refused** — a document-service subscription for it has nothing to
bind to. Both lists are explicit in `ws/ws-subscriptions.js`
(`localCollections` / `documentServicelessCollections`): adding a publisher for a
collection means moving it between them, rather than a case quietly starting to
pass.

## Coverage

43 ProLife-domain GraphQL fields, one request/test each (see the collection's folder-per-SDL-file structure), plus the `02 Orders` product-lifecycle scenario (11 additional requests covering `OrderUpdate`'s side effects on `Devices`/`SoftwareProducts` - see above) and the `08 Meta Info Propagation` scenario (14 additional requests covering live Account/Order field resolution on `DevicesList`/`SoftwareProductsList`/`OrdersList` - see above). `ChildLicensesList`, `SplitLicense`, `RevokeLicense` are **new coverage** - they aren't exercised by any prior ProLife test suite, so a failure there may be revealing a real gap rather than a suite bug.

IoT device fields (`IotDeviceAdd`/`Update`/`List`/`Item`, `GetIotDeviceRepresentation`, `UpdateIotDeviceFromRepresentation`) were removed from this collection entirely at the user's request - they are out of scope for this suite.

## Current status

504/504 assertions pass.

## Known Limitations

- The multi-role `PagesData` checks depend on the `productid` request header being sent (see "Important - the `productid` request header" under the Multi-role Scenario section above). This is handled automatically by the collection-level pre-request script; if you copy an individual `PagesData` request out of this collection and run it standalone without that header, expect only `Search`/`Tickets` back. That is correct server behaviour, not a bug.
- Two investigation dead-ends worth recording so they aren't re-chased:
  - `GetSettings`/`GetStyleData`/`GetProfile`/`GetProductPermissions` at one point *appeared* entirely unwired ("Unexpected request for command-ID" errors). That was self-inflicted: ad-hoc diagnostic calls using empty `input: {}` where the schema requires specific fields (`GetSettings` needs `userId`, `GetStyleData` needs `schemeId`). The server returns a misleading "Unexpected request for command-ID" for a malformed/incomplete input rather than a proper validation error (a minor cosmetic server wart, not a functional gap). All four work correctly with a complete, schema-valid input, and the collection's own requests already call them correctly.
  - The "only Search/Tickets in `PagesData`" symptom was likewise mis-attributed at one point to a server permission-propagation bug. It was purely the missing `productid` header described above - a test defect, now fixed.
- The one *real* collection bug found during that investigation: the `ProductPermissions` request used a GraphQL field name (`ProductPermissions`) that does not exist in the live schema - the real field is `GetProductPermissions` (see `Sdl\imtauth\1.0\Permissions.sdl`). Fixed by renaming the request (and its query field + test-script references + description) throughout.
- `DecryptLicenseFile` has no GraphQL-exposed way to obtain a real decryption key, so its test only asserts a well-formed response, not a full round-trip.
- `TransferLicenses`, `RequestTransferLicenses`, `SplitLicense`, `RevokeLicense` assert well-formed payloads (data object OR a graceful `errors[]`) rather than requiring success, since their success depends on license-tree/hardware/transfer-count state that a clean bootstrap can't fully control - confirmed via raw response inspection that the errors returned (transfer limit reached, non-multiple license, no parent license) are genuine business-rule rejections, not malformed requests.
- `CreateLicenseFile`/`ResetTransferCounter` require `DPS_FINISHED` device status, a non-empty MAC address, and a real device-binding entry with non-empty `softwareIds` (see `CDeviceControllerComp.cpp`). The collection now creates a real software-product binding (`UpdateDeviceBinding` with `softwareIds: ["{{deviceBoundSoftwareProductId}}"]`) and runs these requests *before* `TransferLicenses` (which deliberately flips status to `DPS_DEFECTED` as a side effect - see `CDeviceControllerComp.cpp:451`), rather than after.
- `deviceType`/`productId`/`licenseUuid`/`deviceConfigurationId` values are pinned to specific pre-existing catalog records (see Environment Variables above) - `Run-CiTests.ps1` now restores `prolife_test` from a real export specifically so these exist; if you point `-ProLifeBackupPath` at a different/empty database, adjust the environment variables to match real records there instead. `licenseName` on `DeviceDataInput` is a misleadingly-named required field that actually maps to `ConfigurationType` server-side (`CDeviceCollectionControllerComp.cpp:696-708`) - it must be a real configuration-type UUID, not an empty string.
- GraphQL error shape: as with Puma/DeskTicketApiPostman, HTTP status can be 200 even when a GraphQL-level error occurs; tests check `errors[]`/payload status fields rather than relying on HTTP status alone.
- `AccountItem`/`OrderItem`/`DeviceItem`/`SoftwareProductItem` (the collectionSchema `get` operations) return flat fields directly (no `item { ... }` wrapper) on the live server, despite the collection's own former description claiming otherwise based on a legacy collection - confirmed against the live `.sdl` (`AddedNotificationPayload`/`UpdatedNotificationPayload` in `Sdl\imtbase\1.0\ImtCollection.sdl` only have `id`, no wrapper field either). Fixed throughout.
- `SetSettings`'s `settings` argument format (serialized `ParamsSet` string) isn't confirmed from any mined example - the test only checks for a well-formed response.
