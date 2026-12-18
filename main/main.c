#define _CRT_SECURE_NO_WARNINGS
#include <locale.h>
#include <math.h>
#include <float.h>
#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <limits.h>
#include <errno.h>
#include <ctype.h>


#define MAX_TIMES 1000
#define COMPONENT_COUNT 3
#define L_THRESHOLD 1.5
#define Q_MIN (-L_THRESHOLD)
#define Q_MAX (L_THRESHOLD)

typedef enum { COMPONENT_APP, COMPONENT_LOG, COMPONENT_QUE } Component;
typedef enum { INCIDENT_NONE, INCIDENT_MAJORITY } IncidentType;
typedef struct { int time, type, first, second; } Incident;
static const char *const COMPONENT_NAMES[COMPONENT_COUNT] = {"APP","LOG","QUE"};

typedef struct {
    int time[MAX_TIMES];
    double x[COMPONENT_COUNT][MAX_TIMES];
    int count;
} Telemetry;


typedef struct {
    double q_values[MAX_TIMES][COMPONENT_COUNT];
    bool q_valid[MAX_TIMES][COMPONENT_COUNT];
    bool alarm[MAX_TIMES][COMPONENT_COUNT];
    Incident incidents[MAX_TIMES];
    int total;
} Results;

double calc_q(double current, double previous, bool *valid);
bool check_state(double q);
bool check_incident(const bool problem_states[COMPONENT_COUNT], int time, Incident *incident);
static int field(FILE *file, char s[64]);
static const char *read_telemetry(FILE *file, Telemetry *data);
static void compute_all_q(const Telemetry *data, int k, Results *r);
static void evaluate_states(const Telemetry *data, Results *r);
static void print_results(const Telemetry *data, int k, const Results *r);

int main(int argc, char **argv)
{
    Telemetry data;
    Results results;
    FILE *file;
    const char *path = argc > 1 ? argv[1] : "telemetry.txt";
    const char *error, *step = "1";
    char input[64], *end;
    long k;

    /* Системная локаль для текста, точка для чисел из файла. */
    setlocale(LC_ALL, "");
    setlocale(LC_NUMERIC, "C");
    puts("Контроль облачной инфраструктуры. Вариант 22");
    if (argc == 1) {
        puts("1 — основной файл, 2 — контрольный файл с тревогой, 0 — выход");
        if (!fgets(input, sizeof input, stdin)) return 0;
        input[strcspn(input, "\r\n")] = 0;
        if (!strcmp(input, "0")) return 0;
        if (!strcmp(input, "2")) path = "control.txt";
        else if (strcmp(input, "1")) {
            fputs("Неверный пункт меню\n", stderr);
            return 1;
        }
        puts("Введите шаг k (Enter — 1)");
        if (!fgets(input, sizeof input, stdin)) return 1;
        input[strcspn(input, "\r\n")] = 0;
        if (*input) step = input;
    } else if (argc > 2) step = argv[2];

    errno = 0;
    k = strtol(step, &end, 10);
    if (*end || errno || k < 1 || k > INT_MAX) {
        fputs("Неверный k\n", stderr);
        return 1;
    }
    file = fopen(path, "rb");
    if (!file) {
        fprintf(stderr, "Не удалось открыть файл %s\n", path);
        return 1;
    }
    error = read_telemetry(file, &data);
    fclose(file);
    if (error) {
        fprintf(stderr, "%s (полных отсчётов: %d)\n", error, data.count);
        return 1;
    }
    compute_all_q(&data, (int)k, &results);
    evaluate_states(&data, &results);
    print_results(&data, (int)k, &results);
    return 0;
}

/* D = 20 относится к нормированному приросту N (МУ, 2.2).
 * Расчёт Q для пары значений одного компонента. */
double calc_q(double current, double previous, bool *valid)
{
    const double denominator = (fabs(current) + fabs(previous)) / 2.0;
    if (valid == NULL) return 0.0;
    if (denominator == 0.0) {
        *valid = false;
        return 0.0;
    }
    *valid = true;
    return (current - previous) / denominator;
}

bool check_state(double q)
{
    return q < Q_MIN || q > Q_MAX;
}

/* Запоминаем первые два компонента в тревоге. */
bool check_incident(const bool problem_states[COMPONENT_COUNT], int time, Incident *incident)
{
    int problem_indices[COMPONENT_COUNT];
    int i;
    int problem_count = 0;
    if (problem_states == NULL || incident == NULL) return false;
    for (i = 0; i < COMPONENT_COUNT; ++i) {
        if (problem_states[i]) problem_indices[problem_count++] = i;
    }
    if (problem_count < 2) return false;
    incident->time = time;
    incident->type = INCIDENT_MAJORITY;
    incident->first = problem_indices[0];
    incident->second = problem_indices[1];
    return true;
}

