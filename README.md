# STEAL MY BRAINROT 💀

**2D top-down veiksmo ir strategijos žaidimas, sukurtas procedūrinio programavimo stiliumi C++17 kalba su SFML biblioteka.**

Žaidimo tikslas – rinkti rečiausias *brainrot* būtybes, kaupti pinigus, gudriai vogti iš priešininkų bazių naudojant **Counter-Brainrot** taktiką, gaudyti ir **BONK**'inti vagis, išgyventi atsitiktinius įvykius ir laimėti **SUPREME BRAINROT LORD** titulą!

---

## Pagrindinės funkcijos

- **3 žaidimo režimai ir 2–10 žaidėjų / botų pasirinkimas:**
  - Pagrindiniame meniu galima patogiai pasirinkti bendrą dalyvių skaičių (**2–10**):
    - **Solo vs AI Bots** – jūs + nuo **1 iki 9** protingų AI botų (su kliūčių apėjimu ir aktyvia gynyba!).
    - **Local 2P (+ Bots)** – 2 žaidėjai viename ekrane (`WASD` prieš `Rodykles`) + **0–8** AI botai.
    - **LAN Multiplayer (Host / Join iki 10 žaidėjų)** – server-authoritative hibridinė **TCP + UDP** tinklo architektūra su saugiu numatytuoju `LOCALHOST ONLY` (127.0.0.1) režimu ir `sessionToken` autentifikavimu.
- **4 skirtingi žemėlapiai su unikaliomis interaktyviomis mechanikomis (automatiškai prisitaiko prie 2–10 bazių):**
  1. **CLASSIC BRAINROT PARK** – subalansuota arena su **Speed Boost Pads** greičio zonomis.
  2. **FRIDGERINO ICE LAB** – užšalusi laboratorija su ilgais bunkeriais ir **Ice Drift** ledo zonomis.
  3. **OHIO LAVA CITADEL** – obsidiano tvirtovė su pulsuojančiais **Lava Geysers** geizeriais.
  4. **CYBER 67 METROPOLIS** – neoninis labirintas su sujungtais **Teleport Portals** portalais.
- **10 unikalių *Brainrot* būtybių** su skirtingais sviediniais (įskaitant naujas **Tralalero Tralala** su rikošetuojančiais sportbačiais, **Bombardiro Crocodilo** su mini-bombomis ir **Tung Tung Sahur** su 360° garsine šoko banga!).
- **Arenos *Power-Up'ai* ir *Mystery Crate*:** *Sigma Speed*, *Ghost Cloak*, *Iron Shield*, *Cash Magnet*, *Mega Bonk* bei auksinė paslapčių skrynia (`Hold E`).
- **Mutation Fusion Lab (`[U] → [7]`):** suliekite 2 vienodas būtybes į aukštesnę mutaciją (`Normal → Golden → Diamond → Rainbow → 67 MUTATION`).
- **Gyvos mini-užduotys (*Contracts*), *Steal Streak* ir *Bounty* sistema:** vykdykite mini-užduotis už pinigines premijas ir medžiokite lyderį su auksine `BOUNTY +$250` karūna!
  1. **Bananini Criminalini** *(Common)* – bananų žievelės (priverčia slysti!)
  2. **Fridgerino** *(Common)* – ledo kubeliai (sulėtina 45 %)
  3. **Pigeonio Mafia** *(Rare)* – sprogstantys kiaušiniai (AoE sprogimas + atstūmimas)
  4. **Froggini Rizzini** *(Rare)* – lipni gleivė (sulėtina 70 %)
  5. **Cappuccinio Assassino** *(Epic)* – greitas espreso šūvis (numuša Dash energiją)
  6. **Sharkanini 67** *(Epic)* – greita 3 vandens srovių serija
  7. **THE 67 GOD** *(Legendary)* – milžiniškas švytintis „67“ sviedinys, kertantis kliūtis
- **Counter-Brainrot sistema (`Q` – Flex Decoy):** priartėjus prie priešo būtybės rodoma užuomina, kas ją neutralizuoja, o HUD apačioje matoma turimų *Flex* būtybių juosta (`TAB`). Iškvietus *Flex* hologramą, konkurentas nustoja šaudyti (o *THE 67 GOD* pradeda šokti!).
- **Vagystė ir gynybinis BONK smūgis:** laikykite `E` prie priešo būtybės, venkite šūvių ir parneškite ją į savo bazę (-30 % greičio, 2 smūgiai = pametate, šeimininkui įsijungia **ALARM!** ir raudona rodyklė). Šeimininkas gali pasivyti vagį ir paspausti **`G` arba `Left Click` (BONK!)**, kad išmuštų pavogtą būtybę!
- **Fizinis Centrinis turgus, pardavimas ir mutacijos:** turguje stovi 5 gyvi būtybių pjedestalai (galima pirkti priėjus ir paspaudus `E`, arba spausti `B` pilnam langui + *Reroll*). Mutacijos: *Golden (2x)*, *Diamond (5x)*, *Rainbow (10x)*, *67 Mutation (67x)*. Nereikalingą būtybę galima parduoti už 60 % vertės (`X` šalia jos arba `[6]` Upgrade lange).
- **5 atsitiktiniai įvykiai:** `67 RAIN`, `BRAINROT REVOLUTION`, `COUNTER DAY`, `SPEED MODE`, `GOLDEN HOUR`.
- **Failų išsaugojimas (*Hall of Brainrot Fame*):** nustatymai automatiškai išsaugomi `settings.cfg`, o Top 5 rekordai – `highscores.txt` (peržiūrimi pagrindiniame meniu).

