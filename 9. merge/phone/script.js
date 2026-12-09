// Which screen the phone shows:
//   win        all 100 animals are free (after the 5 seconds of "active")
//   active     the counter just went up: 5 seconds, shows the new number
//   error-book the klep closed without a magic book (the ESP32 keeps it 8 seconds)
//   waiting    the animal is playing on the big screen
//   idle       the big screen shows the idle animation
//
// Preview a screen without the ESP32: open index.html#active (or #idle, #waiting, #error-book, #win)

const TOTAL = 100;
const ACTIVE_MS = 5000;
const POLL_MS = 500;

const screens = document.querySelectorAll('[data-screen]');
let lastCount = null; // null = first answer, don't celebrate the count we start with
let activeUntil = 0;
let state = { count: 0, busy: false, full: false, error: false };

function show(name) {
  for (const s of screens) s.hidden = s.dataset.screen !== name;
}

function showCount(count) {
  for (const el of document.querySelectorAll('.js-count')) el.textContent = count;
  for (const el of document.querySelectorAll('.js-left')) el.textContent = Math.max(TOTAL - count, 0);
  for (const el of document.querySelectorAll('.js-fill')) el.style.width = Math.min(count / TOTAL, 1) * 100 + '%';
}

function render() {
  const now = Date.now();
  if (now < activeUntil) show('active');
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
    if (lastCount !== null && count > lastCount) activeUntil = Date.now() + ACTIVE_MS; // new animal!
    if (lastCount !== null && count < lastCount) activeUntil = 0; // reset button
    lastCount = count;
    state = { count, busy: busy === 1, full: full === 1, error: error === 1 };
    showCount(count);
  } catch (e) {
    // ESP32 didn't answer this time: keep showing what we have
  }
  render();
  setTimeout(poll, POLL_MS); // ask again once this answer is in
}

const preview = location.hash.slice(1);
if (preview && document.querySelector(`[data-screen="${preview}"]`)) {
  showCount(10);
  show(preview);
} else {
  poll();
}
