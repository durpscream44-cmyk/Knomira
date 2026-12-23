# Installing the world test build

The world probe is a supervised development build. It uses disposable saves and is not a release installer.

Check out the exact commit built by a successful **Knomira Noesis-Free Game Shell (Windows)** run, then run from the repository root in PowerShell.

```powershell
.\prototype\rmlui\Install-Prototype.ps1 -WorldProbe -RunId 123456789 -NoLaunch
```

Replace the example run ID with the successful run ID. The installer checks the workflow name, result and exact checkout commit before downloading. GitHub CLI must be authenticated. The installation is placed under `build/rmlui-prototype/desktop-test-world-probe` and existing installations are preserved as backups.

To start a colony, provide authorized test content through the absolute `KNOMIRA_TEST_CONTENT_DIR` environment variable or an adjacent `test-content` directory. The folder must contain the required tilesheets, shaders, AI files and JSON configuration. These assets are not included in the downloadable artifact. The world probe refuses to start without them. Export sessions before closing if you want to keep them.
