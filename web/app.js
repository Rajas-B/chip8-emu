import createChip8 from './chip8-web.js';

// Games from John Earnest's CHIP-8 Archive (CC0); see web/games/CREDITS.md.
// variant: 0 = CHIP-8, 1 = SUPER-CHIP, 2 = XO-CHIP. These games were written in Octo, whose default
// behaviour matches the XO-CHIP quirk preset.
// speed: instructions per 60 Hz frame, taken from each game's archive entry.
// controls: CHIP-8 key -> label shown on the keypad.
const MOVE_KEYS = { 0x5: 'Up', 0x7: 'Left', 0x8: 'Down', 0x9: 'Right' };
const GAMES = [
  { name: 'Br8kout', file: 'games/br8kout.ch8', variant: 2, speed: 7, controls: { 0x7: 'Left', 0x9: 'Right' } },
  { name: 'Snek', file: 'games/snek.ch8', variant: 2, speed: 1000, controls: MOVE_KEYS },
  { name: 'Super Pong', file: 'games/superpong.ch8', variant: 2, speed: 30, controls: { ...MOVE_KEYS, 0x6: 'Reset' } },
  { name: 'Slippery Slope', file: 'games/slipperyslope.ch8', variant: 2, speed: 30, controls: { ...MOVE_KEYS, 0x6: 'Reset' } },
  { name: 'Flight Runner', file: 'games/flightrunner.ch8', variant: 2, speed: 15, controls: MOVE_KEYS },
  { name: 'Cave Explorer', file: 'games/caveexplorer.ch8', variant: 2, speed: 20, controls: { ...MOVE_KEYS, 0x6: 'Grab', 0x4: 'Retry' } },
];

const TIMER_HZ = 60;
const SPEED_OPTIONS = [7, 10, 15, 20, 30, 50, 100, 200, 500, 1000];
const DEFAULT_SPEED = 10; // 600 instructions per second, like the desktop build
const TICK_SECONDS = 1 / TIMER_HZ;
const MAX_FRAME_SECONDS = 0.1;
// a quick tap stays down in the emulator until the program checks that key, fix for lag in key input
const MAX_TAP_HOLD_TICKS = 15;

// CHIP-8 hex keypad layout
const KEYPAD_LAYOUT = [0x1, 0x2, 0x3, 0xc, 0x4, 0x5, 0x6, 0xd, 0x7, 0x8, 0x9, 0xe, 0xa, 0x0, 0xb, 0xf];

// same physical keys
const KEYBOARD_MAP = {
  Digit1: 0x1, Digit2: 0x2, Digit3: 0x3, Digit4: 0xc,
  KeyQ: 0x4, KeyW: 0x5, KeyE: 0x6, KeyR: 0xd,
  KeyA: 0x7, KeyS: 0x8, KeyD: 0x9, KeyF: 0xe,
  KeyZ: 0xa, KeyX: 0x0, KeyC: 0xb, KeyV: 0xf,
};
// Keyboard key shown for each CHIP-8 key, e.g. 0x5 -> 'W'.
const KEYBOARD_HINT = {};
for (const [code, key] of Object.entries(KEYBOARD_MAP)) KEYBOARD_HINT[key] = code.replace(/^(Digit|Key)/, '');

const $ = (id) => document.getElementById(id);
const canvas = $('screen');
const statusEl = $('status');
const gameSelect = $('game');
const variantSelect = $('variant');
const speedSelect = $('speed');
const keypadEl = $('keypad');
const fileInput = $('file');
const muteButton = $('mute');
const screenTitle = $('screen-title');
const keyboardHint = $('hint-keyboard');
const touchHint = $('hint-touch');
const DEFAULT_KEYBOARD_HINT = keyboardHint.textContent;
const DEFAULT_TOUCH_HINT = touchHint.textContent;

const ctx = canvas.getContext('2d');
const image = ctx.createImageData(canvas.width, canvas.height);
const imagePixels = new Uint32Array(image.data.buffer);
const PIXEL_ON = 0xffffffff;
const PIXEL_OFF = 0xff000000;

let chip8 = null;
let currentRom = null;
let running = false;
let lastTime = null;
let timerAccumulator = 0;
let cyclesPerTick = DEFAULT_SPEED;
let tickCount = 0;

