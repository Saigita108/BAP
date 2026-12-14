import { defineConfig } from 'vite';

// The laptop talks to the ESP32 over USB and passes the animals on to every
// screen that opens the display page (laptop, iPad, ...) over Wi-Fi.
//   GET  /board/status  -> "connected" or "disconnected"
//   GET  /board/events  -> live stream: "animal", "win" and "status" events
//   POST /board/send    -> body "busy", "idle" or "reset", forwarded to the ESP32
// Pick a port by hand with: BOARD_PORT=/dev/tty.usbmodem1101 npm run display
function boardRelay() {
  const clients = new Set();
  let port = null;
  let connected = false;
  let available = true; // false when the "serialport" package is missing

  function broadcast(event, data) {
    for (const res of clients) res.write(`event: ${event}\ndata: ${data}\n\n`);
  }

  function setConnected(value) {
    if (connected === value) return;
    connected = value;
    console.log(value ? `[board] connected on ${port.path}` : '[board] disconnected');
    broadcast('status', value ? 'connected' : 'disconnected');
  }

  async function findPath(SerialPort) {
    if (process.env.BOARD_PORT) return process.env.BOARD_PORT;
    const ports = await SerialPort.list();
    const esp = ports.find(p => (p.vendorId || '').toLowerCase() === '303a') // Espressif
      || ports.find(p => /usbmodem|usbserial|wchusbserial|SLAB/i.test(p.path));
    return esp && esp.path;
  }

  async function connect() {
    let lib;
    try {
      lib = await import('serialport');
    } catch {
      available = false;
      console.warn('[board] "serialport" is not installed — run: npm install --save-dev serialport');
      return;
    }
    const { SerialPort, ReadlineParser } = lib;
    const tryOpen = async () => {
      if (port && port.isOpen) return;
      const path = await findPath(SerialPort).catch(() => null);
      if (!path) return;
      port = new SerialPort({ path, baudRate: 115200, autoOpen: false });
      port.on('close', () => setConnected(false));
      port.on('error', () => setConnected(false));
      port.pipe(new ReadlineParser({ delimiter: '\n' })).on('data', raw => {
        const line = raw.trim();
        if (line === 'WIN') { // all books found
          console.log('[board] win!');
          broadcast('win', 'win');
          return;
        }
        // Only lines starting with "ANIMAL:" are animals; print the rest
        // (klep open/closed, book scanned, gyroscope status) to help testing
        if (!line.startsWith('ANIMAL:')) {
          if (line) console.log('[board]', line);
          return;
        }
        const animal = line.slice('ANIMAL:'.length).trim();
        if (animal) {
          console.log('[board] tag:', animal);
          broadcast('animal', animal);
        }
      });
      port.open(err => { if (!err) setConnected(true); });
    };
    tryOpen();
    setInterval(tryOpen, 2000); // keep looking for the board / reconnect
  }

  return {
    name: 'board-relay',
    configureServer(server) {
      connect();
      server.middlewares.use('/board/status', (req, res) => {
        res.setHeader('Cache-Control', 'no-store');
        res.end(!available ? 'unavailable' : connected ? 'connected' : 'disconnected');
      });
      server.middlewares.use('/board/events', (req, res) => {
        res.writeHead(200, {
          'Content-Type': 'text/event-stream',
          'Cache-Control': 'no-store',
          Connection: 'keep-alive',
        });
        res.write(`event: status\ndata: ${connected ? 'connected' : 'disconnected'}\n\n`);
        clients.add(res);
        const ping = setInterval(() => res.write(': ping\n\n'), 15000);
        req.on('close', () => { clearInterval(ping); clients.delete(res); });
      });
      server.middlewares.use('/board/send', (req, res) => {
        let body = '';
        req.on('data', c => { body += c; });
        req.on('end', () => {
          const msg = body.trim();
          if (/^(busy(:[a-z0-9-]+)?|idle|reset)$/.test(msg) && port && port.isOpen) port.write(msg + '\n');
          res.end('ok');
        });
      });
    },
  };
}

export default defineConfig({
  root: '9. merge/display',
  server: { host: true }, // also reachable from other devices on the same Wi-Fi
  plugins: [boardRelay()],
});
