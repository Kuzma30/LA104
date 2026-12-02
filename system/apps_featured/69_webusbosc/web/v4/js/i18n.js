// Texts of the page: English keys, Ukrainian translations.

const I18n = {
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
    'The device does not answer: start the WebUSB oscilloscope on the DS203': 'Пристрій не відповідає: запустіть WebUSB осцилограф на DS203',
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
    'Full': 'Повний', 'Peak': 'Пік', 'pairs': 'пар', 'no CH3 / CH4': 'без CH3 / CH4',
    '4050 samples; Peak: min and max of the fast samples (FPGA 2.68)': '4050 вибірок; Пік: мін. і макс. швидких вибірок (ПЛІС 2.68)',
    'Peak: 5 µs/div and slower; now as Full': 'Пік: від 5 мкс/под і повільніше; зараз як Повний',
    'Peak: the FPGA is older than 2.68; now as Full': 'Пік: ПЛІС старіша за 2.68; зараз як Повний',
    'Peak: webusb.elf is too old; now as Full': 'Пік: застарілий webusb.elf; зараз як Повний',
    // setup
    'Language': 'Мова', 'Files': 'Файли', 'Save PNG': 'Зберегти PNG', 'Export settings': 'Експорт налаштувань',
    'Import settings': 'Імпорт налаштувань', 'Calibration': 'Калібрування', 'zero': 'нуль', 'gain': 'підсилення',
    'Auto zero': 'Автонуль', 'Reset calibration': 'Скинути калібрування', 'Reset settings': 'Скинути налаштування',
    'Link': 'Зв\'язок', 'Captures/s': 'Кадрів/с', 'Received': 'Отримано',
    'Auto zero: ground the input (or DC coupling without a signal), the mean of the buffer becomes the zero of this V/div. Gain: the correction of the volts of this V/div (v3 values by default).':
      'Автонуль: замкніть вхід на землю (або DC без сигналу) — середнє буфера стане нулем цього В/под. Підсилення: поправка вольтів цього В/под (типово значення v3).',
    'Keys: Space run/stop, S single, 1-4 channels, ←/→ move, +/− zoom, Ctrl+←/→ time base.':
      'Клавіші: Пробіл — запуск/стоп, S — одноразово, 1-4 — канали, ←/→ — зсув, +/− — масштаб, Ctrl+←/→ — розгортка.',
  },
};

function t(s) {
  if (I18n.lang === 'uk' && I18n.uk[s] !== undefined) return I18n.uk[s];
  return s.startsWith('m:') ? s.slice(2) : s;
}
