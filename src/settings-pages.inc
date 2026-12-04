/* Fixed settings pages, compiled as part of settings-provider.c. */
    { .id="kaarne.keyboard", .group=2, .slot="keyboard", .parent="input", .icon="input-keyboard",
      .en="Keyboard", .ru="Клавиатура", .confirm_en="", .confirm_ru="",
      .count=8, .fields=(const FieldDef[]){
        { .id="hold", .type=KS_NUMBER, .en="Hold time (ms)", .ru="Удержание (мс)", .min=200, .max=1200, .step=1, },
        { .id="double", .type=KS_NUMBER, .en="Shift double-tap (ms)", .ru="Двойное нажатие Shift (мс)", .min=150, .max=700, .step=1, },
        { .id="height", .type=KS_NUMBER, .en="Keyboard height (%)", .ru="Высота клавиатуры (%)", .min=22, .max=42, .step=1, },
        { .id="numbers", .type=KS_SWITCH, .en="Number row", .ru="Цифровой ряд", },
        { .id="gap", .type=KS_NUMBER, .en="Key spacing (px)", .ru="Расстояние между клавишами (пкс)", .min=2, .max=14, .step=1, },
        { .id="repeat", .type=KS_NUMBER, .en="Backspace repeat (ms)", .ru="Повтор Backspace (мс)", .min=50, .max=500, .step=1, },
        { .id="layouts", .type=KS_TEXT, .en="XKB layouts (comma-separated, up to 4)", .ru="Раскладки XKB (до 4 через запятую)", },
        { .id="variants", .type=KS_TEXT, .en="XKB variants (comma-separated)", .ru="Варианты XKB (через запятую)", },
      } },

    { .id="kaarne.clock", .group=3, .slot="clock", .parent="root", .icon="preferences-system-time",
      .en="Date & time", .ru="Дата и время", .confirm_en="", .confirm_ru="",
      .count=3, .fields=(const FieldDef[]){
        { .id="zone", .type=KS_CHOICE, .en="Time zone", .ru="Часовой пояс", .dynamic=true, },
        { .id="ntp", .type=KS_SWITCH, .en="Automatic time (NTP)", .ru="Автоматическое время (NTP)", },
        { .id="sync", .type=KS_STATUS, .en="Synchronization", .ru="Синхронизация", },
      } },

    { .id="kaarne.identity", .group=3, .slot="identity", .parent="root", .icon="computer",
      .en="Identity", .ru="Имя компьютера", .confirm_en="", .confirm_ru="",
      .count=2, .fields=(const FieldDef[]){
        { .id="hostname", .type=KS_TEXT, .en="Computer name", .ru="Имя компьютера", },
        { .id="address", .type=KS_STATUS, .en="Network hardware address", .ru="Аппаратный адрес сети", },
      } },

    { .id="kaarne.cpu", .group=0, .slot="cpu", .parent="power", .icon="utilities-system-monitor",
      .en="CPU governor", .ru="Режим процессора", .confirm_en="", .confirm_ru="",
      .count=1, .fields=(const FieldDef[]){
        { .id="governor", .type=KS_CHOICE, .en="CPU frequency governor", .ru="Регулятор частоты процессора", .dynamic=true, },
      } },

    { .id="kaarne.storage", .group=3, .slot="storage", .parent="root", .icon="drive-harddisk",
      .en="Storage", .ru="Накопители", .confirm_en="Apply the selected storage operation?", .confirm_ru="Выполнить выбранную операцию с накопителем?",
      .count=2, .fields=(const FieldDef[]){
        { .id="device", .type=KS_CHOICE, .en="Device / capacity / mount point", .ru="Устройство / объём / точка подключения", .dynamic=true, },
        { .id="operation", .type=KS_CHOICE, .en="Operation", .ru="Операция",
          .option_count=3, .options=(const OptionDef[]){
            {"none","No change","Без изменений"},
            {"mount","Mount","Подключить"},
            {"unmount","Unmount safely","Безопасно извлечь"},
          }, },
      } },

    { .id="kaarne.dpi", .group=1, .slot="dpi", .parent="display", .icon="preferences-desktop-font",
      .en="Application DPI", .ru="Масштаб приложений", .confirm_en="Apply display scale to new application windows?", .confirm_ru="Применить масштаб к новым окнам приложений?",
      .count=1, .fields=(const FieldDef[]){
        { .id="dpi", .type=KS_CHOICE, .en="Application DPI (new windows)", .ru="DPI приложений (новые окна)",
          .option_count=17, .options=(const OptionDef[]){
            {"auto","auto","auto"},
            {"72","72","72"},
            {"84","84","84"},
            {"96","96","96"},
            {"108","108","108"},
            {"120","120","120"},
            {"132","132","132"},
            {"144","144","144"},
            {"156","156","156"},
            {"168","168","168"},
            {"180","180","180"},
            {"192","192","192"},
            {"216","216","216"},
            {"240","240","240"},
            {"264","264","264"},
            {"288","288","288"},
            {"320","320","320"},
          }, },
      } },

    { .id="kaarne.icons", .group=1, .slot="icons", .parent="personalization", .icon="preferences-desktop-theme",
      .en="Icon theme", .ru="Тема пиктограмм", .confirm_en="", .confirm_ru="",
      .count=1, .fields=(const FieldDef[]){
        { .id="theme", .type=KS_CHOICE, .en="Icon theme", .ru="Тема пиктограмм", .dynamic=true, },
      } },

    { .id="kaarne.font", .group=1, .slot="font", .parent="personalization", .icon="preferences-desktop-font",
      .en="Font", .ru="Шрифт", .confirm_en="", .confirm_ru="",
      .count=3, .fields=(const FieldDef[]){
        { .id="current", .type=KS_STATUS, .en="Interface font", .ru="Шрифт интерфейса", },
        { .id="path", .type=KS_FILE, .en="Font file (TTF or OTF)", .ru="Файл шрифта (TTF или OTF)", .suffixes="ttf,otf", .visible_source=3, .visible_value="import", },
        { .id="operation", .type=KS_CHOICE, .en="Operation", .ru="Операция",
          .option_count=3, .options=(const OptionDef[]){
            {"none","No change","Без изменений"},
            {"import","Import font","Импортировать шрифт"},
            {"reset","System default","Системный шрифт"},
          }, },
      } },

    { .id="kaarne.about", .group=3, .slot="about", .parent="root", .icon="dialog-information",
      .en="About system", .ru="О системе", .confirm_en="", .confirm_ru="",
      .count=4, .fields=(const FieldDef[]){
        { .id="version", .type=KS_STATUS, .en="Kaarne UI", .ru="Kaarne UI", },
        { .id="os", .type=KS_STATUS, .en="Operating system", .ru="Операционная система", },
        { .id="kernel", .type=KS_STATUS, .en="Kernel", .ru="Ядро", },
        { .id="session", .type=KS_STATUS, .en="Session", .ru="Сессия", },
      } },

    { .id="kaarne.actions", .group=3, .slot="actions", .parent="root", .icon="preferences-system",
      .en="System actions", .ru="Системные действия", .confirm_en="Execute the selected system action?", .confirm_ru="Выполнить выбранное системное действие?",
      .count=1, .fields=(const FieldDef[]){
        { .id="action", .type=KS_CHOICE, .en="Action", .ru="Действие", .dynamic=true, },
      } },

    { .id="kaarne.wifi", .group=0, .slot="wifi", .parent="network", .icon="network-wireless",
      .en="Wi-Fi networks", .ru="Сети Wi-Fi", .confirm_en="", .confirm_ru="", .refresh_field=1,
      .count=4, .fields=(const FieldDef[]){
        { .id="station", .type=KS_CHOICE, .en="Adapter", .ru="Адаптер", .dynamic=true, },
        { .id="network", .type=KS_CHOICE, .en="Network", .ru="Сеть", .dynamic=true, .visible_source=4, .visible_value="connect", },
        { .id="password", .type=KS_SECRET, .en="Wi-Fi password", .ru="Пароль Wi-Fi", .visible_source=4, .visible_value="connect", },
        { .id="operation", .type=KS_CHOICE, .en="Operation", .ru="Операция",
          .option_count=4, .options=(const OptionDef[]){
            {"none","No change","Без изменений"},
            {"connect","Connect","Подключиться"},
            {"scan","Scan","Сканировать"},
            {"disconnect","Disconnect","Отключиться"},
          }, },
      } },

    { .id="kaarne.profiles", .group=0, .slot="profiles", .parent="kaarne.wifi", .icon="network-wireless",
      .en="Saved networks", .ru="Сохранённые сети", .confirm_en="Apply this profile operation? Address changes apply on reconnect.", .confirm_ru="Выполнить операцию с профилем? Адреса изменятся после переподключения.", .refresh_field=1,
      .count=7, .fields=(const FieldDef[]){
        { .id="profile", .type=KS_CHOICE, .en="Saved network", .ru="Сохранённая сеть", .dynamic=true, },
        { .id="operation", .type=KS_CHOICE, .en="Operation", .ru="Операция",
          .option_count=5, .options=(const OptionDef[]){
            {"none","No change","Без изменений"},
            {"auto-on","Enable automatic connection","Включить автоподключение"},
            {"auto-off","Disable automatic connection","Отключить автоподключение"},
            {"forget","Forget network","Забыть сеть"},
            {"configure","Configure IPv4 / MAC","Настроить IPv4 / MAC"},
          }, },
        { .id="method", .type=KS_CHOICE, .en="IPv4 method", .ru="Метод IPv4", .visible_source=2, .visible_value="configure",
          .option_count=2, .options=(const OptionDef[]){
            {"auto","DHCP","DHCP"},
            {"manual","Static","Статический"},
          }, },
        { .id="address", .type=KS_TEXT, .en="IPv4 address / prefix", .ru="Адрес IPv4 / префикс", .visible_source=2, .visible_value="configure", .enabled_source=3, .enabled_value="manual", },
        { .id="gateway", .type=KS_TEXT, .en="IPv4 gateway", .ru="Шлюз IPv4", .visible_source=2, .visible_value="configure", .enabled_source=3, .enabled_value="manual", },
        { .id="dns", .type=KS_TEXT, .en="DNS IPv4 (comma-separated; empty = automatic)", .ru="DNS IPv4 (через запятую; пусто = авто)", .visible_source=2, .visible_value="configure", },
        { .id="mac", .type=KS_TEXT, .en="MAC (default, random, stable or address)", .ru="MAC (default, random, stable или адрес)", .visible_source=2, .visible_value="configure", },
      } },

    { .id="kaarne.poweroff", .group=1, .slot="poweroff", .parent="personalization", .icon="video-display",
      .en="Power-off image", .ru="Изображение выключения", .confirm_en="Replace the saved power-off image?", .confirm_ru="Заменить сохранённое изображение выключения?",
      .count=6, .fields=(const FieldDef[]){
        { .id="path", .type=KS_FILE, .en="Image file", .ru="Файл изображения", .suffixes="png,jpg,jpeg,bmp,gif,webp,tif,tiff", .visible_source=6, .visible_value="save", },
        { .id="rotation", .type=KS_CHOICE, .en="Rotate", .ru="Поворот", .visible_source=6, .visible_value="save",
          .option_count=4, .options=(const OptionDef[]){
            {"0","0","0"},
            {"90","90","90"},
            {"180","180","180"},
            {"270","270","270"},
          }, },
        { .id="zoom", .type=KS_SLIDER, .en="Zoom (%)", .ru="Масштаб (%)", .min=100, .max=400, .step=25, .visible_source=6, .visible_value="save", },
        { .id="x", .type=KS_SLIDER, .en="Horizontal crop position (%)", .ru="Положение по горизонтали (%)", .min=0, .max=100, .step=5, .visible_source=6, .visible_value="save", },
        { .id="y", .type=KS_SLIDER, .en="Vertical crop position (%)", .ru="Положение по вертикали (%)", .min=0, .max=100, .step=5, .visible_source=6, .visible_value="save", },
        { .id="operation", .type=KS_CHOICE, .en="Operation", .ru="Операция",
          .option_count=3, .options=(const OptionDef[]){
            {"none","No change","Без изменений"},
            {"save","Save image","Сохранить изображение"},
            {"clear","Use white screen","Белый экран"},
          }, },
      } },

    { .id="kaarne.buttons", .group=2, .slot="buttons", .parent="root", .icon="preferences-desktop-keyboard-shortcuts",
      .en="Key bindings", .ru="Назначение кнопок", .confirm_en="", .confirm_ru="",
      .count=2, .fields=(const FieldDef[]){
        { .id="hold", .type=KS_NUMBER, .en="Hold interval (ms)", .ru="Удержание (мс)", .min=300, .max=2000, .step=1, },
        { .id="double", .type=KS_NUMBER, .en="Double-press interval (ms)", .ru="Двойное нажатие (мс)", .min=200, .max=750, .step=1, },
      } },

    { .id="kaarne.powerkey", .group=2, .slot="powerkey", .parent="root", .icon="preferences-desktop-keyboard-shortcuts",
      .en="Power button", .ru="Кнопка питания", .confirm_en="", .confirm_ru="",
      .count=3, .fields=(const FieldDef[]){
        { .id="single", .type=KS_CHOICE, .en="Single press", .ru="Одинарное", .dynamic=true, },
        { .id="double", .type=KS_CHOICE, .en="Double press", .ru="Двойное", .dynamic=true, },
        { .id="interval", .type=KS_NUMBER, .en="Double-press interval (ms)", .ru="Двойное нажатие (мс)", .min=200, .max=750, .step=1, },
      } },
