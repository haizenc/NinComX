#include "i18n.h"
#include "library.h"
#include <atomic>
#include <cstdarg>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <unordered_map>
#ifdef __SWITCH__
#include <switch.h>
#endif

static std::atomic<bool> english{false};

static bool systemEnglish() {
#ifdef __SWITCH__
	bool en = true;
	if (R_SUCCEEDED(setInitialize())) {
		u64 code = 0;
		SetLanguage lang;
		if (R_SUCCEEDED(setGetSystemLanguage(&code)) && R_SUCCEEDED(setMakeLanguage(code, &lang))) en = lang != SetLanguage_RU;
		setExit();
	}
	return en;
#else
	const char* l = getenv("NCX_LANG");
	if (!l) l = getenv("LANG");
	return !(l && strncmp(l, "ru", 2) == 0);
#endif
}

void refreshLang() {
	std::string l = sget("lang", "auto");
	static int sys = -1;
	if (l == "en") english = true;
	else if (l == "ru") english = false;
	else {
		if (sys < 0) sys = systemEnglish() ? 1 : 0;
		english = sys == 1;
	}
}

bool langEn() { return english; }

static const std::unordered_map<std::string, const char*>& table() {
	static const std::unordered_map<std::string, const char*> t = {
	    {"Горизонтально", "Landscape"},
	    {"Вертикально (правый край вверх)", "Portrait (right edge up)"},
	    {"Вертикально (левый край вверх)", "Portrait (left edge up)"},
	    {"Ошибка", "Error"},
	    {"Нажмите любую кнопку", "Press any button"},
	    {"Не удалось открыть архив: ", "Could not open the archive: "},
	    {"Архив повреждён или не поддерживается: ", "The archive is damaged or not supported: "},
	    {"В архиве нет такой страницы", "No such page in the archive"},
	    {"Не удалось распаковать страницу: ", "Could not unpack the page: "},
	    {"Отмена", "Cancel"},
	    {"Тёмная", "Dark"},
	    {"Манга (ч/б)", "Manga (b/w)"},
	    {"Графит", "Graphite"},
	    {"Бумага", "Paper"},
	    {"все", "all"},
	    {"не начатые", "not started"},
	    {"читаю", "reading"},
	    {"прочитанные", "finished"},
	    {"Нет серий: ", "No series: "},
	    {"«−» → Показывать — сменить фильтр", "«−» → Show — change the filter"},
	    {"Ничего не найдено: «", "Nothing found: «"},
	    {"B — показать всю библиотеку", "B — show the whole library"},
	    {"Библиотека пуста", "The library is empty"},
	    {"Скопируйте комиксы на карту памяти в папку", "Copy comics to the SD card into the folder"},
	    {"sdmc:/comics/Название серии/Глава.cbz", "sdmc:/comics/Series name/Chapter.cbz"},
	    {"Подходят CBZ, ZIP, CBR, RAR, 7Z и папки с картинками", "CBZ, ZIP, CBR, RAR, 7Z and folders of images work"},
	    {"или загрузите по Wi-Fi: «−» → Загрузка по Wi-Fi", "or upload over Wi-Fi: «−» → Wi-Fi upload"},
	    {"Читать дальше", "Continue"},
	    {"страница %d из %d", "page %d of %d"},
	    {"ПРОДОЛЖИТЬ ЧТЕНИЕ", "CONTINUE READING"},
	    {"поиск «", "search «"},
	    {"» · B — сбросить", "» · B — clear"},
	    {"сначала недавние", "recent first"},
	    {"по названию", "by title"},
	    {"Библиотека", "Library"},
	    {"Настройки", "Settings"},
	    {"Открыть", "Open"},
	    {"Меню", "Menu"},
	    {"Поворот экрана", "Rotate screen"},
	    {"Выход", "Exit"},
	    {"прочитано", "read"},
	    {"В этой папке нет комиксов", "No comics in this folder"},
	    {"Найти", "Search"},
	    {"Часть названия серии", "Part of the series title"},
	    {"Ничего не найдено", "Nothing found"},
	    {"Готово", "Done"},
	    {"Название в библиотеке (файлы не меняются)", "Name in the library (files are not renamed)"},
	    {"Переименовано", "Renamed"},
	    {"Файл удаляется насовсем", "The file will be deleted for good"},
	    {"Папка удаляется целиком, со всеми главами", "The whole folder will be deleted, with all chapters"},
	    {"Удалить с карты памяти?", "Delete from the SD card?"},
	    {"Удалить", "Delete"},
	    {"Не удалось удалить: ", "Could not delete: "},
	    {"Удалено", "Deleted"},
	    {"Поиск по названию…", "Search by title…"},
	    {"Сбросить поиск", "Clear search"},
	    {"Сортировать по названию", "Sort by title"},
	    {"Сортировать: сначала недавние", "Sort: recent first"},
	    {"Показывать: ", "Show: "},
	    {"Статистика чтения", "Reading statistics"},
	    {"Загрузка по Wi-Fi", "Wi-Fi upload"},
	    {"Переименовать…", "Rename…"},
	    {"Отметить непрочитанным", "Mark as unread"},
	    {"Отмечено непрочитанным", "Marked as unread"},
	    {"Удалить с карты памяти…", "Delete from the SD card…"},
	    {"Не удалось открыть картинку: ", "Could not open the image: "},
	    {"Не хватает памяти для картинки", "Not enough memory for the image"},
	    {"Нет такой страницы", "No such page"},
	    {"Не удалось прочитать файл: ", "Could not read the file: "},
	    {"В этой главе нет картинок: ", "No images in this chapter: "},
	    {"Разворот — поверните консоль", "Spread — turn the console"},
	    {"Конец. Дальше глав нет", "The end. No more chapters"},
	    {"Это первая страница", "This is the first page"},
	    {"Конец главы. Ещё раз — следующая", "End of chapter. Again for the next one"},
	    {"Страница целиком", "Fit page"},
	    {"По ширине экрана", "Fit width"},
	    {"Лента: страницы сплошной полосой", "Strip: pages as one continuous scroll"},
	    {"Манга: справа налево", "Manga: right to left"},
	    {"Комикс: слева направо", "Comic: left to right"},
	    {"Поля", "Margins"},
	    {"Белые поля обрезаются", "White margins are trimmed"},
	    {"Страница без обрезки", "Page without trimming"},
	    {"Ночь", "Night"},
	    {"Манга", "Manga"},
	    {"Комикс", "Comic"},
	    {"Лента", "Strip"},
	    {"Ширина", "Width"},
	    {"Целиком", "Page"},
	    {"Закладка", "Bookmark"},
	    {"Закладка убрана", "Bookmark removed"},
	    {"Закладка на странице %d", "Bookmark on page %d"},
	    {"Поворот", "Rotate"},
	    {"Не удалось открыть страницу", "Could not open the page"},
	    {"Загрузка…", "Loading…"},
	    {"Изображение", "Image"},
	    {" из %d", " of %d"},
	    {"осталось около %d мин", "about %d min left"},
	    {"по ширине", "fit width"},
	    {"лента (вебтун)", "strip (webtoon)"},
	    {"страница целиком", "fit page"},
	    {"Прочитано %d из %d", "Read %d of %d"},
	    {"Прочитано глав: %d", "Chapters read: %d"},
	    {"томов: %d", "volumes: %d"},
	    {"глав: %d", "chapters: %d"},
	    {"Продолжить: ", "Continue: "},
	    {"ДЛЯ ЭТОЙ СЕРИИ", "FOR THIS SERIES"},
	    {"Направление", "Direction"},
	    {"справа налево", "right to left"},
	    {"слева направо", "left to right"},
	    {"Режим", "Mode"},
	    {"Обрезка полей", "Trim margins"},
	    {"включена", "on"},
	    {"выключена", "off"},
	    {"Без тома", "No volume"},
	    {"стр. %d из %d", "p. %d of %d"},
	    {"Читать", "Read"},
	    {"Прочитано", "Mark read"},
	    {"Назад", "Back"},
	    {"Тома", "Volumes"},
	    {"Файл удаляется насовсем, восстановить его нельзя", "The file will be deleted for good and cannot be restored"},
	    {"Папка с картинками удаляется насовсем", "The folder of images will be deleted for good"},
	    {"Сеть недоступна", "Network unavailable"},
	    {"Не удалось открыть сокет", "Could not open a socket"},
	    {"Порт %d занят (%s)", "Port %d is busy (%s)"},
	    {"ошибка", "error"},
	    {"нужен файл .cbz, .zip, .cbr, .rar или .7z", "a .cbz, .zip, .cbr, .rar or .7z file is required"},
	    {"пустой файл", "empty file"},
	    {"не удалось создать файл на карте памяти", "could not create the file on the SD card"},
	    {"ошибка записи на карту памяти (нет места?)", "write error on the SD card (out of space?)"},
	    {"файл получен не полностью", "the file was not received completely"},
	    {"не удалось переименовать файл", "could not rename the file"},
	    {"файл не появился на карте памяти", "the file did not appear on the SD card"},
	    {"поворачивать экран", "rotate the screen"},
	    {"делить на две страницы", "split into two pages"},
	    {"не трогать", "leave as is"},
	    {"слабая", "low"},
	    {"сильная", "high"},
	    {"Чтение", "Reading"},
	    {"Направление чтения по умолчанию", "Default reading direction"},
	    {"В панели читалки можно задать своё для каждой серии", "Can be set per series in the reader panel"},
	    {"Масштаб по умолчанию", "Default fit"},
	    {"Как страница вписывается в экран", "How the page fits the screen"},
	    {"Убирает белые края скана, страница становится крупнее", "Removes white scan borders so the page gets bigger"},
	    {"Развороты", "Spreads"},
	    {"Широкая страница: повернуть экран или показать по половинкам", "Wide pages: rotate the screen or show them half by half"},
	    {"Управление одной рукой", "One-handed controls"},
	    {"Вертикальный хват: листать всеми кнопками нижнего Joy-Con", "Portrait: turn pages with every button of the lower Joy-Con"},
	    {"Переход к следующей главе", "Go to the next chapter"},
	    {"В конце главы открывать следующую без вопроса", "Open the next chapter at the end without asking"},
	    {"Экран и тема", "Display & theme"},
	    {"Тема оформления", "Theme"},
	    {"Меняет меню и панели. Страница комикса всегда на чёрном фоне", "Changes menus and panels. Comic pages always stay on black"},
	    {"Ночной режим", "Night mode"},
	    {"Затемнение и тёплый оттенок поверх страницы", "Dims the page and adds a warm tint"},
	    {"Тёплый оттенок", "Warm tint"},
	    {"Работает вместе с ночным режимом", "Works together with night mode"},
	    {"Ориентация экрана", "Screen orientation"},
	    {"Кнопка Y поворачивает экран в любой момент", "The Y button rotates the screen at any time"},
	    {"горизонтально", "landscape"},
	    {"вертикально, правый край вверх", "portrait, right edge up"},
	    {"вертикально, левый край вверх", "portrait, left edge up"},
	    {"Яркость", "Brightness"},
	    {"Светлее или темнее страницы", "Make pages lighter or darker"},
	    {"Контраст", "Contrast"},
	    {"Бледный скан станет чётче, слишком тёмный — мягче", "Faded scans get crisper, dark ones softer"},
	    {"Резкость", "Sharpness"},
	    {"Подчёркивает линии и мелкий текст", "Brings out lines and small text"},
	    {"Фон под цвет страницы", "Background matches the page"},
	    {"Поля вокруг страницы того же цвета, что её края, а не чёрные", "The area around the page takes the colour of its edges instead of black"},
	    {"Сбросить", "Reset"},
	    {"Яркость и контраст по нулям, резкость выключена", "Brightness and contrast to zero, sharpness off"},
	    {"Изображение сброшено", "Image settings reset"},
	    {"Изменить", "Change"},
	    {"Раздел", "Section"},
	    {"%d мин", "%d min"},
	    {"%d ч %d мин", "%d h %d min"},
	    {"Страниц прочитано", "Pages read"},
	    {"Время чтения", "Reading time"},
	    {"Глав закончено", "Chapters finished"},
	    {"Серий начато", "Series started"},
	    {"Сегодня", "Today"},
	    {"%d стр.", "%d pages"},
	    {"Страниц в день, последние две недели", "Pages per day, last two weeks"},
	    {"Не удалось запустить загрузку", "Could not start the upload"},
	    {"Консоль не подключена к Wi-Fi", "The console is not connected to Wi-Fi"},
	    {"Откройте в браузере на компьютере или телефоне:", "Open in a browser on your computer or phone:"},
	    {"Та же сеть Wi-Fi. Файлы сохраняются на карту в папку comics, серию и том выбираете на странице.", "Same Wi-Fi network. Files are saved to the comics folder; choose the series and volume on the page."},
	    {"Файлов пока нет", "No files yet"},
	    {"готово", "done"},
	    {" МБ", " MB"},
	    {"Закрыть и остановить", "Close and stop"},
	    {"Файл не найден или пуст: ", "File not found or empty: "},
	    {"Это не ZIP-архив или он повреждён", "Not a ZIP archive, or it is damaged"},
	    {"Повреждённое оглавление архива", "Damaged archive directory"},
	    {"Неподдерживаемое сжатие в архиве: ", "Unsupported compression in the archive: "},
	    {"Повреждённая запись в архиве: ", "Damaged entry in the archive: "},
	    {"Не удалось прочитать запись: ", "Could not read the entry: "},
	    {"Ошибка распаковки", "Unpacking error"},
	    {"Повреждённые данные в архиве: ", "Damaged data in the archive: "},
	    {"Язык / Language", "Language / Язык"},
	    {"Язык интерфейса и страницы загрузки", "Language of the interface and the upload page"},
	    {"как в системе", "system"},
	    {"русский", "Russian"},
	    {"Это не EPUB: нет META-INF/container.xml", "Not an EPUB: META-INF/container.xml is missing"},
	    {"Не найдено описание книги (OPF)", "The book description (OPF) was not found"},
	    {"В книге не найден текст", "No text found in the book"},
	    {"В архиве нет книги FB2", "No FB2 book in the archive"},
	    {"Комиксы", "Comics"},
	    {"Книги", "Books"},
	    {"Книг пока нет", "No books yet"},
	    {"Скопируйте книги на карту памяти в папку", "Copy books to the SD card into the folder"},
	    {"Подходят EPUB, FB2, FB2.ZIP и TXT", "EPUB, FB2, FB2.ZIP and TXT work"},
	    {"Комиксы / Книги", "Comics / Books"},
	    {"Название или автор", "Title or author"},
	    {"Не удалось открыть книгу", "Could not open the book"},
	    {"Это начало книги", "This is the beginning of the book"},
	    {"Конец книги", "The end of the book"},
	    {"B — назад", "B — back"},
	    {"Глава %d из %d", "Chapter %d of %d"},
	    {"Оглавление", "Contents"},
	    {"Меньше", "Smaller"},
	    {"Больше", "Larger"},
	    {"Шрифт", "Font"},
	    {"Фон", "Paper"},
	    {"В книге нет оглавления", "The book has no table of contents"},
	    {"Глава %d", "Chapter %d"},
	    {"Перейти", "Go"},
	    {"Примечание", "Note"},
	    {"B — закрыть", "B — close"},
	    {"нужен комикс (.cbz, .zip, .cbr, .rar, .7z) или книга (.epub, .fb2, .txt)", "a comic (.cbz, .zip, .cbr, .rar, .7z) or a book (.epub, .fb2, .txt) is required"},
	    {"плотный", "tight"},
	    {"обычный", "normal"},
	    {"свободный", "relaxed"},
	    {"очень свободный", "very relaxed"},
	    {"узкие", "narrow"},
	    {"средние", "medium"},
	    {"широкие", "wide"},
	    {"бумага", "paper"},
	    {"сепия", "sepia"},
	    {"серый", "grey"},
	    {"ночь", "night"},
	    {"Шрифт текста книги", "Typeface for book text"},
	    {"с засечками (PT Serif)", "serif (PT Serif)"},
	    {"без засечек (PT Sans)", "sans serif (PT Sans)"},
	    {"Размер шрифта", "Font size"},
	    {"Кнопки «Меньше» и «Больше» есть и в панели читалки", "The Smaller and Larger buttons are in the reader panel too"},
	    {"Межстрочный интервал", "Line spacing"},
	    {"Расстояние между строками", "Space between lines"},
	    {"Отступы слева и справа от текста", "Space to the left and right of the text"},
	    {"Выравнивание по ширине", "Justify"},
	    {"Ровный правый край, как в бумажной книге", "An even right edge, like in a printed book"},
	    {"Переносы слов", "Hyphenation"},
	    {"Русские и английские переносы по слогам", "Russian and English hyphenation by syllables"},
	    {"Абзацы", "Paragraphs"},
	    {"Как отделять абзацы друг от друга", "How paragraphs are separated"},
	    {"отступ первой строки", "first line indent"},
	    {"интервал между абзацами", "space between paragraphs"},
	    {"Фон страницы", "Page colour"},
	    {"Цвет бумаги и текста в книгах", "Paper and text colour in books"},
	};
	return t;
}

const char* tr(const char* ru) {
	if (!english) return ru;
	auto& t = table();
	auto it = t.find(ru);
	return it == t.end() ? ru : it->second;
}

std::string trf(const char* ru, ...) {
	char buf[512];
	va_list ap;
	va_start(ap, ru);
	vsnprintf(buf, sizeof buf, tr(ru), ap);
	va_end(ap);
	return buf;
}
