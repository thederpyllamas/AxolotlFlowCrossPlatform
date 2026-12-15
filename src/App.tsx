import React, { useCallback, useEffect, useRef, useState } from 'react';
import { Download, Upload, Maximize2, X, CheckCircle2, AlertCircle, Database } from 'lucide-react';

interface SaveStageRecord {
  id: number;
  bestScore: number;
  bestStars: number;
}

interface PortableSaveData {
  schemaVersion: 1;
  game: 'axolotl-flow';
  progression: {
    highestUnlockedLevel: number;
    currentStageId: number;
    completedLevels: number[];
    stageRecords: SaveStageRecord[];
  };
  boosters: {
    addTray: number;
    hand: number;
    shuffle: number;
    superShooter: number;
  };
  preferences: {
    soundEnabled: boolean;
    colorblindMode: boolean;
    fastSpeed: boolean;
    showFps: boolean;
  };
}

interface AxolotlWasmModule {
  _malloc: (size: number) => number;
  _free: (ptr: number) => void;
  HEAPU8: Uint8Array;
  HEAP16: Int16Array;
  UTF8ToString: (ptr: number) => string;
  stringToUTF8: (str: string, outPtr: number, maxBytesToWrite: number) => void;
  lengthBytesUTF8: (str: string) => number;
  _axolotl_load_asset_pack: (ptr: number, compLen: number, rawLen: number) => number;
  _axolotl_init: (selPtr: number, w: number, h: number) => number;
  _axolotl_resize: (w: number, h: number) => void;
  _axolotl_render_frame: (dt: number) => void;
  _axolotl_touch_down: (x: number, y: number) => void;
  _axolotl_touch_dragged: (x: number, y: number) => void;
  _axolotl_touch_up: (x: number, y: number) => void;
  _axolotl_scroll: (deltaY: number) => void;
  _axolotl_render_audio: (ptr: number, frameCount: number) => void;
  _axolotl_export_save_json: () => number;
  _axolotl_import_save_json: (ptr: number) => number;
  _axolotl_on_save_export_done: (success: number) => void;
  _axolotl_on_save_import_done: (success: number, ptr: number) => number;
  _axolotl_open_save_modal: () => void;
  _axolotl_get_progress_summary: () => number;
  _axolotl_pause: () => void;
  _axolotl_resume: () => void;
}

declare global {
  interface Window {
    __AXOLOTL_ASSET_PACK?: {
      fileCount: number;
      rawBytes: number;
      compressedBytes: number;
      base64: string;
    };
    createAxolotlModule?: () => Promise<AxolotlWasmModule>;
    __axolotlSaveExport?: (filename: string, payload: string) => boolean;
    __axolotlSaveImport?: () => boolean;
    __axolotlRefreshHz?: number;
  }
}

const PREF_PREFIX = 'axolotl_flow_pref:';
const TOTAL_STAGES = 944;

function readPref(key: string, defVal: string): string {
  try {
    const v = window.localStorage.getItem(PREF_PREFIX + key);
    return v === null ? defVal : v;
  } catch {
    return defVal;
  }
}

function writePref(key: string, val: string): void {
  try {
    window.localStorage.setItem(PREF_PREFIX + key, val);
  } catch {
    // Ignore private browsing storage restrictions
  }
}

function readLocalSaveFromStorage(): PortableSaveData {
  const completedRaw = readPref('completed_levels', '');
  const completedSet = new Set<number>();
  let highest = Math.max(1, Math.min(TOTAL_STAGES, parseInt(readPref('highest_unlocked_level', '1'), 10) || 1));

  if (completedRaw) {
    for (const tok of completedRaw.split(',')) {
      const id = parseInt(tok.trim(), 10);
      if (id >= 1 && id <= TOTAL_STAGES) {
        completedSet.add(id);
        if (id + 1 <= TOTAL_STAGES) highest = Math.max(highest, id + 1);
      }
    }
  }

  const records: SaveStageRecord[] = [];
  const recRaw = readPref('stage_records', '');
  if (recRaw) {
    for (const tok of recRaw.split(',')) {
      const parts = tok.split(':');
      if (parts.length === 3) {
        const id = parseInt(parts[0], 10);
        const bestScore = Math.max(0, parseInt(parts[1], 10) || 0);
        const bestStars = Math.max(0, Math.min(3, parseInt(parts[2], 10) || 0));
        if (id >= 1 && id <= TOTAL_STAGES && (bestScore > 0 || bestStars > 0)) {
          records.push({ id, bestScore, bestStars });
          completedSet.add(id);
          if (id + 1 <= TOTAL_STAGES) highest = Math.max(highest, id + 1);
        }
      }
    }
  }

  records.sort((a, b) => a.id - b.id);
  const completedLevels = Array.from(completedSet).sort((a, b) => a - b);
  const currentStageId = Math.max(1, Math.min(highest, parseInt(readPref('current_stage_id', String(highest)), 10) || highest));

  return {
    schemaVersion: 1,
    game: 'axolotl-flow',
    progression: {
      highestUnlockedLevel: highest,
      currentStageId,
      completedLevels,
      stageRecords: records,
    },
    boosters: {
      addTray: Math.max(0, Math.min(99, parseInt(readPref('chg_add_tray', '2'), 10) || 2)),
      hand: Math.max(0, Math.min(99, parseInt(readPref('chg_hand', '2'), 10) || 2)),
      shuffle: Math.max(0, Math.min(99, parseInt(readPref('chg_shuffle', '2'), 10) || 2)),
      superShooter: Math.max(0, Math.min(99, parseInt(readPref('chg_blast', '2'), 10) || 2)),
    },
    preferences: {
      soundEnabled: readPref('sound_enabled', 'true') !== 'false',
      colorblindMode: readPref('colorblind', 'false') === 'true',
      fastSpeed: readPref('fast_speed', 'false') === 'true',
      showFps: readPref('show_fps', 'false') === 'true',
    },
  };
}

