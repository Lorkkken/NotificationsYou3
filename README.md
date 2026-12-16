<div align="center">
  <img src="assets/app.png" alt="NotificationsYou3 Logo" width="330" />
  <p><b>A fast, lightweight replacement for standard Windows notifications in the style of Material You 3.</b></p>
  <p>Replaces default system banners with clean, animated cards without slowing down your PC.</p>
</div>

> [!NOTE]
> Currently, the application interface is only available in Russian. English localization will be added in update **1.1**.

---

## About the project
NotificationsYou3 replaces standard Windows toast notifications with clean, modern banners featuring smooth animations and soft shadows. The app is written from scratch in pure C++17 using native Windows APIs (Direct2D and DirectWrite), so it runs silently in the background with almost zero impact on RAM or CPU.

## Key features
* **Material You 3 aesthetic:** Clean modern design with smooth fade/slide transitions and native font rendering.
* **Lightweight and fast:** No Electron, .NET, or heavy frameworks — just a small standalone executable.
* **One-click setup:** Includes a custom GUI installer (`NotificationsYou3_Setup.exe`) that handles installation, autostart, and hiding default Windows banners automatically.

## Roadmap / Upcoming updates
* **Version 1.1:** A built-in settings menu will be added, allowing you to customize notification colors, animation styles, and screen position, along with English language support.

## Screenshots
![Notifications Preview](assets/preview.png)

## Installation
1. Open the **[Releases](../../releases)** page.
2. Download the latest `NotificationsYou3_Setup.exe`.
3. Run the installer, choose a folder, and click **Install**.

## Building from source (MSYS2 / MinGW-w64)
1. Install [MSYS2](https://msys2.org) along with the `mingw-w64-ucrt-x86_64-toolchain` package.
2. Open the **MSYS2 UCRT64** terminal inside the project directory and run:
```bash
windres app.rc -O coff -o app.res
g++ -static -O3 -std=c++17 -DUNICODE -D_UNICODE -mwindows NotificationsYou3.cpp app.res -o NotificationsYou3.exe -luser32 -lgdi32 -lshell32 -lole32 -ld2d1 -ldwrite -lwindowscodecs -ladvapi32
windres installer.rc -O coff -o installer.res
g++ -static -O3 -std=c++17 -DUNICODE -D_UNICODE -mwindows installer.cpp installer.res -o NotificationsYou3_Setup.exe -luser32 -lgdi32 -lshell32 -lole32 -luuid -lcomctl32 -ladvapi32
```

## Author
Created by **Lorkken**

---
---

<div align="center">
  <h1>NotificationsYou3 (Русский)</h1>
  <p><b>Быстрая и лёгкая замена стандартных уведомлений Windows в стиле Material You 3.</b></p>
  <p>Меняет обычные системные баннеры на аккуратные анимированные карточки и почти не тратит ресурсы ПК.</p>
</div>

> [!NOTE]
> На данный момент интерфейс программы доступен только на русском языке. Поддержка других языков (включая английский) появится в обновлении **1.1**.

## О проекте
NotificationsYou3 заменяет обычные системные уведомления Windows на аккуратные современные баннеры с плавной анимацией и мягкими тенями. Программа написана с нуля на чистом C++17 с использованием стандартных компонентов Windows (Direct2D и DirectWrite), поэтому работает в фоне незаметно и почти не расходует оперативную память и процессор.

## Основные возможности
* **Стиль Material You 3:** Лаконичный современный дизайн с плавным появлением и чётким рендерингом шрифтов.
* **Минимальная нагрузка:** Никаких тяжёлых движков вроде Electron или .NET — только компактный нативный `.exe`.
* **Простая установка:** В комплекте идёт собственный графический установщик (`NotificationsYou3_Setup.exe`), который сам скопирует файлы, добавит программу в автозапуск и отключит стандартные уведомления Windows.

## Планы и обновления
* **Версия 1.1:** Будет добавлено окно настроек уведомлений (можно будет менять цвет, тип анимации и расположение баннеров на экране), а также поддержка английского языка.

## Скриншоты
![Превью уведомлений](assets/preview.png)

## Установка
1. Перейдите в раздел **[Releases](../../releases)**.
2. Скачайте актуальный файл `NotificationsYou3_Setup.exe`.
3. Запустите установщик, выберите папку и нажмите **«Установить»**.

## Сборка из исходного кода (MSYS2 / MinGW-w64)
1. Установите [MSYS2](https://msys2.org) и пакет компилятора `mingw-w64-ucrt-x86_64-toolchain`.
2. Откройте терминал **MSYS2 UCRT64** в папке с исходниками и выполните:
```bash
windres app.rc -O coff -o app.res
g++ -static -O3 -std=c++17 -DUNICODE -D_UNICODE -mwindows NotificationsYou3.cpp app.res -o NotificationsYou3.exe -luser32 -lgdi32 -lshell32 -lole32 -ld2d1 -ldwrite -lwindowscodecs -ladvapi32
windres installer.rc -O coff -o installer.res
g++ -static -O3 -std=c++17 -DUNICODE -D_UNICODE -mwindows installer.cpp installer.res -o NotificationsYou3_Setup.exe -luser32 -lgdi32 -lshell32 -lole32 -luuid -lcomctl32 -ladvapi32
```

## Автор
Разработано **Lorkken**
