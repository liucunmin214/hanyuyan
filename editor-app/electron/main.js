'use strict';

const { app, BrowserWindow, ipcMain, dialog, shell, Menu } = require('electron');
const path = require('path');
const fs = require('fs');
const { spawn } = require('child_process');

let win = null;
let child = null;          // 正在运行的子进程（编译期或运行期）
let runToken = 0;          // 每次运行递增，丢弃过期输出

/* ---------------- 设置持久化 ---------------- */

const DEFAULT_SETTINGS = {
  theme: 'dark',        // dark | light | auto
  accent: 'blue',       // blue | cyan | emerald | violet | amber | pink
  runMode: 'terminal',  // terminal | cmd
  fontSize: 15,
  autoSave: true,
};

function settingsPath() {
  return path.join(app.getPath('userData'), 'settings.json');
}

function loadSettings() {
  try {
    const raw = fs.readFileSync(settingsPath(), 'utf8').replace(/^\uFEFF/, '');
    return { ...DEFAULT_SETTINGS, ...JSON.parse(raw) };
  } catch {
    return { ...DEFAULT_SETTINGS };
  }
}

function saveSettings(s) {
  const merged = { ...DEFAULT_SETTINGS, ...s };
  fs.mkdirSync(path.dirname(settingsPath()), { recursive: true });
  fs.writeFileSync(settingsPath(), JSON.stringify(merged, null, 2), 'utf8');
  return merged;
}

/* ---------------- 定位 han.exe ---------------- */

function fileExists(p) {
  try { return fs.statSync(p).isFile(); } catch { return false; }
}

function findHan() {
  const candidates = [];
  if (process.env.HANYUYAN_HAN) candidates.push(process.env.HANYUYAN_HAN);
  candidates.push(path.join(process.resourcesPath || '', 'han.exe'));
  candidates.push(path.join(path.dirname(app.getPath('exe')), 'han.exe'));
  candidates.push(path.join(app.getAppPath(), '..', 'build', 'han.exe'));
  candidates.push(path.join(app.getAppPath(), '..', '..', 'build', 'han.exe'));
  if (process.env.LOCALAPPDATA) {
    candidates.push(path.join(process.env.LOCALAPPDATA, 'Programs', '汉语言', 'han.exe'));
  }
  candidates.push('C:\\Program Files\\汉语言\\han.exe');
  for (const p of candidates) {
    if (p && fileExists(p)) return p;
  }
  for (const dir of (process.env.PATH || '').split(';')) {
    if (!dir) continue;
    const p = path.join(dir, 'han.exe');
    if (fileExists(p)) return p;
  }
  return null;
}

/* ---------------- 输出辅助 ---------------- */

function send(channel, payload) {
  if (win && !win.isDestroyed()) win.webContents.send(channel, payload);
}

function out(kind, text) {
  if (!text) return;
  if (process.env.HAN_IDE_DEBUG) {
    try { fs.appendFileSync(process.env.HAN_IDE_DEBUG, `[out:${kind}] ${text}`); } catch { /* 忽略 */ }
  }
  send('run:output', { kind, text });
}

/* 汉语言编译器的错误形如 “文件:行:列: 错误: …” */
function classify(line) {
  return /错误|error/i.test(line) ? 'err' : 'out';
}

function streamLines(stream, token) {
  let buf = '';
  stream.setEncoding('utf8');
  stream.on('data', (chunk) => {
    if (token !== runToken) return;
    buf += chunk;
    let idx;
    while ((idx = buf.indexOf('\n')) >= 0) {
      const line = buf.slice(0, idx).replace(/\r$/, '');
      buf = buf.slice(idx + 1);
      out(classify(line), line + '\n');
    }
  });
  stream.on('end', () => {
    if (token !== runToken) return;
    if (buf) { out(classify(buf), buf + '\n'); buf = ''; }
  });
}

function finish(token, code, message) {
  if (token !== runToken) return;
  child = null;
  if (process.env.HAN_IDE_DEBUG) {
    try { fs.appendFileSync(process.env.HAN_IDE_DEBUG, `[finish] code=${code} msg=${message}\n`); } catch { /* 忽略 */ }
  }
  send('run:state', { running: false, code, message });
}

/* ---------------- 编译 + 运行 ---------------- */

