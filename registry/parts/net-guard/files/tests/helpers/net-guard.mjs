// Keeps test code from reaching another machine by accident. Provided by the harness; agents do not write it.
// Loaded before the tests with `node --import`. It refuses every host but 127.0.0.1, ::1 and localhost with "S0Q-NET: <host> is outside this machine".
// A guard against accidents, not a sandbox: code that sets out to get round it can.
import net from 'node:net';
import dns from 'node:dns';
import dgram from 'node:dgram';
import http2 from 'node:http2';
import { syncBuiltinESMExports } from 'node:module';

const LOCAL = new Set(['127.0.0.1', '::1', 'localhost']);
// No host means this machine to every API wrapped here.
const local = (host) => !host || LOCAL.has(String(host).toLowerCase().replace(/^\[(.*)\]$/, '$1'));
const refusal = (host) => Object.assign(new Error(`S0Q-NET: ${host} is outside this machine`), { code: 'S0Q_NET' });
const lastFunction = (args) => args.findLast((a) => typeof a === 'function');

// TCP, and so TLS, HTTP and fetch. A refusal arrives as a connection error does.
const tcpConnect = net.Socket.prototype.connect;
net.Socket.prototype.connect = function (...args) {
  // (options), (port[, host]), (path), or the already sorted array net.connect passes.
  const first = Array.isArray(args[0]) ? args[0][0] : args[0];
  let host;
  if (typeof first === 'object' && first !== null) host = first.path ? undefined : first.host;
  else if (typeof first === 'number' || /^\d+$/.test(first)) host = typeof args[1] === 'string' ? args[1] : undefined;
  if (local(host)) return tcpConnect.apply(this, args);
  process.nextTick(() => this.destroy(refusal(host)));
  return this;
};

// Names. An address written out asks nobody, and listening on one goes through here: connecting to it is refused above.
const asks = (name) => !!name && !net.isIP(String(name)) && !local(name);
const lookup = dns.lookup;
dns.lookup = function (name, ...rest) {
  if (!asks(name)) return lookup.call(this, name, ...rest);
  process.nextTick(lastFunction(rest), refusal(name));
  return {};
};
// What util.promisify reads from the function it replaces: the names of the two answers.
for (const key of Object.getOwnPropertySymbols(lookup)) Object.defineProperty(dns.lookup, key, Object.getOwnPropertyDescriptor(lookup, key));
const lookupAsync = dns.promises.lookup;
dns.promises.lookup = function (name, ...rest) {
  return asks(name) ? Promise.reject(refusal(name)) : lookupAsync.call(this, name, ...rest);
};

// UDP: a destination given to connect, or to each send.
const udpConnect = dgram.Socket.prototype.connect;
dgram.Socket.prototype.connect = function (port, address, callback) {
  const host = typeof address === 'string' ? address : undefined;
  if (local(host)) return udpConnect.call(this, port, address, callback);
  const done = typeof address === 'function' ? address : callback;
  process.nextTick(() => (done ? done(refusal(host)) : this.emit('error', refusal(host))));
};
const udpSend = dgram.Socket.prototype.send;
dgram.Socket.prototype.send = function (message, ...rest) {
  const host = rest.find((a) => typeof a === 'string' && !/^\d+$/.test(a));
  if (local(host)) return udpSend.call(this, message, ...rest);
  const done = lastFunction(rest);
  process.nextTick(() => (done ? done(refusal(host)) : this.emit('error', refusal(host))));
};

const h2Connect = http2.connect;
http2.connect = function (authority, ...rest) {
  const to = typeof authority === 'string' ? new URL(authority) : authority;
  const host = to?.hostname ?? to?.host;
  if (!local(host)) throw refusal(host);
  return h2Connect.call(this, authority, ...rest);
};

// `import { lookup } from 'node:dns'` sees the guarded functions too.
syncBuiltinESMExports();