---

## Valdymas

### 1 žaidėjas (ir LAN žaidėjas)
| Klavišas | Veiksmas |
| :--- | :--- |
| `W / A / S / D` | Judėjimas |
| `Space` | Dash (spurtas, nutraukia slydimą) |
| `G` arba `Left Click` | **BONK** smūgis (atstumia priešą ir išmuša pavogtą būtybę!) |
| `Laikyti E` | Vogti priešo būtybę / įsilaužti pro duris / pirkti nuo turgaus pjedestalo |
| `Q` / `Tab` | Counter-Brainrot **Flex** holograma / perjungti Flex būtybę |
| `X` | Parduoti šalia esančią savo būtybę (+60 % vertės) |
| `F` | Užrakinti / atrakinti savo bazės saugumo duris |
| `B` | Atidaryti Turgaus langą (būnant Centriniame turguje) |
| `U` | Atidaryti Patobulinimų langą (būnant savo bazėje) |
| `C` | Perjungti kamerą (Sekti žaidėją su krypties rodyklėmis / Visas žemėlapis) |
| `Esc` | Pauzė / uždaryti langą |

### 2 žaidėjas (Local 2P režime)
- `Rodyklės` – judėjimas | `RShift` – Dash | `K` – **BONK**
- `Laikyti Enter` arba `RCtrl` – vogti / įsilaužti / pirkti nuo pjedestalo
- `M` – Flex | `/` – perjungti Flex | `L` – parduoti būtybę | `.` – durų užraktas
- `N` – Turgaus langas (centre) | `,` – Patobulinimai (bazėje)

---

## Kaip sukompiliuoti ir paleisti (veikia bet kuriame PC)

Projektas naudoja **CMake** ir automatiškai parsisiunčia **SFML 2.6.2** per `FetchContent`, todėl nereikia rankiniu būdu diegti SFML bibliotekos!

### 1 būdas: Visual Studio (rekomenduojama Windows aplinkoje)
1. Atidarykite **Visual Studio** → *Open a local folder* → pasirinkite šio projekto aplanką.
2. Visual Studio automatiškai sukonfigūruos `CMakeLists.txt` ir parsisiųs SFML.
3. Viršuje pasirinkite `StealMyBrainrot.exe` ir spauskite **Run (F5)**.

### 2 būdas: Komandinė eilutė (Windows MSVC / Ninja arba Linux / macOS)
```bash
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build -j
```
Paleidimas Windows:
```bash
.\build\StealMyBrainrot.exe
```

---

## Projekto architektūra (Procedūrinis C++17)

Visi duomenys aprašyti paprastose `struct` struktūrose (`src/types.h`), o visa logika realizuota procedūrinėmis funkcijomis atskiruose moduliuose:

| Failas | Paskirtis |
| :--- | :--- |
| `src/main.cpp` | SFML langas, įvesties apdorojimas, LAN maršrutizavimas ir pagrindinis ciklas |
| `src/types.h` | Visi `enum` ir `struct` duomenų modeliai (`Player`, `Creature`, `Base`, `GameState`) |
| `src/config.h` | Visos balanso konstantos, 7 būtybių lentelė ir LAN prievadai |
| `src/game.h / .cpp` | Žaidimo paleidimas, `updateGame()`, skaičiavimo ir reitingų funkcijos |
| `src/player.h / .cpp` | Fizika, kolizijos, Dash, **BONK** ir Counter-Flex valdymas |
| `src/ai.h / .cpp` | **Grid A\*** kelio paieška, Utility AI, 4 botų asmenybės, Orbit-Weave ir 3 sudėtingumo lygiai (Easy/Normal/Hard) |
| `src/creature.h / .cpp` | Būtybių kūrimas, Counter-Brainrot tikrinimas, šaudymas ir 7 sviedinių efektai |
| `src/stealing.h / .cpp` | Vagystės progresas, nešimas, pametimas, aliarmas ir saugumo durys |
| `src/economy.h / .cpp` | Pajamos, Vault surinkimas, turgaus pjedestalai, mutacijos, pardavimas ir patobulinimai |
| `src/events.h / .cpp` | 5 atsitiktiniai įvykiai ir jų modifikatoriai |
| `src/render.h / .cpp` | 2D grafika, cartoon PNG sprite'ai su *Squash & Stretch* animacijomis, 2.5D sienos, adityvūs švytėjimai (`BlendAdd`), HUD, Hall of Fame ir LAN Lobby |
| `src/textures.h / .cpp` | `TextureBank` modulis (užkrauna 10 būtybių sprite'us, 4 žemėlapių plytelių tekstūras ir sugeneruoja radialinius šviesos/šešėlių sluoksnius) |
| `src/audio.h / .cpp` | Garsų sintezė, apsauga nuo spamo ir `.wav` užkrovimas |
| `src/save.h / .cpp` | Failų skaitymas/rašymas (`settings.cfg` ir `highscores.txt`) |
| `src/network.h / .cpp` | Server-authoritative LAN Multiplayer per `sf::TcpSocket` ir `sf::UdpSocket` |
