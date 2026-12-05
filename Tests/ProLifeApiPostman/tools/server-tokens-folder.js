// Builds the folder "14 Server tokens" of ProLifeApi.postman_collection.json: run "node tools/server-tokens-folder.js"
// after editing the cases here. The real ProLife server registered itself at Puma and Run-CiTests.ps1 authorized it;
// probe servers register here the same way to check the permissions of a token. Refusals pin the handler's reason.
const fs = require('fs');
const path = require('path');

const collectionPath = path.join(__dirname, '..', 'ProLifeApi.postman_collection.json');
const urls = { ProLife: '{{baseUrl}}/graphql', Puma: '{{pumaUrl}}/graphql' };

function item(name, server, query, options = {}){
	const headers = [];
	if (options.auth){
		headers.push({ key: 'x-authentication-token', value: options.auth });
	}
	if (options.server){
		headers.push({ key: 'x-server-token', value: options.server });
	}

	const prerequest = [...(options.setup || [])];
	if (options.product === null){
		// A request of another product: the collection names ProLife on every request otherwise
		prerequest.push("pm.request.headers.remove('productid');");
	}
	else{
		prerequest.push(`pm.request.headers.upsert({ key: 'productid', value: '${options.product || server}' });`);
	}
	if (options.status){
		prerequest.push(`pm.variables.set('expectedHttpStatus', ${options.status});`);
	}

	return {
		name,
		request: {
			// Only the headers of the case: the collection signs every request in as the user of ProLife otherwise
			auth: { type: 'noauth' },
			method: 'POST',
			header: headers,
			body: { mode: 'graphql', graphql: { query, variables: '' } },
			url: urls[server]
		},
		event: [
			{ listen: 'prerequest', script: { type: 'text/javascript', exec: prerequest } },
			{ listen: 'test', script: { type: 'text/javascript', exec: options.test } }
		]
	};
}

function refused(pattern){
	return [
		'const json = pm.response.json();',
		"const messages = (json.errors || []).map(function (e) { return e.message || ''; }).join(' | ');",
		`pm.test('refused: ${pattern.replace(/\\/g, '').replace(/'/g, '')}', function () { pm.expect(messages, JSON.stringify(json)).to.match(${pattern}); });`,
		"pm.test('no data', function () { const data = json.data || {}; Object.keys(data).forEach(function (k) { pm.expect(data[k], k).to.eql(null); }); });"
	];
}

function accepted(command, checks){
	return [
		'const json = pm.response.json();',
		`const payload = json.data && json.data.${command};`,
		`pm.test('${command} answered', function () { pm.expect(json.errors, JSON.stringify(json.errors)).to.eql(undefined); pm.expect(payload, JSON.stringify(json)).to.be.an('object'); });`,
		...(checks || [])
	];
}

const signIn = (product) => `query Authorization { Authorization(input: { login: "{{suLogin}}", password: "{{suPassword}}", productId: "${product}" }) { token userId } }`;
const appInfo = 'query GetApplicationInfo { GetApplicationInfo(input: {}) { applicationId version dependencies { applicationName status credentialStatus version dependencies { applicationName status credentialStatus } } } }';
const enroll = (key, extra) => `mutation RequestServerEnrollment { RequestServerEnrollment(input: { productId: "ProLife", instanceId: "{{${key}InstanceId}}", instanceName: "${key}", productName: "ProLife probe", productVersion: "1", hostName: "postman", secret: "{{${key}Secret}}"${extra || ''} }) { status clientProductId verificationCode token serverTokensEnabled } }`;
const authorize = (key, scopes) => `mutation AuthorizeServerInstance { AuthorizeServerInstance(input: { id: "{{${key}InstanceId}}", scopes: ${scopes} }) { success scopes } }`;
const byId = (mutation, key) => `mutation ${mutation} { ${mutation}(input: { id: "{{${key}InstanceId}}" }) { success } }`;
const listInstances = 'query GetServerInstanceList { GetServerInstanceList(input: { clientProductId: "ProLife" }) { instances { id instanceName status scopes verificationCode tokenCreatedAt tokenLastUsedAt } } }';
// A probe server: an instance ID and a secret of its own, as a server generates them at its first start
const newProbe = (key) => [
	`pm.environment.set('${key}InstanceId', require('uuid').v4());`,
	`pm.environment.set('${key}Secret', Array.from({ length: 64 }, function () { return '0123456789abcdef'[Math.floor(Math.random() * 16)]; }).join(''));`
];
const permissionIds = 'const ids = []; (payload.groups || []).forEach(function (g) { (g.entries || []).forEach(function (e) { ids.push(e.permissionId); }); });';

