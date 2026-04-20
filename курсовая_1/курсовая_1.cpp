/**
 * Курсовая работа: учёт реализации билетов на концерт.
 * Данные — в бинарном файле; сортировки и поиск выполняются по индексам записей
 * с чтением/записью отдельных записей (без загрузки всего файла в массив).
 */

#include <algorithm>
#include <clocale>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <fstream>
#include <iostream>
#include <limits>
#include <optional>
#include <string>
#include <vector>

using namespace std;

namespace {

    constexpr const char* kDataFile = "concert_tickets.dat";
    constexpr const char* kStatsReport = "statistics_report.txt";

    // Тип кресел задаётся номером (без ввода русского текста с клавиатуры — меньше проблем с кодировкой консоли)
    constexpr const char* kSeatTypeOptions[] = {
        "мягкие",
        "жёсткие",
        "премиум",
        "стоячие",
    };
    constexpr size_t kSeatTypeCount = sizeof(kSeatTypeOptions) / sizeof(kSeatTypeOptions[0]);

#pragma pack(push, 1)
    struct TicketRecord {
        char zone[64]{};              // зона
        int32_t free_seats{};         // свободные места
        double price{};               // стоимость
        char seat_type[64]{};         // тип кресел
        uint8_t concession{};         // 1 — льгота допустима
    };
#pragma pack(pop)

    static_assert(sizeof(TicketRecord) == 64 + 4 + 8 + 64 + 1, "Unexpected TicketRecord size");

    // --- Работа с файлом одной записи -------------------------------------------------

    streamoff record_offset(size_t index) {
        return static_cast<streamoff>(index * sizeof(TicketRecord));
    }

    bool read_record(fstream& f, size_t index, TicketRecord& out) {
        f.clear();
        f.seekg(record_offset(index));
        if (!f) {
            return false;
        }
        f.read(reinterpret_cast<char*>(&out), sizeof(TicketRecord));
        return static_cast<bool>(f) && f.gcount() == static_cast<streamsize>(sizeof(TicketRecord));
    }

    bool write_record(fstream& f, size_t index, const TicketRecord& rec) {
        f.clear();
        f.seekp(record_offset(index));
        if (!f) {
            return false;
        }
        f.write(reinterpret_cast<const char*>(&rec), sizeof(TicketRecord));
        f.flush();
        return static_cast<bool>(f);
    }

    bool swap_records(fstream& f, size_t i, size_t j) {
        if (i == j) {
            return true;
        }
        TicketRecord a{};
        TicketRecord b{};
        if (!read_record(f, i, a) || !read_record(f, j, b)) {
            return false;
        }
        if (!write_record(f, i, b) || !write_record(f, j, a)) {
            return false;
        }
        return true;
    }

    size_t record_count(fstream& f) {
        f.clear();
        f.seekg(0, ios::end);
        const auto end = f.tellg();
        if (end <= 0) {
            return 0;
        }
        return static_cast<size_t>(end) / sizeof(TicketRecord);
    }

    void clear_zone(TicketRecord& r) {
        memset(r.zone, 0, sizeof(r.zone));
    }

    void clear_seat_type(TicketRecord& r) {
        memset(r.seat_type, 0, sizeof(r.seat_type));
    }

    void set_zone(TicketRecord& r, const string& s) {
        clear_zone(r);
        const auto n = min(s.size(), sizeof(r.zone) - 1);
        memcpy(r.zone, s.c_str(), n);
    }

    void set_seat_type(TicketRecord& r, const string& s) {
        clear_seat_type(r);
        const auto n = min(s.size(), sizeof(r.seat_type) - 1);
        memcpy(r.seat_type, s.c_str(), n);
    }

    int cmp_zone_at(fstream& f, size_t i, size_t j) {
        TicketRecord a{};
        TicketRecord b{};
        read_record(f, i, a);
        read_record(f, j, b);
        return strncmp(a.zone, b.zone, sizeof(a.zone));
    }

    int cmp_free_seats_at(fstream& f, size_t i, size_t j) {
        TicketRecord a{};
        TicketRecord b{};
        read_record(f, i, a);
        read_record(f, j, b);
        if (a.free_seats < b.free_seats) {
            return -1;
        }
        if (a.free_seats > b.free_seats) {
            return 1;
        }
        return 0;
    }

