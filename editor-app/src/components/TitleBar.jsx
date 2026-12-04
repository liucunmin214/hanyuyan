import {
  IconNew, IconOpen, IconSave, IconRun, IconStop, IconSettings,
  IconSun, IconMoon, IconMin, IconMax, IconRestore, IconClose,
} from './Icons';
import appIcon from '../../assets/han.ico';

export default function TitleBar({
  fileName, dirty, running, isDark, maximized,
  onNew, onOpen, onSave, onRun, onStop, onSettings, onToggleTheme,
}) {
  return (
    <div className="titlebar">
      <div className="flex items-center gap-2.5 no-drag pr-1">
        <img
          src={appIcon}
          alt="汉语言"
          draggable={false}
          className="w-7 h-7 rounded-[7px] select-none"
        />
        <span className="text-[12.5px] font-semibold tracking-wide" style={{ color: 'var(--text)' }}>
          汉语言 IDE
        </span>
      </div>

      <div className="h-5 w-px mx-1.5" style={{ background: 'var(--border)' }} />

      <div className="flex items-center gap-0.5 no-drag">
        <button className="icon-btn" title="新建 (Ctrl+N)" onClick={onNew}><IconNew /></button>
        <button className="icon-btn" title="打开 (Ctrl+O)" onClick={onOpen}><IconOpen /></button>
        <button className="icon-btn" title="保存 (Ctrl+S)" onClick={onSave}><IconSave /></button>
      </div>

      <div className="h-5 w-px mx-1.5" style={{ background: 'var(--border)' }} />

      <div className="no-drag">
        {running ? (
          <button className="btn btn-danger" onClick={onStop} title="停止运行 (Shift+F5)">
            <IconStop size={12} /> 停止
          </button>
        ) : (
          <button className="btn btn-primary" onClick={onRun} title="编译并运行 (F5)">
            <IconRun size={12} /> 运行
          </button>
        )}
      </div>

      <div className="flex-1 min-w-0 flex items-center justify-center gap-2 px-4">
        <span className="truncate text-[12.5px]" style={{ color: 'var(--text-soft)' }}>
          {fileName}
        </span>
        {dirty && (
          <span className="w-1.5 h-1.5 rounded-full flex-none" style={{ background: 'var(--accent)' }} title="有未保存的修改" />
        )}
      </div>

      <div className="flex items-center gap-0.5 no-drag">
        <button className="icon-btn" title={isDark ? '切换到浅色' : '切换到深色'} onClick={onToggleTheme}>
          {isDark ? <IconSun /> : <IconMoon />}
        </button>
        <button className="icon-btn" title="设置 (Ctrl+,)" onClick={onSettings}><IconSettings /></button>
      </div>

      <div className="h-5 w-px mx-1.5" style={{ background: 'var(--border)' }} />

      <div className="flex items-center no-drag">
        <button className="win-btn" title="最小化" onClick={() => window.han.minimize()}><IconMin size={14} /></button>
        <button className="win-btn" title={maximized ? '还原' : '最大化'} onClick={() => window.han.toggleMaximize()}>
          {maximized ? <IconRestore size={13} /> : <IconMax size={13} />}
        </button>
        <button className="win-btn close" title="关闭" onClick={() => window.han.close()}><IconClose size={14} /></button>
      </div>
    </div>
  );
}