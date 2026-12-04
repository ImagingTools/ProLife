// Builds the folder "17 Contract Document Shares - Documents Shared Under Several Contracts":
// run "node tools/contract-shares-folder.js" after editing it.
//
// A is linked with B by two contracts K1 and K2 allowing to share documents, with C by K3 allowing it and with D by K4
// not allowing it. A shares its accounts A1..A4 under several contracts at once, also with the same organization:
// the sharing dialog reads whom and under which contracts in one request (GetDocumentShareTargets), and ShareDocuments
// makes all the shares of the pairs "organization + contract" or none. Then the receiver sees the document once with the
// highest level, a revoked share drops it to the remaining one, a replacing contract K5 takes the place of K1 in the
// offer while the shares under K1 stay in force, and the end of K3 takes the documents from C.
const fs = require('fs');
const path = require('path');

const collectionPath = path.join(__dirname, '..', 'ProLifeApi.postman_collection.json');
const FOLDER = '17 Contract Document Shares - Documents Shared Under Several Contracts';
const ORGS = ['A', 'B', 'C', 'D'];
const PASSWORD = 'ShareApi_2026!';
// The related organizations are cached by the share manager for 10 s; without a server token nothing drops them sooner
const CACHE_WAIT = 'setTimeout(() => {}, 11000); // the related organizations may be cached for 10 s';

const PRELUDE = [
	'(function () {',
	'  const json = pm.response.json();',
	'  const data = json.data || {};',
	'  const errors = json.errors || [];',
	'  function payload(name) { return data[name]; }',
	'  function refused(name) { const p = data[name]; return errors.length > 0 || !p || !!p.errorMessage || p.success === false || p.ok === false; }',
	'  function ok(name) { const p = data[name]; return errors.length === 0 && !!p && !p.errorMessage && p.success !== false && p.ok !== false; }',
	'  const env = (key) => pm.environment.get(key);',
	"  const letters = { [env('csTA')]: 'A', [env('csTB')]: 'B', [env('csTC')]: 'C', [env('csTD')]: 'D' };",
	"  const contracts = { [env('csK1')]: 'K1', [env('csK2')]: 'K2', [env('csK3')]: 'K3', [env('csK4')]: 'K4', [env('csK5')]: 'K5' };",
	"  const accounts = { [env('csAccA1')]: 'A1', [env('csAccA2')]: 'A2', [env('csAccA3')]: 'A3', [env('csAccA4')]: 'A4', [env('csAccB1')]: 'B1' };",
	"  const contractOf = (id) => contracts[id] || id;",
	// The pairs of GetDocumentShareTargets: "B/K1" -> the target, with the contract it came in
	"  function pairs() { const result = {}; (((payload('GetDocumentShareTargets') || {}).contracts) || []).forEach((c) => (c.targets || []).forEach((t) => { result[(letters[t.tenantId] || t.tenantId) + '/' + contractOf(c.contractId)] = Object.assign({ contract: c }, t); })); return result; }"
];

const UNSAFE_JS_CHAR_MAP = {
	'<': '\\u003C',
	'>': '\\u003E',
	'/': '\\u002F',
	'\\': '\\\\',
	'\b': '\\b',
	'\f': '\\f',
	'\n': '\\n',
	'\r': '\\r',
	'\t': '\\t',
	'\0': '\\0',
	'\u2028': '\\u2028',
	'\u2029': '\\u2029'
};

function escapeUnsafeChars(str) {
	return str.replace(/[<>\/\\\b\f\n\r\t\0\u2028\u2029]/g, (ch) => UNSAFE_JS_CHAR_MAP[ch]);
}

const js = (value) => escapeUnsafeChars(JSON.stringify(value));

function item(name, query, token, tests, prerequest){
	const event = [];
	if (prerequest){
		event.push({ listen: 'prerequest', script: { type: 'text/javascript', exec: prerequest } });
	}
	event.push({ listen: 'test', script: { type: 'text/javascript', exec: PRELUDE.concat(tests.map((t) => '  ' + t), ['})();']) } });

	const request = {
		method: 'POST',
		header: [],
		body: { mode: 'graphql', graphql: { query, variables: '' } },
		url: '{{baseUrl}}/graphql',
		auth: token
			? { type: 'apikey', apikey: [{ key: 'key', value: 'x-authentication-token', type: 'string' }, { key: 'value', value: '{{' + token + '}}', type: 'string' }, { key: 'in', value: 'header', type: 'string' }] }
			: { type: 'noauth' }
	};

	return { name: 'CS: ' + name, event, request, response: [] };
}

