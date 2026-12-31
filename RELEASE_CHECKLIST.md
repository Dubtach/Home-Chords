# Releasing Home-Chords 1.0.0

1. **Licence: done.** AGPLv3 (`LICENSE`, `THIRD_PARTY_NOTICES.md`). Keep the full source public on GitHub (the AGPL requires it).
2. **Green CI**: push to GitHub; the Windows build, unit tests and pluginval (strictness 10) must pass.
3. **Test the installer** (CI artifact `Home-Chords-1.0.0-Windows-Setup.exe`) on a clean Windows machine: VST3 in your DAW, Standalone, uninstall.
4. **Try it in Ableton / FL / Reaper**: save + reopen a project, change buffer size, play from keys, solo/mute parts, copy icon + paste, export.
5. **Sign** (optional but avoids "unknown publisher"): Windows = code-signing certificate (e.g. Azure Trusted Signing or an OV/EV cert) + `signtool` on the plugin and the installer.
6. **Tag and release**: set `VERSION`, `git tag v1.0.0 && git push --tags`; the workflow attaches the zips/installer to a GitHub Release.
7. **Publish**: release page, short demo video, README with install steps, a contact/support address, and a privacy line (the plugin collects nothing).