function startRun({ filePath, mode }) {
  if (child) return { ok: false, error: '已有任务在运行，请先停止' };
  const han = findHan();
  if (!han) {
    return { ok: false, error: '未找到 han.exe 编译器，请重新安装汉语言或设置 HANYUYAN_HAN 环境变量' };
  }
  if (!fileExists(filePath)) {
    return { ok: false, error: '源文件不存在：' + filePath };
  }
  runToken++;
  const token = runToken;
  const exeDir = path.join(app.getPath('temp'), 'hanyuyan-run');
  fs.mkdirSync(exeDir, { recursive: true });
  const outExe = path.join(exeDir, path.basename(filePath, path.extname(filePath)) + '.exe');

  send('run:state', { running: true, phase: 'compiling', code: null });
  out('meta', `正在编译 ${path.basename(filePath)} …\n`);

  child = spawn(han, [filePath, '-o', outExe], {
    cwd: path.dirname(filePath),
    windowsHide: true,
    stdio: ['ignore', 'pipe', 'pipe'],
  });
  const proc = child;
  streamLines(proc.stdout, token);
  streamLines(proc.stderr, token);

  proc.on('error', (err) => {
    out('err', `启动编译器失败：${err.message}\n`);
    finish(token, -1, '编译失败');
  });

  proc.on('exit', (code) => {
    if (token !== runToken) return;
    child = null;
    if (code !== 0) {
      out('err', `编译失败（退出码 ${code}）\n`);
      finish(token, code, '编译失败');
      return;
    }
    out('ok', '编译成功\n');

    if (mode === 'cmd') {
      // 外部 CMD 窗口：弹出独立控制台，可交互输入
      const c = spawn('cmd.exe', ['/c', 'start', '', 'cmd.exe', '/k', outExe], {
        windowsHide: true,
        detached: true,
        stdio: 'ignore',
      });
      c.unref();
      out('meta', '已在独立 CMD 窗口中启动程序\n');
      finish(token, 0, '已在外部 CMD 中运行');
      return;
    }

    // 内置终端：管道输出，标准输入保持打开供交互
    send('run:state', { running: true, phase: 'running', code: null });
    out('meta', '—— 程序开始运行 ——\n');
    const appProc = spawn(outExe, [], {
      cwd: path.dirname(filePath),
      windowsHide: true,
      stdio: ['pipe', 'pipe', 'pipe'],
    });
    child = appProc;
    streamLines(appProc.stdout, token);
    appProc.stderr.setEncoding('utf8');
    appProc.stderr.on('data', (d) => { if (token === runToken) out('err', d); });

    appProc.on('error', (err) => {
      out('err', `运行失败：${err.message}\n`);
      finish(token, -1, '运行失败');
    });
    appProc.on('exit', (code) => {
      out('meta', `—— 程序结束（退出码 ${code}）——\n`);
      finish(token, code, '运行结束');
    });
  });

  return { ok: true };
}

/* ---------------- 窗口 ---------------- */

/* 应用图标：沿用汉语言原有图标（icon/han.ico），窗口、任务栏统一使用 */
function appIconPath() {
  const candidates = [
    path.join(app.getAppPath(), 'assets', 'han.ico'),
    path.join(process.resourcesPath || '', 'han.ico'),
    path.join(app.getAppPath(), '..', 'icon', 'han.ico'),
  ];
  for (const p of candidates) {
    if (p && fileExists(p)) return p;
  }
  return undefined;
}

function createWindow() {
  win = new BrowserWindow({
    width: 1320,
    height: 840,
    minWidth: 920,
    minHeight: 580,
    frame: false,
    show: false,
    icon: appIconPath(),
    backgroundColor: '#0f1115',
    title: '汉语言 IDE',
    webPreferences: {
      preload: path.join(__dirname, 'preload.js'),
      contextIsolation: true,
      nodeIntegration: false,
      sandbox: false,
      backgroundThrottling: false,
    },
  });

  Menu.setApplicationMenu(null);
  win.once('ready-to-show', () => win.show());

  // 自动化验证：HAN_IDE_SHOT=<png 路径> 启动时截图后退出（冒烟模式下由下方钩子负责）
  if (process.env.HAN_IDE_SHOT && !process.env.HAN_IDE_SMOKE) {
    win.webContents.once('did-finish-load', () => {
      setTimeout(async () => {
        try {
          if (process.env.HAN_IDE_SETTINGS) {
            await win.webContents.executeJavaScript(
              'document.querySelector(\'button[title^="设置"]\') && document.querySelector(\'button[title^="设置"]\').click(), 1'
            );
            await new Promise((r) => setTimeout(r, 600));
          }
          const img = await win.webContents.capturePage();
          fs.writeFileSync(process.env.HAN_IDE_SHOT, img.toPNG());
        } catch (e) {
          console.error('截图失败', e);
        }
        app.quit();
      }, 1800);
    });
  }

  // 自动化验证：HAN_IDE_SMOKE=<源文件> 启动后自动运行一次并截图
  if (process.env.HAN_IDE_SMOKE) {
    win.webContents.once('did-finish-load', () => {
      win.show();
      win.setAlwaysOnTop(true, 'screen-saver');
      win.focus();
      setTimeout(() => {
        const r = startRun({ filePath: process.env.HAN_IDE_SMOKE, mode: loadSettings().runMode });
        if (!r.ok) { console.error('冒烟测试启动失败:', r.error); app.quit(); return; }
        let idle = 0;
        const timer = setInterval(async () => {
          if (child) { idle = 0; return; }
          if (++idle < 3) return;
          clearInterval(timer);
          await new Promise((res) => setTimeout(res, 700));
          try {
            const text = await win.webContents.executeJavaScript(
              "document.querySelector('.term-scroll') ? document.querySelector('.term-scroll').innerText : '(无终端)'"
            );
            if (process.env.HAN_IDE_DEBUG) {
              fs.appendFileSync(process.env.HAN_IDE_DEBUG, '\n[renderer-term]\n' + text + '\n[title] ' + win.getTitle() + '\n');
            }
          } catch (e) {
            if (process.env.HAN_IDE_DEBUG) {
              fs.appendFileSync(process.env.HAN_IDE_DEBUG, '\n[renderer-error] ' + e.message + '\n[title] ' + win.getTitle() + '\n');
            }
          }
          try {
            if (process.env.HAN_IDE_SHOT) {
              const img = await win.webContents.capturePage();
              fs.writeFileSync(process.env.HAN_IDE_SHOT, img.toPNG());
            }
          } catch (e) { console.error('截图失败', e); }
          app.quit();
        }, 400);
      }, 1500);
    });
  }

  const devUrl = process.env.VITE_DEV_SERVER_URL;
  if (devUrl) {
    win.loadURL(devUrl);
  } else {
    win.loadFile(path.join(__dirname, '..', 'dist', 'index.html'));
  }

  // 文件关联：双击 .汉 文件启动时，把内容送进编辑器
  win.webContents.once('did-finish-load', () => {
    const arg = process.argv.slice(1).find((a) => /\.(汉|han)$/i.test(a) && fileExists(a));
    if (!arg) return;
    try {
      const text = fs.readFileSync(arg, 'utf8');
      win.webContents.send('file:opened', { path: arg, text });
    } catch (e) {
      console.error('打开关联文件失败', e);
    }
  });

  win.on('maximize', () => send('win:state', { maximized: true }));
  win.on('unmaximize', () => send('win:state', { maximized: false }));

  // 外部链接交给系统浏览器
  win.webContents.setWindowOpenHandler(({ url }) => {
    shell.openExternal(url);
    return { action: 'deny' };
  });
}