const accepted = (command, label) => `pm.test(${js(label)}, () => pm.expect(ok('${command}'), JSON.stringify(json)).to.eql(true));`;
const refusedFor = (command, reason) => [
	`const reason = errors.map((e) => e.message || '').concat(payload('${command}') && payload('${command}').errorMessage ? [payload('${command}').errorMessage] : []).join(' | ');`,
	`pm.test(${js('Refused: ' + reason)}, () => { pm.expect(refused('${command}'), JSON.stringify(json)).to.eql(true); pm.expect(reason).to.match(new RegExp(${js(reason)})); });`
];

const ids = (list) => '[' + list.map((v) => `"{{${v}}}"`).join(', ') + ']';

// ---------------------------------------------------------------- the organizations

function organization(L){
	return [
		item(`UserAdd owner of ${L}`,
			`mutation UserAdd { UserAdd(input: { typeId: "User", productId: "{{productId}}", id: "{{csO${L}Id}}", item: { id: "{{csO${L}Id}}", productId: "{{productId}}", name: "Shares Owner ${L}", username: "cs_o${L.toLowerCase()}_{{csRun}}", password: "${PASSWORD}", email: "cs_o${L.toLowerCase()}_{{csRun}}@prolifeapi.test", groups: [], roles: [], permissions: [], systemInfos: [] } }) { id } }`,
			'csSu', [accepted('UserAdd', 'Owner created')], [`pm.environment.set('csO${L}Id', pm.variables.replaceIn('{{$guid}}'));`]),
		item(`CreateTenant ${L}`,
			`mutation CreateTenant { CreateTenant(input: { name: "Shares Org ${L} {{csRun}}", ownerId: "{{csO${L}Id}}" }) { tenantId errorMessage } }`,
			'csSu', [accepted('CreateTenant', 'Organization created'), `pm.environment.set('csT${L}', payload('CreateTenant').tenantId);`]),
		item(`The creator gives ${L} the whole product`,
			`mutation UpdateTenant { UpdateTenant(input: { tenantId: "{{csT${L}}}", name: "Shares Org ${L} {{csRun}}", tenantPermissions: {{csScope}} }) { success errorMessage } }`,
			'csSu', [accepted('UpdateTenant', 'The scope is the whole product')]),
		item(`Auth owner of ${L}`,
			`query Authorization { Authorization(input: { login: "cs_o${L.toLowerCase()}_{{csRun}}", password: "${PASSWORD}", productId: "{{productId}}" }) { token userId } }`,
			null, [`pm.test('Authorized', () => pm.expect(payload('Authorization') && payload('Authorization').token, JSON.stringify(json)).to.be.a('string').and.not.empty);`,
				`pm.environment.set('csLogin', payload('Authorization').token);`]),
		item(`SelectTenant ${L} as its owner`,
			`mutation SelectTenant { SelectTenant(input: { tenantId: "{{csT${L}}}" }) { ok errorMessage userSession { accessToken } } }`,
			'csLogin', [accepted('SelectTenant', 'The owner works in its organization'), `pm.environment.set('csO${L}Token', payload('SelectTenant').userSession.accessToken);`])
	];
}

function account(L, key){
	return item(`AccountAdd ${key}`,
		`mutation AccountAdd { AccountAdd(input: { typeId: "Account", id: "{{csAcc${key}}}", item: { id: "{{csAcc${key}}}", name: "Shared account ${key} {{csRun}}", customerId: "CS-${key}-{{csRun}}", description: "", email: "cs${key.toLowerCase()}@prolifeapi.test", companyName: "", country: "", city: "", postalCode: "", street: "", groups: [] } }) { id } }`,
		`csO${L}Token`, [accepted('AccountAdd', 'Account created')], [`pm.environment.set('csAcc${key}', pm.variables.replaceIn('{{$guid}}'));`]);
}

