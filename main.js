const { app, BrowserWindow } = require("electron");

app.whenReady().then(() => {
  const win = new BrowserWindow({
    width: 1280,
    height: 800,
    backgroundColor: "#060606", // the page's own black, so the window doesn't flash white while it loads
    autoHideMenuBar: true
  });
  win.loadFile("index.html");
});

app.on("window-all-closed", () => app.quit());