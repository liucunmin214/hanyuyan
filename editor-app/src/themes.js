/* 主题与配色：UI 用 CSS 变量，代码高亮用这里的色板 */

export const ACCENTS = {
  blue:    { name: '经典蓝', hex: '#3b82f6' },
  cyan:    { name: '湖光青', hex: '#0891b2' },
  emerald: { name: '松石绿', hex: '#059669' },
  violet:  { name: '星云紫', hex: '#7c3aed' },
  amber:   { name: '暖阳橙', hex: '#d97706' },
  pink:    { name: '樱花粉', hex: '#db2777' },
};

export const THEMES = {
  dark: {
    ui: {
      '--bg': '#0d0f14',
      '--bg-soft': '#121620',
      '--panel': '#151a23',
      '--panel-2': '#1a202b',
      '--panel-3': '#20273400',
      '--border': '#242b37',
      '--border-strong': '#2f3846',
      '--text': '#e8ecf3',
      '--text-soft': '#c2c9d6',
      '--dim': '#8b95a7',
      '--shadow': 'rgba(0, 0, 0, 0.45)',
      '--term-bg': '#10141b',
      '--hover': 'rgba(255, 255, 255, 0.06)',
      '--active': 'rgba(255, 255, 255, 0.10)',
    },
    hl: {
      kw: '#7aa2f7',
      type: '#bb9af7',
      str: '#9ece6a',
      num: '#2ac3de',
      com: '#5c6773',
      fn: '#7dcfff',
      op: '#a9b1d6',
      text: '#c8d3e6',
      gutter: '#3f4a5c',
      selection: 'rgba(122, 162, 247, 0.22)',
      activeLine: 'rgba(255, 255, 255, 0.035)',
    },
  },
  light: {
    ui: {
      '--bg': '#eceff5',
      '--bg-soft': '#f4f6fa',
      '--panel': '#ffffff',
      '--panel-2': '#f7f9fc',
      '--panel-3': '#eef2f800',
      '--border': '#e2e7f0',
      '--border-strong': '#d3dae6',
      '--text': '#1b2130',
      '--text-soft': '#3a4356',
      '--dim': '#6b7487',
      '--shadow': 'rgba(23, 33, 54, 0.10)',
      '--term-bg': '#fbfcfe',
      '--hover': 'rgba(23, 33, 54, 0.05)',
      '--active': 'rgba(23, 33, 54, 0.08)',
    },
    hl: {
      kw: '#1d4ed8',
      type: '#7c3aed',
      str: '#0f7b3f',
      num: '#0e7490',
      com: '#8d97a8',
      fn: '#0369a1',
      op: '#4b5563',
      text: '#232a3a',
      gutter: '#b3bccb',
      selection: 'rgba(29, 78, 216, 0.14)',
      activeLine: 'rgba(23, 33, 54, 0.035)',
    },
  },
};

export function resolveTheme(theme) {
  if (theme === 'auto') {
    const dark = window.matchMedia('(prefers-color-scheme: dark)').matches;
    return dark ? 'dark' : 'light';
  }
  return theme === 'light' ? 'light' : 'dark';
}