const st = [];

st.push(item('ST seed: su of ProLife', 'ProLife', signIn('ProLife'), {
	test: accepted('Authorization', ["pm.environment.set('stProLifeSu', payload.token);"])
}));
st.push(item('ST seed: su of Puma', 'Puma', signIn('Puma'), {
	test: accepted('Authorization', ["pm.environment.set('stPumaSu', payload.token);"])
}));

// ProLife and its connections
st.push(item('ST: ProLife reaches Puma with a valid token', 'ProLife', appInfo, {
	test: accepted('GetApplicationInfo', [
		'const byName = {}; (payload.dependencies || []).forEach(function (d) { byName[d.applicationName] = d; });',
		"pm.test('Puma: connected, the token is valid', function () { pm.expect(byName.Puma, JSON.stringify(payload.dependencies)).to.include({ status: 'CONNECTED', credentialStatus: 'VALID' }); pm.expect(byName.Puma.version).to.not.be.empty; });",
		"pm.environment.set('stProLifeVersion', payload.version);"
	])
}));
st.push(item('ST: the catalog of Puma shows ProLife online with the version it published', 'Puma', 'query ConnectedProductsList { ConnectedProductsList(input: { viewParams: { offset: 0, count: 100 } }) { items { productId status productVersion tokenCreatedAt lastUsedAt } } }', {
	auth: '{{stPumaSu}}',
	test: accepted('ConnectedProductsList', [
		'const byId = {}; (payload.items || []).forEach(function (i) { byId[i.productId] = i; });',
		"pm.test('ProLife is online and published its version', function () { pm.expect(byId.ProLife, JSON.stringify(payload.items)).to.include({ status: 'Online', productVersion: pm.environment.get('stProLifeVersion') }); pm.expect(byId.ProLife.lastUsedAt).to.match(/^\\d{2}\\.\\d{2}\\.\\d{4} \\d{2}:\\d{2}:\\d{2}$/); });",
		"pm.test('Puma is the server itself', function () { pm.expect(byId.Puma.status).to.eql('This server'); });"
	])
}));
st.push(item('ST: Puma lists the authorized ProLife server and the permissions of its token', 'Puma', listInstances, {
	auth: '{{stPumaSu}}',
	test: accepted('GetServerInstanceList', [
		"const working = (payload.instances || []).filter(function (i) { return i.status === 'Authorized' && i.tokenLastUsedAt; });",
		"pm.test('the ProLife server works with its token', function () { pm.expect(working, JSON.stringify(payload.instances)).to.not.be.empty; working.forEach(function (i) { pm.expect(i.verificationCode).to.match(/^[0-9A-F]{4}-[0-9A-F]{4}$/); pm.expect(i.tokenCreatedAt).to.not.be.empty; }); });",
		"// The runner authorizes it with every permission Puma offers: the token holds exactly that catalog",
		"pm.sendRequest({",
		"  url: pm.environment.get('pumaUrl') + '/graphql',",
		"  method: 'POST',",
		"  header: { 'Content-Type': 'application/json', productid: 'Puma', 'x-authentication-token': pm.environment.get('stPumaSu') },",
		"  body: { mode: 'raw', raw: JSON.stringify({ query: 'query GetServerTokenReceiver { GetServerTokenReceiver { groups { entries { permissionId } } } }' }) }",
		"}, function (error, response) {",
		"  pm.test('holds the catalog of Puma', function () {",
		"    pm.expect(error, String(error)).to.eql(null);",
		"    const receiver = response.json().data && response.json().data.GetServerTokenReceiver;",
		"    const catalog = [];",
		"    ((receiver && receiver.groups) || []).forEach(function (g) { (g.entries || []).forEach(function (e) { catalog.push(e.permissionId); }); });",
		"    pm.expect(catalog, JSON.stringify(response.json())).to.not.be.empty;",
		"    working.forEach(function (i) { pm.expect(i.scopes).to.have.members(catalog); });",
		"  });",
		"});"
	])
}));
st.push(item('ST: Puma holds the permissions ProLife published', 'Puma', 'query GetProductPermissions { GetProductPermissions(input: { productId: "ProLife" }) { groups { entries { permissionId } } } }', {
	auth: '{{stPumaSu}}',
	test: accepted('GetProductPermissions', [permissionIds, "pm.test('the tree of ProLife', function () { pm.expect(ids).to.include('/SensorManagement/ViewPage'); });"])
}));
st.push(item('ST: ProLife offers its roles the permissions Puma gives', 'ProLife', 'query GetProductPermissions { GetProductPermissions(input: { productId: "ProLife" }) { groups { entries { permissionId } } } }', {
	auth: '{{stProLifeSu}}',
	test: accepted('GetProductPermissions', [
		permissionIds,
		"pm.test('its own permissions', function () { pm.expect(ids).to.include('/SensorManagement/ViewPage'); });",
		"pm.test('the administration of Puma, fetched with the token', function () { pm.expect(ids.filter(function (id) { return id.indexOf('/Administration/') === 0; })).to.not.be.empty; });"
	])
}));
st.push(item('ST: a user signs in to ProLife through its server', 'ProLife', signIn('ProLife'), {
	test: accepted('Authorization', ["pm.test('signed in', function () { pm.expect(payload.token).to.not.be.empty; pm.expect(payload.userId).to.not.be.empty; });"])
}));
st.push(item('ST: Puma refuses the sign-in to ProLife that skips its server', 'Puma', signIn('ProLife'), { product: 'ProLife', status: 403, test: refused("/ProLife is not connected to Puma: its server has no valid server token/") }));