    int cmp_price_at(fstream& f, size_t i, size_t j) {
        TicketRecord a{};
        TicketRecord b{};
        read_record(f, i, a);
        read_record(f, j, b);
        if (a.price < b.price) {
            return -1;
        }
        if (a.price > b.price) {
            return 1;
        }
        return 0;
    }

    double price_at(fstream& f, size_t index) {
        TicketRecord r{};
        read_record(f, index, r);
        return r.price;
    }

    // --- Быстрая сортировка по зоне (разбиение Ломуто, опорная запись — high) ---------

    size_t lomuto_partition_by_zone(fstream& f, size_t low, size_t high) {
        size_t i = low;
        for (size_t j = low; j < high; ++j) {
            if (cmp_zone_at(f, j, high) <= 0) {
                swap_records(f, i, j);
                ++i;
            }
        }
        swap_records(f, i, high);
        return i;
    }

    void quicksort_by_zone(fstream& f, size_t low, size_t high) {
        if (low >= high) {
            return;
        }
        size_t p = lomuto_partition_by_zone(f, low, high);
        if (p > 0) {
            quicksort_by_zone(f, low, p - 1);
        }
        quicksort_by_zone(f, p + 1, high);
    }

    // --- Сортировка вставками по числу свободных мест ---------------------------------

    void insertion_sort_by_free_seats(fstream& f, size_t n) {
        if (n <= 1) {
            return;
        }
        for (size_t i = 1; i < n; ++i) {
            size_t j = i;
            while (j > 0 && cmp_free_seats_at(f, j - 1, j) > 0) {
                swap_records(f, j - 1, j);
                --j;
            }
        }
    }

    // --- Сортировка пузырьком по стоимости --------------------------------------------

    void bubble_sort_by_price(fstream& f, size_t n) {
        if (n <= 1) {
            return;
        }
        for (size_t i = 0; i + 1 < n; ++i) {
            for (size_t j = 0; j + 1 < n - i; ++j) {
                if (cmp_price_at(f, j, j + 1) > 0) {
                    swap_records(f, j, j + 1);
                }
            }
        }
    }

    // --- Линейный поиск по количеству свободных мест ----------------------------------

    void linear_search_free_seats(fstream& f, size_t n, int32_t target) {
        cout << "Линейный поиск записей с free_seats == " << target << ":\n";
        bool any = false;
        for (size_t i = 0; i < n; ++i) {
            TicketRecord r{};
            if (!read_record(f, i, r)) {
                continue;
            }
            if (r.free_seats == target) {
                any = true;
                cout << "  индекс " << i << ": зона=[" << r.zone << "], мест=" << r.free_seats
                    << ", цена=" << r.price << ", тип=[" << r.seat_type << "], льгота="
                    << static_cast<int>(r.concession) << "\n";
            }
        }
        if (!any) {
            cout << "  (ничего не найдено)\n";
        }
    }

    // --- Интерполяционный поиск по стоимости (файл должен быть отсортирован по цене) --

    optional<size_t> interpolation_search_price(fstream& f, size_t n, double key) {
        if (n == 0) {
            return nullopt;
        }
        size_t left = 0;
        size_t right = n - 1;

        while (left <= right) {
            double p_left = price_at(f, left);
            double p_right = price_at(f, right);

            if (key < p_left || key > p_right) {
                break;
            }

            if (p_left == p_right) {
                return (abs(p_left - key) < 1e-9) ? optional<size_t>(left) : nullopt;
            }

            double pos =
                static_cast<double>(left) +
                static_cast<double>(right - left) * (key - p_left) / (p_right - p_left);

            if (isnan(pos) || isinf(pos)) {
                break;
            }

            size_t mid = static_cast<size_t>(pos + 0.5);
            if (mid < left) {
                mid = left;
            }
            if (mid > right) {
                mid = right;
            }

            double p_mid = price_at(f, mid);
            if (abs(p_mid - key) < 1e-9) {
                return mid;
            }
            if (p_mid < key) {
                left = mid + 1;
            }
            else {
                if (mid == 0) {
                    break;
                }
                right = mid - 1;
            }
        }

        for (size_t i = 0; i < n; ++i) {
            if (abs(price_at(f, i) - key) < 1e-9) {
                return i;
            }
        }
        return nullopt;
    }

