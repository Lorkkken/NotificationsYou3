<div align="center">
  <img src="assets/app.png" alt="NotificationsYou3 logo" width="300" />
  <h1>NotificationsYou3</h1>
  <p><strong>A lightweight native Windows notification replacement with a Material You 3-inspired interface.</strong></p>
  <p>Custom notification cards, appearance settings and animated transitions — built with C++17 and Windows APIs.</p>
</div>

<p align="center">
  <img src="assets/preview.png" alt="NotificationsYou3 preview" width="760" />
</p>

> [!NOTE]
> The application interface is currently available in Russian.

## Features

- Native Windows application written in C++17.
- Material You 3-inspired appearance with dark and light themes.
- Optional Glass styling and glow effects.
- Rounded or square notification cards.
- Full-perimeter or left-side accent border.
- Classic, Drop and Mixed notification animations.
- Click a notification to switch to or open the source application (including apps minimized to the tray).
- Optional handling of standard Windows notification banners.
- Lightweight implementation using Win32, Direct2D and DirectWrite.

## What's New in v1.2.1

- **Click to open app** — left-clicking a notification card switches to or activates the corresponding application; clicking the close button (`×`) or right-clicking only dismisses the notification.
- **Tray app wake-up** — apps minimized to the system tray (such as Discord, Steam, Telegram and Spotify) are properly woken via AUMID activation (`IApplicationActivationManager` / `shell:AppsFolder`) or single-instance executable relaunch instead of just forcing a hidden window visible.
- **Version bump** — updated application and installer version strings to `1.2.1`.

## Installation

1. Open [Releases](../../releases).
2. Download the latest `NotificationsYou3_Setup.exe`.
3. Run the installer and follow its instructions.

Only download binaries published in this repository's Releases.

## Build from source — MSYS2 UCRT64

### Requirements