// Probe servers of ProLife register, wait, are authorized with chosen permissions and get their tokens
st.push(item('ST: a probe server registers at Puma and waits', 'Puma', enroll('stNarrow'), {
	setup: [...newProbe('stNarrow'), ...newProbe('stUsers')],
	test: accepted('RequestServerEnrollment', [
		"pm.test('pending, without a token', function () { pm.expect(payload).to.include({ status: 'Pending', clientProductId: 'ProLife', serverTokensEnabled: true }); pm.expect(payload.token).to.not.exist; pm.expect(payload.verificationCode).to.match(/^[0-9A-F]{4}-[0-9A-F]{4}$/); });",
		"pm.environment.set('stNarrowCode', payload.verificationCode);"
	])
}));
st.push(item('ST: a second probe server registers at Puma', 'Puma', enroll('stUsers'), {
	test: accepted('RequestServerEnrollment', ["pm.test('pending', function () { pm.expect(payload.status).to.eql('Pending'); pm.expect(payload.token).to.not.exist; });"])
}));
st.push(item('ST: Puma refuses the instance of the probe with another secret', 'Puma', enroll('stNarrow').replace('{{stNarrowSecret}}', '{{stUsersSecret}}'), {
	test: refused('/Another server is registered with this instance ID/')
}));
st.push(item('ST: Puma refuses a server that names Puma as its product', 'Puma', enroll('stNarrow').replace('productId: "ProLife"', 'productId: "Puma"'), {
	test: refused('/A server token is issued to the server of another product/')
}));
st.push(item('ST: Puma lists the waiting probe with its verification code', 'Puma', listInstances, {
	auth: '{{stPumaSu}}',
	test: accepted('GetServerInstanceList', [
		"const probe = (payload.instances || []).find(function (i) { return i.id === pm.environment.get('stNarrowInstanceId'); });",
		"pm.test('pending with the code the server got', function () { pm.expect(probe, JSON.stringify(payload.instances)).to.include({ status: 'Pending', instanceName: 'stNarrow', verificationCode: pm.environment.get('stNarrowCode') }); pm.expect(probe.tokenCreatedAt).to.not.be.ok; });"
	])
}));
st.push(item('ST: Puma authorizes the probe without Users/View', 'Puma', authorize('stNarrow', '[]'), {
	auth: '{{stPumaSu}}',
	test: accepted('AuthorizeServerInstance', [
		"pm.test('authorized without Users/View', function () { pm.expect(payload.success).to.eql(true); pm.expect(payload.scopes).to.be.an('array').that.does.not.include('/Administration/Users/View'); });",
		"pm.environment.set('stPumaNarrowScopes', JSON.stringify(payload.scopes));"
	])
}));
st.push(item('ST: Puma authorizes the second probe with Users/View', 'Puma', authorize('stUsers', '["/Administration/Users/View"]'), {
	auth: '{{stPumaSu}}',
	test: accepted('AuthorizeServerInstance', [
		"pm.test('only Users/View is added to the narrow scopes', function () { pm.expect(payload.success).to.eql(true); pm.expect(payload.scopes).to.have.members(JSON.parse(pm.environment.get('stPumaNarrowScopes')).concat(['/Administration/Users/View'])); });"
	])
}));
for (const key of ['stNarrow', 'stUsers']){
	st.push(item(`ST: the probe ${key} gets its token at its next request`, 'Puma', enroll(key), {
		test: accepted('RequestServerEnrollment', [
			"pm.test('authorized with a token', function () { pm.expect(payload.status).to.eql('Authorized'); pm.expect(payload.token).to.be.a('string').and.match(/^imt_srv_/); });",
			`pm.environment.set('${key === 'stNarrow' ? 'stPumaNarrow' : 'stPumaUsers'}', payload.token);`
		])
	}));
}
st.push(item('ST: the probe holding its token gets no other', 'Puma', enroll('stNarrow', ', tokenHash: "{{stNarrowTokenHash}}"'), {
	setup: ["pm.environment.set('stNarrowTokenHash', CryptoJS.SHA256(pm.environment.get('stPumaNarrow')).toString());"],
	test: accepted('RequestServerEnrollment', ["pm.test('authorized, no new token', function () { pm.expect(payload.status).to.eql('Authorized'); pm.expect(payload.token).to.not.exist; });"])
}));
const users = 'query UsersList { UsersList(input: { viewParams: { offset: 0, count: 1 } }) { items { id } } }';
st.push(item('ST: Puma refuses UsersList outside the token of the probe', 'Puma', users, {
	auth: '{{stPumaNarrow}}', product: null,
	test: refused("/Invalid permissions for the user 'ProLife'/")
}));
st.push(item('ST: Puma answers the same UsersList with Users/View', 'Puma', users, {
	auth: '{{stPumaUsers}}', product: null,
	test: accepted('UsersList', ["pm.test('the same ProLife server principal can read users', function () { pm.expect(payload.items).to.be.an('array').with.length(1); });"])
}));
st.push(item('ST: Puma rejects the second probe', 'Puma', byId('RejectServerInstance', 'stUsers'), {
	auth: '{{stPumaSu}}',
	test: accepted('RejectServerInstance', ["pm.test('rejected', function () { pm.expect(payload.success).to.eql(true); });"])
}));
st.push(item('ST: Puma refuses the token of the rejected probe at once', 'Puma', users, {
	auth: '{{stPumaUsers}}', product: null, status: 403, test: refused('/Invalid personal access token/')
}));
st.push(item('ST: the rejected probe is told so and gets no token', 'Puma', enroll('stUsers'), {
	test: accepted('RequestServerEnrollment', ["pm.test('rejected, no token', function () { pm.expect(payload.status).to.eql('Rejected'); pm.expect(payload.token).to.not.exist; });"])
}));
// Remove the probes only; never change the working connection
for (const key of ['stUsers', 'stNarrow']){
	st.push(item(`ST cleanup: Puma removes the probe ${key}`, 'Puma', byId('RemoveServerInstance', key), {
		auth: '{{stPumaSu}}',
		test: accepted('RemoveServerInstance', ["pm.test('removed', function () { pm.expect(payload.success).to.eql(true); });"])
	}));
}
st.push(item('ST: Puma refuses the token of the removed probe', 'Puma', users, {
	auth: '{{stPumaNarrow}}', product: null, status: 403, test: refused('/Invalid personal access token/')
}));
st.push(item('ST cleanup: Puma lists no probe any more', 'Puma', listInstances, {
	auth: '{{stPumaSu}}',
	test: accepted('GetServerInstanceList', [
		"const ids = (payload.instances || []).map(function (i) { return i.id; });",
		"pm.test('the probes are gone', function () { pm.expect(ids).to.not.include(pm.environment.get('stNarrowInstanceId')); pm.expect(ids).to.not.include(pm.environment.get('stUsersInstanceId')); });"
	])
}));
// The real ProLife server: Puma takes the permissions of its token away and gives them back, ProLife follows at once
const proLifeUsers = 'query UsersList { UsersList(input: { viewParams: { offset: 0, count: 1 } }) { items { id } } }';
const proLifeRoles = 'query RolesList { RolesList(input: { viewParams: { offset: 0, count: 1 } }) { items { id } } }';
const throughProLife = "/Invalid permissions for the user '[^']*'\. The request came through the server of ProLife/";
const setProLifeScopes = (scopes) => `mutation UpdateServerInstanceScopes { UpdateServerInstanceScopes(input: { id: "{{stProLifeInstanceId}}", scopes: ${scopes} }) { success scopes } }`;
st.push(item('ST seed: Puma names the working ProLife server and its permissions', 'Puma', listInstances, {
	auth: '{{stPumaSu}}',
	test: accepted('GetServerInstanceList', [
		"const working = (payload.instances || []).filter(function (i) { return i.status === 'Authorized' && i.tokenLastUsedAt; });",
		"pm.test('one working ProLife server', function () { pm.expect(working, JSON.stringify(payload.instances)).to.have.length(1); });",
		"pm.test('it may read users and roles', function () { pm.expect(working[0].scopes).to.include.members(['/Administration/Users/View', '/Administration/Roles/View']); });",
		"pm.environment.set('stProLifeInstanceId', working[0].id);",
		"pm.environment.set('stProLifeScopes', JSON.stringify(working[0].scopes));"
	])
}));
st.push(item('ST: ProLife reads the users of Puma within the permissions of its server', 'ProLife', proLifeUsers, {
	auth: '{{stProLifeSu}}',
	test: accepted('UsersList', ["pm.test('a user', function () { pm.expect(payload.items).to.be.an('array').with.length(1); });"])
}));
st.push(item('ST: Puma takes every permission away from the ProLife server', 'Puma', setProLifeScopes('[]'), {
	auth: '{{stPumaSu}}',
	test: accepted('UpdateServerInstanceScopes', ["pm.test('no permissions', function () { pm.expect(payload.success).to.eql(true); pm.expect(payload.scopes || []).to.be.empty; });"])
}));
st.push(item('ST: the superuser of ProLife no longer reads the users of Puma', 'ProLife', proLifeUsers, {
	auth: '{{stProLifeSu}}',
	test: refused(throughProLife)
}));
st.push(item('ST: the superuser of ProLife no longer reads the roles of Puma', 'ProLife', proLifeRoles, {
	auth: '{{stProLifeSu}}',
	test: refused(throughProLife)
}));
st.push(item('ST: ProLife still signs its users in without permissions', 'ProLife', signIn('ProLife'), {
	test: accepted('Authorization', ["pm.test('signed in', function () { pm.expect(payload.token).to.not.be.empty; });", "pm.environment.set('stProLifeSu', payload.token);"])
}));
st.push(item('ST: Puma gives the ProLife server its permissions back', 'Puma', setProLifeScopes('{{stProLifeScopes}}'), {
	auth: '{{stPumaSu}}',
	test: accepted('UpdateServerInstanceScopes', ["pm.test('the permissions it had', function () { pm.expect(payload.success).to.eql(true); pm.expect(payload.scopes).to.have.members(JSON.parse(pm.environment.get('stProLifeScopes'))); });"])
}));
st.push(item('ST: the superuser of ProLife reads the users of Puma again', 'ProLife', proLifeUsers, {
	auth: '{{stProLifeSu}}',
	test: accepted('UsersList', ["pm.test('a user', function () { pm.expect(payload.items).to.be.an('array').with.length(1); });"])
}));
st.push(item('ST: the superuser of ProLife reads the roles of Puma again', 'ProLife', proLifeRoles, {
	auth: '{{stProLifeSu}}',
	test: accepted('RolesList', ["pm.test('a list', function () { pm.expect(payload.items || []).to.be.an('array'); });"])
}));
st.push(item('ST: ProLife still reaches Puma', 'ProLife', appInfo, {
	test: accepted('GetApplicationInfo', [
		'const byName = {}; (payload.dependencies || []).forEach(function (d) { byName[d.applicationName] = d; });',
		"pm.test('the tokens of ProLife were not touched', function () { pm.expect(byName.Puma.credentialStatus).to.eql('VALID'); });"
	])
}));

// ---------------------------------------------------------------- apply

const collection = JSON.parse(fs.readFileSync(collectionPath, 'utf8'));
const folder = {
	name: '14 Server tokens - Connections Between the Product Servers',
	description: 'ProLife works with Puma through a token Puma issued for it. ProLife registered itself at Puma, Run-CiTests.ps1 authorized it as an administrator would.',
	item: st
};
const index = collection.item.findIndex((f) => f.name === folder.name);
if (index >= 0){
	collection.item[index] = folder;
}
else{
	collection.item.splice(collection.item.findIndex((f) => f.name.startsWith('99')), 0, folder);
}

fs.writeFileSync(collectionPath, JSON.stringify(collection, null, 2).replace(/\n/g, '\r\n'));
console.log(`14: ${st.length} requests`);
