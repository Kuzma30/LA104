# Контейнер розробки DS203

Один образ Docker з усім, що потрібно для форку: прошивка й програми, ПЛІС
iCE65L04, веб-сторінки, посібник, плати KiCad і Claude Code. Образ містить
лише інструменти. Код лежить на вашому комп'ютері й видно в контейнері як
`/work`; зібрані файли належать вашому користувачеві.

## Встановлення

Потрібні Docker з `docker compose` (Linux, або Docker Desktop на Windows / macOS),
приблизно 20 ГБ на диску й інтернет. Процесор x86-64.

```sh
git clone https://github.com/Kuzma30/LA104 && cd LA104
docker/dev.sh build          # образ full, 20–40 хв; другий раз — з кешу
docker/dev.sh ds doctor      # версії інструментів
docker/dev.sh claude         # Claude Code у репозиторії
```

| Образ | Що є | Розмір на диску |
|---|---|---|
| `core` | прошивка, ПЛІС, веб, тести, Claude Code | 7,3 ГБ |
| `full` | `core` + LaTeX (посібник), KiCad 10, CadQuery | ≈ 12 ГБ |

`docker/dev.sh build core`, далі `docker/dev.sh --core ...` або `export DS203_TARGET=core`.

Windows без WSL (PowerShell, у теці репозиторію):

```powershell
docker compose -f docker/compose.yml build dev
docker compose -f docker/compose.yml run --rm --service-ports dev claude
```

Репозиторій клонуйте з `git config --global core.autocrlf input`, інакше
скрипти отримають CR LF і не запустяться. Швидше працює клон усередині WSL 2.

## Claude Code

Перший запуск `docker/dev.sh claude` попросить увійти: відкрийте показане
посилання в браузері й вставте код. Вхід зберігається в томі `ds203_home`.
Замість входу можна передати змінну `ANTHROPIC_API_KEY` або
`CLAUDE_CODE_OAUTH_TOKEN` (її дає `claude setup-token`).

- Правила проєкту Claude читає з `CLAUDE.md` у корені репозиторію.
- Автооновлення вимкнено, бо програма лежить в образі: `docker/dev.sh update`.
- Контейнер бачить лише репозиторій, том `ds203_home` і теки, які ви передали
  опціями. Доступ до інтернету не обмежено.

## Збірка й тести: `ds`

```sh
docker/dev.sh                # термінал, далі ds ...
docker/dev.sh ds disk        # або одразу команда
```

| Команда | Результат |
|---|---|
| `ds os` | `output/ds203/firmware/system_ds203.hex` |
| `ds app logic` | одна програма; `ds app` — список |
| `ds disk` | усі програми, LAFPGA.BIN, переклад: `output/ds203/disk` |
| `ds fpga` | обидва образи ПЛІС, порівняння з образами в `tools/fpga` |
| `ds test` | тести C++ і веб-сторінок |
| `ds test fpga`, `ds test gate` | симуляція Verilog; нетліста й бітстріму (довго) |
| `ds wasm` | декодери для веб-сторінок |
| `ds manual` | посібник PDF |
| `ds serve` | http://localhost:8203/ — WebUSB працює в Chrome / Edge на вашому комп'ютері |
| `ds release` | нова тека `output/ds203-…` і zip |

Yosys, nextpnr і icestorm закріплено за версіями, якими зібрано образи 2.71 і
LAFPGA 9.07: із незмінених джерел `ds fpga` дає ті самі файли біт у біт.
Образи в `tools/fpga` команда не змінює, скопіюйте новий туди самі.

## Прилад

Диск DS203 монтує ваш комп'ютер, контейнер лише копіює:

```sh
docker/dev.sh --disk /media/$USER/ДИСК ds copy
```

ОС і ПЛІС прошивайте в режимі DFU, як описано в посібнику (розділ 2).
ST-Link: `docker/dev.sh --usb`, далі `openocd` (лише Linux).

## Плати (KiCad)

Яку KiCad поставити в образ, задає змінна `KICAD` під час збірки:

| `KICAD` | Що в образі |
|---|---|
| `10.0` (за замовчуванням) | найновіша версія 10.0.x з офіційного PPA `kicad/kicad-10.0-releases` |
| `ubuntu` | пакет Ubuntu 24.04 — KiCad 7.0 |
| `none` | KiCad немає: користуєтеся системною |

```sh
echo KICAD=none > docker/.env      # вибір зберігається для build і update
docker/dev.sh build
```

PPA оновлюється трохи пізніше за вихід KiCad. Щоб узяти
новий випуск 10.0.x: `docker compose -f docker/compose.yml build --no-cache dev`
(збирає образ заново).

**Системна KiCad.** Проєкт плати — звичайна тека на вашому комп'ютері, тож його
можна відкрити й у системній KiCad. Скриптам плати контейнер не потрібен:
`python3 gen/bom.py isodin16.kicad_pcb` (Linux: системний `python3`; Windows:
*KiCad Command Prompt* і `python`). Для `gen/bom.py` потрібен ще `openpyxl`.
Тримайте ту саму основну версію в системі й в образі: файл, збережений у
новішій KiCad, старіша не відкриє.

У контейнері:

```sh
docker/dev.sh --hw ~/isodin16-B4
cd /hw && python3 gen/bom.py isodin16.kicad_pcb
```

`python3` у контейнері має `pcbnew`, `cadquery`, `openpyxl`. Вікна KiCad:
`docker/dev.sh --gui --hw ~/isodin16-B4 kicad` (Linux з X11 або XWayland).

## Якщо щось не так

- *permission denied ... docker.sock*: `sudo usermod -aG docker $USER` і вхід у систему заново.
- Порт 8203 зайнятий: `DS203_PORT=8300 docker/dev.sh ds serve` і адреса з цим портом.
- Почати з чистого профілю (вхід Claude Code і gh пропаде): `docker volume rm ds203_home`.
