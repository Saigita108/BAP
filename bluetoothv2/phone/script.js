// Which screen the phone shows:
//   connect    not connected to the installation yet: tap "Verbinden"
//   active     the counter just went up: 5 seconds. First the old number for
//              2 seconds, then "ping" to the new number
//   win        all 5 books are found (after "active")
//   error-book the klep closed without a magic book (the ESP32 keeps it 8 seconds)
//   waiting    the animal is playing on the big screen
//   idle       the big screen shows the idle animation
//
// Preview a screen without the ESP32: open index.html#active (or #connect, #idle, #waiting, #error-book, #win)

const TOTAL = 5;
const ACTIVE_MS = 5000;   // how long "active" stays
const OLD_NUMBER_MS = 2000; // how long the old number shows before the ping
const RETRY_MS = 2000;    // try to reconnect this often after losing Bluetooth

// Bluetooth: must be the same as in arduino.ino
const BLE_NAME = 'Boektopia';
const SERVICE_UUID = '6e400001-b5a3-f393-e0a9-e50e24dcca9e';
const STATE_UUID = '6e400003-b5a3-f393-e0a9-e50e24dcca9e';

const screens = document.querySelectorAll('[data-screen]');
const activeNumber = document.querySelector('.js-active-number');
const activeFill = document.querySelector('.js-active-fill');
let lastCount = null; // null = first answer, don't celebrate the count we start with
let activeUntil = 0;
let pingTimer = null;
let state = { count: 0, busy: false, full: false, error: false };
let connected = false;

function show(name) {
  for (const s of screens) s.classList.toggle('is-shown', s.dataset.screen === name);
}

function fillWidth(count) {
  return Math.min(count / TOTAL, 1) * 100 + '%';
}

// Counter on idle, waiting and error-book
function showCount(count) {
  for (const el of document.querySelectorAll('.js-count')) el.textContent = count;
  for (const el of document.querySelectorAll('.js-left')) el.textContent = Math.max(TOTAL - count, 0);
  for (const el of document.querySelectorAll('.js-fill')) el.style.width = fillWidth(count);
}

// Counter on the active screen
function showActiveCount(count, ping) {
  activeNumber.textContent = count;
  activeFill.style.width = fillWidth(count);
  if (!ping) return;
  activeNumber.classList.remove('ping');
  void activeNumber.offsetWidth; // restart the animation
  activeNumber.classList.add('ping');
}

// New animal found: show the old number, then ping to the new one
function celebrate(oldCount) {
  activeUntil = Date.now() + ACTIVE_MS;
  showActiveCount(oldCount, false);
  clearTimeout(pingTimer);
  pingTimer = setTimeout(() => showActiveCount(state.count, true), OLD_NUMBER_MS);
}

function render() {
  if (!connected) show('connect');
  else if (Date.now() < activeUntil) show('active');
  else if (state.full) show('win');
  else if (state.error) show('error-book');
  else if (state.busy) show('waiting');
  else show('idle');
}

// New state from the ESP32, text like "12,1,0,0":
// count, animal playing, all books found, error
function handleState(text) {
  const [count, busy, full, error] = text.trim().split(',').map(Number);
  if (Number.isNaN(count)) return;
  const old = lastCount;
  lastCount = count;
  state = { count, busy: busy === 1, full: full === 1, error: error === 1 };
  if (old !== null && count > old) {
    // While "active" is already showing (2 animals quickly after each other),
    // only ping to the newest number
    if (Date.now() < activeUntil) {
      activeUntil = Date.now() + ACTIVE_MS;
      clearTimeout(pingTimer);
      showActiveCount(count, true);
    } else {
      celebrate(old);
    }
  }
  if (old !== null && count < old) { // reset button
    activeUntil = 0;
    clearTimeout(pingTimer);
  }
  showCount(count);
  render();
}

// ---------- Bluetooth ----------
const connectButton = document.querySelector('.js-connect');
const connectHint = document.querySelector('.js-connect-hint');
let device = null;

function setHint(text) {
  connectHint.textContent = text;
}

// Connect to the device we already picked, and listen for every new state
async function connectGatt() {
  const server = await device.gatt.connect();
  const service = await server.getPrimaryService(SERVICE_UUID);
  const characteristic = await service.getCharacteristic(STATE_UUID);
  characteristic.addEventListener('characteristicvaluechanged', e => {
    handleState(new TextDecoder().decode(e.target.value));
  });
  await characteristic.startNotifications();
  handleState(new TextDecoder().decode(await characteristic.readValue()));
  connected = true;
  render();
}

// Lost the ESP32 (too far away, restarted, ...): keep trying to reconnect
async function reconnect() {
  connected = false;
  lastCount = null; // don't celebrate the count we get back
  setHint('Verbinding kwijt... even geduld');
  render();
  while (!connected) {
    try {
      await connectGatt();
    } catch {
      await new Promise(done => setTimeout(done, RETRY_MS));
    }
  }
}

// The browser only allows Bluetooth after a tap, so this runs from the button
connectButton.addEventListener('click', async () => {
  if (!navigator.bluetooth) {
    setHint('Open deze pagina in de Bluefy app (iPhone) of Chrome (Android)');
    return;
  }
  connectButton.disabled = true;
  try {
    if (!device) {
      device = await navigator.bluetooth.requestDevice({
        filters: [{ name: BLE_NAME }],
        optionalServices: [SERVICE_UUID],
      });
      device.addEventListener('gattserverdisconnected', reconnect);
    }
    setHint('Verbinden...');
    await connectGatt();
  } catch (e) {
    console.error(e);
    setHint('Dat lukte niet. Probeer het nog eens!');
  }
  connectButton.disabled = false;
});

const preview = location.hash.slice(1);
if (preview && document.querySelector(`[data-screen="${preview}"]`)) {
  state.count = 11;
  showCount(10);
  if (preview === 'active') celebrate(10); // 10, then ping to 11
  show(preview);
} else {
  render();
  setInterval(render, 250); // "active" ends on a timer, so keep the screen up to date
}