function connect(from, to){
	return [
		item(`Connection code of ${to} for ${from}`,
			`query GetConnectionCode { GetConnectionCode(input: { tenantId: "{{csT${to}}}" }) { connectionCode { connectionCode } errorMessage } }`,
			`csO${to}Token`, [accepted('GetConnectionCode', 'Code read'), `pm.environment.set('csCode', payload('GetConnectionCode').connectionCode.connectionCode);`]),
		item(`${from} asks ${to} for a connection`,
			`mutation CreateConnectionRequest { CreateConnectionRequest(input: { sourceTenantId: "{{csT${from}}}", connectionCode: "{{csCode}}", message: "Shares" }) { requestId errorMessage } }`,
			`csO${from}Token`, [accepted('CreateConnectionRequest', 'Asked'), `pm.environment.set('csRequest', payload('CreateConnectionRequest').requestId);`]),
		item(`${to} approves ${from}`,
			`mutation ApproveConnectionRequest { ApproveConnectionRequest(input: { requestId: "{{csRequest}}", tenantId: "{{csT${to}}}" }) { connectionId errorMessage } }`,
			`csO${to}Token`, [accepted('ApproveConnectionRequest', 'Connected')])
	];
}

// ---------------------------------------------------------------- the contracts

const COMMAND = '{ success contractId revision errorMessage }';

// A concluded contract of A and the partner; its id, number and name are kept as csK<n>, csK<n>Number, csK<n>Name
function contract(K, partner, isSharingAllowed, references){
	const draft = `{ name: "Shares ${K} {{csRun}}", typeId: "Services", parties: [{ tenantId: "{{csTA}}", roleId: "Customer" }, { tenantId: "{{csT${partner}}}", roleId: "ServiceProvider" }],`
		+ ` links: [{ tenantAId: "{{csTA}}", tenantBId: "{{csT${partner}}}", roleAId: "Customer", roleBId: "ServiceProvider", isSharingAllowed: ${isSharingAllowed} }]`
		+ (references ? `, references: [${references.map((r) => `{ contractId: "{{cs${r}}}", referenceType: Supersedes }`).join(', ')}]` : '') + ' }';

	return [
		item(`A drafts ${K} with ${partner}${isSharingAllowed ? '' : ', sharing not allowed'}${references ? ', replacing ' + references.join(', ') : ''}`,
			`mutation CreateContract { CreateContract(input: { tenantId: "{{csTA}}", draft: ${draft} }) ${COMMAND} }`,
			'csOAToken', [accepted('CreateContract', 'Drafted'), `pm.environment.set('cs${K}', payload('CreateContract').contractId);`, `pm.environment.set('cs${K}Rev', payload('CreateContract').revision);`]),
		item(`A sends ${K}`,
			`mutation SubmitContract { SubmitContract(input: { tenantId: "{{csTA}}", contractId: "{{cs${K}}}", revision: {{cs${K}Rev}} }) ${COMMAND} }`,
			'csOAToken', [accepted('SubmitContract', 'Sent')]),
		item(`${partner} signs ${K}`,
			`mutation SignContract { SignContract(input: { tenantId: "{{csT${partner}}}", contractId: "{{cs${K}}}", revision: {{cs${K}Rev}} }) ${COMMAND} }`,
			`csO${partner}Token`, [accepted('SignContract', 'Signed')]),
		item(`A signs ${K}`,
			`mutation SignContract { SignContract(input: { tenantId: "{{csTA}}", contractId: "{{cs${K}}}", revision: {{cs${K}Rev}} }) ${COMMAND} }`,
			'csOAToken', [accepted('SignContract', 'Signed')]),
		item(`${K} is in force`,
			`query GetContract { GetContract(input: { tenantId: "{{csTA}}", contractId: "{{cs${K}}}" }) { contract { state number name } errorMessage } }`,
			'csOAToken', [
				"const contract = (payload('GetContract') || {}).contract || {};",
				"pm.test('Active', () => pm.expect(contract.state, JSON.stringify(json)).to.eql('Active'));",
				`pm.environment.set('cs${K}Number', contract.number || '');`,
				`pm.environment.set('cs${K}Name', contract.name || '');`])
	];
}

// ---------------------------------------------------------------- the requests of the dialog and of the shares

const TARGETS_FIELDS = '{ contracts { contractId number name targets { tenantId tenantName sharedCount shareId accessLevel } } errorMessage }';

function targets(objects, token){
	return `query GetDocumentShareTargets { GetDocumentShareTargets(input: { collectionId: "Accounts", objectIds: ${ids(objects)} }) ${TARGETS_FIELDS} }`;
}

