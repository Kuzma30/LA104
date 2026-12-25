// Texts of the page: English keys, Ukrainian translations.

const I18n = {
  ver: '20261225a',         // the same in all files (see App.init)
  lang: 'en',
  uk: {
    // tabs
    'Inputs': 'Входи', 'Trigger': 'Синхр.', 'Cursors': 'Курсори', 'Measure': 'Виміри', 'Decoder': 'Декодер',
    'Math': 'Матем.', 'References': 'Опорні', 'Mask': 'Маска', 'Setup': 'Налашт.',
    // header, status
    'Connect': 'З\'єднати', 'Disconnect': 'Від\'єднати', 'Demo': 'Демо', 'Running': 'Запис', 'Stopped': 'Стоп',
    'Waiting': 'Очікування', 'Single': 'Одноразово', 'Space': 'Пробіл', 'Faster time base': 'Швидша розгортка',
    'Slower time base': 'Повільніша розгортка', 'Show / hide': 'Показати / сховати',
    'WebUSB is not supported (use Chrome or Edge)': 'WebUSB не підтримується (потрібен Chrome або Edge)',
    'No device selected': 'Пристрій не вибрано', 'Cannot open the device': 'Не вдалося відкрити пристрій',
    'Disconnected': 'Від\'єднано', 'Connected': 'З\'єднано',
    'The device does not answer: start miniosc.elf on the DS203': 'Пристрій не відповідає: запустіть miniosc.elf на DS203',
    'Communication error': 'Помилка зв\'язку', 'Demo signals (no device)': 'Демо-сигнали (без пристрою)',
    'Not connected: press Connect, or Demo for test signals': 'Не з\'єднано: натисніть «З\'єднати» або «Демо» для тестових сигналів',
    // inputs
    'Show': 'Показати', 'Coupling': 'Вхід', 'V/div': 'В/под', 'Probe': 'Щуп', 'Position': 'Положення',
    '(digital)': '(цифровий)', 'Time base': 'Розгортка', 'Time/div': 'Час/под', 'Sample rate': 'Частота вибірок',
    'View': 'Вигляд', 'Whole buffer': 'Весь буфер',
    'Plot: drag to move, wheel to zoom, double click: 10 divisions. Drag the markers of the channels (left) and of the trigger (right).':
      'Графік: перетягування — зсув, коліщатко — масштаб, подвійний клік — 10 поділок. Мітки каналів (зліва) і синхронізації (справа) можна перетягувати.',
    // trigger
    'Mode': 'Режим', 'Auto': 'Авто', 'Normal': 'Звичайний', 'Free run': 'Без синхр.', 'Run': 'Запуск', 'Stop': 'Стоп',
    'Type': 'Тип', 'Source': 'Джерело', 'Level': 'Рівень', 'Time T': 'Час T', 'samples': 'вибірок', 'State': 'Стан',
    'Falling edge': 'Спад', 'Rising edge': 'Фронт', 'Low level': 'Низький рівень', 'High level': 'Високий рівень',
    'Low shorter than T': 'Низький коротше T', 'Low longer than T': 'Низький довше T',
    'High shorter than T': 'Високий коротше T', 'High longer than T': 'Високий довше T',
    'Digital inputs: the logic level.': 'Цифрові входи: логічний рівень.',
    'Auto (no trigger)': 'Авто (без синхронізації)', 'Triggered': 'Синхронізовано', 'aligned': 'вирівняно',
    'At 2 µs/div and faster the edge is aligned to the trigger position in the samples (as on the device).':
      'На 2 мкс/под і швидше фронт вирівнюється до позиції синхронізації за вибірками (як на пристрої).',
    // cursors
    'Off': 'Вимк.', 'On': 'Увімк.', 'Y of': 'Y для', 'To the screen': 'На екран', 'To the trigger': 'До синхр.',
    'Drag the dashed lines in the plot.': 'Перетягуйте пунктирні лінії на графіку.',
    // measurements
    'Area': 'Область', 'Screen': 'Екран', 'Buffer': 'Буфер', 'Add': 'Додати',
    'm:Vpp': 'Розмах', 'm:Vmax': 'Макс.', 'm:Vmin': 'Мін.', 'm:Vavg': 'Середнє', 'm:Vrms': 'СКЗ', 'm:Freq': 'Частота',
    'm:Period': 'Період', 'm:Duty': 'Заповн.', 'm:WidthH': 'Трив. 1', 'm:WidthL': 'Трив. 0', 'm:Rise': 'Фронт',
    'm:Fall': 'Спад', 'm:Delay': 'Затримка', 'm:Phase': 'Фаза', 'm:Count': 'Імпульси',
    'Delay and Phase: from the source to the other analog channel (CH1 ↔ CH2), rising edges.':
      'Затримка і фаза: від джерела до іншого аналогового каналу (CH1 ↔ CH2), за фронтами.',
    'captures/s': 'кадрів/с',
    // decoder
    'Protocol': 'Протокол', 'Baud': 'Швидкість', 'Bits': 'Біти', 'Parity': 'Парність', 'None': 'Немає', 'Even': 'Парна',
    'Odd': 'Непарна', 'Polarity': 'Полярність', 'Inverted': 'Інверсна', 'Order': 'Порядок', 'MSB first': 'Старший перший',
    'LSB first': 'Молодший перший', 'Active low': 'Активний 0', 'Active high': 'Активна 1', 'Rate': 'Швидкість',
    'Colors': 'Кольори', 'Pulse': 'Імпульс', 'High': 'Високий', 'Low': 'Низький', 'Edge': 'Перепад', 'Rising': 'Фронт',
    'Falling': 'Спад', 'Both': 'Обидва', 'Resolution': 'Роздільність', 'Direction': 'Напрямок', 'Reverse': 'Зворотний',
    'Speed': 'Швидкість', 'Format': 'Формат', 'Summary': 'Підсумок', 'List': 'Список', 'Copy text': 'Копіювати текст',
    'Save CSV': 'Зберегти CSV', 'items': 'елем.', 'edges': 'перепадів', 'steps': 'кроків', 'per rev.': 'на оберт',
    'overflow': 'переповнення', 'decoder.wasm is not loaded': 'decoder.wasm не завантажено',
    'The decoders of the device (UART, LIN, I2C, SPI, 1-Wire, CAN, WS2812, NEC, PS/2, Pulse, Counter, Encoder, USB) on the captured buffer. Analog inputs get an automatic threshold.':
      'Декодери пристрою (UART, LIN, I2C, SPI, 1-Wire, CAN, WS2812, NEC, PS/2, Імпульс, Лічильник, Енкодер, USB) по захопленому буферу. Для аналогових входів поріг автоматичний.',
    // math
    'Operation': 'Операція', 'FIR filter F(A)': 'КІХ-фільтр F(A)', 'Taps': 'Коефіцієнтів', 'invalid file': 'помилка у файлі',
    'Apply': 'Застосувати', 'Open FILTER.TXT': 'Відкрити FILTER.TXT', 'Save FILTER.TXT': 'Зберегти FILTER.TXT', 'Sample': 'Приклад',
    'The math of the device: A, B, C from CH1, CH2, R1..R4 or the constant K; F(A) is the FIR filter of A.':
      'Математика пристрою: A, B, C з CH1, CH2, R1..R4 або константи K; F(A) — КІХ-фільтр сигналу A.',
    'The file format of the device: the number of taps, then the coefficients (the first to the newest sample); # starts a comment.':
      'Формат файлу пристрою: кількість коефіцієнтів, далі коефіцієнти (перший — до найновішої вибірки); # — коментар.',
    // references
    'Store from': 'Зберігати з', 'Store': 'Зберегти', 'Clear': 'Стерти', 'Open': 'Відкрити', 'empty': 'порожньо',
    'References are kept in this browser; math can use them as operands (sample by sample).':
      'Опорні сигнали зберігаються в цьому браузері; математика використовує їх як операнди (вибірка за вибіркою).',
    'No values in the file': 'У файлі немає значень', 'Math is off': 'Математику вимкнено', 'No capture yet': 'Ще немає захоплення',
    // mask
    'Reset': 'Скинути', 'Collect': 'Збирати', 'Stop collecting': 'Зупинити збір', 'Step': 'Крок', 'Expand': 'Розширити',
    'Blur': 'Розмити', 'Test': 'Тест', 'On fail': 'При збої', 'Count': 'Рахувати', 'Beep': 'Сигнал', 'Beep + stop': 'Сигнал + стоп',
    'Passed': 'Пройшло', 'Failed': 'Збоїв', 'Last fail': 'Останній збій', 'Clear counters': 'Скинути лічильники', 'Save': 'Зберегти',
    'Reset takes the envelope from the last capture, Collect widens it with every capture, Expand and Blur widen it in volts and in time. The test runs on the whole buffer of every capture with a trigger.':
      '«Скинути» бере обвідну з останнього захоплення, «Збирати» розширює її кожним захопленням, «Розширити» і «Розмити» — за напругою і в часі. Тест іде по всьому буферу кожного синхронізованого захоплення.',
    // FFT
    'Window': 'Вікно', 'Range': 'Діапазон', 'Harmonics': 'Гармоніки', 'Hann': 'Ханна', 'Rect': 'Прямокутне',
    'Blackman': 'Блекмана', 'Flat top': 'Flat top', 'FFT is off': 'FFT вимкнено', 'Fundamental': 'Основна',
    'Amplitude': 'Амплітуда', 'Bin': 'Крок',
    // peak detection
    'Full': 'Повний', 'Peak': 'Пік',
    '450 samples: one screen, as Buf Scr of the device (quicker captures)': '450 вибірок: один екран, як Buf Scr пристрою (швидші захоплення)', 'pairs': 'пар', 'no CH3 / CH4': 'без CH3 / CH4',
    '4050 samples; Peak: min and max of the fast samples (FPGA 2.68)': '4050 вибірок; Пік: мін. і макс. швидких вибірок (ПЛІС 2.68)',
    'Peak: 5 µs/div and slower; now as Full': 'Пік: від 5 мкс/под і повільніше; зараз як Повний',
    'Peak: the FPGA is older than 2.68; now as Full': 'Пік: ПЛІС старіша за 2.68; зараз як Повний',
    'Peak: not possible here (FPGA 2.68, 5 us/div and slower); now as Full': 'Пік: тут неможливий (ПЛІС 2.68, від 5 мкс/под); зараз як Повний',
    // generator
    'Generator': 'Генератор', 'Gen.': 'Генер.', 'Mod. rate': 'Частота мод.', 'Output': 'Вихід', 'Wave': 'Сигнал', 'Frequency': 'Частота', 'Duty': 'Заповнення',
    'Amplitude': 'Амплітуда', 'Offset': 'Зміщення', 'Modulation': 'Модуляція', 'Sweep': 'Розгортка', 'Depth': 'Глибина',
    'Deviation': 'Девіація', 'From': 'Від', 'To': 'До', 'Time': 'Час', 'Scale': 'Шкала', 'Linear': 'Лінійна', 'Log': 'Лог.',
    'Sine HQ': 'Синус HQ', 'Sine LQ': 'Синус LQ', 'Triangle': 'Трикутник', 'Sawtooth': 'Пилка', 'Square': 'Меандр',
    'Cardiac': 'Кардіо', 'Noise': 'Шум', 'Triangle HW': 'Трикутник HW', 'Custom': 'Свій', 'max': 'макс.',
    'DDS (more periods in the buffer, exact frequency)': 'DDS (кілька періодів у буфері, точна частота)',
    'DC level': 'Рівень', 'set': 'задано', 'periods': 'періодів', 'DAC hardware wave': 'апаратний сигнал ЦАП',
    'amplitude': 'амплітуда', 'codes': 'кодів', 'Modulation in the buffer (exact)': 'Модуляція в буфері (точна)',
    'Modulation by the device': 'Модуляція приладом',
    'Modulation by the page (about 25 steps/s)': 'Модуляція сторінкою (близько 25 кроків/с)',
    'not in miniosc.elf': 'немає в miniosc.elf', 'No AM for this wave': 'Для цього сигналу AM немає',
    'Swing': 'Розмах', 'p-p': 'p-p', 'middle': 'середина', 'Not connected: preview only': 'Не з\'єднано: лише перегляд',
    'Output off (0 V)': 'Вихід вимкнено (0 В)', 'The PID regulator drives the output': 'Вихід керує ПІД-регулятор',
    'AM / FM faster than 1/128 of the carrier is exact (in the buffer); slower ones and the sweep are done by the page, about 25 steps per second (the device does 500).':
      'AM / FM швидше за 1/128 несучої — точні (у буфері); повільніші і розгортку робить сторінка, близько 25 кроків за секунду (пристрій робить 500).',
    'Custom wave': 'Свій сигнал', 'Points': 'Точок', 'Copy': 'Копіювати', 'From CH1': 'З CH1', 'Smooth': 'Згладити',
    'No period of CH1 in the capture': 'У захопленні немає періоду CH1',
    'Draw the period with the mouse; 0 .. 255 is the full swing of the amplitude. At least 16 samples of the DAC per point period.':
      'Малюйте період мишею; 0 .. 255 — повний розмах амплітуди. Щонайменше 16 вибірок ЦАП на період.',
    'PID regulator': 'ПІД-регулятор', 'Simulation': 'Симуляція', 'Set point': 'Уставка', 'Period': 'Період',
    'Measured': 'Виміряно', 'Error': 'Похибка', 'Steps': 'Кроків', 'no new capture': 'немає нового захоплення',
    'Run: CH1 (the mean of the newest samples) is the measured value, Wave Out a DC level 0 .. 2.75 V. Simulation: a first order system (0.5 s), no output.':
      'Запуск: CH1 (середнє найновіших вибірок) — виміряне значення, Wave Out — постійний рівень 0 .. 2,75 В. Симуляція: система першого порядку (0,5 с), без виходу.',
    'USB speed test': 'Тест швидкості USB', 'Measuring...': 'Вимірювання...', 'Not connected': 'Не з\'єднано',
    'Answer (command + reply)': 'Відповідь (команда + відповідь)', 'Bulk rate (without the command)': 'Швидкість потоку (без команди)',
    'Stream of the logic analyzer': 'Потік логічного аналізатора', 'changes/s (18 bit words)': 'змін/с (18-бітні слова)',
    'of the device': 'пристрою', 'ranges default': 'діапазонів типові', 'Read again': 'Прочитати знову',
    'no MINICAL.CFG on the device: the values of v3': 'на пристрої немає MINICAL.CFG: значення v3',
    'no MINICAL.CFG on the device: the values of v3': 'на пристрої немає MINICAL.CFG: значення v3',
    'MINICAL.CFG not valid: the values of v3': 'MINICAL.CFG пошкоджений: значення v3',
    'not connected: the values of v3': 'не з\'єднано: значення v3',
    'The zero and the gain of every V/div and the Wave Out volts come from MINICAL.CFG, as in the oscilloscope of the device. Calibrate with MiniCal or Tools / Zero of the oscilloscope, then Read again.':
      'Нуль і підсилення кожного В/под та вольти Wave Out беруться з MINICAL.CFG, як в осцилографі пристрою. Калібруйте в MiniCal або Tools / Zero осцилографа, потім «Прочитати знову».',
    'Old files of the page in the browser cache: press Ctrl+Shift+R': 'У кеші браузера старі файли сторінки: натисніть Ctrl+Shift+R',
    'Page version': 'Версія сторінки',
    'Plot against time': 'Графік від часу', 'Value': 'Значення', 'Captures': 'Захоплення', 'This one': 'Поточне',
    'Accumulate': 'Накопичувати', 'Width': 'Тривалість', 'Event count': 'Кількість', 'Event rate': 'Частота подій', 'Speed': 'Швидкість',
    'Data value': 'Значення даних', 'No values': 'Немає значень', 'Points': 'Точок', 'mean': 'середнє',
    'm:FreqHW': 'FreqHW', 'FPGA too old': 'стара ПЛІС', 'not here': 'тут немає', 'no signal': 'немає сигналу',
    'One value per capture': 'Одне значення на захоплення', 'per gate of the counters': 'на кожен інтервал лічильників',
    'Per period only for frequency, period, duty, widths and the voltages: use Accumulate': 'Поперіодно — лише частота, період, заповнення, тривалості й напруги: увімкніть «Накопичувати»',
    'Values of every period of this capture': 'Значення кожного періоду цього захоплення',
    'Delay and Phase: from the source to the other analog channel (CH1 ↔ CH2), rising edges. FreqHW: the edge counters of the FPGA (CH3 / CH4 on 2.62+, CH1 / CH2 on 2.66+), reciprocal counting with a gate of 1 .. 3 s, independent of the time base.':
      'Затримка і фаза: від джерела до іншого аналогового каналу (CH1 ↔ CH2), за фронтами. FreqHW: апаратні лічильники ПЛІС (CH3 / CH4 з 2.62, CH1 / CH2 з 2.66), обернений рахунок з інтервалом 1 .. 3 с, не залежить від розгортки.',
    'VERTICAL': 'ВЕРТИКАЛЬ', 'HORIZONTAL': 'ГОРИЗОНТАЛЬ', 'TRIGGER': 'СИНХРОНІЗАЦІЯ', 'POSITION': 'ПОЛОЖЕННЯ', 'SCALE': 'МАСШТАБ',
    'LEVEL': 'РІВЕНЬ', 'FORCE': 'ПРИМУС.', 'FREE RUN': 'БЕЗ СИНХР.', 'Menu': 'Меню', 'Menu on / off': 'Меню увімк. / вимк.',
    'On / select / off': 'Увімк. / вибрати / вимк.', 'Push: to the middle': 'Натиснути: на середину', 'Push: the menu': 'Натиснути: меню',
    'Push: the trigger back to the screen': 'Натиснути: синхронізацію на екран', 'Push: the whole buffer / 10 div': 'Натиснути: весь буфер / 10 поділок',
    'Push: 50 %': 'Натиснути: 50 %', 'A capture now, without a trigger': 'Захоплення зараз, без синхронізації',
    'Auto setup from the signal': 'Автоналаштування за сигналом', 'Auto setup': 'Автоналаштування', 'AUTO SET': 'АВТО', 'Auto setup: no signal': 'Автоналаштування: немає сигналу', 'no capture': 'немає захоплення',
    'Auto setup: no periodic signal': 'Автоналаштування: немає періодичного сигналу', 'digital': 'цифр.',
    'WAVE OUT': 'ГЕНЕРАТОР', 'FREQUENCY': 'ЧАСТОТА', 'AMPLITUDE': 'АМПЛІТУДА', 'OUTPUT ON': 'ВИХІД УВІМК.', 'OUTPUT OFF': 'ВИХІД ВИМК.',
    '1-2-5 steps; push: the menu': 'Кроки 1-2-5; натиснути: меню',
    // X-Y
    'Axes': 'Осі', 'Drawing': 'Малювання', 'Lines': 'Лінії', 'Dots': 'Точки', 'Persistence': 'Післясвітіння', 'Fading': 'Згасає', 'Keep all': 'Лишати все',
    'Samples': 'Відліки', 'Turn CH1 and CH2 on': 'Увімкніть CH1 і CH2', 'X-Y needs the buffer Full or Screen': 'Для X-Y потрібен буфер «Повний» або «Екран»',
    'X-Y: CH1 across, CH2 up. Y-X: the other way round. The mode follows Disp / Mode of the device, both ways.':
      'X-Y: CH1 по горизонталі, CH2 по вертикалі. Y-X — навпаки. Режим спільний з меню Disp / Mode приладу, в обидва боки.',
    'Phase: how much Y is later than X, from the fundamental. A straight line: 0° or 180°, a circle: 90° at equal amplitudes.':
      'Фаза: на скільки Y відстає від X, за основною гармонікою. Пряма — 0° або 180°, коло — 90° за рівних амплітуд.',
    // setup
    'Language': 'Мова', 'Files': 'Файли', 'Save PNG': 'Зберегти PNG', 'Export settings': 'Експорт налаштувань',
    'Import settings': 'Імпорт налаштувань', 'Calibration': 'Калібрування', 'zero': 'нуль', 'gain': 'підсилення',
    'Auto zero': 'Автонуль', 'Reset calibration': 'Скинути калібрування', 'Reset settings': 'Скинути налаштування',
    'Link': 'Зв\'язок', 'Captures/s': 'Кадрів/с', 'Received': 'Отримано',
    'Auto zero: ground the input (or DC coupling without a signal), the mean of the buffer becomes the zero of this V/div. Gain: the correction of the volts of this V/div (v3 values by default).':
      'Автонуль: замкніть вхід на землю (або DC без сигналу) — середнє буфера стане нулем цього В/под. Підсилення: поправка вольтів цього В/под (типово значення v3).',
    'Keys: Space run/stop, S single, X X-Y, 1-4 channels, ←/→ move, +/− zoom, Ctrl+←/→ time base.':
      'Клавіші: Пробіл — запуск/стоп, S — одноразово, X — X-Y, 1-4 — канали, ←/→ — зсув, +/− — масштаб, Ctrl+←/→ — розгортка.',
  },
};

function t(s) {
  if (I18n.lang === 'uk' && I18n.uk[s] !== undefined) return I18n.uk[s];
  return s.startsWith('m:') ? s.slice(2) : s;
}