function showStatus(message) {
  statusEl.textContent = message;
  statusEl.hidden = !message;
}

// ---------- display ----------

function drawScreen() {
  const address = chip8._chip8_display();
  const display = chip8.HEAPU8.subarray(address, address + imagePixels.length);
  for (let i = 0; i < display.length; i++) {
    imagePixels[i] = display[i] ? PIXEL_ON : PIXEL_OFF;
  }
  ctx.putImageData(image, 0, 0);
}

// ---------- sound ----------

let audioCtx = null;
let beepGain = null;
let muted = false;
let beeping = false;

// browser locks audio to start after a user gesture, audio unlock on first tap or key press
function unlockAudio() {
  if (!audioCtx) {
    audioCtx = new AudioContext();
    const oscillator = audioCtx.createOscillator();
    oscillator.type = 'square';
    oscillator.frequency.value = 440;
    beepGain = audioCtx.createGain();
    beepGain.gain.value = 0;
    oscillator.connect(beepGain).connect(audioCtx.destination);
    oscillator.start();
  }
  if (audioCtx.state === 'suspended') audioCtx.resume();
}

function setBeep(on) {
  beeping = on;
  if (!beepGain) return;
  beepGain.gain.setTargetAtTime(on && !muted ? 0.06 : 0, audioCtx.currentTime, 0.005);
}

// ---------- input ----------

// A CHIP-8 key is held while any finger, mouse button, or keyboard key is holding it
const keyHolders = Array.from({ length: 16 }, () => new Set());
const keyButtons = [];
const pointerKeys = new Map();

function setHeld(key, holder, held) {
  const holders = keyHolders[key];
  const wasPressed = holders.size > 0;
  if (held) holders.add(holder);
  else holders.delete(holder);
  const pressed = holders.size > 0;
  if (pressed === wasPressed) return;

  keyButtons[key].classList.toggle('pressed', pressed);
  if (pressed) {
    releaseAtTick[key] = 0;
    awaitingRead[key] = true;
    setEmulatorKey(key, true);
  } else if (awaitingRead[key] && running) {
    // a quick tap releases the key before the emulator is able to read that key: keep it down until it does (see applyKeyReads).
    releaseAtTick[key] = tickCount + MAX_TAP_HOLD_TICKS;
  } else {
    setEmulatorKey(key, false);
  }
  if (pressed && navigator.vibrate) navigator.vibrate(8);
}

// emulator key state, can lag behind on screen key in case of a quick tap.
const awaitingRead = new Array(16).fill(false);
const releaseAtTick = new Array(16).fill(0);

function setEmulatorKey(key, down) {
  if (chip8) chip8._chip8_set_key(key, down ? 1 : 0);
}

// called after every 60 Hz tick, releases the key taps that the emulator has now seen
function applyKeyReads() {
  const reads = chip8._chip8_take_key_reads();
  for (let key = 0; key < 16; key++) {
    if (reads & (1 << key)) awaitingRead[key] = false;
    if (releaseAtTick[key] && (!awaitingRead[key] || tickCount >= releaseAtTick[key])) {
      releaseAtTick[key] = 0;
      awaitingRead[key] = false;
      setEmulatorKey(key, false);
    }
  }
}

// syncs emulator keys with on screen keys, dropping any pending tap releases.
function syncEmulatorKeys() {
  keyHolders.forEach((holders, key) => {
    awaitingRead[key] = false;
    releaseAtTick[key] = 0;
    setEmulatorKey(key, holders.size > 0);
  });
}

function releaseAllKeys() {
  pointerKeys.clear();
  keyHolders.forEach((holders, key) => {
    [...holders].forEach((holder) => setHeld(key, holder, false));
  });
  syncEmulatorKeys();
}

function keyFromElement(element) {
  const button = element && element.closest ? element.closest('.key') : null;
  return button ? Number(button.dataset.key) : null;
}

function movePointer(pointerId, key) {
  const previous = pointerKeys.get(pointerId);
  if (previous === key) return;
  if (previous !== null && previous !== undefined) setHeld(previous, pointerId, false);
  pointerKeys.set(pointerId, key);
  if (key !== null) setHeld(key, pointerId, true);
}