function validateAndStoreLocalSave(rawText: string): PortableSaveData | null {
  try {
    const parsed = JSON.parse(rawText) as Partial<PortableSaveData>;
    if (!parsed || parsed.game !== 'axolotl-flow' || parsed.schemaVersion !== 1 || !parsed.progression) {
      return null;
    }

    let highest = Math.max(1, Math.min(TOTAL_STAGES, Number(parsed.progression.highestUnlockedLevel) || 1));
    const completedSet = new Set<number>();
    if (Array.isArray(parsed.progression.completedLevels)) {
      for (const rawId of parsed.progression.completedLevels) {
        const id = Number(rawId);
        if (Number.isInteger(id) && id >= 1 && id <= TOTAL_STAGES) {
          completedSet.add(id);
          if (id + 1 <= TOTAL_STAGES) highest = Math.max(highest, id + 1);
        }
      }
    }

    const recMap = new Map<number, SaveStageRecord>();
    if (Array.isArray(parsed.progression.stageRecords)) {
      for (const r of parsed.progression.stageRecords) {
        if (!r || typeof r !== 'object') continue;
        const id = Number(r.id);
        if (!Number.isInteger(id) || id < 1 || id > TOTAL_STAGES) continue;
        const bestScore = Math.max(0, Math.floor(Number(r.bestScore) || 0));
        const bestStars = Math.max(0, Math.min(3, Math.floor(Number(r.bestStars) || 0)));
        if (bestScore > 0 || bestStars > 0) {
          recMap.set(id, { id, bestScore, bestStars });
          completedSet.add(id);
          if (id + 1 <= TOTAL_STAGES) highest = Math.max(highest, id + 1);
        }
      }
    }

    const currentStageId = Math.max(1, Math.min(highest, Math.floor(Number(parsed.progression.currentStageId) || highest)));
    const boosters = {
      addTray: Math.max(0, Math.min(99, Math.floor(Number(parsed.boosters?.addTray ?? 2)))),
      hand: Math.max(0, Math.min(99, Math.floor(Number(parsed.boosters?.hand ?? 2)))),
      shuffle: Math.max(0, Math.min(99, Math.floor(Number(parsed.boosters?.shuffle ?? 2)))),
      superShooter: Math.max(0, Math.min(99, Math.floor(Number(parsed.boosters?.superShooter ?? 2)))),
    };
    const preferences = {
      soundEnabled: parsed.preferences?.soundEnabled !== false,
      colorblindMode: Boolean(parsed.preferences?.colorblindMode),
      fastSpeed: Boolean(parsed.preferences?.fastSpeed),
      showFps: Boolean(parsed.preferences?.showFps),
    };

    const completedSorted = Array.from(completedSet).sort((a, b) => a - b);
    const recordsSorted = Array.from(recMap.values()).sort((a, b) => a.id - b.id);

    writePref('highest_unlocked_level', String(highest));
    writePref('current_stage_id', String(currentStageId));
    writePref('completed_levels', completedSorted.join(','));
    writePref('stage_records', recordsSorted.map((r) => `${r.id}:${r.bestScore}:${r.bestStars}`).join(','));
    writePref('chg_add_tray', String(boosters.addTray));
    writePref('chg_hand', String(boosters.hand));
    writePref('chg_shuffle', String(boosters.shuffle));
    writePref('chg_blast', String(boosters.superShooter));
    writePref('sound_enabled', preferences.soundEnabled ? 'true' : 'false');
    writePref('colorblind', preferences.colorblindMode ? 'true' : 'false');
    writePref('fast_speed', preferences.fastSpeed ? 'true' : 'false');
    writePref('show_fps', preferences.showFps ? 'true' : 'false');

    return {
      schemaVersion: 1,
      game: 'axolotl-flow',
      progression: {
        highestUnlockedLevel: highest,
        currentStageId,
        completedLevels: completedSorted,
        stageRecords: recordsSorted,
      },
      boosters,
      preferences,
    };
  } catch {
    return null;
  }
}

