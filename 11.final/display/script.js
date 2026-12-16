const FOLDER = 'animals';
const IMAGE_EXT = ['png', 'jpg', 'jpeg', 'webp', 'gif', 'svg'];
const VIDEO_EXT = ['mp4', 'webm', 'mov'];
const IGNORE = ['scan nfc tag...', 'starting esp32-s3...', 'wi-fi started!', 'wi-fi failed!', 'ip address: 192.168.4.1'];

const img = document.getElementById('animal');
const video = document.getElementById('video');
const nameEl = document.getElementById('name');
const statusEl = document.getElementById('status');
const stage = document.getElementById('stage');

const MUSIC_VOLUME = 1;
const WIN_VOLUME = 1;
const SOUND_FADE_MS = 1500;

const music = new Audio('sounds/background.wav');
music.loop = true;
music.volume = MUSIC_VOLUME;
const magic = new Audio('sounds/magic-SE.mp3');
magic.volume = 1;
const winSound = new Audio('sounds/win.wav');
winSound.volume = WIN_VOLUME;

const fades = new Map();
function fadeTo(audio, target) {
  clearInterval(fades.get(audio));
  if (target > 0 && audio.paused) {
    audio.volume = 0;
    audio.play().catch(() => {});
  }
  const from = audio.volume;
  const start = performance.now();
  fades.set(audio, setInterval(() => {
    const k = Math.min((performance.now() - start) / SOUND_FADE_MS, 1);
    audio.volume = from + (target - from) * k;
    if (k < 1) return;
    clearInterval(fades.get(audio));
    if (target === 0) audio.pause();
  }, 30));
}

function musicBack() {
  if (!music.paused) return;
  fadeTo(winSound, 0);
  fadeTo(music, MUSIC_VOLUME);
}
winSound.addEventListener('timeupdate', () => {
  if (winSound.duration - winSound.currentTime < SOUND_FADE_MS / 1000) musicBack();
});
winSound.addEventListener('ended', musicBack);

function startMusic() {
  if (!winSound.paused || !music.paused) return;
  fadeTo(music, MUSIC_VOLUME);
}
startMusic();
document.addEventListener('click', startMusic);
document.addEventListener('keydown', startMusic);

function playMagic() {
  magic.currentTime = 0;
  magic.play().catch(() => {});
}

function playWin() {
  fadeTo(music, 0);
  winSound.pause();
  winSound.currentTime = 0;
  fadeTo(winSound, WIN_VOLUME);
}

const WIN = '__win__';
function showWin() {
  console.log('All books found: win!');
  showAnimal(WIN);
}

const idleVideo = document.getElementById('idle');

const SHOW_SECONDS = 10;
const FADE_MS = 1000;
let idleTimer = null;
let fadeTimer = null;
let pauseTimer = null;
let busy = false;
let current = '';
const queue = [];

let writer = null;
let relay = false;
function tellBoard(state) {
  if (relay) fetch('/board/send', { method: 'POST', body: state }).catch(() => {});
  else if (writer) writer.write(new TextEncoder().encode(state + '\n')).catch(() => {});
}

function resetToIdle() {
  clearTimeout(idleTimer);
  clearTimeout(fadeTimer);
  clearTimeout(pauseTimer);
  if (queue.length) {
    busy = false;
    showAnimal(queue.shift());
    return;
  }
  idleVideo.play().catch(() => {});
  document.body.classList.remove('showing');
  fadeTimer = setTimeout(() => {
    clearStage();
    busy = false;
    if (queue.length) {
      showAnimal(queue.shift());
      return;
    }
    tellBoard('idle');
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

video.addEventListener('ended', resetToIdle);
video.addEventListener('error', () => { if (video.getAttribute('src')) resetToIdle(); });

function slug(text) {
  return text.trim().toLowerCase().replace(/[^a-z0-9]+/g, '-').replace(/^-|-$/g, '');
}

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
  const isWin = text === WIN;
  current = slug(text);
  tellBoard('busy:' + current);
  const media = isWin ? { src: `${FOLDER}/win.mp4`, kind: 'video' } : await findMedia(text);
  clearTimeout(idleTimer);
  if (!media || media.kind !== 'video') {
    idleTimer = setTimeout(resetToIdle, SHOW_SECONDS * 1000);
  }

  clearStage();

  if (!media) {
    nameEl.textContent = text;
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
  document.body.classList.add('showing');
  if (isWin) playWin();
  else playMagic();
  clearTimeout(pauseTimer);
  pauseTimer = setTimeout(() => {
    if (document.body.classList.contains('showing')) idleVideo.pause();
  }, FADE_MS);
}

function resetAll() {
  queue.length = 0;
  resetToIdle();
  tellBoard('reset');
  console.log(relay || writer ? 'Reset: queue, tag list and counter cleared' : 'Reset: queue cleared (board not connected)');
}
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
        if (line === 'WIN') { showWin(); continue; }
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
document.getElementById('bar').addEventListener('dblclick', e => e.stopPropagation());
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

function useRelay() {
  relay = true;
  document.getElementById('connect').style.display = 'none';
  const events = new EventSource('/board/events');
  events.addEventListener('animal', e => {
    console.log('Tag:', e.data);
    showAnimal(e.data);
  });
  events.addEventListener('win', showWin);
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
  if ('serial' in navigator) {
    navigator.serial.getPorts().then(ports => { if (ports[0]) open(ports[0]).catch(() => {}); });
    navigator.serial.addEventListener('connect', e => open(e.target).catch(() => {}));
  }
}

fetch('/board/status', { cache: 'no-store' })
  .then(res => res.ok ? res.text() : '')
  .then(text => (text === 'connected' || text === 'disconnected') ? useRelay() : useWebSerial())
  .catch(useWebSerial);
