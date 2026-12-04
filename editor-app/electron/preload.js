'use strict';

const { contextBridge, ipcRenderer } = require('electron');

contextBridge.exposeInMainWorld('han', {
  info: () => ipcRenderer.invoke('app:info'),

  getSettings: () => ipcRenderer.invoke('settings:get'),
  setSettings: (s) => ipcRenderer.invoke('settings:set', s),

  openDialog: () => ipcRenderer.invoke('dialog:open'),
  saveDialog: (suggest) => ipcRenderer.invoke('dialog:save', suggest),
  readFile: (p) => ipcRenderer.invoke('file:read', p),
  writeFile: (filePath, text) => ipcRenderer.invoke('file:write', { filePath, text }),

  run: (payload) => ipcRenderer.invoke('run:start', payload),
  stop: () => ipcRenderer.send('run:stop'),
  sendInput: (text) => ipcRenderer.send('run:input', text),

  minimize: () => ipcRenderer.send('win:minimize'),
  toggleMaximize: () => ipcRenderer.send('win:maximize'),
  close: () => ipcRenderer.send('win:close'),

  onOutput: (fn) => {
    const h = (_e, payload) => fn(payload);
    ipcRenderer.on('run:output', h);
    return () => ipcRenderer.removeListener('run:output', h);
  },
  onState: (fn) => {
    const h = (_e, payload) => fn(payload);
    ipcRenderer.on('run:state', h);
    return () => ipcRenderer.removeListener('run:state', h);
  },
  onWindowState: (fn) => {
    const h = (_e, payload) => fn(payload);
    ipcRenderer.on('win:state', h);
    return () => ipcRenderer.removeListener('win:state', h);
  },
  onOpenFile: (fn) => {
    const h = (_e, payload) => fn(payload);
    ipcRenderer.on('file:opened', h);
    return () => ipcRenderer.removeListener('file:opened', h);
  },
});