    // --- Подбор мест: места >= запрос, льгота; вывод по возрастанию цены ---------------
    // Переставляет файл в порядке возрастания цены (пузырьком), затем выводит подходящие.

    void find_suitable_sorted_by_price(fstream& f, size_t n, int32_t need_seats, bool need_concession) {
        bubble_sort_by_price(f, n);
        cout << "Подходящие зоны (мест >= " << need_seats
            << ", льгота " << (need_concession ? "обязательна" : "не важна")
            << "), по возрастанию цены:\n";
        bool any = false;
        for (size_t i = 0; i < n; ++i) {
            TicketRecord r{};
            if (!read_record(f, i, r)) {
                continue;
            }
            if (r.free_seats < need_seats) {
                continue;
            }
            if (need_concession && r.concession == 0) {
                continue;
            }
            any = true;
            cout << "  зона=[" << r.zone << "], свободно=" << r.free_seats << ", цена=" << r.price
                << ", тип=[" << r.seat_type << "], льгота=" << static_cast<int>(r.concession) << "\n";
        }
        if (!any) {
            cout << "  (нет подходящих записей)\n";
        }
    }

    // --- Вставка по убыванию free_seats для массива индексов (ключи из файла) ----------

    void insertion_sort_indices_desc_free_seats(fstream& f, vector<size_t>& idx) {
        const size_t m = idx.size();
        if (m <= 1) {
            return;
        }
        for (size_t i = 1; i < m; ++i) {
            size_t j = i;
            while (j > 0 && cmp_free_seats_at(f, idx[j - 1], idx[j]) < 0) {
                swap(idx[j - 1], idx[j]);
                --j;
            }
        }
    }

    // --- Статистика по типу кресел ----------------------------------------------------

    void collect_unique_seat_types(fstream& f, size_t n, vector<string>& types) {
        types.clear();
        for (size_t i = 0; i < n; ++i) {
            TicketRecord r{};
            if (!read_record(f, i, r)) {
                continue;
            }
            string t(reinterpret_cast<char*>(r.seat_type));
            bool seen = false;
            for (const auto& x : types) {
                if (x == t) {
                    seen = true;
                    break;
                }
            }
            if (!seen) {
                types.push_back(t);
            }
        }
    }

    void statistics_by_seat_type(fstream& f, size_t n) {
        vector<string> types;
        collect_unique_seat_types(f, n, types);

        ofstream report(kStatsReport, ios::out | ios::trunc);
        if (!report) {
            cerr << "Не удалось создать " << kStatsReport << "\n";
            return;
        }

        report << "Отчёт: статистика по типу кресел\n";
        report << "Всего записей в файле: " << n << "\n\n";

        cout << "Статистика по типу кресел (файл отчёта: " << kStatsReport << "):\n";

        for (const auto& st : types) {
            vector<size_t> indices;
            double sum_price = 0;
            size_t cnt = 0;

            for (size_t i = 0; i < n; ++i) {
                TicketRecord r{};
                if (!read_record(f, i, r)) {
                    continue;
                }
                string t(reinterpret_cast<char*>(r.seat_type));
                if (t != st) {
                    continue;
                }
                indices.push_back(i);
                sum_price += r.price;
                ++cnt;
            }

            insertion_sort_indices_desc_free_seats(f, indices);

            report << "Тип кресел: \"" << st << "\"\n";
            report << "  Количество вариантов: " << cnt << "\n";
            if (cnt > 0) {
                report << "  Средняя стоимость: " << (sum_price / static_cast<double>(cnt)) << "\n";
            }
            report << "  Варианты (по убыванию свободных мест):\n";

            cout << "  Тип \"" << st << "\": вариантов=" << cnt;
            if (cnt > 0) {
                cout << ", средняя цена=" << (sum_price / static_cast<double>(cnt));
            }
            cout << "\n";

            for (size_t ix : indices) {
                TicketRecord r{};
                read_record(f, ix, r);
                report << "    индекс " << ix << ": зона=[" << r.zone << "], мест=" << r.free_seats
                    << ", цена=" << r.price << ", льгота=" << static_cast<int>(r.concession) << "\n";
            }
            report << "\n";
        }

        cout << "Отчёт записан.\n";
    }

