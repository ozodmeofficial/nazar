# Nazar — sinfxonani boshqarish tizimi

Veyon g'oyasi asosida, lekin **bitta kalit** bilan ishlaydigan, C++17 va Qt 6 da yozilgan dastur.
IP manzil ham, MAC manzil ham kiritilmaydi: kompyuterlar lokal tarmoqda o'zi topiladi.

| Dastur | Kim uchun | Vazifasi |
|---|---|---|
| `nazar-master` | Ustoz | Kompyuterlar paneli, ekranlarni ko'rish va boshqarish, demo, qulflash, fayl yuborish... |
| `nazar-agent`  | O'quvchi | Fonda ishlaydi, ustoz buyruqlarini bajaradi, tray'da "✋ qo'l ko'tarish" tugmasi bor |

## Yuklab olish

**Windows:** [Nazar-windows-x64.zip](https://github.com/ozodmeofficial/nazar/releases/download/latest/Nazar-windows-x64.zip)
— arxivni oching, ichida `nazar-master.exe` (ustoz) va `nazar-agent.exe` (o'quvchi) bor.
Qo'shimcha hech narsa o'rnatish shart emas (Qt, OpenSSL va VC++ runtime ichida).

Har bir `main` ga push'dan keyin GitHub Actions dasturni qayta yig'adi, barcha testlarni (Windows va Linux'da)
o'tkazadi va shu havoladagi faylni yangilaydi.

## Qanday ishlatiladi (3 qadam)

1. **Ustoz kompyuteri:** `nazar-master.exe` ni ishga tushiring. Birinchi marta **sinf kaliti** ko'rsatiladi,
   masalan: `EQWK-576R-H1P6-SZJT-K8NW-AV5K-B209-KFSN`.
2. **O'quvchi kompyuterlari:** `nazar-agent.exe` ni ishga tushiring va shu kalitni bir marta kiriting.
   Ko'p kompyuterga birdaniga o'rnatish uchun: `nazar-agent.exe --key EQWK-576R-...`
3. Tamom. Agent keyingi safar Windows bilan birga o'zi ishga tushadi, ustoz panelida esa kompyuterlar
   avtomatik paydo bo'ladi.

> Windows Firewall so'rasa, **ruxsat bering** (TCP 47800, UDP 47801–47802).

## Imkoniyatlar (v0.1)

**Kuzatish va boshqarish**
- Barcha ekranlar jonli ko'rinishda; o'lchamni pastdagi slayder bilan o'zgartirish mumkin
- Ikki marta bosilsa — masofadan ko'rish, "🖱 Boshqarish" tugmasi bilan — to'liq boshqarish
  (sichqoncha, klaviatura; lotin va kirill harflari to'g'ri yetib boradi)
- Skrinshot (bitta yoki barcha kompyuterlar)

**Dars o'tish**
- 🔒 Qulflash ("Diqqat! Ustozga qarang" ekrani; Windows'da Alt+Tab va Win tugmasi ham bloklanadi)
- 📺 Demo: ustoz ekrani o'quvchilarga to'liq ekranda yoki oynada ko'rsatiladi
- 💬 Xabar va chat (ikki tomonlama), ✋ qo'l ko'tarish (ustozga ovozli signal bilan)
- 🌐 Saytni ochish, ▶ dasturni ishga tushirish, 📁 fayl yuborish
  (o'quvchida `Ish stoli/Nazar fayllar` papkasiga tushadi)

**Quvvat**
- ⚡ Wake-on-LAN: MAC manzillar agentdan **avtomatik** yig'iladi; boshqa subnetdagi kompyuterlar
  yoniq agentlar orqali uyg'otiladi
- Qayta yuklash, o'chirish, tizimdan chiqarish

**Ishonchlilik**
- Ustoz dasturi to'satdan yopilsa, o'quvchilar 15 soniyadan keyin avtomatik qulfdan chiqadi
- Uzilgan kompyuterlarga avtomatik qayta ulanish (exponential backoff)
- Oflayn kompyuterlar ro'yxatda qoladi (WoL bilan yoqish uchun)

## Arxitektura

```
src/core/     — sof C++17 + OpenSSL: kalit formati, handshake, shifrlash (Qt'siz, testlar bilan)
src/common/   — Qt: shifrlangan ulanish, avtomatik topish, ekran kodeki, WoL
src/agent/    — o'quvchi ilovasi
src/master/   — ustoz ilovasi
tests/        — core testlari (493 ta tekshiruv)
```

### "Bitta kalit" qanday ishlaydi

- Ustoz birinchi ishga tushganda **Ed25519** kalit juftligi yaratiladi (maxfiy qismi faqat ustoz kompyuterida).
- **Sinf kaliti** = ustoz ochiq kalitining 136-bitli barmoq izi + 24-bitli nazorat yig'indisi,
  Crockford Base32 da 32 belgi. Bitta harf xato yozilsa — darhol aniqlanadi.
- Kalitda **maxfiy narsa yo'q**. O'quvchi kompyuteridan uni o'g'irlagan odam baribir ustoz bo'la olmaydi.
- Har bir ulanish: X25519 (forward secrecy) + Ed25519 imzolar (SIGMA uslubida o'zaro autentifikatsiya)
  → HKDF-SHA256 → **ChaCha20-Poly1305**. Replay va o'zgartirilgan paketlar rad etiladi.
- Agent identifikatori uning ochiq kalitidan hosil qilinadi — boshqa kompyuter uni soxtalashtira olmaydi.

### Tezlik

- Hammasi asinxron (Qt event loop). Kodlash alohida oqimlarda (`QtConcurrent`).
- Ekran 64×64 bo'laklarga bo'linadi, faqat **o'zgargan** qismlar yuboriladi; ekran ko'p o'zgarsa — butun kadr.
- **Flow control:** agent keyingi kadrni ustoz oldingisini qabul qilganidan keyingina yuboradi —
  tarmoq bo'g'ilganda navbat to'planmaydi, kechikish o'smaydi.
- Panelda kichik ko'rinish (480px, 2 kadr/s), masofadan ko'rishda to'liq (25 kadr/s) — avtomatik almashadi.
- Demo: ustoz ekrani **bir marta** kodlanadi, barcha o'quvchilarga ulashiladi. Sekin kompyuter
  boshqalarni sekinlashtirmaydi.

## Yig'ish (build)

Har bir `push` da GitHub Actions Windows va Linux uchun avtomatik yig'adi.
Tayyor fayllar: **Actions → oxirgi build → Artifacts** (`nazar-windows-x64`).

Qo'lda yig'ish:

```bash
# Linux (Ubuntu 24.04)
sudo apt install cmake ninja-build libssl-dev libx11-dev libxtst-dev
# Qt 6.5+ (masalan, Qt Online Installer orqali)
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release -DCMAKE_PREFIX_PATH=~/Qt/6.8.3/gcc_64
cmake --build build && ctest --test-dir build
```

Windows: Qt 6.5+ (MSVC 2022) + OpenSSL 3 (`OPENSSL_ROOT_DIR` o'rnating), so'ngra xuddi shunday CMake.

## Hozirgi cheklovlar (halol ro'yxat)

- Agent foydalanuvchi seansida ishlaydi (Windows service emas) — kirish ekranini (login) ko'rsatmaydi.
- Ekranni olish `QScreen::grabWindow` orqali (faqat asosiy monitor). Wayland'da ishlamaydi.
- macOS'da masofadan boshqarish hali yo'q.
- Ctrl+Alt+Del'ni hech qaysi oddiy dastur bloklay olmaydi (Windows himoyasi).
- Avtomatik topish faqat bitta broadcast domenida ishlaydi (relay server — keyingi bosqichda).

## Yo'l xaritasi

**v0.2 — tezlik**
- Apparat H.264/HEVC kodlash (NVENC / QuickSync / AMF / VA-API) FFmpeg orqali
- DXGI Desktop Duplication (Windows), PipeWire portal (Wayland), ScreenCaptureKit (macOS)
- Demo uchun UDP multicast + FEC (100+ kompyuter, ustoz tarmog'iga yuk qo'shmasdan)

**v0.3 — korxona darajasi**
- Windows service + seans ishchisi (login ekrani, foydalanuvchini almashtirish)
- O'rnatuvchi (MSI/NSIS), guruh siyosati orqali ommaviy o'rnatish
- Relay/rendezvous server (turli binolar, internet orqali)
- Yangi kompyuterlarni ustoz tasdiqlashi (hozir — avtomatik)

**v0.4 — dars uchun**
- Sayt filtri (oq/qora ro'yxat), dasturlarni bloklash, USB/audio/kamera boshqaruvi
- Test va so'rovnoma, yulduzcha va reyting, klaviatura mashqlari
- Topshiriqni tarqatish va yig'ish, darsni yozib olish, ekranga chizish (annotatsiya)
- Dars jadvali bo'yicha avtomatik siyosatlar, ustoz uchun mobil ilova, plagin SDK
