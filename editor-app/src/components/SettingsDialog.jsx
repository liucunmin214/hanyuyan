import { ACCENTS } from '../themes';
import { IconClose, IconCheck } from './Icons';

const themeOptions = [
  { id: 'dark', label: '深色' },
  { id: 'light', label: '浅色' },
  { id: 'auto', label: '跟随系统' },
];

const runOptions = [
  { id: 'terminal', label: '内置终端' },
  { id: 'cmd', label: '外部 CMD 窗口' },
];

export default function SettingsDialog({ settings, version, hanPath, onChange, onClose }) {
  const set = (patch) => onChange({ ...settings, ...patch });

  return (
    <div className="overlay" onMouseDown={(e) => { if (e.target === e.currentTarget) onClose(); }}>
      <div className="modal">
        <div className="modal-head">
          <div>
            <div className="text-[16px] font-semibold" style={{ color: 'var(--text)' }}>设置</div>
            <div className="text-[11.5px] mt-0.5" style={{ color: 'var(--dim)' }}>外观与运行方式，修改后立即生效</div>
          </div>
          <button className="icon-btn" onClick={onClose} title="关闭"><IconClose /></button>
        </div>

        <div className="section">
          <div className="section-title">外观</div>

          <div className="field">
            <div>
              <div className="field-label">外观模式</div>
              <div className="field-desc">深色、浅色，或跟随 Windows 系统设置自动切换</div>
            </div>
            <div className="seg">
              {themeOptions.map((o) => (
                <button
                  key={o.id}
                  className={settings.theme === o.id ? 'on' : ''}
                  onClick={() => set({ theme: o.id })}
                >
                  {o.label}
                </button>
              ))}
            </div>
          </div>

          <div className="field">
            <div>
              <div className="field-label">主题色</div>
              <div className="field-desc">强调色用于按钮、选中项与运行状态</div>
            </div>
            <div className="swatches">
              {Object.entries(ACCENTS).map(([id, a]) => (
                <button
                  key={id}
                  title={a.name}
                  className={'swatch' + (settings.accent === id ? ' on' : '')}
                  style={{ background: a.hex, color: a.hex }}
                  onClick={() => set({ accent: id })}
                >
                  {settings.accent === id && (
                    <span className="absolute inset-0 flex items-center justify-center text-white">
                      <IconCheck size={13} />
                    </span>
                  )}
                </button>
              ))}
            </div>
          </div>

          <div className="field">
            <div>
              <div className="field-label">编辑器字号</div>
              <div className="field-desc">当前 {settings.fontSize} px</div>
            </div>
            <input
              type="range"
              min="12"
              max="22"
              step="1"
              value={settings.fontSize}
              onChange={(e) => set({ fontSize: Number(e.target.value) })}
            />
          </div>
        </div>

        <div className="section">
          <div className="section-title">运行</div>

          <div className="field">
            <div>
              <div className="field-label">运行方式</div>
              <div className="field-desc">
                内置终端：输出显示在右侧终端，支持直接输入；
                <br />
                外部 CMD 窗口：弹出独立控制台运行程序
              </div>
            </div>
            <div className="seg">
              {runOptions.map((o) => (
                <button
                  key={o.id}
                  className={settings.runMode === o.id ? 'on' : ''}
                  onClick={() => set({ runMode: o.id })}
                >
                  {o.label}
                </button>
              ))}
            </div>
          </div>

          <div className="field">
            <div>
              <div className="field-label">运行前自动保存</div>
              <div className="field-desc">编译前自动把当前内容写入文件</div>
            </div>
            <button
              className="switch"
              data-on={settings.autoSave ? '1' : '0'}
              onClick={() => set({ autoSave: !settings.autoSave })}
              title={settings.autoSave ? '已开启' : '已关闭'}
            >
              <span />
            </button>
          </div>
        </div>

        <div className="section">
          <div className="section-title">关于</div>
          <div className="field">
            <div>
              <div className="field-label">汉语言 IDE</div>
              <div className="field-desc" style={{ wordBreak: 'break-all' }}>
                版本 V{version} · 编译器：{hanPath || '未找到 han.exe'}
              </div>
            </div>
          </div>
        </div>
      </div>
    </div>
  );
}