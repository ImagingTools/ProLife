# AI assistant in ProLife

ProLife has the AI assistant of ImtCore (issue ImagingTools/ImtCore#1206). The general documentation is
`Docs/Assistant/README.md` in ImtCore; this page describes the integration into ProLife. Puma is the template
(`Docs/Assistant.md` in Puma).

## For the administrators of an organization

The assistant is configured per organization on the page **Administration → Assistant** of ProLife:

1. Enable the assistant, choose the model provider and the model, and enter the API key of the provider.
2. Save. The members of the organization see the button of the assistant in the top panel of ProLife.

The configuration belongs to ProLife: an organization that also uses the assistant in other products configures
it there separately. The API key is stored protected and never shown again; leave the field empty to keep it, or
remove it.

The assistant can do only what the user may do: it uses the same GraphQL commands as the client, with the
rights of the user, in the organization the user works in. It knows ProLife from its knowledge base and from the
descriptions of the API.

What the assistant may use in ProLife:

- read customers, suppliers and manufacturers, orders, devices and their binding, issued licenses and their
  parts, the catalog (products, features, hardware models, configurations, components) and the statistics of
  the workspace; read users, groups and roles;
- change customers, orders, devices and issued licenses (`AccountUpdate`, `OrderUpdate`, `DeviceUpdate`,
  `SoftwareProductUpdate`).

Changes are proposed as a plan: the plan shows every change with the data it sends, the user confirms or
rejects the whole plan. The steps run in order and stop at the first failure; applied steps are not undone
automatically. The server checks the permission of every changed field, so a plan that changes a field the user
may not change is refused ("No permission to change: ...").

Apart from the data import (below), the assistant does not create or remove documents, bind or unbind licenses,
create license files, transfer licenses, split or revoke licenses, or share documents: these stay in the client.

**Importing data from another system:** the action `prolife.importData` imports customers, devices and licenses
from an ERP, a CRM or a spreadsheet in batches of at most 300 records. The assistant maps the source data to its
fields; records are matched by Customer-ID, serial number and license number, so nothing is duplicated. Devices
and licenses get their customer through an import order per customer (`IMP-<SOURCE>-<Customer-ID>`); unknown
models and software products are created as "[Imported] <name>" placeholders in the catalog. Each batch is one
document action and can be rolled back. Details: [Knowledge/Import.md](Knowledge/Import.md).

**MCP:** customers can connect their own AI client (Claude Code, Claude Desktop) to ProLife and use the same
actions, e.g. for the import, with a personal access token and the permission `/Administration/Assistant/UseMcp`.
Setup: [Mcp.md](Mcp.md).

**Undoing a change:** every confirmed change is recorded as a document action. Ask the assistant to undo it
("undo the last change", "roll back the change of order PO-1"); it shows what will be restored and applies the
rollback after confirmation. The rollback also covers the devices and licenses the change wrote on the way
(e.g. linked to an order by its product list). A document action is not rolled back if one of its documents was
changed again afterwards, or if it wrote data without a record. Rolling back restores the former revision and needs `Revisions/Restore` of the area
(e.g. `/OrderManagement/Revisions/Restore`). Every user can roll back the own document actions;
`/Administration/Assistant/RollbackAny` allows it for the document actions of others. Document actions are
kept 90 days.

Permissions (below `/Administration/Assistant`): `ViewPage` opens the page, `View` reads the configuration
(without the key), `Edit` changes it, `RollbackAny` rolls back the changes of other users. New organizations
have them in their permission scope; for an existing organization the system administrator adds them to its
scope. `UseMcp` allows connecting an external AI client; it is never in the default scope.

## For the operator of the server

| Where | What |
|---|---|
| `Partitura/ProLifeQmlVoce.arp/ProLifeServerBase.acc` | Element `Assistant` (`ImtAssistVoce/TenantAssistant`); its GraphQL handlers `Assistant/AssistantController` and `Assistant/ConfigurationController` are in `ExternRequestHandlers` of `ProLifeHandlers`; the actions use `ProLifeHandlers` with the context of the user. Element `AssistantSecretProtector` protects the API keys |
| `ProLifeServerBase.acc` | `AssistantConfigurationRepository` (`ImtAssistVoce/AssistantConfigurationSqlRepository`): table `AssistantConfigurations`, created automatically |
| `ProLifeServerBase.acc` | `DocumentActionJournal` (`ImtDatabasePck/DocumentActionJournal` with `PostgresXPathExtractor`): tables `DocumentActions` and `DocumentActionEntries`, created with the first document action |
| `Assistant`: `RollbackCollections`, `RollbackDelegates`, `RollbackEditPermissions`, `RollbackRemovePermissions` | The repositories of accounts, orders, devices and licenses and of the catalog (products, license definitions, hardware configurations, for the placeholders of the import) with their document delegates; restoring needs `Revisions/Restore`, removing a created document `Edit/Remove` of the area |
| `ProLifeServerBase.acc`: element `ImportDataAction` (`ProLifeGqlPck/ImportDataAction`, `Include/prolifegql/CImportDataActionComp`) | The action `prolife.importData`, in `ProductActions` of `Assistant`; it writes through `ProLifeHandlers` into the `DocumentActionJournal`. Attribute `OrderDescription` (default "Import from %1") |
| `Assistant`: `McpContextCreator`, `ApplicationInfo`; `ExternalHttpRequestHandlers` of `ProLifeHandlers` (exported from `ApplicationHandlers`) | The MCP endpoint `ProLife/mcp` (`Assistant/McpServlet`); tokens are checked by `AuthorizableServerFramework/AuthenticationManager` |
| `Partitura/ProLifeQmlVoce.arp/ProLifeHandlers.acc` | Element `GqlRequestHandler`: one GraphQL handler for all commands of ProLife (the external handlers and the pages), exported as `imtgql::IGqlRequestHandler` for the actions of the assistant |
| `Impl/ProLifeServer/ProLifeFeatures.h` | Permissions `/Administration/Assistant/{ViewPage,View,Edit,RollbackAny,UseMcp}` |
| `Tests/AssistantImportTest` | Tests of the import against a fake of the GraphQL API of ProLife |
| `Qml/Include/prolifeqml/ProLifeMain.qml` | `AssistantCenter.controller` |
| `Impl/ProLifeServer/ProLifeServer.qrc`, `Impl/ProLifeServerTest/ProLifeServerTest.qrc` | Knowledge (`:/AssistantKnowledge/ProLife`: `Docs/Knowledge/*.md` and this page) and the SDL files of ProLife (`:/AssistantApi/prolife`); with the knowledge and the schemas of ImtCore (`:/AssistantKnowledge/ImtCore`, `:/AssistantApi`) |
| `Assistant`: `AllowedQueries`, `AllowedMutations` | What the assistant may call. Extend the lists to give it more functions; commands of authentication and secret fields stay closed |

Policy of the server, attributes of `Assistant` (defaults of ImtCore):

- `AllowedPresets`: the providers the organizations may choose. Default: all providers with a fixed public
  endpoint.
- `AllowCustomEndpoints` (default off): allows an organization to enter its own endpoint, for example a
  self-hosted model server. The server then sends requests to an address chosen by the organization; enable it
  only if the network of the server is restricted.
- `AllowServerCredentials` (default off): organizations without own key use the key of the server from the
  environment variable `IMT_ASSISTANT_API_KEY`.
- `Enabled` (default on): switches the assistant off for all organizations.

**Protection of the API keys:** `AssistantSecretProtector` is `ImtCryptPck/SystemSecretProtector`. On Windows it
encrypts with the data protection API of the server account. On Linux it stores the key as is, so the database
must be protected like the other secrets of the server.

The server log masks `password` and `apiKey` values (`Impl/ProLifeServer/SensitiveLogMasking.h`).

## Keeping the knowledge current

The production servers have no access to GitHub or the internet: the assistant knows only what is compiled into
the server. The knowledge therefore lives in the repository and is kept current by
`.github/workflows/assistant-knowledge.yml`:

1. After every merged pull request, Claude reads the change (instructions:
   `.github/assistant-knowledge/prompt.md`). If the assistant must know about it, Claude updates
   `Docs/Knowledge` and opens a pull request **Assistant knowledge: update for #N** with a summary and
   suggestions (e.g. commands for `AllowedQueries`). If nothing matters, no pull request is opened.
2. A person reviews and merges it; the next build of the servers compiles the new texts in.
3. On every pull request the workflow checks that all knowledge and SDL files are in the resources of the servers
   (`.github/assistant-knowledge/update_qrc.py --check`). After adding a file to `Docs/Knowledge` or
   `Sdl/prolife/1.0`, run `python3 .github/assistant-knowledge/update_qrc.py`.

Set up once: the secret `ANTHROPIC_API_KEY` and, in the settings of the repository, "Allow GitHub Actions to
create and approve pull requests". A run can also be started by hand for a merged pull request (Actions →
Assistant knowledge → Run workflow).
