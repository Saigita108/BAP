// Media lookup: tag text "Kitsune" -> animals/Kitsune.png, animals/kitsune.mp4, ...
const FOLDER = 'animals';
const IMAGE_EXT = ['png', 'jpg', 'jpeg', 'webp', 'gif', 'svg'];
const VIDEO_EXT = ['mp4', 'webm', 'mov'];
const IGNORE = ['scan nfc tag...', 'starting esp32-s3...', 'wi-fi started!', 'wi-fi failed!', 'ip address: 192.168.4.1'];

const img = document.getElementById('animal');
const video = document.getElementById('video');
const nameEl = document.getElementById('name');
const statusEl = document.getElementById('status');
const stage = document.getElementById('stage');

// Sound: background music loops the whole time (idle and animals),
// the magic sound plays each time a new animal appears
const music = new Audio('sounds/background.mp3');
music.loop = true;
music.volume = 1; // 0 = silent, 1 = full
const magic = new Audio('sounds/magic-SE.mp3');
magic.volume = 1;

// Browsers only allow sound after someone has clicked or pressed a key on the page.
// Try right away; if that's blocked, start the music on the first click or key press.
function startMusic() {
  music.play().catch(() => {});
}
startMusic();
document.addEventListener('click', startMusic);
document.addEventListener('keydown', startMusic);

function playMagic() {
  magic.currentTime = 0; // start from the beginning, also if it was still playing
  magic.play().catch(() => {});
}

// Idle animations: while nobody scans a tag, these play one after another in random order
const IDLE_CLIPS = ['griffin', 'jackalope', 'kitsune', 'pegasus', 'zeepaard'].map(n => `idle/idle-${n}.mp4`);
const idlePlayers = [...document.querySelectorAll('.idle-clip')];
let idleActive = 0;   // index of the player that is visible
let lastIdleClip = '';

function randomIdleClip() {
  const choices = IDLE_CLIPS.filter(c => c !== lastIdleClip); // never the same clip twice in a row
  lastIdleClip = choices[Math.floor(Math.random() * choices.length)] || IDLE_CLIPS[0];
  return lastIdleClip;
}
function activeIdle() { return idlePlayers[idleActive]; }
function hiddenIdle() { return idlePlayers[1 - idleActive]; }

// Load the next random clip in the hidden player, so the switch is instant
function preloadNextIdle() {
  const next = hiddenIdle();
  next.src = randomIdleClip();
  next.load();
}

// Current clip finished: show the preloaded one and prepare the one after it
function nextIdle() {
  const old = activeIdle();
  idleActive = 1 - idleActive;
  const now = activeIdle();
  now.currentTime = 0;
  now.play().catch(() => {});
  now.classList.add('active');
  old.classList.remove('active');
  old.pause();
  preloadNextIdle();
}

idlePlayers.forEach(p => {
  p.addEventListener('ended', () => { if (p === activeIdle()) nextIdle(); });
  // A clip that can't play: skip it instead of getting stuck
  p.addEventListener('error', () => { if (p === activeIdle() && p.getAttribute('src')) setTimeout(nextIdle, 500); });
});

activeIdle().src = randomIdleClip();
activeIdle().play().catch(() => {});
preloadNextIdle();

// How long an animal without a video stays on screen
const SHOW_SECONDS = 10;
const FADE_MS = 1000; // keep in sync with the #stage transition in the CSS
let idleTimer = null;
let fadeTimer = null;
let pauseTimer = null;
let busy = false; // true while an animal is on screen (until the idle animation is back)
let current = ''; // the animal on screen, sent to the board for the LED colour
// Animals scanned while another one was playing; shown one by one afterwards
const queue = [];

// Tell the ESP32 whether an animal is on screen, so it only counts scans we show
// Two ways to reach the board: through the laptop's dev server (works on
// iPad and every screen on the Wi-Fi), or directly over Web Serial (Chrome on the laptop)
let writer = null;  // Web Serial
let relay = false;  // laptop dev server
function tellBoard(state) {
  if (relay) fetch('/board/send', { method: 'POST', body: state }).catch(() => {});
  else if (writer) writer.write(new TextEncoder().encode(state + '\n')).catch(() => {});
}

