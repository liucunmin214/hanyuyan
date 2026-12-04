import { useEffect, useRef, useState } from 'react';
import { IconTerminal, IconTrash, IconStop } from './Icons';

export default function Terminal({ lines, running, phase, runMode, onStop, onClear, onSend }) {
  const boxRef = useRef(null);
  const stick = useRef(true);
  const [input, setInput] = useState('');
  const inputRef = useRef(null);

  useEffect(() => {
    const el = boxRef.current;
    if (!el) return;
    if (stick.current) el.scrollTop = el.scrollHeight;
  }, [lines]);

  useEffect(() => {
    if (running && phase === 'running' && runMode === 'terminal') inputRef.current?.focus();
  }, [running, phase, runMode]);

  const onScroll = () => {
    const el = boxRef.current;
    if (!el) return;
    stick.current = el.scrollHeight - el.scrollTop - el.clientHeight < 48;
  };

  const submit = (e) => {
    if (e.key !== 'Enter') return;
    e.preventDefault();
    const text = input;
    setInput('');
    onSend(text + '\n');
  };

  const statusText = running ? (phase === 'compiling' ? '编译中' : '运行中') : '就绪';

  return (
    <>
      <div className="pane-head">
        <IconTerminal size={14} />
        <span className="pane-title">终端</span>
        <span
          className="text-[10.5px] px-2 py-[1px] rounded-full border"
          style={{
            color: running ? 'var(--accent)' : 'var(--dim)',
            borderColor: running ? 'color-mix(in srgb, var(--accent) 40%, transparent)' : 'var(--border)',
            background: running ? 'color-mix(in srgb, var(--accent) 10%, transparent)' : 'transparent',
          }}
        >
          {statusText}
        </span>
        <div className="flex-1" />
        {running && (
          <button className="icon-btn" title="停止" onClick={onStop}><IconStop size={13} /></button>
        )}
        <button className="icon-btn" title="清空终端" onClick={onClear}><IconTrash size={14} /></button>
      </div>

      <div ref={boxRef} className="term-scroll" onScroll={onScroll}>
        {lines.length === 0 ? (
          <div className="term-empty">
            点击上方「运行」即可编译并执行当前文件。
            <br />
            程序输出会显示在这里；若程序用「输入」读取内容，可直接在下方输入。
          </div>
        ) : (
          lines.map((l, i) => (
            <div key={i} className={'term-line ' + l.kind}>{l.text}</div>
          ))
        )}
      </div>

      {running && phase === 'running' && runMode === 'terminal' && (
        <div className="term-input-row">
          <span style={{ color: 'var(--accent)', fontFamily: 'monospace' }}>›</span>
          <input
            ref={inputRef}
            className="term-input"
            placeholder="输入内容后按回车发送给程序…"
            value={input}
            onChange={(e) => setInput(e.target.value)}
            onKeyDown={submit}
            spellCheck={false}
          />
        </div>
      )}
    </>
  );
}