# Contributing

Thanks for helping improve this project.

## Development

1. Use Windows 10/11.
2. Install Node.js, npm, CMake, and Visual Studio Build Tools with the Desktop development with C++ workload.
3. Run `npm ci`.
4. Run `npm run check` before opening a pull request.
5. Build native components from an elevated PowerShell terminal when driver registration is required.

## Pull requests

- Keep demo and production behavior separate.
- Do not commit `node_modules/`, `dist/`, native build outputs, generated installers, private certificates, or FFmpeg binaries.
- Document any new native dependency in `readme.md`.
- Mention whether a change requires re-registering the DirectShow virtual camera.