// Fade the current animal out, revealing the idle animations again
function resetToIdle() {
  clearTimeout(idleTimer);
  clearTimeout(fadeTimer);
  clearTimeout(pauseTimer);
  // Another animal is waiting: go straight to it, without the idle animation in between
  if (queue.length) {
    busy = false;
    showAnimal(queue.shift());
    return;
  }
  activeIdle().play().catch(() => {});
  document.body.classList.remove('showing');
  fadeTimer = setTimeout(() => {
    clearStage();
    busy = false;
    // Someone scanned during the animation: show the next animal right away
    if (queue.length) {
      showAnimal(queue.shift());
      return;
    }
    tellBoard('idle'); // ready for the next tag
  }, FADE_MS);
}

function clearStage() {
  img.style.display = 'none';
  video.pause();
  video.style.display = 'none';
  video.removeAttribute('src');
  video.load();
  nameEl.textContent = '';
}

// A video plays once, then back to the waiting screen
video.addEventListener('ended', resetToIdle);
// If a video can't play, don't get stuck: go back to the waiting screen
video.addEventListener('error', () => { if (video.getAttribute('src')) resetToIdle(); });

function slug(text) {
  return text.trim().toLowerCase().replace(/[^a-z0-9]+/g, '-').replace(/^-|-$/g, '');
}

// Check that the file exists and really is an image/video
// (the dev server answers missing files with the HTML page)
async function exists(src) {
  try {
    const res = await fetch(src, { method: 'HEAD', cache: 'no-store' });
    const type = res.headers.get('content-type') || '';
    return res.ok && (type.startsWith('image/') || type.startsWith('video/'));
  } catch { return false; }
}

async function findMedia(text) {
  const names = [...new Set([text.trim(), slug(text)])].filter(Boolean);
  for (const name of names) {
    for (const ext of VIDEO_EXT) {
      const src = `${FOLDER}/${encodeURIComponent(name)}.${ext}`;
      if (await exists(src)) return { src, kind: 'video' };
    }
    for (const ext of IMAGE_EXT) {
      const src = `${FOLDER}/${encodeURIComponent(name)}.${ext}`;
      if (await exists(src)) return { src, kind: 'image' };
    }
  }
  return null;
}

async function showAnimal(text) {
  if (!slug(text)) return;
  if (busy) {
    queue.push(text);
    console.log(`Queued "${text}" — ${queue.length} waiting`);
    return;
  }
  busy = true;
  current = slug(text);
  tellBoard('busy:' + current); // the board picks the LED colour for this animal
  const media = await findMedia(text);
  clearTimeout(idleTimer);
  // No video: go back to the waiting screen after SHOW_SECONDS
  if (!media || media.kind !== 'video') {
    idleTimer = setTimeout(resetToIdle, SHOW_SECONDS * 1000);
  }

  clearStage();

  if (!media) {
    nameEl.textContent = text; // only show the name when there's no image/video
    console.warn(`No file found for "${text}" — add ${FOLDER}/${text.trim()}.png or .mp4`);
  } else if (media.kind === 'video') {
    video.src = media.src;
    video.style.display = 'block';
    video.play().catch(() => {});
  } else {
    img.src = media.src;
    img.alt = text;
    img.style.display = 'block';
  }
  // Soft crossfade from the idle animation to the animal
  document.body.classList.add('showing');
  playMagic();
  // Once the animal covers the screen, pause the idle video to save the laptop some work
  clearTimeout(pauseTimer);
  pauseTimer = setTimeout(() => {
    if (document.body.classList.contains('showing')) activeIdle().pause();
  }, FADE_MS);
}