- Windows 10/11.
- [MSYS2](https://www.msys2.org/).
- The **UCRT64** environment.
- MinGW-w64 GCC toolchain.

Open the **MSYS2 UCRT64** terminal and update/install the toolchain:

```bash
pacman -Syu
pacman -S --needed mingw-w64-ucrt-x86_64-toolchain
```

If MSYS2 asks you to close the terminal during the update, reopen UCRT64 and run the update command again.

### Build

The C++ sources and resource files are in `SourceСode/` (the folder name contains a Cyrillic capital **С**). In the UCRT64 terminal, go to that directory. For example:

```bash
cd /c/path/to/NotificationsYou3/SourceСode
```

A build script is provided:

```bash
chmod +x build-msys2-ucrt64.sh
./build-msys2-ucrt64.sh
```

The script performs the required steps in order:

1. Compiles `app.rc` into `app.res`.
2. Builds `NotificationsYou3.exe`.
3. Compiles `installer.rc` into `installer.res`.
4. Builds `NotificationsYou3_Setup.exe`.

The order matters: `installer.rc` embeds `NotificationsYou3.exe`, so the main application must exist before the installer resources are compiled.

### Manual build commands

Run these commands from inside `SourceСode/`.

Build the application:

```bash
windres app.rc -O coff -o app.res

g++ -static -static-libgcc -static-libstdc++ -O3 -std=c++17 \
  -DUNICODE -D_UNICODE -mwindows \
  NotificationsYou3.cpp app.res \
  -o NotificationsYou3.exe \
  -luser32 -lgdi32 -lshell32 -lole32 \
  -ld2d1 -ldwrite -lwindowscodecs -ladvapi32
```

Then build the installer:

```bash
windres installer.rc -O coff -o installer.res

g++ -static -static-libgcc -static-libstdc++ -O3 -std=c++17 \
  -DUNICODE -D_UNICODE -mwindows \
  installer.cpp installer.res \
  -o NotificationsYou3_Setup.exe \
  -luser32 -lgdi32 -lshell32 -lole32 -luuid \
  -lcomctl32 -ladvapi32
```

### Static linking notes

The `-static`, `-static-libgcc` and `-static-libstdc++` flags statically link the available MinGW/GCC runtime libraries. Windows system APIs and components such as Win32, Direct2D and DirectWrite remain Windows-provided DLL dependencies; they are not bundled into the executable.

### Verify the build

```bash
file NotificationsYou3.exe NotificationsYou3_Setup.exe
```

Test both executables on Windows before publishing a release.

## Repository hygiene

Generated object/resource files and local build outputs should generally not be committed. The repository's `.gitignore` excludes common MSYS2/MinGW build artifacts.

## Author

Created by **Lorkken**.

---

<div align="center">
  <h1>NotificationsYou3 — Русский</h1>
  <p><strong>Лёгкая нативная замена стандартных уведомлений Windows с интерфейсом в стиле Material You 3.</strong></p>
  <p>Настройка внешнего вида уведомлений, эффектов и анимаций. C++17, Win32, Direct2D и DirectWrite.</p>
</div>

## Возможности

- Нативное приложение Windows на C++17.
- Интерфейс в стиле Material You 3 с тёмной и светлой темами.
- Стеклянное оформление Glass и эффект свечения.
- Скруглённая или квадратная форма уведомлений.
- Обводка по периметру или только слева.
- Три варианта анимации: классическая, капля и смешанная.
- Переход в приложение по клику на уведомление (включая программы, свёрнутые в трей).
- Настройка отображения стандартных баннеров Windows.
- Низкая нагрузка благодаря использованию Win32, Direct2D и DirectWrite.

## Что нового в v1.2.1

- **Переход в приложение по клику** — левый клик по карточке уведомления переключает на соответствующую программу или запускает её; клик по кнопке `×` и правый клик по-прежнему только закрывают уведомление.
- **Корректное пробуждение из трея** — программы, свёрнутые в трей (например, Discord, Steam, Telegram и Spotify), сначала активируются по `primaryId` (`IApplicationActivationManager` / `shell:AppsFolder`) или через повторный запуск их `.exe`, чтобы окно не открывалось в «зависшем» состоянии.
- **Обновление версии** — версия приложения и установщика обновлена до `1.2.1`.

## Установка

1. Перейдите в раздел [Releases](../../releases).
2. Скачайте последнюю версию `NotificationsYou3_Setup.exe`.
3. Запустите установщик и следуйте инструкциям.

Скачивайте исполняемые файлы только из Releases этого репозитория.

## Сборка из исходного кода — MSYS2 UCRT64

### Требования

- Windows 10/11.
- [MSYS2](https://www.msys2.org/).
- Среда **UCRT64**.
- Компилятор MinGW-w64 GCC.

Откройте терминал **MSYS2 UCRT64**, обновите пакеты и установите компилятор:

```bash
pacman -Syu
pacman -S --needed mingw-w64-ucrt-x86_64-toolchain
```

Если MSYS2 попросит закрыть терминал во время обновления, откройте UCRT64 заново и повторите обновление.

### Сборка

Исходники C++ и ресурсные файлы находятся в папке `SourceСode/` (в имени папки используется кириллическая заглавная буква **С**). Перейдите в неё из терминала UCRT64:

```bash
cd /c/path/to/NotificationsYou3/SourceСode
```

В репозитории есть скрипт автоматической сборки:

```bash
chmod +x build-msys2-ucrt64.sh
./build-msys2-ucrt64.sh
```

Скрипт выполняет действия в правильном порядке:

1. Компилирует `app.rc` в `app.res`.
2. Собирает `NotificationsYou3.exe`.
3. Компилирует `installer.rc` в `installer.res`.
4. Собирает `NotificationsYou3_Setup.exe`.

Порядок важен: файл `installer.rc` встраивает `NotificationsYou3.exe`, поэтому сначала необходимо собрать основное приложение.

### Ручная сборка

Все команды выполняются из папки `SourceСode/`.

Сборка приложения:

```bash
windres app.rc -O coff -o app.res

g++ -static -static-libgcc -static-libstdc++ -O3 -std=c++17 \
  -DUNICODE -D_UNICODE -mwindows \
  NotificationsYou3.cpp app.res \
  -o NotificationsYou3.exe \
  -luser32 -lgdi32 -lshell32 -lole32 \
  -ld2d1 -ldwrite -lwindowscodecs -ladvapi32
```

Затем сборка установщика:

```bash
windres installer.rc -O coff -o installer.res

g++ -static -static-libgcc -static-libstdc++ -O3 -std=c++17 \
  -DUNICODE -D_UNICODE -mwindows \
  installer.cpp installer.res \
  -o NotificationsYou3_Setup.exe \
  -luser32 -lgdi32 -lshell32 -lole32 -luuid \
  -lcomctl32 -ladvapi32
```

### Что означает статическая сборка

Флаги `-static`, `-static-libgcc` и `-static-libstdc++` статически подключают доступные библиотеки MinGW/GCC и C++ runtime. Системные API и компоненты Windows, включая Win32, Direct2D и DirectWrite, остаются DLL-зависимостями самой Windows и не встраиваются в EXE.

### Проверка результата

```bash
file NotificationsYou3.exe NotificationsYou3_Setup.exe
```

Перед публикацией проверьте оба EXE на Windows.

## Файлы сборки

Временные объектные файлы, ресурсы и локальные EXE обычно не нужно добавлять в Git. Файл `.gitignore` исключает распространённые артефакты сборки MSYS2/MinGW.

## Автор

Разработано **Lorkken**.
