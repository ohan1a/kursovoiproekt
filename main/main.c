#include <locale.h>
#include <math.h>
#include <stdbool.h>
#include <stdio.h>

#define TIME_COUNT 5
#define COMPONENT_COUNT 3
#define L_THRESHOLD 1.5
#define Q_MIN (-L_THRESHOLD)
#define Q_MAX (L_THRESHOLD)

/* Порядок индексов компонентов: APP = 0, LOG = 1, QUE = 2. */
typedef enum {
    COMPONENT_APP = 0,
    COMPONENT_LOG = 1,
    COMPONENT_QUE = 2
} Component;

typedef enum {
    INCIDENT_NONE = 0,
    INCIDENT_MAJORITY = 1
} IncidentType;

typedef struct {
    int time;
    int type;
    int first;
    int second;
} Incident;

static const char *const COMPONENT_NAMES[COMPONENT_COUNT] = {
    "APP", "LOG", "QUE"
};

/* Пять тестовых отсчётов из индивидуального задания, без чтения файла. */
static const double TELEMETRY[TIME_COUNT][COMPONENT_COUNT] = {
    {41.9, 57.4, 30.2},
    {47.8, 55.4, 29.5},
    {48.3, 53.4, 34.1},
    {48.8, 51.4, 33.4},
    {49.3, 54.8, 32.6}
};

/* Прототипы функций. */
double calc_q(double current, double previous, bool *valid);
bool check_state(double q);
bool check_incident(const bool problem_states[COMPONENT_COUNT],
                    int time,
                    Incident *incident);
void print_component_results(void);
void print_incident_results(void);

/*
 * Вычисляет симметрированное относительное изменение.
 * Если оба значения равны нулю, знаменатель равен нулю и расчёт невозможен.
 */
double calc_q(double current, double previous, bool *valid)
{
    const double denominator = (fabs(current) + fabs(previous)) / 2.0;

    if (valid == NULL) {
        return 0.0;
    }

    if (denominator == 0.0) {
        *valid = false;
        return 0.0;
    }

    *valid = true;
    return (current - previous) / denominator;
}

/* Возвращает true, если показатель вышел за границы [-1.5; 1.5]. */
bool check_state(double q)
{
    return q < Q_MIN || q > Q_MAX;
}

/*
 * Проверяет правило большинства: проблемными должны быть не менее двух
 * из трёх компонентов. При инциденте сохраняет время, тип и индексы первых
 * двух проблемных компонентов.
 */
bool check_incident(const bool problem_states[COMPONENT_COUNT],
                    int time,
                    Incident *incident)
{
    int problem_indices[COMPONENT_COUNT];
    int problem_count = 0;
    int i;

    if (problem_states == NULL || incident == NULL) {
        return false;
    }

    for (i = 0; i < COMPONENT_COUNT; ++i) {
        if (problem_states[i]) {
            problem_indices[problem_count] = i;
            ++problem_count;
        }
    }

    if (problem_count < 2) {
        return false;
    }

    incident->time = time;
    incident->type = INCIDENT_MAJORITY;
    incident->first = problem_indices[0];
    incident->second = problem_indices[1];
    return true;
}

void print_component_results(void)
{
    int time_index;
    int component_index;

    printf("\nРЕЗУЛЬТАТЫ РАСЧЁТА Q И СОСТОЯНИЙ\n");
    printf("Порог: Qmin = %.2f; Qmax = %.2f\n", Q_MIN, Q_MAX);
    printf("Первый отсчёт используется как исходный: для него Q не рассчитывается.\n\n");

    printf("Отсчёт | Компонент | X предыдущий | X текущий | Q          | Состояние\n");
    printf("-------|-----------|--------------|-----------|------------|----------\n");

    for (time_index = 1; time_index < TIME_COUNT; ++time_index) {
        for (component_index = 0;
             component_index < COMPONENT_COUNT;
             ++component_index) {
            bool valid = false;
            const double previous = TELEMETRY[time_index - 1][component_index];
            const double current = TELEMETRY[time_index][component_index];
            const double q = calc_q(current, previous, &valid);

            if (!valid) {
                printf("%7d | %-9s | %12.2f | %9.2f | %10s | ОШИБКА: деление на ноль\n",
                       time_index + 1,
                       COMPONENT_NAMES[component_index],
                       previous,
                       current,
                       "—");
            } else {
                printf("%7d | %-9s | %12.2f | %9.2f | %10.5f | %s\n",
                       time_index + 1,
                       COMPONENT_NAMES[component_index],
                       previous,
                       current,
                       q,
                       check_state(q) ? "ТРЕВОГА" : "НОРМА");
            }
        }
    }
}

void print_incident_results(void)
{
    int time_index;
    int incident_count = 0;

    printf("\nПРОВЕРКА ПРАВИЛА ИНЦИДЕНТА (БОЛЬШИНСТВО)\n");

    for (time_index = 1; time_index < TIME_COUNT; ++time_index) {
        bool problem_states[COMPONENT_COUNT] = {false, false, false};
        Incident incident = {0, INCIDENT_NONE, -1, -1};
        int component_index;

        for (component_index = 0;
             component_index < COMPONENT_COUNT;
             ++component_index) {
            bool valid = false;
            const double q = calc_q(
                TELEMETRY[time_index][component_index],
                TELEMETRY[time_index - 1][component_index],
                &valid);

            /* Некорректный расчёт не объявляется нормой: он считается проблемой. */
            problem_states[component_index] = !valid || check_state(q);
        }

        if (check_incident(problem_states, time_index + 1, &incident)) {
            ++incident_count;
            printf("Отсчёт %d: ИНЦИДЕНТ (тип=%d, индексы компонентов=%d и %d).\n",
                   incident.time,
                   incident.type,
                   incident.first,
                   incident.second);
        } else {
            printf("Отсчёт %d: инцидента нет.\n", time_index + 1);
        }
    }

    printf("Всего инцидентов: %d\n", incident_count);
}

int main(void)
{
    (void)setlocale(LC_CTYPE, "");

    printf("============================================================\n");
    printf("Программа контроля телеметрии облачной инфраструктуры\n");
    printf("Вариант 22 | Компоненты: APP, LOG, QUE | Шаг k = 1\n");
    printf("Режим КТ1: используется встроенный тестовый набор (5 отсчётов).\n");
    printf("============================================================\n");
    printf("Нажмите Enter для запуска расчёта и проверки инцидентов...");
    (void)getchar();

    print_component_results();
    print_incident_results();

    printf("\nПроверка завершена.\n");
    return 0;
}
