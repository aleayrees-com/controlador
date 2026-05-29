const path = require('node:path');
const dgram = require('node:dgram');
const { app, BrowserWindow, Menu, session } = require('electron');
const { parseAbletonBridgePacket } = require('./ableton-bridge-packet');

const ABLETON_BRIDGE_PORT = 49152;
const bridgeWindows = new Set();
let abletonBridgeServer = null;

app.disableHardwareAcceleration();
app.commandLine.appendSwitch('autoplay-policy', 'no-user-gesture-required');
app.commandLine.appendSwitch('enable-features', 'WebMidi');

function allowLocalHardwarePermissions() {
  const allowed = new Set(['media', 'microphone', 'midi', 'midiSysex']);

  session.defaultSession.setPermissionCheckHandler((_webContents, permission) => {
    return allowed.has(permission);
  });

  session.defaultSession.setPermissionRequestHandler((_webContents, permission, callback) => {
    callback(allowed.has(permission));
  });
}

function createWindow() {
  const win = new BrowserWindow({
    width: 1536,
    height: 864,
    minWidth: 1024,
    minHeight: 640,
    title: 'StomperAYRES Foot Display',
    backgroundColor: '#020617',
    autoHideMenuBar: true,
    webPreferences: {
      contextIsolation: true,
      nodeIntegration: false,
      sandbox: true,
      preload: path.join(__dirname, 'preload.js'),
    },
  });

  bridgeWindows.add(win);
  win.on('closed', () => bridgeWindows.delete(win));
  win.loadFile(path.join(__dirname, 'StomperAYRES_Foot_Display_TUNER_PREVIEW_v1.html'));
}

function broadcastAbletonState(payload) {
  for (const win of bridgeWindows) {
    if (!win.isDestroyed()) {
      const { webContents } = win;
      webContents.send('ableton-state', payload);
    }
  }
}

function startAbletonBridgeServer() {
  if (abletonBridgeServer) return;

  const server = dgram.createSocket('udp4');
  server.on('message', (message) => {
    const payload = parseAbletonBridgePacket(message);
    if (payload) broadcastAbletonState(payload);
  });
  server.on('error', () => {
    try { server.close(); } catch (_error) {}
    abletonBridgeServer = null;
  });
  server.bind(ABLETON_BRIDGE_PORT, '127.0.0.1');
  abletonBridgeServer = server;
}

app.whenReady().then(() => {
  Menu.setApplicationMenu(null);
  allowLocalHardwarePermissions();
  startAbletonBridgeServer();
  createWindow();

  app.on('activate', () => {
    if (BrowserWindow.getAllWindows().length === 0) createWindow();
  });
});

app.on('window-all-closed', () => {
  if (abletonBridgeServer) {
    try { abletonBridgeServer.close(); } catch (_error) {}
    abletonBridgeServer = null;
  }
  if (process.platform !== 'darwin') app.quit();
});
