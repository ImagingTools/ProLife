# Connecting Claude to ProLife (MCP)

ProLife has an MCP endpoint (Model Context Protocol). With it an AI client of the customer, e.g. Claude Code or
Claude Desktop, uses the actions of the ProLife assistant: read customers, orders, devices and licenses, look
things up in the knowledge base, and import data from other systems (`prolife.importData`, see
[Knowledge/Import.md](Knowledge/Import.md)). The general description is `Docs/Assistant/Mcp.md` in ImtCore.

The client acts with the rights of the user whose token it uses, in the organization of the token. Every change
is shown as a preview first and applied only after a second call; the client is told to ask the user in between.

## Setting it up

### 1. Allow MCP for the organization

The permission `/Administration/Assistant/UseMcp` ("Use the MCP Endpoint") is not in the default permission
scope of the organizations.

1. The system administrator adds it to the permission scope of the organization.
2. The administrator of the organization gives it to a role of the users who may connect a client.

### 2. Create an access token

The user opens his profile → **Access tokens** → **New Token** and copies the token (`imt_pat_...`). It is shown
only once. The token can be revoked on the same page at any time; a revoked token stops working immediately.

### 3. Connect the client

Endpoint: `https://<server>/ProLife/mcp`

**Claude Code:**

```
claude mcp add --transport http prolife https://<server>/ProLife/mcp --header "Authorization: Bearer <token>"
```

**Claude Desktop** (through the bridge `mcp-remote`, needs Node.js): add to `claude_desktop_config.json`

```json
{
	"mcpServers": {
		"prolife": {
			"command": "npx",
			"args": ["mcp-remote", "https://<server>/ProLife/mcp", "--header", "Authorization:${PROLIFE_AUTH}"],
			"env": {
				"PROLIFE_AUTH": "Bearer <token>"
			}
		}
	}
}
```

Other clients that support MCP over Streamable HTTP work the same way: URL plus the header
`Authorization: Bearer <token>`.

## Importing data

Give Claude the export of the other system and ask it to import it, e.g. "Import the customers and devices of
this SAP export into ProLife". Claude reads the data, proposes the mapping, and calls the import in batches of at
most 300 records. Each batch shows a preview: new and updated records, placeholders for the catalog, notes. After
your confirmation the batch is applied as one document action, which can be rolled back ("undo the last import").

Records are matched by Customer-ID, serial number and license number, so a batch can be repeated without creating
duplicates.

## Limits

- One request at most 2 MiB, 120 requests per minute and user.
- Browser requests (with an `Origin` header) are refused unless the server allows the origin.
- No OAuth yet: connectors of claude.ai cannot be used; the token is entered in the client configuration.
- The audit log records who called which action and the outcome, never the transferred data or the token.
