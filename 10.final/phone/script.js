// Which screen the phone shows:
//   active     the counter just went up: 5 seconds. First the old number for
//              2 seconds, then "ping" to the new number
//   win        all 100 animals are free (after "active")
//   error-book the klep closed without a magic book (the ESP32 keeps it 8 seconds)
//   waiting    the animal is playing on the big screen
//   idle       the big screen shows the idle animation
//
// Preview a screen without the ESP32: open index.html#active (or #idle, #waiting, #error-book, #win)

const TOTAL = 100;
const ACTIVE_MS = 5000;   // how long "active" stays
const OLD_NUMBER_MS = 2000; // how long the old number shows before the ping
const POLL_MS = 500;

const screens = document.querySelectorAll('[data-screen]');
const activeNumber = document.querySelector('.js-active-number');
const activeFill = document.querySelector('.js-active-fill');
let lastCount = null; // null = first answer, don't celebrate the count we start with
let activeUntil = 0;
let pingTimer = null;
let state = { count: 0, busy: false, full: false, error: false };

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
  if (Date.now() < activeUntil) show('active');
  else if (state.full) show('win');
  else if (state.error) show('error-book');
  else if (state.busy) show('waiting');
  else show('idle');
}

async function poll() {
  try {
    const timeout = AbortSignal.timeout ? AbortSignal.timeout(3000) : undefined; // don't hang forever
    const res = await fetch('/state', { cache: 'no-store', signal: timeout });
    // Answer looks like "12,1,0,0": count, animal playing, all 100 free, error
    const [count, busy, full, error] = (await res.text()).trim().split(',').map(Number);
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
  } catch (e) {
    // ESP32 didn't answer this time: keep showing what we have
  }
  render();
  setTimeout(poll, POLL_MS); // ask again once this answer is in
}

const preview = location.hash.slice(1);
if (preview && document.querySelector(`[data-screen="${preview}"]`)) {
  state.count = 11;
  showCount(10);
  if (preview === 'active') celebrate(10); // 10, then ping to 11
  show(preview);
} else {
  poll();
}
