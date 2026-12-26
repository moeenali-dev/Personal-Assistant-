\# Personal Assistant



A lightweight Windows desktop sticky-note pill widget built with a \*\*C++ UI\*\* and a \*\*headless Java core\*\* communicating over a local TCP bridge (`127.0.0.1:5050`).



\## Features (v2)

\- Hover-to-expand floating pill with drag-to-move and remembered position

\- Global hotkeys: `Ctrl + Alt + H` (hide/show), `Ctrl + Alt + Space` (quick add)

\- Tags \& due dates (e.g. `Submit lab #uni @2026-12-30 17:00`) with reminder popups

\- Search (`Find`), `Focus 25m` Pomodoro timer, and `Trash` (restore / delete forever)

\- Tray icon controls: Pause hover, Opacity, Auto-start, Quit



\## Build (Windows 10/11)

1\. Install JDK 17+ and 64-bit MinGW-w64 (both on `PATH`).

2\. Run `powershell -ExecutionPolicy Bypass -File .\\build.ps1`.

3\. Output is generated in `dist\\PersonalAssistant`.