// Reset: empty the queue, stop the current animal and tell the ESP32 to
// forget every scanned tag, so all animals can be shown again
function resetAll() {
  queue.length = 0;
  resetToIdle();
  tellBoard('reset');
  console.log(relay || writer ? 'Reset: queue, tag list and counter cleared' : 'Reset: queue cleared (board not connected)');
}
// No buttons on screen anymore. Keyboard shortcuts instead:
//   R = reset, C = connect the board over Web Serial (first time only), F = fullscreen
document.addEventListener('keydown', e => {
  if (e.key === 'r' || e.key === 'R') {
    if (confirm('Reset? The queue, the list of scanned tags and the counter will be emptied.')) resetAll();
  } else if ((e.key === 'c' || e.key === 'C') && !relay) {
    connectBoard();
  }
});

async function readLoop(port) {
  const decoder = new TextDecoderStream();
  port.readable.pipeTo(decoder.writable).catch(() => {});
  const reader = decoder.readable.getReader();
  let buffer = '';
  try {
    while (true) {
      const { value, done } = await reader.read();
      if (done) break;
      buffer += value;
      const lines = buffer.split(/\r?\n/);
      buffer = lines.pop();
      for (const raw of lines) {
        const line = raw.trim();
        // Only lines starting with "ANIMAL:" are animals; ignore everything
        // else the board prints (Wi-Fi messages, startup text, ...)
        if (!line.startsWith('ANIMAL:')) continue;
        const animal = line.slice('ANIMAL:'.length).trim();
        if (!animal) continue;
        console.log('Tag:', animal);
        showAnimal(animal);
      }
    }
  } catch (err) {
    console.error(err);
  } finally {
    reader.releaseLock();
    document.body.classList.remove('connected');
    statusEl.textContent = 'Disconnected — click Connect board';
  }
}

async function open(port) {
  await port.open({ baudRate: 115200 });
  document.body.classList.add('connected');
  statusEl.textContent = 'Connected';
  writer = port.writable.getWriter();
  tellBoard(busy ? 'busy:' + current : 'idle');
  readLoop(port);
}

document.getElementById('connect').addEventListener('click', connectBoard);
document.getElementById('bar').addEventListener('dblclick', e => e.stopPropagation()); // don't toggle fullscreen
async function connectBoard() {
  if (!('serial' in navigator)) {
    statusEl.textContent = 'Web Serial not supported — use Chrome or Edge';
    return;
  }
  try {
    await open(await navigator.serial.requestPort());
  } catch (err) {
    statusEl.textContent = `Could not connect: ${err.message}`;
  }
}

// Board through the laptop's dev server: animals arrive as live events
function useRelay() {
  relay = true;
  document.getElementById('connect').style.display = 'none'; // the laptop handles the USB
  const events = new EventSource('/board/events');
  events.addEventListener('animal', e => {
    console.log('Tag:', e.data);
    showAnimal(e.data);
  });
  events.addEventListener('status', e => {
    const ok = e.data === 'connected';
    document.body.classList.toggle('connected', ok);
    statusEl.textContent = ok ? 'Connected (via laptop)' : 'Board not found — plug it into the laptop';
    if (ok) tellBoard(busy ? 'busy:' + current : 'idle');
  });
  events.onerror = () => {
    document.body.classList.remove('connected');
    statusEl.textContent = 'Lost the laptop — reconnecting…';
  };
}

function useWebSerial() {
  // Reconnect automatically to a board that was allowed before
  if ('serial' in navigator) {
    navigator.serial.getPorts().then(ports => { if (ports[0]) open(ports[0]).catch(() => {}); });
    navigator.serial.addEventListener('connect', e => open(e.target).catch(() => {}));
  }
}

// Started with "npm run display"? Then the laptop holds the board: use that.
fetch('/board/status', { cache: 'no-store' })
  .then(res => res.ok ? res.text() : '')
  .then(text => (text === 'connected' || text === 'disconnected') ? useRelay() : useWebSerial())
  .catch(useWebSerial);