// expected: { "B/K1": { sharedCount, shareId (environment key or null), accessLevel } }; the pairs offered are exactly its keys
function offered(label, objects, expected){
	const tests = [
		accepted('GetDocumentShareTargets', 'Read'),
		`pm.test(${js('Offered exactly: ' + Object.keys(expected).sort().join(', '))}, () => pm.expect(Object.keys(pairs()).sort(), JSON.stringify(json)).to.eql(${js(Object.keys(expected).sort())}));`
	];
	for (const key of Object.keys(expected)){
		const target = expected[key];
		tests.push(`pm.test(${js(key + ': ' + target.sharedCount + ' shared')}, () => pm.expect((pairs()[${js(key)}] || {}).sharedCount, JSON.stringify(json)).to.eql(${target.sharedCount}));`);
		if (target.shareId){
			tests.push(`pm.test(${js(key + ': the share ' + target.shareId + ', ' + target.accessLevel)}, () => { const t = pairs()[${js(key)}] || {}; pm.expect(t.shareId, JSON.stringify(json)).to.eql(env(${js(target.shareId)})); pm.expect(t.accessLevel).to.eql(${js(target.accessLevel)}); });`);
		}
		else{
			tests.push(`pm.test(${js(key + ': no share of a single document')}, () => pm.expect((pairs()[${js(key)}] || {}).shareId || '', JSON.stringify(json)).to.eql(''));`);
		}
	}

	return item(label, targets(objects), 'csOAToken', tests);
}

// pairs: [[letter, contract]]
function share(label, objects, pairs, accessLevel, tests, contractId){
	const tenants = '[' + pairs.map((p) => `"{{csT${p[0]}}}"`).join(', ') + ']';
	const contractIds = pairs.length > 0 && pairs[0][1] ? ', targetContractIds: [' + pairs.map((p) => `"{{cs${p[1]}}}"`).join(', ') + ']' : '';
	const single = contractId ? `, contractId: "{{cs${contractId}}}"` : '';

	return item(label,
		`mutation ShareDocuments { ShareDocuments(input: { collectionId: "Accounts", objectIds: ${ids(objects)}, targetTenantIds: ${tenants}${contractIds}${single}, accessLevel: "${accessLevel}" }) { shareIds errorMessage } }`,
		'csOAToken', tests);
}

// The shares of the request, in the order of the documents and of the pairs, are kept as the given environment keys
function sharedAs(keys){
	return [
		accepted('ShareDocuments', 'Shared'),
		"const shareIds = (payload('ShareDocuments') || {}).shareIds || [];",
		`pm.test(${js(keys.length + ' shares')}, () => pm.expect(shareIds.length, JSON.stringify(json)).to.eql(${keys.length}));`,
		...keys.map((key, index) => `pm.environment.set(${js(key)}, shareIds[${index}]);`)
	];
}

function documentShares(label, object, tests){
	return item(label,
		`query GetDocumentShares { GetDocumentShares(input: { collectionId: "Accounts", objectId: "{{csAcc${object}}}" }) { shares { id targetTenantId contractId accessLevel isEffective } } }`,
		'csOAToken', ["const shares = ((payload('GetDocumentShares') || {}).shares) || [];", ...tests]);
}

function accountsOf(L, expected, absent, prerequest){
	return item(`${L} lists the accounts it received`,
		'query AccountsList { AccountsList(input: { viewParams: { count: 500, offset: 0 } }) { items { id } } }',
		`csO${L}Token`, [
			"const read = (((payload('AccountsList') || {}).items) || []).map((i) => accounts[i.id]).filter((k) => !!k);",
			"pm.test('Read', () => pm.expect(errors, JSON.stringify(json)).to.have.length(0));",
			...expected.map((key) => `pm.test(${js(key + ' once')}, () => pm.expect(read.filter((k) => k === ${js(key)}).length, JSON.stringify(json)).to.eql(1));`),
			...absent.map((key) => `pm.test(${js('No ' + key)}, () => pm.expect(read, JSON.stringify(json)).to.not.include(${js(key)}));`)
		], prerequest);
}

function accessOf(L, object, level, prerequest){
	// The row of the list tells the receiver the highest level its shares give
	return item(`${L} has ${level} access to ${object}`,
		'query AccountsList { AccountsList(input: { viewParams: { count: 500, offset: 0 } }) { items { id sharingAccess } } }',
		`csO${L}Token`, [`pm.test(${js(level)}, () => pm.expect(((((payload('AccountsList') || {}).items) || []).find((i) => i.id === env(${js('csAcc' + object)})) || {}).sharingAccess, JSON.stringify(json)).to.eql(${js(level)}));`], prerequest);
}

