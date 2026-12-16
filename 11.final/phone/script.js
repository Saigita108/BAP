
const TOTAL = 5;
const ACTIVE_MS = 5000;
const OLD_NUMBER_MS = 2000;
const RETRY_MS = 2000;

const BLE_NAME = 'Boektopia';
const SERVICE_UUID = '6e400001-b5a3-f393-e0a9-e50e24dcca9e';
const STATE_UUID = '6e400003-b5a3-f393-e0a9-e50e24dcca9e';

const screens = document.querySelectorAll('[data-screen]');
const activeNumber = document.querySelector('.js-active-number');
const activeFill = document.querySelector('.js-active-fill');
let lastCount = null;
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

function showCount(count) {
  for (const el of document.querySelectorAll('.js-count')) el.textContent = count;
  for (const el of document.querySelectorAll('.js-left')) el.textContent = Math.max(TOTAL - count, 0);
  for (const el of document.querySelectorAll('.js-fill')) el.style.width = fillWidth(count);
}

function showActiveCount(count, ping) {
  activeNumber.textContent = count;
  activeFill.style.width = fillWidth(count);
  if (!ping) return;
  activeNumber.classList.remove('ping');
  void activeNumber.offsetWidth;
  activeNumber.classList.add('ping');
}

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

function handleState(text) {
  const [count, busy, full, error] = text.trim().split(',').map(Number);
  if (Number.isNaN(count)) return;
  const old = lastCount;
  lastCount = count;
  state = { count, busy: busy === 1, full: full === 1, error: error === 1 };
  if (old !== null && count > old) {
    if (Date.now() < activeUntil) {
      activeUntil = Date.now() + ACTIVE_MS;
      clearTimeout(pingTimer);
      showActiveCount(count, true);
    } else {
      celebrate(old);
    }
  }
  if (old !== null && count < old) {
    activeUntil = 0;
    clearTimeout(pingTimer);
  }
  showCount(count);
  render();
}

const connectButton = document.querySelector('.js-connect');
const connectHint = document.querySelector('.js-connect-hint');
let device = null;

function setHint(text) {
  connectHint.textContent = text;
}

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

async function reconnect() {
  connected = false;
  lastCount = null;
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
  if (preview === 'active') celebrate(10);
  show(preview);
} else {
  render();
  setInterval(render, 250);
}