    // --- Вывод всего файла ------------------------------------------------------------

    void print_all(fstream& f, size_t n) {
        cout << "Записей: " << n << "\n";
        for (size_t i = 0; i < n; ++i) {
            TicketRecord r{};
            if (!read_record(f, i, r)) {
                continue;
            }
            cout << i << ": зона=[" << r.zone << "], мест=" << r.free_seats << ", цена=" << r.price
                << ", тип=[" << r.seat_type << "], льгота=" << static_cast<int>(r.concession) << "\n";
        }
    }

    bool open_data_file(fstream& f) {
        f.open(kDataFile, ios::in | ios::out | ios::binary);
        if (f.is_open()) {
            return true;
        }
        f.clear();
        f.open(kDataFile, ios::out | ios::binary | ios::trunc);
        if (!f.is_open()) {
            return false;
        }
        f.close();
        f.open(kDataFile, ios::in | ios::out | ios::binary);
        return f.is_open();
    }

    void fill_demo_data(fstream& f) {
        f.close();
        static const struct {
            const char* zone;
            int32_t seats;
            double price;
            const char* stype;
            int concession;
        } demo[] = {
            {"Партер A", 12, 38.0, "мягкие", 1},
            {"Партер B", 45, 30.0, "мягкие", 0},
            {"Балкон 1", 8, 25.0, "жёсткие", 1},
            {"Балкон 2", 30, 22.0, "жёсткие", 1},
            {"VIP", 5, 35.0, "премиум", 0},
            {"Фан-зона", 100, 12.0, "стоячие", 0},
            {"Партер C", 20, 30.0, "мягкие", 1},
            {"Ложа", 4, 48.0, "премиум", 0},
        };
        constexpr size_t kDemoCount = sizeof(demo) / sizeof(demo[0]);

        {
            ofstream out(kDataFile, ios::binary | ios::trunc);
            if (!out) {
                cerr << "Ошибка записи демо-данных.\n";
                return;
            }
            for (size_t i = 0; i < kDemoCount; ++i) {
                const auto& d = demo[i];
                TicketRecord r{};
                set_zone(r, d.zone);
                r.free_seats = d.seats;
                r.price = d.price;
                set_seat_type(r, d.stype);
                r.concession = static_cast<uint8_t>(d.concession);
                out.write(reinterpret_cast<const char*>(&r), sizeof(r));
            }
        }
        f.open(kDataFile, ios::in | ios::out | ios::binary);
        cout << "Загружены демонстрационные данные (" << kDemoCount << " записей).\n";
    }

    void add_record_interactive(fstream& f) {
        f.seekp(0, ios::end);
        TicketRecord r{};
        string zone;
        cout << "Зона: ";
        getline(cin, zone);
        if (zone.empty()) {
            getline(cin, zone);
        }
        cout << "Свободных мест: ";
        cin >> r.free_seats;
        cout << "Цена: ";
        cin >> r.price;
        cin.ignore(numeric_limits<streamsize>::max(), '\n');
        cout << "Тип кресел (введите номер):\n";
        for (size_t i = 0; i < kSeatTypeCount; ++i) {
            cout << "  " << (i + 1) << " — " << kSeatTypeOptions[i] << "\n";
        }
        cout << "Номер: ";
        int st = 0;
        cin >> st;
        cin.ignore(numeric_limits<streamsize>::max(), '\n');
        if (st < 1 || st > static_cast<int>(kSeatTypeCount)) {
            cout << "Неверный номер, записан вариант 1.\n";
            st = 1;
        }
        cout << "Льгота допустима (1/0): ";
        int c = 0;
        cin >> c;
        cin.ignore(numeric_limits<streamsize>::max(), '\n');
        set_zone(r, zone);
        set_seat_type(r, kSeatTypeOptions[static_cast<size_t>(st - 1)]);
        r.concession = c ? 1 : 0;
        f.write(reinterpret_cast<const char*>(&r), sizeof(r));
        f.flush();
        cout << "Запись добавлена.\n";
    }