function incomingOf(L, K, expected){
	return item(`${L} lists what it received under ${K}`,
		`query GetOrganizationDocumentShares { GetOrganizationDocumentShares(input: { direction: "Incoming", contractId: "{{cs${K}}}" }) { shares { objectId contractId } } }`,
		`csO${L}Token`, [
			"const shares = ((payload('GetOrganizationDocumentShares') || {}).shares) || [];",
			`pm.test(${js('Only the shares of ' + K)}, () => shares.forEach((s) => pm.expect(contractOf(s.contractId), JSON.stringify(json)).to.eql(${js(K)})));`,
			`pm.test(${js('The documents ' + expected.join(', '))}, () => pm.expect(shares.map((s) => accounts[s.objectId]).filter((k) => !!k).sort(), JSON.stringify(json)).to.eql(${js(expected.slice().sort())}));`]);
}

// The organizations A may share with and the contracts it may share under, as Puma tells the product
function relatedOfA(label, expected, sharingIdsOfB, prerequest){
	return item(label,
		'query GetRelatedTenants { GetRelatedTenants(input: { tenantId: "{{csTA}}" }) { relatedTenants { tenantId sharingContractIds sharingContracts { contractId number name } } errorMessage } }',
		'csOAToken', [
			accepted('GetRelatedTenants', 'Read'),
			"const related = {}; (((payload('GetRelatedTenants') || {}).relatedTenants) || []).forEach((t) => { related[letters[t.tenantId] || t.tenantId] = t; });",
			...Object.keys(expected).map((L) => `pm.test(${js(L + ' shares under ' + (expected[L].join(', ') || 'no contract'))}, () => pm.expect(((related[${js(L)}] || {}).sharingContracts || []).map((c) => contractOf(c.contractId)).sort(), JSON.stringify(json)).to.eql(${js(expected[L].slice().sort())}));`),
			...Object.keys(expected).flatMap((L) => expected[L].map((K) => `pm.test(${js(K + ' has its number and name')}, () => { const c = ((related[${js(L)}] || {}).sharingContracts || []).find((x) => contractOf(x.contractId) === ${js(K)}) || {}; pm.expect(c.number || '', JSON.stringify(json)).to.eql(env(${js('cs' + K + 'Number')})); pm.expect(c.name).to.eql(env(${js('cs' + K + 'Name')})); });`)),
			...(sharingIdsOfB ? [`pm.test(${js('The shares of B stay under ' + sharingIdsOfB.join(', '))}, () => pm.expect(((related.B || {}).sharingContractIds || []).map(contractOf).sort(), JSON.stringify(json)).to.eql(${js(sharingIdsOfB.slice().sort())}));`] : [])
		], prerequest);
}

// ---------------------------------------------------------------- the folder

