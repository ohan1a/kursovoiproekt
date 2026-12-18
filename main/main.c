#define _CRT_SECURE_NO_WARNINGS
#include <math.h>
#include <float.h>
#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <limits.h>
#include <errno.h>
#include <ctype.h>
#ifdef _WIN32
#include <windows.h>
#endif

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

/* Расчёт Q для пары значений одного компонента. */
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
    int problem_count = 0;
    if (problem_states == NULL || incident == NULL) return false;
    for (int i = 0; i < COMPONENT_COUNT; ++i) {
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
static const char *read_data(FILE *file, Telemetry *data)
{
    char t[64], code[64], value[64], *end;
    bool seen[COMPONENT_COUNT] = {false};
    int used = 0;
    data->count = 0;
    for (;;) {
        int sep = field(file, t);
        if (sep == EOF && !*t) break;
        if (sep != ';' || field(file, code) != ';' || !*code)
            return "Некорректная запись";
        sep = field(file, value);
        if (sep == -2 || !*value) return "Ошибка чтения значения";

        errno = 0;
        long time = strtol(t, &end, 10);
        if (errno || *end || time < 1 || time > INT_MAX)
            return "Неверный номер отсчёта";
        errno = 0;
        double x = strtod(value, &end);
        if (errno || *end || !isfinite(x) || fabs(x) > FLT_MAX ||
            strpbrk(value, "xX")) return "Неверное значение";

        int c = 0;
        while (c < COMPONENT_COUNT && strcmp(code, COMPONENT_NAMES[c])) ++c;
        if (c == COMPONENT_COUNT) return "Неизвестный код компонента";
        int i = data->count;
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

/* Один проход для расчёта состояний и проверки большинства. */
static void analyze(const Telemetry *data, int k)
{
    int total = 0;
    for (int i = 0; i < data->count; ++i) {
        bool states[COMPONENT_COUNT] = {false};
        Incident incident;
        printf("Отсчёт %d\n", data->time[i]);
        for (int c = 0; c < COMPONENT_COUNT; ++c) {
            const double *row = data->x[c];
            printf("  %s X=%.8g ", COMPONENT_NAMES[c], row[i]);
            if (i < k) {
                puts("нет предыдущего значения");
                continue;
            }
            bool valid;
            double q = calc_q(row[i], row[i-k], &valid);
            if (!valid) {
                puts("Q не определён (деление на ноль)");
                continue;
            }
            states[c] = check_state(q);
            printf("Q=%.5f %s\n", q, states[c] ? "ТРЕВОГА" : "НОРМА");
        }
        if (i < k) continue;
        if (check_incident(states, data->time[i], &incident)) {
            ++total;
            printf("Инцидент %d: %s и %s\n", incident.time,
                   COMPONENT_NAMES[incident.first], COMPONENT_NAMES[incident.second]);
        } else puts("Инцидента нет");
    }
    printf("Всего инцидентов: %d\n", total);
}

int main(int argc, char **argv)
{
#ifdef _WIN32
    SetConsoleOutputCP(CP_UTF8);
#endif
    Telemetry data;
    const char *path = argc > 1 ? argv[1] : "telemetry.txt";
    FILE *file = fopen(path, "rb");
    if (!file) {
        perror(path);
        return 1;
    }
    const char *error = read_data(file, &data);
    fclose(file);
    if (error) {
        fprintf(stderr, "%s (полных отсчётов: %d)\n", error, data.count);
        return 1;
    }
    char *end;
    long k = 1;
    if (argc > 2) {
        errno = 0;
        k = strtol(argv[2], &end, 10);
        if (*end || errno || k < 1 || k > INT_MAX) {
            fputs("Неверный k\n", stderr);
            return 1;
        }
    }
    analyze(&data, (int)k);
    return 0;
}