/* ---------------- IPC ---------------- */

ipcMain.handle('app:info', () => ({
  hanPath: findHan(),
  version: app.getVersion(),
  settings: loadSettings(),
}));

ipcMain.handle('settings:get', () => loadSettings());
ipcMain.handle('settings:set', (_e, s) => saveSettings(s));

ipcMain.handle('dialog:open', async () => {
  const r = await dialog.showOpenDialog(win, {
    title: '打开汉语言文件',
    filters: [{ name: '汉语言源文件', extensions: ['汉'] }, { name: '所有文件', extensions: ['*'] }],
    properties: ['openFile'],
  });
  return r.canceled ? null : r.filePaths[0];
});

ipcMain.handle('dialog:save', async (_e, suggest) => {
  const r = await dialog.showSaveDialog(win, {
    title: '保存汉语言文件',
    defaultPath: suggest || '未命名.汉',
    filters: [{ name: '汉语言源文件', extensions: ['汉'] }],
  });
  return r.canceled ? null : r.filePath;
});

ipcMain.handle('file:read', (_e, p) => {
  try { return { ok: true, text: fs.readFileSync(p, 'utf8') }; }
  catch (err) { return { ok: false, error: err.message }; }
});

ipcMain.handle('file:write', (_e, { filePath, text }) => {
  try {
    fs.mkdirSync(path.dirname(filePath), { recursive: true });
    fs.writeFileSync(filePath, text, 'utf8');
    return { ok: true };
  } catch (err) {
    return { ok: false, error: err.message };
  }
});

ipcMain.handle('run:start', (_e, payload) => startRun(payload));

ipcMain.on('run:stop', () => {
  if (child) {
    try { child.kill(); } catch { /* 已退出 */ }
    out('meta', '已停止\n');
    child = null;
    runToken++;
    send('run:state', { running: false, code: null, message: '已停止' });
  }
});

ipcMain.on('run:input', (_e, text) => {
  if (child && child.stdin && child.stdin.writable) {
    try { child.stdin.write(text); } catch { /* 管道已关闭 */ }
  }
});

ipcMain.on('win:minimize', () => win && win.minimize());
ipcMain.on('win:maximize', () => {
  if (!win) return;
  win.isMaximized() ? win.unmaximize() : win.maximize();
});
ipcMain.on('win:close', () => win && win.close());

/* ---------------- 生命周期 ---------------- */

app.whenReady().then(() => {
  // 任务栏归组标识（与安装包一致，保证图标稳定）
  app.setAppUserModelId('com.hanyuyan.ide');
  if (process.env.HAN_IDE_DEBUG) {
    try { fs.appendFileSync(process.env.HAN_IDE_DEBUG, `[userData] ${app.getPath('userData')}\n`); } catch { /* 忽略 */ }
  }
  createWindow();
});

app.on('window-all-closed', () => {
  if (child) { try { child.kill(); } catch { /* 已退出 */ } }
  app.quit();
});

app.on('activate', () => {
  if (BrowserWindow.getAllWindows().length === 0) createWindow();
});