/* Небольшие модульные проверки граничных случаев КТ1. */
#define main application_main
#include "../main/main.c"
#undef main

#include <assert.h>

int main(void)
{
    bool valid = false;
    double q;
    bool two_problem_components[COMPONENT_COUNT] = {true, false, true};
    bool one_problem_component[COMPONENT_COUNT] = {false, true, false};
    Incident incident = {0, INCIDENT_NONE, -1, -1};

    /* Проверка обычного вычисления и выхода за верхнюю границу. */
    q = calc_q(80.0, 10.0, &valid);
    assert(valid);
    assert(fabs(q - (70.0 / 45.0)) < 1e-12);
    assert(check_state(q));

    /* Границы включены в диапазон нормы: сравнение строгое. */
    assert(!check_state(1.5));
    assert(!check_state(-1.5));

    /* Большинство: две проблемы дают инцидент, одна — нет. */
    assert(!check_incident(one_problem_component, 3, &incident));
    assert(check_incident(two_problem_components, 4, &incident));
    assert(incident.time == 4);
    assert(incident.type == INCIDENT_MAJORITY);
    assert(incident.first == COMPONENT_APP);
    assert(incident.second == COMPONENT_QUE);

    /* Защита от деления на ноль. */
    q = calc_q(0.0, 0.0, &valid);
    assert(!valid);
    assert(q == 0.0);

    /* Проверка срабатывания инцидента при двух компонентах в состоянии ТРЕВОГА. */
    {
        bool states[COMPONENT_COUNT] = {false, false, false};
        Incident inc = {0, INCIDENT_NONE, -1, -1};
        double q_app = calc_q(80.0, 10.0, &valid);
        double q_log = calc_q(90.0, 10.0, &valid);
        double q_que = calc_q(10.5, 10.0, &valid);

        states[COMPONENT_APP] = !valid || check_state(q_app);
        states[COMPONENT_LOG] = !valid || check_state(q_log);
        states[COMPONENT_QUE] = !valid || check_state(q_que);

        assert(states[COMPONENT_APP]);
        assert(states[COMPONENT_LOG]);
        assert(!states[COMPONENT_QUE]);
        assert(check_incident(states, 2, &inc));
        assert(inc.type == INCIDENT_MAJORITY);
        assert(inc.first == COMPONENT_APP);
        assert(inc.second == COMPONENT_LOG);
    }

    puts("Все модульные проверки пройдены.");
    return 0;
}