    void menu() {
        cout
            << "\n=== Учёт билетов на концерт ===\n"
            << "1  — Показать все записи\n"
            << "2  — Заполнить файл демонстрационными данными\n"
            << "3  — Добавить запись в конец файла\n"
            << "4  — Быстрая сортировка по зоне\n"
            << "5  — Сортировка вставками по числу свободных мест\n"
            << "6  — Сортировка пузырьком по стоимости\n"
            << "7  — Линейный поиск по количеству свободных мест\n"
            << "8  — Интерполяционный поиск по стоимости (сначала п.6)\n"
            << "9  — Подбор мест по количеству и льготе (порядок — по возрастанию цены)\n"
            << "10 — Статистика по типу кресел (+ текстовый отчёт)\n"
            << "0  — Выход\n"
            << "Выбор: ";
    }

}  // namespace

int main() {
    setlocale(LC_ALL, "Russian");
    ios::sync_with_stdio(false);
    fstream file;
    if (!open_data_file(file)) {
        cerr << "Не удалось открыть файл данных.\n";
        return 1;
    }

    int choice = -1;
    while (choice != 0) {
        menu();
        if (!(cin >> choice)) {
            break;
        }
        cin.ignore(numeric_limits<streamsize>::max(), '\n');

        const size_t n = record_count(file);

        switch (choice) {
        case 1:
            if (n == 0) {
                cout << "Записей нет.\n";
                break;
            }
            print_all(file, n);
            break;
        case 2:
            fill_demo_data(file);
            break;
        case 3:
            add_record_interactive(file);
            break;
        case 4:
            if (n == 0) {
                cout << "Записей нет. Сначала добавьте записи (п.3) или загрузите демо-данные (п.2).\n";
                break;
            }
            if (n > 1) {
                quicksort_by_zone(file, 0, n - 1);
            }
            cout << "Сортировка по зоне выполнена.\n";
            break;
        case 5:
            if (n == 0) {
                cout << "Записей нет. Сначала добавьте записи (п.3) или загрузите демо-данные (п.2).\n";
                break;
            }
            insertion_sort_by_free_seats(file, n);
            cout << "Сортировка вставками по местам выполнена.\n";
            break;
        case 6:
            if (n == 0) {
                cout << "Записей нет. Сначала добавьте записи (п.3) или загрузите демо-данные (п.2).\n";
                break;
            }
            bubble_sort_by_price(file, n);
            cout << "Сортировка пузырьком по цене выполнена.\n";
            break;
        case 7: {
            if (n == 0) {
                cout << "Записей нет. Сначала добавьте записи (п.3) или загрузите демо-данные (п.2).\n";
                break;
            }
            cout << "Искать свободных мест (точное совпадение): ";
            int32_t v{};
            cin >> v;
            linear_search_free_seats(file, n, v);
            break;
        }
        case 8: {
            if (n == 0) {
                cout << "Записей нет. Сначала добавьте записи (п.3) или загрузите демо-данные (п.2).\n";
                break;
            }
            cout << "Искать цену (файл должен быть отсортирован по цене — пункт 6): ";
            double p{};
            cin >> p;
            auto idx = interpolation_search_price(file, n, p);
            if (idx) {
                TicketRecord r{};
                read_record(file, *idx, r);
                cout << "Найдено на индексе " << *idx << ": зона=[" << r.zone << "], цена=" << r.price
                    << "\n";
            }
            else {
                cout << "Не найдено.\n";
            }
            break;
        }
        case 9: {
            if (n == 0) {
                cout << "Записей нет. Сначала добавьте записи (п.3) или загрузите демо-данные (п.2).\n";
                break;
            }
            int32_t seats{};
            int need_lg{};
            cout << "Нужно мест (минимум): ";
            cin >> seats;
            cout << "Требуется льготный билет? (1 да / 0 нет): ";
            cin >> need_lg;
            find_suitable_sorted_by_price(file, n, seats, need_lg != 0);
            break;
        }
        case 10:
            if (n == 0) {
                ofstream report(kStatsReport, ios::out | ios::trunc);
                if (report) {
                    report << "Записей нет.\n";
                }
                cout << "Отчёт записан в " << kStatsReport << ".\n";
                break;
            }
            statistics_by_seat_type(file, n);
            break;
        case 0:
            break;
        default:
            cout << "Неизвестный пункт.\n";
            break;
        }
    }

    file.close();
    return 0;
}