function buildKeypad() {
  for (const key of KEYPAD_LAYOUT) {
    const button = document.createElement('button');
    button.type = 'button';
    button.className = 'key';
    button.tabIndex = -1;
    button.dataset.key = key;
    button.setAttribute('aria-label', `Key ${key.toString(16).toUpperCase()}`);
    button.innerHTML = `<span class="label" aria-hidden="true"></span>${key.toString(16).toUpperCase()}`
      + `<span class="hint" aria-hidden="true">${KEYBOARD_HINT[key]}</span>`;
    keyButtons[key] = button;
    keypadEl.append(button);
  }

  keypadEl.addEventListener('pointerdown', (event) => {
    const key = keyFromElement(event.target);
    if (key === null) return;
    event.preventDefault();
    unlockAudio();
    // Touch pointers are captured by the first element they touch. Releasing the capture lets a
    // finger slide from one key to the next, which games with directional keys rely on.
    if (keypadEl.hasPointerCapture(event.pointerId)) keypadEl.releasePointerCapture(event.pointerId);
    if (event.target.hasPointerCapture && event.target.hasPointerCapture(event.pointerId)) {
      event.target.releasePointerCapture(event.pointerId);
    }
    movePointer(event.pointerId, key);
  });

  keypadEl.addEventListener('pointerover', (event) => {
    if (pointerKeys.has(event.pointerId)) movePointer(event.pointerId, keyFromElement(event.target));
  });

  keypadEl.addEventListener('pointerleave', (event) => {
    if (pointerKeys.has(event.pointerId)) movePointer(event.pointerId, null);
  });

  const endPointer = (event) => {
    if (!pointerKeys.has(event.pointerId)) return;
    movePointer(event.pointerId, null);
    pointerKeys.delete(event.pointerId);
  };
  window.addEventListener('pointerup', endPointer);
  window.addEventListener('pointercancel', endPointer);

  keypadEl.addEventListener('contextmenu', (event) => event.preventDefault());
}

function handleKeyboard(event, held) {
  const key = KEYBOARD_MAP[event.code];
  if (key === undefined || event.ctrlKey || event.metaKey || event.altKey) return;
  event.preventDefault();
  if (held) unlockAudio();
  setHeld(key, event.code, held);
}

// ---------- emulation ----------

function setSpeed(speed) {
  cyclesPerTick = speed;
  speedSelect.value = String(speed);
}

// games in game catalog have highlighted keys (constants), other games show all keys plainlu
function showControls(controls) {
  keyButtons.forEach((button, key) => {
    const label = controls ? controls[key] : undefined;
    button.querySelector('.label').textContent = label || '';
    button.classList.toggle('unused', Boolean(controls) && !label);
  });
  if (controls) {
    // Movement keys (W A S D) first, then the rest.
    const isMove = (key) => key in MOVE_KEYS;
    const keys = Object.keys(controls).map(Number).sort((a, b) => (isMove(b) - isMove(a)) || a - b);
    keyboardHint.textContent = keys.map((key) => `${KEYBOARD_HINT[key]}:${controls[key]}`).join(' ');
    touchHint.textContent = 'Tap the labelled keys';
  } else {
    keyboardHint.textContent = DEFAULT_KEYBOARD_HINT;
    touchHint.textContent = DEFAULT_TOUCH_HINT;
  }
}

function startRom(bytes, variant, title, speed) {
  if (bytes.length > chip8._chip8_rom_capacity()) {
    showStatus('That ROM is too large for CHIP-8 memory.');
    running = false;
    return;
  }
  chip8.HEAPU8.set(bytes, chip8._chip8_rom_buffer());
  if (!chip8._chip8_load_rom(bytes.length, variant)) {
    showStatus('Could not load that ROM.');
    running = false;
    return;
  }

  currentRom = bytes;
  if (title) screenTitle.textContent = title;
  variantSelect.value = String(variant);
  if (speed) setSpeed(speed);
  // reset() cleared the emulator's keys; re-apply the ones still held.
  syncEmulatorKeys();
  setBeep(false);
  drawScreen();
  timerAccumulator = 0;
  lastTime = null;
  running = true;
  showStatus('');
}

