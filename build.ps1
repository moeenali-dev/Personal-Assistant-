# Builds dist\PersonalAssistant. Needs JDK 17+ and MinGW-w64 (64-bit) on PATH.
$ErrorActionPreference = "Stop"
function Check { if ($LASTEXITCODE) { throw "Build step failed" } }
$out = "dist\PersonalAssistant"
if (Test-Path build) { Remove-Item build -Recurse -Force }
New-Item -ItemType Directory -Force build, "$out\data" | Out-Null
if (Test-Path "$out\runtime") { Remove-Item "$out\runtime" -Recurse -Force }
javac -encoding UTF-8 -d build (Get-ChildItem java-core\*.java).FullName; Check
jar cf "$out\app.jar" -C build .; Check
jlink --add-modules java.base --strip-debug --no-header-files --no-man-pages --output "$out\runtime"; Check
g++ -std=c++17 -O2 -static -mwindows -municode -DUNICODE -D_UNICODE cpp-ui\main.cpp cpp-ui\pill_window.cpp cpp-ui\bridge.cpp -o "$out\PersonalAssistant.exe" -lws2_32 -lgdi32 -luser32 -lshell32 -ladvapi32; Check
Write-Host "Done: $out"