/* Возвращает разделитель, EOF или -2 при ошибке. */
static int field(FILE *file, char s[64])
{
    int ch, n = 0;
    do { ch = fgetc(file); } while (isspace(ch));
    while (ch != EOF && ch != ';') {
        if (n == 63 || ch == 0) return -2;
        s[n++] = (char)ch;
        ch = fgetc(file);
    }
    if (ferror(file)) return -2;
    while (n && isspace((unsigned char)s[n-1])) --n;
    s[n] = '\0';
    return ch;
}

/* Каждый отсчёт содержит ровно три разные записи в любом порядке. */
static const char *read_telemetry(FILE *file, Telemetry *data)
{
    char t[64], code[64], value[64], *end;
    bool seen[COMPONENT_COUNT] = {false};
    int used = 0, sep, c, i;
    long time;
    double x;
    data->count = 0;
    for (;;) {
        sep = field(file, t);
        if (sep == EOF && !*t) break;
        if (sep != ';' || field(file, code) != ';' || !*code)
            return "Некорректная запись";
        sep = field(file, value);
        if (sep == -2 || !*value) return "Ошибка чтения значения";

        errno = 0;
        time = strtol(t, &end, 10);
        if (errno || *end || time < 1 || time > INT_MAX)
            return "Неверный номер отсчёта";
        errno = 0;
        x = strtod(value, &end);
        if (errno || *end || !isfinite(x) || fabs(x) > FLT_MAX ||
            strpbrk(value, "xX")) return "Неверное значение";

        c = 0;
        while (c < COMPONENT_COUNT && strcmp(code, COMPONENT_NAMES[c])) ++c;
        if (c == COMPONENT_COUNT) return "Неизвестный код компонента";
        i = data->count;
        if (i == MAX_TIMES) return "Переполнение массива";
        if (!used) {
            if (i && time <= data->time[i-1]) return "Нарушен порядок времени";
            data->time[i] = (int)time;
        }
        if (time != data->time[i]) return "Неполный отсчёт";
        if (seen[c]) return "Повтор компонента";
        seen[c] = true;
        data->x[c][i] = x;
        if (++used == COMPONENT_COUNT) {
            ++data->count;
            used = 0;
            memset(seen, 0, sizeof seen);
        }
        if (sep == EOF) break;
    }
    if (used) return "Неполный отсчёт";
    return data->count ? NULL : "Пустой файл";
}

/* Для каждой доступной пары вычисляем Q ровно один раз. */
static void compute_all_q(const Telemetry *data, int k, Results *r)
{
    int i, c;
    for (i = 0; i < data->count; ++i) {
        for (c = 0; c < COMPONENT_COUNT; ++c) {
            r->q_valid[i][c] = false;
            if (i >= k) {
                r->q_values[i][c] = calc_q(data->x[c][i], data->x[c][i-k],
                                           &r->q_valid[i][c]);
            }
        }
    }
}

/* Проверяем сохранённые значения и заполняем журнал инцидентов. */
static void evaluate_states(const Telemetry *data, Results *r)
{
    int i, c;
    r->total = 0;
    for (i = 0; i < data->count; ++i) {
        for (c = 0; c < COMPONENT_COUNT; ++c) {
            r->alarm[i][c] = r->q_valid[i][c] && check_state(r->q_values[i][c]);
        }
        if (check_incident(r->alarm[i], data->time[i], &r->incidents[r->total]))
            ++r->total;
    }
}

/* Вывод без повторного расчёта Q и проверки порогов. */
static void print_results(const Telemetry *data, int k, const Results *r)
{
    int i, c, j = 0;
    const Incident *event;
    for (i = 0; i < data->count; ++i) {
        printf("Отсчёт %d\n", data->time[i]);
        for (c = 0; c < COMPONENT_COUNT; ++c) {
            printf("  %s X=%.8g ", COMPONENT_NAMES[c], data->x[c][i]);
            if (i < k) puts("нет предыдущего значения");
            else if (!r->q_valid[i][c]) puts("Q не определён (деление на ноль)");
            else printf("Q=%.5f %s\n", r->q_values[i][c],
                        r->alarm[i][c] ? "ТРЕВОГА" : "НОРМА");
        }
        if (i < k) continue;
        if (j < r->total && r->incidents[j].time == data->time[i]) {
            event = &r->incidents[j++];
            printf("Инцидент %d: %s и %s\n", event->time,
                   COMPONENT_NAMES[event->first], COMPONENT_NAMES[event->second]);
        } else puts("Инцидента нет");
    }
    printf("Всего инцидентов: %d\n", r->total);
}