async function loadGame(index) {
  const game = GAMES[index];
  running = false;
  showStatus(`Loading ${game.name}\u2026`);
  try {
    const response = await fetch(game.file);
    if (!response.ok) throw new Error(`HTTP ${response.status}`);
    startRom(new Uint8Array(await response.arrayBuffer()), game.variant, game.name, game.speed);
    showControls(game.controls);
  } catch (error) {
    console.error(error);
    showStatus(`Could not download ${game.name}.`);
  }
}

// runs once per screen refresh. Each 60 Hz tick runs `cyclesPerTick` instructions and then updates
// the timers, so the speed stays the same on 60 Hz, 120 Hz, and 144 Hz screens
function frame(now) {
  requestAnimationFrame(frame);
  if (!running) return;

  if (lastTime === null) lastTime = now;
  const elapsed = Math.min((now - lastTime) / 1000, MAX_FRAME_SECONDS);
  lastTime = now;

  timerAccumulator += elapsed;
  while (timerAccumulator >= TICK_SECONDS) {
    chip8._chip8_run_cycles(cyclesPerTick);
    chip8._chip8_tick_timers();
    tickCount++;
    applyKeyReads();
    timerAccumulator -= TICK_SECONDS;
  }

  const shouldBeep = chip8._chip8_sound_active() === 1;
  if (shouldBeep !== beeping) setBeep(shouldBeep);
  if (chip8._chip8_take_draw_flag()) drawScreen();
}

// ---------- setup ----------

function setupControls() {
  GAMES.forEach((game, index) => gameSelect.add(new Option(game.name, String(index))));
  SPEED_OPTIONS.forEach((speed) => {
    const hz = speed * TIMER_HZ;
    speedSelect.add(new Option(hz >= 1000 ? `${hz / 1000}kHz` : `${hz}Hz`, String(speed)));
  });
  setSpeed(DEFAULT_SPEED);

  speedSelect.addEventListener('change', () => {
    speedSelect.blur();
    setSpeed(Number(speedSelect.value));
  });

  gameSelect.addEventListener('change', () => {
    unlockAudio();
    gameSelect.blur(); // otherwise letter keys would change the selected game
    if (gameSelect.value !== '') loadGame(Number(gameSelect.value));
  });

  variantSelect.addEventListener('change', () => {
    variantSelect.blur();
    if (currentRom) startRom(currentRom, Number(variantSelect.value));
  });

  $('restart').addEventListener('click', (event) => {
    event.currentTarget.blur();
    unlockAudio();
    if (currentRom) startRom(currentRom, Number(variantSelect.value));
  });

  $('open').addEventListener('click', (event) => {
    event.currentTarget.blur();
    unlockAudio();
    fileInput.click();
  });

  fileInput.addEventListener('change', async () => {
    const file = fileInput.files[0];
    fileInput.value = '';
    if (!file) return;
    if (!gameSelect.querySelector('option[value=""]')) {
      gameSelect.add(new Option('Your ROM', ''));
    }
    const customOption = gameSelect.querySelector('option[value=""]');
    customOption.textContent = file.name;
    gameSelect.value = '';
    showControls(null);
    startRom(new Uint8Array(await file.arrayBuffer()), Number(variantSelect.value), file.name);
  });

  muteButton.addEventListener('click', () => {
    muted = !muted;
    muteButton.setAttribute('aria-pressed', String(muted));
    muteButton.textContent = muted ? 'Snd:Off' : 'Snd:On';
    muteButton.blur();
    unlockAudio();
    setBeep(beeping);
  });

  window.addEventListener('keydown', (event) => handleKeyboard(event, true));
  window.addEventListener('keyup', (event) => handleKeyboard(event, false));
  window.addEventListener('blur', releaseAllKeys);
  document.addEventListener('visibilitychange', () => {
    if (document.hidden) {
      releaseAllKeys();
      setBeep(false);
    }
  });
}

async function main() {
  buildKeypad();
  setupControls();
  try {
    chip8 = await createChip8();
  } catch (error) {
    console.error(error);
    showStatus('This browser could not start WebAssembly.');
    return;
  }
  requestAnimationFrame(frame);
  loadGame(0);
}

main();