const items = [
	item('Auth SU and start the run',
		'query Authorization { Authorization(input: { login: "{{suLogin}}", password: "{{suPassword}}", productId: "{{productId}}" }) { token userId } }',
		null, [`pm.test('SU authorized', () => pm.expect(payload('Authorization') && payload('Authorization').token, JSON.stringify(json)).to.be.a('string').and.not.empty);`,
			"pm.environment.set('csSu', payload('Authorization').token);"],
		["pm.environment.set('csRun', Date.now().toString(36));", "pm.environment.set('csK5', '');"]),
	item('The product permissions for the scopes of the organizations',
		'query GetProductPermissions { GetProductPermissions(input: { productId: "{{productId}}" }) { groups { entries { permissionId } } errorMessage } }',
		'csSu', [
			"const ids = []; (((payload('GetProductPermissions') || {}).groups) || []).forEach((g) => (g.entries || []).forEach((e) => ids.push(e.permissionId)));",
			"pm.test('The product declares the sharing of the accounts', () => pm.expect(ids, JSON.stringify(json)).to.include('/AccountManagement/Share'));",
			"pm.environment.set('csScope', JSON.stringify(ids));"]),
	...ORGS.flatMap(organization),
	account('A', 'A1'), account('A', 'A2'), account('A', 'A3'), account('A', 'A4'), account('B', 'B1'),
	...connect('B', 'A'), ...connect('C', 'A'), ...connect('D', 'A'),
	...contract('K1', 'B', true), ...contract('K2', 'B', true), ...contract('K3', 'C', true), ...contract('K4', 'D', false),

	// What Puma tells about the contracts to share under
	relatedOfA('A shares with B under K1 and K2, with C under K3, with D under none', { B: ['K1', 'K2'], C: ['K3'], D: [] }),

	// I. The request of the dialog
	offered('Nothing shared yet: one document', ['csAccA1'], {
		'B/K1': { sharedCount: 0 }, 'B/K2': { sharedCount: 0 }, 'C/K3': { sharedCount: 0 } }),
	item('The contracts come with their numbers and names', targets(['csAccA1']), 'csOAToken', [
		...['K1', 'K2', 'K3'].map((K) => `pm.test(${js(K)}, () => { const c = (((payload('GetDocumentShareTargets') || {}).contracts) || []).find((x) => contractOf(x.contractId) === ${js(K)}) || {}; pm.expect(c.number || '', JSON.stringify(json)).to.eql(env(${js('cs' + K + 'Number')})); pm.expect(c.name).to.eql(env(${js('cs' + K + 'Name')})); });`),
		"pm.test('The contract not allowing to share is not offered', () => pm.expect((((payload('GetDocumentShareTargets') || {}).contracts) || []).map((c) => contractOf(c.contractId)), JSON.stringify(json)).to.not.include('K4'));"]),
	offered('Nothing shared yet: two documents', ['csAccA1', 'csAccA2'], {
		'B/K1': { sharedCount: 0 }, 'B/K2': { sharedCount: 0 }, 'C/K3': { sharedCount: 0 } }),
	item('B cannot read the targets of a document of A', targets(['csAccA1']), 'csOBToken', refusedFor('GetDocumentShareTargets', 'Only documents of the own organization')),
	item('A cannot read the targets of a document of B among its own', targets(['csAccA1', 'csAccB1']), 'csOAToken', refusedFor('GetDocumentShareTargets', 'Only documents of the own organization')),
	item('A cannot read the targets of no document', 'query GetDocumentShareTargets { GetDocumentShareTargets(input: { collectionId: "Accounts", objectIds: [] }) ' + TARGETS_FIELDS + ' }',
		'csOAToken', refusedFor('GetDocumentShareTargets', 'Only documents of the own organization')),
	item('The superuser outside an organization cannot read the targets', targets(['csAccA1']), 'csSu', refusedFor('GetDocumentShareTargets', 'within an organization|Invalid permissions')),
	item('Nobody signed in cannot read the targets', targets(['csAccA1']), null, refusedFor('GetDocumentShareTargets', 'Invalid permissions')),

	// II. Shares under several contracts in one request
	share('A shares A1 with B under K1 and K2 at once', ['csAccA1'], [['B', 'K1'], ['B', 'K2']], 'View', sharedAs(['csShareA1BK1', 'csShareA1BK2'])),
	item('The two shares of A1 are two', targets(['csAccA1']), 'csOAToken', ["pm.test('Different shares', () => pm.expect(env('csShareA1BK1'), JSON.stringify(json)).to.not.eql(env('csShareA1BK2')));"]),
	offered('A1 is shared with B under K1 and K2', ['csAccA1'], {
		'B/K1': { sharedCount: 1, shareId: 'csShareA1BK1', accessLevel: 'View' },
		'B/K2': { sharedCount: 1, shareId: 'csShareA1BK2', accessLevel: 'View' },
		'C/K3': { sharedCount: 0 } }),
	share('A shares A2 and A3 with B under K1 and with C under K3', ['csAccA2', 'csAccA3'], [['B', 'K1'], ['C', 'K3']], 'Edit',
		sharedAs(['csShareA2BK1', 'csShareA2CK3', 'csShareA3BK1', 'csShareA3CK3'])),
	offered('Two documents: how many each pair has', ['csAccA2', 'csAccA3'], {
		'B/K1': { sharedCount: 2 }, 'B/K2': { sharedCount: 0 }, 'C/K3': { sharedCount: 2 } }),
	offered('Two documents shared in part', ['csAccA1', 'csAccA2'], {
		'B/K1': { sharedCount: 2 }, 'B/K2': { sharedCount: 1 }, 'C/K3': { sharedCount: 1 } }),

	// All the shares or none
	share('A cannot share A3 with B under K2 and with D under K4: K4 does not allow it', ['csAccA3'], [['B', 'K2'], ['D', 'K4']], 'View',
		refusedFor('ShareDocuments', 'No contract in force allows the organizations to share documents')),
	share('A cannot share A3 with B under K3, a contract of A and C', ['csAccA3'], [['B', 'K3']], 'View',
		refusedFor('ShareDocuments', 'not in force or does not allow to share documents')),
	item('A cannot share A3 with B under a contract that does not exist',
		'mutation ShareDocuments { ShareDocuments(input: { collectionId: "Accounts", objectIds: ["{{csAccA3}}"], targetTenantIds: ["{{csTB}}"], targetContractIds: ["{{$guid}}"], accessLevel: "View" }) { shareIds errorMessage } }',
		'csOAToken', refusedFor('ShareDocuments', 'not in force or does not allow to share documents')),
	item('A cannot share with two organizations naming one contract',
		'mutation ShareDocuments { ShareDocuments(input: { collectionId: "Accounts", objectIds: ["{{csAccA3}}"], targetTenantIds: ["{{csTB}}", "{{csTC}}"], targetContractIds: ["{{csK2}}"], accessLevel: "View" }) { shareIds errorMessage } }',
		'csOAToken', refusedFor('ShareDocuments', 'Every target organization needs its contract')),
	offered('Nothing of the refused requests was stored', ['csAccA3'], {
		'B/K1': { sharedCount: 1, shareId: 'csShareA3BK1', accessLevel: 'Edit' },
		'B/K2': { sharedCount: 0 },
		'C/K3': { sharedCount: 1, shareId: 'csShareA3CK3', accessLevel: 'Edit' } }),

	// The same pair twice is one share; sharing again changes the share
	share('A shares A2 with B under K1 twice in one request', ['csAccA2'], [['B', 'K1'], ['B', 'K1']], 'Edit', [
		...sharedAs(['csShareA2BK1Again']),
		"pm.test('The existing share', () => pm.expect(env('csShareA2BK1Again'), JSON.stringify(json)).to.eql(env('csShareA2BK1')));"]),
	share('A shares A1 with B under K2 again, for editing', ['csAccA1'], [['B', 'K2']], 'Edit', [
		...sharedAs(['csShareA1BK2Again']),
		"pm.test('The existing share', () => pm.expect(env('csShareA1BK2Again'), JSON.stringify(json)).to.eql(env('csShareA1BK2')));"]),
	offered('A1: K1 for viewing, K2 for editing', ['csAccA1'], {
		'B/K1': { sharedCount: 1, shareId: 'csShareA1BK1', accessLevel: 'View' },
		'B/K2': { sharedCount: 1, shareId: 'csShareA1BK2', accessLevel: 'Edit' },
		'C/K3': { sharedCount: 0 } }),

	// The request of before: one contract for every organization, or the first contract of the pair
	share('A shares A4 with B naming only the contract K2', ['csAccA4'], [['B', null]], 'View', sharedAs(['csShareA4BK2']), 'K2'),
	share('A shares A4 with C naming no contract', ['csAccA4'], [['C', null]], 'View', sharedAs(['csShareA4CK3'])),
	documentShares('A4 is shared with B under K2 and with C under K3', 'A4', [
		"pm.test('Two shares', () => pm.expect(shares.length, JSON.stringify(json)).to.eql(2));",
		"pm.test('B under K2', () => pm.expect(contractOf((shares.find((s) => letters[s.targetTenantId] === 'B') || {}).contractId), JSON.stringify(json)).to.eql('K2'));",
		"pm.test('C under K3, its only contract', () => pm.expect(contractOf((shares.find((s) => letters[s.targetTenantId] === 'C') || {}).contractId), JSON.stringify(json)).to.eql('K3'));"]),

	// III. What the receiver sees
	accountsOf('B', ['A1', 'A2', 'A3', 'A4'], []),
	item('B exports only the accounts it received under K2',
		'query ExportCollection { ExportCollection(input: { collectionId: "Accounts", format: "csv", columnIds: ["customerId"] }) { data rowCount } }',
		'csOBToken', [
			"pm.test('Only A1 and A4 are exported', () => {",
			"  pm.expect(errors).to.have.length(0);",
			"  const result = payload('ExportCollection');",
			"  const csv = Buffer.from(result.data, 'base64').toString('utf8');",
			"  const exportedIds = csv.trimEnd().split('\\r\\n').slice(1).map((row) => row.split(';')[0]).sort();",
			"  pm.expect(result.rowCount).to.eql(2);",
			"  pm.expect(exportedIds).to.eql(['CS-A1-' + env('csRun'), 'CS-A4-' + env('csRun')]);",
			"});"
		], [
			"pm.request.headers.upsert({ key: 'sharingScope', value: 'Incoming' });",
			"pm.request.headers.upsert({ key: 'contractFilter', value: pm.environment.get('csK2') });"
		]),
	accessOf('B', 'A1', 'Edit'),
	incomingOf('B', 'K1', ['A1', 'A2', 'A3']),
	incomingOf('B', 'K2', ['A1', 'A4']),

	// IV. A revoked share leaves the other one
	item('A revokes the share of A1 under K2',
		'mutation RevokeDocumentShares { RevokeDocumentShares(input: { collectionId: "Accounts", shareIds: ["{{csShareA1BK2}}"] }) { success } }',
		'csOAToken', ["pm.test('Revoked', () => pm.expect((payload('RevokeDocumentShares') || {}).success, JSON.stringify(json)).to.eql(true));"]),
	offered('A1 is shared with B under K1 only', ['csAccA1'], {
		'B/K1': { sharedCount: 1, shareId: 'csShareA1BK1', accessLevel: 'View' },
		'B/K2': { sharedCount: 0 },
		'C/K3': { sharedCount: 0 } }),
	accessOf('B', 'A1', 'View'),
	accountsOf('B', ['A1'], []),

	// V. K5 replaces K1: it is offered instead, the shares under K1 stay in force through it
	...contract('K5', 'B', true, ['K1']),
	relatedOfA('K5 is offered instead of K1', { B: ['K2', 'K5'], C: ['K3'], D: [] }, ['K1', 'K2', 'K5'], [CACHE_WAIT]),
	offered('A1 under the contracts in force', ['csAccA1'], {
		'B/K2': { sharedCount: 0 }, 'B/K5': { sharedCount: 0 }, 'C/K3': { sharedCount: 0 } }),
	accountsOf('B', ['A1', 'A2', 'A3'], [], [CACHE_WAIT]),
	accessOf('B', 'A1', 'View'),

	// The end of K3 takes the documents from C; the shares stay as the history of the contract
	accountsOf('C', ['A2', 'A3', 'A4'], ['A1']),
	item('A leaves K3 at once',
		'mutation GiveContractNotice { GiveContractNotice(input: { tenantId: "{{csTA}}", contractId: "{{csK3}}", reason: "The test ends the contract", isImmediate: true }) ' + COMMAND + ' }',
		'csOAToken', [accepted('GiveContractNotice', 'Ended')]),
	offered('Nothing is offered under K3 any more', ['csAccA2'], {
		'B/K2': { sharedCount: 0 }, 'B/K5': { sharedCount: 0 } }),
	accountsOf('C', [], ['A2', 'A3', 'A4'], [CACHE_WAIT]),
	documentShares('The share of A2 with C stays, not in force', 'A2', [
		"const share = shares.find((s) => letters[s.targetTenantId] === 'C') || {};",
		"pm.test('Kept under K3', () => pm.expect(contractOf(share.contractId), JSON.stringify(json)).to.eql('K3'));",
		"pm.test('Not in force', () => pm.expect(share.isEffective, JSON.stringify(json)).to.eql(false));"])
];

const raw = fs.readFileSync(collectionPath, 'utf8');
const collection = JSON.parse(raw);
const folder = {
	name: FOLDER,
	description: 'Documents shared under several contracts at once, also with the same organization: the targets of the sharing dialog in one request, all the shares of a request or none, the highest level of the shares, a revoked share, a replacing contract and a contract that ends. Generated by tools/contract-shares-folder.js.',
	item: items
};

const index = collection.item.findIndex((i) => i.name === FOLDER);
if (index >= 0){
	collection.item[index] = folder;
}
else{
	const cleanupIndex = collection.item.findIndex((i) => i.name.startsWith('99 '));
	collection.item.splice(cleanupIndex >= 0 ? cleanupIndex : collection.item.length, 0, folder);
}

const eol = raw.includes('\r\n') ? '\r\n' : '\n';
const indent = raw.match(/^\{\r?\n([ \t]+)/)[1];
fs.writeFileSync(collectionPath, (JSON.stringify(collection, null, indent === '\t' ? '\t' : indent.length) + (raw.endsWith('\n') ? '\n' : '')).replace(/\r?\n/g, eol));
console.log(FOLDER + ': ' + items.length + ' requests');
