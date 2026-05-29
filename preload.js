const { contextBridge, ipcRenderer } = require('electron');

contextBridge.exposeInMainWorld('stomperBridge', {
  onAbletonState(callback) {
    if (typeof callback !== 'function') return () => {};

    const listener = (_event, payload) => callback(payload);
    ipcRenderer.on('ableton-state', listener);

    return () => {
      ipcRenderer.removeListener('ableton-state', listener);
    };
  },
});