function summarizeSave(save: PortableSaveData): string {
  const starMap = new Map<number, number>();
  for (const r of save.progression.stageRecords) {
    starMap.set(r.id, r.bestStars > 0 ? r.bestStars : 1);
  }
  let stars = 0;
  for (const id of save.progression.completedLevels) {
    stars += starMap.get(id) ?? 1;
  }
  return `Cleared ${save.progression.completedLevels.length}/${TOTAL_STAGES} · Stars ${stars} · Lv ${save.progression.highestUnlockedLevel}`;
}

function triggerJsonDownload(filename: string, payload: string): void {
  const blob = new Blob([payload], { type: 'application/json' });
  const url = URL.createObjectURL(blob);
  const link = document.createElement('a');
  link.href = url;
  link.download = filename;
  document.body.appendChild(link);
  link.click();
  document.body.removeChild(link);
  window.setTimeout(() => URL.revokeObjectURL(url), 1000);
}

function loadClassicScript(src: string): Promise<void> {
  return new Promise((resolve, reject) => {
    const el = document.createElement('script');
    el.src = src;
    el.async = true;
    el.onload = () => resolve();
    el.onerror = () => reject(new Error(`Missing ${src}`));
    document.head.appendChild(el);
  });
}

export default function App() {
  const canvasRef = useRef<HTMLCanvasElement | null>(null);
  const frameRef = useRef<HTMLDivElement | null>(null);
  const fileInputRef = useRef<HTMLInputElement | null>(null);
  const wasmRef = useRef<AxolotlWasmModule | null>(null);
  const audioCtxRef = useRef<AudioContext | null>(null);
  const audioPtrRef = useRef<number>(0);
  const draggingRef = useRef<boolean>(false);
  const canvasSizeRef = useRef<{ w: number; h: number }>({ w: 0, h: 0 });

  const [bootMode, setBootMode] = useState<'loading' | 'wasm-ready' | 'offline-packager-needed'>('loading');
  const [bootMessage, setBootMessage] = useState<string>('Checking compiled WebAssembly engine...');
  const [localSave, setLocalSave] = useState<PortableSaveData>(() => readLocalSaveFromStorage());
  const [summaryText, setSummaryText] = useState<string>(() => summarizeSave(readLocalSaveFromStorage()));
  const [backupOpen, setBackupOpen] = useState<boolean>(false);
  const [statusNote, setStatusNote] = useState<{ ok: boolean; text: string } | null>(null);

  const syncSummary = useCallback(() => {
    const mod = wasmRef.current;
    if (mod) {
      const txt = mod.UTF8ToString(mod._axolotl_get_progress_summary());
      if (txt) setSummaryText(txt);
    } else {
      const fresh = readLocalSaveFromStorage();
      setLocalSave(fresh);
      setSummaryText(summarizeSave(fresh));
    }
  }, []);

  const unlockAudio = useCallback(() => {
    const mod = wasmRef.current;
    if (!mod) return;
    if (!audioCtxRef.current) {
      const Ctx = window.AudioContext || (window as unknown as { webkitAudioContext: typeof AudioContext }).webkitAudioContext;
      if (!Ctx) return;
      let ctx: AudioContext;
      try {
        ctx = new Ctx({ sampleRate: 22050 });
      } catch {
        ctx = new Ctx();
      }
      const frames = 512;
      const ptr = mod._malloc(frames * 4);
      const proc = ctx.createScriptProcessor(frames, 0, 2);
      proc.onaudioprocess = (ev) => {
        const outL = ev.outputBuffer.getChannelData(0);
        const outR = ev.outputBuffer.getChannelData(1);
        const activeMod = wasmRef.current;
        if (!activeMod || !audioPtrRef.current) {
          outL.fill(0);
          outR.fill(0);
          return;
        }
        activeMod._axolotl_render_audio(audioPtrRef.current, frames);
        const heap = activeMod.HEAP16;
        const base = audioPtrRef.current >> 1;
        const inv = 1.0 / 32768.0;
        for (let i = 0; i < frames; i++) {
          outL[i] = heap[base + i * 2] * inv;
          outR[i] = heap[base + i * 2 + 1] * inv;
        }
      };
      proc.connect(ctx.destination);
      audioCtxRef.current = ctx;
      audioPtrRef.current = ptr;
    }
    if (audioCtxRef.current && audioCtxRef.current.state === 'suspended') {
      audioCtxRef.current.resume().catch(() => {});
    }
  }, []);

  useEffect(() => {
    let cancelled = false;
    let rafId = 0;

    window.__axolotlSaveExport = (filename: string, payload: string) => {
      triggerJsonDownload(filename || 'axolotl-flow-save.json', payload);
      setStatusNote({ ok: true, text: `Backup downloaded: ${filename}` });
      return true;
    };

    window.__axolotlSaveImport = () => {
      if (fileInputRef.current) {
        fileInputRef.current.value = '';
        fileInputRef.current.click();
        return true;
      }
      return false;
    };

    async function boot() {
      try {
        await loadClassicScript('/axolotl-assets.js');
        await loadClassicScript('/axolotl-wasm.js');
      } catch {
        if (!cancelled) {
          setBootMode('offline-packager-needed');
          setBootMessage('Wasm binary not compiled in this workspace yet. Run the Emscripten packager or use the GitHub Release single-file HTML build.');
        }
        return;
      }

      if (cancelled || !window.createAxolotlModule || !window.__AXOLOTL_ASSET_PACK) {
        if (!cancelled) {
          setBootMode('offline-packager-needed');
          setBootMessage('Compiled Wasm bundle was not found.');
        }
        return;
      }

      try {
        const mod = await window.createAxolotlModule();
        if (cancelled) return;
        wasmRef.current = mod;

        const pack = window.__AXOLOTL_ASSET_PACK;
        const bin = atob(pack.base64);
        const compBytes = new Uint8Array(bin.length);
        for (let i = 0; i < bin.length; i++) compBytes[i] = bin.charCodeAt(i);
        const ptr = mod._malloc(compBytes.length);
        mod.HEAPU8.set(compBytes, ptr);
        const unpacked = mod._axolotl_load_asset_pack(ptr, compBytes.length, pack.rawBytes);
        mod._free(ptr);
        if (!unpacked) {
          setBootMode('offline-packager-needed');
          setBootMessage('Failed to unpack compressed stage assets.');
          return;
        }

        const canvas = canvasRef.current;
        if (!canvas) return;
        const rect = canvas.getBoundingClientRect();
        const dpr = Math.min(window.devicePixelRatio || 1, 2.5);
        const w = Math.max(1, Math.round(rect.width * dpr));
        const h = Math.max(1, Math.round(rect.height * dpr));
        canvas.width = w;
        canvas.height = h;
        canvasSizeRef.current = { w, h };

        const sel = '#axolotl-canvas';
        const selLen = mod.lengthBytesUTF8(sel) + 1;
        const selPtr = mod._malloc(selLen);
        mod.stringToUTF8(sel, selPtr, selLen);
        const ok = mod._axolotl_init(selPtr, w, h);
        mod._free(selPtr);

        if (!ok) {
          setBootMode('offline-packager-needed');
          setBootMessage('WebGL 1.0 initialization failed in this browser.');
          return;
        }

        setBootMode('wasm-ready');
        syncSummary();

        let lastTs = performance.now();
        const tick = (now: number) => {
          if (cancelled) return;
          const dt = Math.min(0.1, Math.max(0.001, (now - lastTs) / 1000));
          lastTs = now;
          mod._axolotl_render_frame(dt);
          rafId = window.requestAnimationFrame(tick);
        };
        rafId = window.requestAnimationFrame(tick);
      } catch (err) {
        if (!cancelled) {
          setBootMode('offline-packager-needed');
          setBootMessage(err instanceof Error ? err.message : 'Unable to boot WebAssembly module.');
        }
      }
    }

    boot();

    const handleResize = () => {
      const canvas = canvasRef.current;
      const mod = wasmRef.current;
      if (!canvas || !mod) return;
      const rect = canvas.getBoundingClientRect();
      const dpr = Math.min(window.devicePixelRatio || 1, 2.5);
      const w = Math.max(1, Math.round(rect.width * dpr));
      const h = Math.max(1, Math.round(rect.height * dpr));
      if (w !== canvasSizeRef.current.w || h !== canvasSizeRef.current.h) {
        canvasSizeRef.current = { w, h };
        canvas.width = w;
        canvas.height = h;
        mod._axolotl_resize(w, h);
      }
    };

    const handleDelayedResize = () => {
      handleResize();
      window.setTimeout(handleResize, 120);
      window.setTimeout(handleResize, 320);
    };

    const handleVisibility = () => {
      const mod = wasmRef.current;
      if (!mod) return;
      if (document.hidden) mod._axolotl_pause();
      else {
        mod._axolotl_resume();
        handleResize();
      }
    };

    const handleGestureAudio = () => {
      unlockAudio();
    };

    let ro: ResizeObserver | null = null;
    if (typeof ResizeObserver !== 'undefined' && frameRef.current) {
      ro = new ResizeObserver(() => handleResize());
      ro.observe(frameRef.current);
    }

    window.addEventListener('resize', handleResize);
    window.addEventListener('orientationchange', handleDelayedResize);
    document.addEventListener('fullscreenchange', handleDelayedResize);
    document.addEventListener('webkitfullscreenchange', handleDelayedResize);
    document.addEventListener('visibilitychange', handleVisibility);
    window.addEventListener('touchend', handleGestureAudio, true);
    window.addEventListener('click', handleGestureAudio, true);

    return () => {
      cancelled = true;
      window.cancelAnimationFrame(rafId);
      if (ro) ro.disconnect();
      window.removeEventListener('resize', handleResize);
      window.removeEventListener('orientationchange', handleDelayedResize);
      document.removeEventListener('fullscreenchange', handleDelayedResize);
      document.removeEventListener('webkitfullscreenchange', handleDelayedResize);
      document.removeEventListener('visibilitychange', handleVisibility);
      window.removeEventListener('touchend', handleGestureAudio, true);
      window.removeEventListener('click', handleGestureAudio, true);
    };
  }, [syncSummary, unlockAudio]);

  const toCanvasCoords = (clientX: number, clientY: number) => {
    const canvas = canvasRef.current;
    if (!canvas) return { x: 0, y: 0 };
    const rect = canvas.getBoundingClientRect();
    return {
      x: ((clientX - rect.left) * canvas.width) / Math.max(1, rect.width),
      y: ((clientY - rect.top) * canvas.height) / Math.max(1, rect.height),
    };
  };

  const handleExportBackup = () => {
    const mod = wasmRef.current;
    if (mod) {
      const json = mod.UTF8ToString(mod._axolotl_export_save_json());
      if (json) {
        triggerJsonDownload('axolotl-flow-save.json', json);
        mod._axolotl_on_save_export_done(1);
        setStatusNote({ ok: true, text: 'Backup downloaded: axolotl-flow-save.json' });
      }
      return;
    }
    const payload = JSON.stringify(readLocalSaveFromStorage(), null, 2);
    triggerJsonDownload('axolotl-flow-save.json', payload);
    setStatusNote({ ok: true, text: 'Backup downloaded: axolotl-flow-save.json' });
  };

  const handleImportClick = () => {
    if (fileInputRef.current) {
      fileInputRef.current.value = '';
      fileInputRef.current.click();
    }
  };

  const handleFileChange = (ev: React.ChangeEvent<HTMLInputElement>) => {
    const file = ev.target.files?.[0];
    const mod = wasmRef.current;
    if (!file) {
      if (mod) mod._axolotl_on_save_import_done(0, 0);
      return;
    }
    if (file.size > 2 * 1024 * 1024) {
      setStatusNote({ ok: false, text: 'Save file exceeds 2 MB limit.' });
      if (mod) mod._axolotl_on_save_import_done(0, 0);
      return;
    }

    const reader = new FileReader();
    reader.onload = () => {
      const text = String(reader.result ?? '');
      if (mod) {
        const len = mod.lengthBytesUTF8(text) + 1;
        const ptr = mod._malloc(len);
        mod.stringToUTF8(text, ptr, len);
        const ok = mod._axolotl_on_save_import_done(1, ptr);
        mod._free(ptr);
        syncSummary();
        setStatusNote({
          ok: Boolean(ok),
          text: ok ? 'Save backup restored!' : 'Invalid save file format.',
        });
      } else {
        const restored = validateAndStoreLocalSave(text);
        if (restored) {
          setLocalSave(restored);
          setSummaryText(summarizeSave(restored));
          setStatusNote({ ok: true, text: 'Save backup restored to browser storage!' });
        } else {
          setStatusNote({ ok: false, text: 'Invalid save file format.' });
        }
      }
    };
    reader.onerror = () => {
      if (mod) mod._axolotl_on_save_import_done(0, 0);
      setStatusNote({ ok: false, text: 'Unable to read selected file.' });
    };
    reader.readAsText(file);
  };

  const [isFullscreen, setIsFullscreen] = useState<boolean>(false);

  useEffect(() => {
    const syncAfterFs = () => {
      const canvas = canvasRef.current;
      const mod = wasmRef.current;
      if (!canvas || !mod) return;
      const rect = canvas.getBoundingClientRect();
      const dpr = Math.min(window.devicePixelRatio || 1, 2.5);
      const w = Math.max(1, Math.round(rect.width * dpr));
      const h = Math.max(1, Math.round(rect.height * dpr));
      if (w !== canvasSizeRef.current.w || h !== canvasSizeRef.current.h) {
        canvasSizeRef.current = { w, h };
        canvas.width = w;
        canvas.height = h;
        mod._axolotl_resize(w, h);
      }
    };
    const id = window.setTimeout(syncAfterFs, 60);
    return () => window.clearTimeout(id);
  }, [isFullscreen]);

  const handleFullscreen = () => {
    unlockAudio();
    const frameEl_ = frameRef.current;
    if (!frameEl_) return;
    const doc = document as Document & {
      webkitFullscreenElement?: Element;
      webkitExitFullscreen?: () => Promise<void>;
    };
    const el = frameEl_ as HTMLElement & {
      webkitRequestFullscreen?: () => Promise<void>;
    };

    const isCurrentlyFs = Boolean(document.fullscreenElement || doc.webkitFullscreenElement || isFullscreen);

    if (!isCurrentlyFs) {
      if (el.requestFullscreen) {
        el.requestFullscreen().then(() => setIsFullscreen(true)).catch(() => {
          setIsFullscreen(true);
        });
      } else if (el.webkitRequestFullscreen) {
        el.webkitRequestFullscreen();
        setIsFullscreen(true);
      } else {
        setIsFullscreen(true);
      }
    } else {
      if (document.exitFullscreen) {
        document.exitFullscreen().then(() => setIsFullscreen(false)).catch(() => {
          setIsFullscreen(false);
        });
      } else if (doc.webkitExitFullscreen) {
        doc.webkitExitFullscreen();
        setIsFullscreen(false);
      } else {
        setIsFullscreen(false);
      }
    }
  };

  return (
    <div className="flex h-full flex-col bg-[#0A192F] text-slate-50">
      <header className="flex h-14 shrink-0 items-center justify-between gap-8 border-b border-slate-700/40 bg-[#0F213B]/95 px-5">
        <span className="font-display whitespace-nowrap shrink-0 text-lg font-bold tracking-tight text-slate-50">
          Axolotl Flow
        </span>

        <div className="hidden md:flex items-center gap-4 text-sm text-slate-300 tabular-nums">
          <span className="whitespace-nowrap">{summaryText}</span>
          <span aria-hidden="true" className="text-slate-600">·</span>
          <span className="whitespace-nowrap text-slate-400">944 Stages</span>
        </div>

        <div className="flex items-center gap-3 shrink-0">
          <button
            type="button"
            onClick={() => {
              syncSummary();
              setStatusNote(null);
              setBackupOpen(true);
            }}
            className="inline-flex min-h-[40px] items-center gap-2 whitespace-nowrap shrink-0 rounded-lg bg-[#10B981] px-4 py-2 text-sm font-semibold text-emerald-950 transition-transform duration-150 hover:bg-emerald-400 active:scale-[0.98] focus-visible:outline-2 focus-visible:outline-offset-2 focus-visible:outline-[#10B981]"
          >
            <Database className="h-4 w-4" aria-hidden="true" />
            <span>Save Backup</span>
          </button>
          {bootMode === 'wasm-ready' && (
            <button
              type="button"
              onClick={handleFullscreen}
              aria-label="Toggle fullscreen"
              className="inline-flex min-h-[40px] items-center gap-1.5 whitespace-nowrap shrink-0 rounded-lg border border-slate-700/60 bg-[#1E293B] px-3 py-2 text-sm font-medium text-slate-100 transition-colors hover:bg-slate-700 focus-visible:outline-2 focus-visible:outline-offset-2 focus-visible:outline-slate-400"
            >
              <Maximize2 className="h-4 w-4" aria-hidden="true" />
              <span className="hidden sm:inline">Fullscreen</span>
            </button>
          )}
        </div>
      </header>

      <main className="relative flex min-h-0 flex-1 items-center justify-center p-0 sm:p-4">
        {bootMode === 'offline-packager-needed' ? (
          <section className="mx-4 w-full max-w-2xl rounded-xl border border-slate-700/50 bg-[#1E293B] p-6 sm:p-8 shadow-2xl">
            <div className="space-y-2">
              <h1 className="font-display text-2xl font-bold tracking-tight text-slate-50">
                Offline Single-File Web Release &amp; Save Backup
              </h1>
              <p className="text-sm leading-relaxed text-slate-300">
                {bootMessage}
              </p>
            </div>

            <div className="mt-6 grid grid-cols-1 gap-4 border-y border-slate-700/50 py-5 sm:grid-cols-3 tabular-nums">
              <div>
                <div className="text-xs font-medium text-slate-400">Stages Cleared</div>
                <div className="mt-1 text-xl font-bold text-slate-50">
                  {localSave.progression.completedLevels.length} / {TOTAL_STAGES}
                </div>
              </div>
              <div>
                <div className="text-xs font-medium text-slate-400">Unlocked Level</div>
                <div className="mt-1 text-xl font-bold text-[#F59E0B]">
                  Level {localSave.progression.highestUnlockedLevel}
                </div>
              </div>
              <div>
                <div className="text-xs font-medium text-slate-400">Booster Stock</div>
                <div className="mt-1 text-sm font-semibold text-slate-200">
                  Tray {localSave.boosters.addTray} · Hand {localSave.boosters.hand} · Shuf {localSave.boosters.shuffle} · Blast {localSave.boosters.superShooter}
                </div>
              </div>
            </div>

            <div className="mt-6 space-y-4">
              <div className="rounded-lg border border-slate-700/50 bg-[#0F172A] p-4">
                <div className="text-sm font-semibold text-slate-100">
                  Build Click-to-Launch Release File
                </div>
                <p className="mt-1 text-xs leading-relaxed text-slate-400">
                  Tagging a release (<code className="text-slate-200">v*</code>) compiles the shared C++14 engine via Emscripten and attaches <code className="text-slate-200">AxolotlFlow-web.html</code> directly to GitHub Releases. Locally with <code className="text-slate-200">emsdk</code> active, run:
                </p>
                <pre className="mt-2 overflow-x-auto rounded bg-slate-950 px-3 py-2 font-mono text-xs text-emerald-300">
                  python3 tools/build_web.py --singlefile
                </pre>
              </div>

              <div className="flex flex-wrap items-center gap-3">
                <button
                  type="button"
                  onClick={handleExportBackup}
                  className="inline-flex min-h-[44px] items-center gap-2 whitespace-nowrap rounded-lg bg-[#10B981] px-5 py-2.5 text-sm font-semibold text-emerald-950 transition-colors hover:bg-emerald-400"
                >
                  <Download className="h-4 w-4" aria-hidden="true" />
                  <span>Export Backup (.json)</span>
                </button>
                <button
                  type="button"
                  onClick={handleImportClick}
                  className="inline-flex min-h-[44px] items-center gap-2 whitespace-nowrap rounded-lg border border-slate-600 bg-slate-800 px-5 py-2.5 text-sm font-semibold text-slate-100 transition-colors hover:bg-slate-700"
                >
                  <Upload className="h-4 w-4" aria-hidden="true" />
                  <span>Import Backup (.json)</span>
                </button>
              </div>

              {statusNote && (
                <div
                  className={`flex items-center gap-2 rounded-lg border px-3.5 py-2.5 text-sm font-medium ${
                    statusNote.ok
                      ? 'border-emerald-500/40 bg-emerald-950/50 text-emerald-300'
                      : 'border-red-500/40 bg-red-950/50 text-red-200'
                  }`}
                >
                  {statusNote.ok ? (
                    <CheckCircle2 className="h-4 w-4 shrink-0" aria-hidden="true" />
                  ) : (
                    <AlertCircle className="h-4 w-4 shrink-0" aria-hidden="true" />
                  )}
                  <span>{statusNote.text}</span>
                </div>
              )}
            </div>
          </section>
        ) : (
          <div
            ref={frameRef}
            className={
              isFullscreen
                ? 'fixed inset-0 z-50 h-screen w-screen max-w-none rounded-none border-0 bg-[#0F2342] shadow-none'
                : 'relative h-full w-full overflow-hidden sm:rounded-2xl sm:border sm:border-slate-700/50 bg-[#0F2342] shadow-2xl'
            }
          >
            <canvas
              id="axolotl-canvas"
              ref={canvasRef}
              className="block h-full w-full touch-none cursor-pointer"
              onPointerDown={(ev) => {
                unlockAudio();
                const mod = wasmRef.current;
                if (!mod) return;
                draggingRef.current = true;
                try {
                  ev.currentTarget.setPointerCapture(ev.pointerId);
                } catch {
                  // Ignore capture failure
                }
                const p = toCanvasCoords(ev.clientX, ev.clientY);
                mod._axolotl_touch_down(p.x, p.y);
              }}
              onPointerMove={(ev) => {
                const mod = wasmRef.current;
                if (!draggingRef.current || !mod) return;
                const p = toCanvasCoords(ev.clientX, ev.clientY);
                mod._axolotl_touch_dragged(p.x, p.y);
              }}
              onPointerUp={(ev) => {
                const mod = wasmRef.current;
                if (!draggingRef.current || !mod) return;
                draggingRef.current = false;
                const p = toCanvasCoords(ev.clientX, ev.clientY);
                mod._axolotl_touch_up(p.x, p.y);
                syncSummary();
              }}
              onPointerCancel={(ev) => {
                const mod = wasmRef.current;
                if (!draggingRef.current || !mod) return;
                draggingRef.current = false;
                const p = toCanvasCoords(ev.clientX, ev.clientY);
                mod._axolotl_touch_up(p.x, p.y);
              }}
              onWheel={(ev) => {
                const mod = wasmRef.current;
                if (!mod) return;
                const dpr = Math.min(window.devicePixelRatio || 1, 2.5);
                mod._axolotl_scroll(ev.deltaY * dpr * 0.85);
              }}
            />

            {bootMode === 'loading' && (
              <div className="absolute inset-0 flex flex-col items-center justify-center gap-2 bg-[#0A192F]/90 p-6 text-center">
                <p className="font-display text-lg font-bold text-slate-50">Loading Axolotl Flow</p>
                <p className="text-sm text-slate-300">{bootMessage}</p>
              </div>
            )}
          </div>
        )}
      </main>

      {backupOpen && (
        <div
          className="fixed inset-0 z-50 flex items-center justify-center bg-slate-950/75 p-4"
          role="dialog"
          aria-modal="true"
          aria-labelledby="backup-modal-title"
          onClick={(ev) => {
            if (ev.target === ev.currentTarget) setBackupOpen(false);
          }}
        >
          <div className="w-full max-w-md rounded-xl border border-slate-700/60 bg-[#1E293B] p-6 shadow-2xl">
            <div className="flex items-center justify-between gap-4">
              <h2 id="backup-modal-title" className="font-display text-lg font-bold text-slate-50">
                Save Backup &amp; Restore
              </h2>
              <button
                type="button"
                onClick={() => setBackupOpen(false)}
                aria-label="Close modal"
                className="inline-flex h-10 w-10 items-center justify-center rounded-lg border border-slate-700/60 bg-slate-800 text-slate-200 hover:bg-slate-700"
              >
                <X className="h-4 w-4" aria-hidden="true" />
              </button>
            </div>

            <p className="mt-3 text-sm font-semibold text-[#F59E0B] tabular-nums">{summaryText}</p>
            <p className="mt-2 text-sm leading-relaxed text-slate-300">
              Export a portable <code className="text-slate-100">axolotl-flow-save.json</code> file to back up your progress offline or move it between Web, Android, and iOS.
            </p>

            {statusNote && (
              <div
                className={`mt-4 flex items-center gap-2 rounded-lg border px-3 py-2 text-sm font-medium ${
                  statusNote.ok
                    ? 'border-emerald-500/40 bg-emerald-950/50 text-emerald-300'
                    : 'border-red-500/40 bg-red-950/50 text-red-200'
                }`}
              >
                {statusNote.ok ? (
                  <CheckCircle2 className="h-4 w-4 shrink-0" aria-hidden="true" />
                ) : (
                  <AlertCircle className="h-4 w-4 shrink-0" aria-hidden="true" />
                )}
                <span>{statusNote.text}</span>
              </div>
            )}

            <div className="mt-5 flex flex-col gap-3">
              <button
                type="button"
                onClick={handleExportBackup}
                className="inline-flex min-h-[44px] w-full items-center justify-center gap-2 whitespace-nowrap rounded-lg bg-[#10B981] px-4 py-2.5 text-sm font-semibold text-emerald-950 transition-colors hover:bg-emerald-400"
              >
                <Download className="h-4 w-4" aria-hidden="true" />
                <span>Export Backup (.json)</span>
              </button>
              <button
                type="button"
                onClick={handleImportClick}
                className="inline-flex min-h-[44px] w-full items-center justify-center gap-2 whitespace-nowrap rounded-lg border border-slate-600 bg-slate-800 px-4 py-2.5 text-sm font-semibold text-slate-100 transition-colors hover:bg-slate-700"
              >
                <Upload className="h-4 w-4" aria-hidden="true" />
                <span>Import Backup (.json)</span>
              </button>
            </div>
          </div>
        </div>
      )}

      <input
        ref={fileInputRef}
        type="file"
        accept=".json,application/json,text/plain"
        className="hidden"
        onChange={handleFileChange}
      />
    </div>
  );
}
