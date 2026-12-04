import { useCallback, useEffect, useMemo, useRef, useState } from 'react';
import TitleBar from './components/TitleBar';
import CodeEditor from './components/CodeEditor';
import Terminal from './components/Terminal';
import SettingsDialog from './components/SettingsDialog';
import { IconCode } from './components/Icons';
import { THEMES, ACCENTS, resolveTheme } from './themes';

const SAMPLE = `# 欢迎使用汉语言 IDE
# 按 F5 编译并运行

字符变量 名字
打印 "请输入你的名字："
输入 【名字】
打印 "你好，{名字}！"

数字变量 总和 = 0
对于 i = 1 到 10
    总和 = 总和 + i
结束
打印 "1 到 10 的和是" 【总和】
`;

const baseName = (p) => (p ? p.split(/[\\/]/).pop() : '未命名.汉');

export default function App() {
  const [settings, setSettings] = useState(null);
  const [filePath, setFilePath] = useState(null);
  const [text, setText] = useState(SAMPLE);
  const [savedText, setSavedText] = useState(SAMPLE);
  const [cursor, setCursor] = useState({ line: 1, col: 1 });
  const [lines, setLines] = useState([]);
  const [running, setRunning] = useState(false);
  const [phase, setPhase] = useState(null);
  const [settingsOpen, setSettingsOpen] = useState(false);
  const [maximized, setMaximized] = useState(false);
  const [hanPath, setHanPath] = useState(null);
  const [version, setVersion] = useState('2.1.1');
  const [termWidth, setTermWidth] = useState(440);
  const [toast, setToast] = useState(null);
  const [statusMsg, setStatusMsg] = useState('就绪');
  const [systemDark, setSystemDark] = useState(
    window.matchMedia('(prefers-color-scheme: dark)').matches
  );

  const dirty = text !== savedText;
  const fileName = baseName(filePath);

  /* ---------- 初始化 ---------- */
  useEffect(() => {
    window.han.info().then((info) => {
      setSettings(info.settings);
      setHanPath(info.hanPath);
      setVersion(info.version || '2.1.1');
    });
  }, []);

  useEffect(() => {
    if (settings) window.han.setSettings(settings);
  }, [settings]);

  useEffect(() => {
    const mq = window.matchMedia('(prefers-color-scheme: dark)');
    const onChange = (e) => setSystemDark(e.matches);
    mq.addEventListener('change', onChange);
    return () => mq.removeEventListener('change', onChange);
  }, []);

  /* ---------- 主题应用 ---------- */
  const resolved = settings ? resolveTheme(settings.theme) : 'dark';

  useEffect(() => {
    if (!settings) return;
    const th = resolveTheme(settings.theme);
    document.documentElement.dataset.theme = th;
    const ui = THEMES[th].ui;
    for (const [k, v] of Object.entries(ui)) {
      document.documentElement.style.setProperty(k, v);
    }
    document.documentElement.style.setProperty('--accent', ACCENTS[settings.accent].hex);
  }, [settings, systemDark]);

  const editorTheme = useMemo(() => {
    if (!settings) return null;
    const th = resolveTheme(settings.theme);
    return {
      palette: THEMES[th],
      accent: ACCENTS[settings.accent].hex,
      fontSize: settings.fontSize,
      isDark: th === 'dark',
    };
  }, [settings, systemDark]);

  /* ---------- 终端输出 ---------- */
  const bufRef = useRef([]);
  const timerRef = useRef(null);

  const flush = useCallback(() => {
    timerRef.current = null;
    if (bufRef.current.length === 0) return;
    const batch = bufRef.current;
    bufRef.current = [];
    setLines((prev) => {
      const next = prev.concat(batch);
      return next.length > 4000 ? next.slice(next.length - 4000) : next;
    });
  }, []);

  useEffect(() => {
    const offOut = window.han.onOutput(({ kind, text: t }) => {
      bufRef.current.push({ kind, text: t });
      if (!timerRef.current) timerRef.current = setTimeout(flush, 40);
    });
    const offState = window.han.onState((s) => {
      setRunning(!!s.running);
      setPhase(s.phase || null);
      if (s.message) setStatusMsg(s.message);
      else if (s.phase === 'compiling') setStatusMsg('正在编译…');
      else if (s.phase === 'running') setStatusMsg('正在运行…');
    });
    const offWin = window.han.onWindowState((s) => setMaximized(!!s.maximized));
    return () => {
      offOut(); offState(); offWin();
      if (timerRef.current) clearTimeout(timerRef.current);
    };
  }, [flush]);

  /* 窗口标题回显终端状态（也便于自动化验证） */
  useEffect(() => {
    const last = lines[lines.length - 1];
    const tail = last ? last.text.trim().replace(/\s+/g, ' ').slice(0, 40) : '';
    document.title = `汉语言 IDE｜${fileName}｜终端 ${lines.length} 行${tail ? '｜' + tail : ''}`;
  }, [lines, fileName]);

  const showToast = useCallback((msg) => {
    setToast(msg);
    window.clearTimeout(showToast._t);
    showToast._t = window.setTimeout(() => setToast(null), 2000);
  }, []);

  /* ---------- 文件操作 ---------- */
  const newFile = useCallback(() => {
    if (dirty && !window.confirm('当前内容尚未保存，确定新建吗？')) return;
    setFilePath(null);
    setText('');
    setSavedText('');
  }, [dirty]);

  const openFile = useCallback(async () => {
    if (dirty && !window.confirm('当前内容尚未保存，确定打开其它文件吗？')) return;
    const p = await window.han.openDialog();
    if (!p) return;
    const r = await window.han.readFile(p);
    if (!r.ok) { showToast('打开失败：' + r.error); return; }
    setFilePath(p);
    setText(r.text);
    setSavedText(r.text);
    setStatusMsg('已打开 ' + baseName(p));
  }, [dirty, showToast]);

  /* 通过文件关联（双击 .汉）打开时，主进程把内容推过来 */
  useEffect(() => {
    const off = window.han.onOpenFile(({ path: p, text }) => {
      setFilePath(p);
      setText(text);
      setSavedText(text);
      setStatusMsg('已打开 ' + baseName(p));
    });
    return off;
  }, []);

  const writeTo = useCallback(async (p, content) => {
    const r = await window.han.writeFile(p, content);
    if (!r.ok) { showToast('保存失败：' + r.error); return false; }
    setSavedText(content);
    setStatusMsg('已保存');
    return true;
  }, [showToast]);

  const saveAs = useCallback(async () => {
    const p = await window.han.saveDialog(fileName);
    if (!p) return false;
    setFilePath(p);
    return writeTo(p, text);
  }, [fileName, text, writeTo]);

  const save = useCallback(async () => {
    if (!filePath) return saveAs();
    return writeTo(filePath, text);
  }, [filePath, saveAs, text, writeTo]);

  /* ---------- 运行 ---------- */
  const stop = useCallback(() => {
    window.han.stop();
  }, []);

  const run = useCallback(async () => {
    if (running) { stop(); return; }
    let p = filePath;
    if (!p) {
      p = await window.han.saveDialog(fileName);
      if (!p) return;
      setFilePath(p);
    }
    if (settings.autoSave || dirty) {
      const ok = await writeTo(p, text);
      if (!ok) return;
    }
    setLines((prev) => [...prev.slice(-3900), { kind: 'meta', text: `\n▶ 运行 ${baseName(p)}\n` }]);
    setStatusMsg('正在编译…');
    const r = await window.han.run({ filePath: p, mode: settings.runMode });
    if (!r.ok) {
      setLines((prev) => [...prev, { kind: 'err', text: r.error + '\n' }]);
      setStatusMsg('无法运行');
    }
  }, [dirty, filePath, fileName, running, settings, stop, text, writeTo]);

  /* ---------- 快捷键 ---------- */
  useEffect(() => {
    const onKey = (e) => {
      const ctrl = e.ctrlKey || e.metaKey;
      if (ctrl && !e.shiftKey && e.key.toLowerCase() === 's') { e.preventDefault(); save(); return; }
      if (ctrl && e.shiftKey && e.key.toLowerCase() === 's') { e.preventDefault(); saveAs(); return; }
      if (ctrl && e.key.toLowerCase() === 'o') { e.preventDefault(); openFile(); return; }
      if (ctrl && e.key.toLowerCase() === 'n') { e.preventDefault(); newFile(); return; }
      if (ctrl && e.key === ',') { e.preventDefault(); setSettingsOpen((v) => !v); return; }
      if (e.key === 'F5' && !e.shiftKey) { e.preventDefault(); run(); return; }
      if (e.key === 'F5' && e.shiftKey) { e.preventDefault(); stop(); return; }
      if (ctrl && e.key === 'Enter') { e.preventDefault(); run(); return; }
      if (e.key === 'Escape') setSettingsOpen(false);
    };
    window.addEventListener('keydown', onKey);
    return () => window.removeEventListener('keydown', onKey);
  }, [newFile, openFile, run, save, saveAs, stop]);

  /* ---------- 分隔条拖拽 ---------- */
  const startDrag = (e) => {
    e.preventDefault();
    const startX = e.clientX;
    const startW = termWidth;
    const move = (ev) => {
      const w = startW - (ev.clientX - startX);
      setTermWidth(Math.max(300, Math.min(Math.round(window.innerWidth * 0.62), w)));
    };
    const up = () => {
      window.removeEventListener('mousemove', move);
      window.removeEventListener('mouseup', up);
      document.body.style.cursor = '';
    };
    document.body.style.cursor = 'col-resize';
    window.addEventListener('mousemove', move);
    window.addEventListener('mouseup', up);
  };

  if (!settings) {
    return (
      <div className="app items-center justify-center">
        <span style={{ color: 'var(--dim)', fontSize: 13 }}>正在启动汉语言 IDE…</span>
      </div>
    );
  }

  return (
    <div className="app">
      <TitleBar
        fileName={fileName}
        dirty={dirty}
        running={running}
        isDark={resolved === 'dark'}
        maximized={maximized}
        onNew={newFile}
        onOpen={openFile}
        onSave={save}
        onRun={run}
        onStop={stop}
        onSettings={() => setSettingsOpen(true)}
        onToggleTheme={() => setSettings((s) => ({ ...s, theme: resolved === 'dark' ? 'light' : 'dark' }))}
      />

      <div className="workspace">
        <div className="pane flex-1">
          <div className="pane-head">
            <IconCode size={14} />
            <span className="pane-title">编辑器</span>
            <span className="text-[11.5px] truncate" style={{ color: 'var(--dim)' }}>{fileName}</span>
            <div className="flex-1" />
            <span className="text-[11px]" style={{ color: 'var(--dim)' }}>汉语言</span>
          </div>
          <CodeEditor value={text} onChange={setText} onCursor={setCursor} theme={editorTheme} />
        </div>

        <div className="splitter" onMouseDown={startDrag} title="拖动调整宽度" />

        <div className="pane" style={{ width: termWidth, flex: 'none' }}>
          <Terminal
            lines={lines}
            running={running}
            phase={phase}
            runMode={settings.runMode}
            onStop={stop}
            onClear={() => setLines([])}
            onSend={(t) => window.han.sendInput(t)}
          />
        </div>
      </div>

      <div className="statusbar">
        <span className="status-item">行 {cursor.line}，列 {cursor.col}</span>
        <span className="status-item">汉语言 V{version}</span>
        <span className="status-item">
          <span className={'status-dot ' + (running ? 'busy' : 'ok')} />
          {statusMsg}
        </span>
        <span className="status-item">
          {settings.runMode === 'cmd' ? '外部 CMD 窗口' : '内置终端'}
        </span>
        <span className="flex-1" />
        <span className="status-item truncate" style={{ maxWidth: 360 }} title={hanPath || ''}>
          {hanPath ? '编译器已就绪' : '未找到编译器'}
        </span>
      </div>

      {settingsOpen && (
        <SettingsDialog
          settings={settings}
          version={version}
          hanPath={hanPath}
          onChange={setSettings}
          onClose={() => setSettingsOpen(false)}
        />
      )}

      {toast && <div className="toast">{toast}</div>}
    </div>
  );
}