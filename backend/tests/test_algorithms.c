#include "assignment.h"
#include "auth.h"
#include "common.h"
#include "database.h"
#include "json.h"
#include "location.h"
#include "priority.h"
#include "reports.h"
#include "responder.h"
#include "sos.h"
#include "status.h"

#include <assert.h>
#include <math.h>
#include <stdio.h>
#include <string.h>

static void test_priority_queue(void) {
    printf("Testing Priority Queue & scoring formula...\n");
    double s1 = priority_calculate_score(5, 5, 5);
    assert(fabs(s1 - 5.0) < 1e-6);
    double s2 = priority_calculate_score(4, 3, 2);
    /* 4*0.5 + 3*0.3 + 2*0.2 = 2.0 + 0.9 + 0.4 = 3.3 */
    assert(fabs(s2 - 3.3) < 1e-6);

    PriorityQueue pq;
    pq_init(&pq, 4);

    PriorityItem a = {.emergency_id = 1, .priority_score = 2.5, .severity = 2, .created_epoch = 100};
    PriorityItem b = {.emergency_id = 2, .priority_score = 4.8, .severity = 5, .created_epoch = 200};
    PriorityItem c = {.emergency_id = 3, .priority_score = 3.7, .severity = 4, .created_epoch = 150};
    PriorityItem d = {.emergency_id = 4, .priority_score = 4.8, .severity = 5, .created_epoch = 120}; /* tie-break earlier */

    assert(pq_push(&pq, &a));
    assert(pq_push(&pq, &b));
    assert(pq_push(&pq, &c));
    assert(pq_push(&pq, &d));

    PriorityItem out;
    assert(pq_pop(&pq, &out) && out.emergency_id == 4);
    assert(pq_pop(&pq, &out) && out.emergency_id == 2);
    assert(pq_pop(&pq, &out) && out.emergency_id == 3);
    assert(pq_pop(&pq, &out) && out.emergency_id == 1);
    assert(pq_is_empty(&pq));
    pq_free(&pq);
}

static void test_fifo_queue(void) {
    printf("Testing FIFO Queue...\n");
    SosQueue q;
    sos_queue_init(&q, 4);
    for (int i = 10; i < 20; ++i) {
        assert(sos_queue_enqueue(&q, i));
    }
    assert(sos_queue_size(&q) == 10);
    for (int i = 10; i < 20; ++i) {
        int val = 0;
        assert(sos_queue_dequeue(&q, &val));
        assert(val == i);
    }
    assert(sos_queue_size(&q) == 0);
    sos_queue_free(&q);
}

static void test_haversine_and_dijkstra(void) {
    printf("Testing Haversine & Dijkstra road routing...\n");
    location_init_road_graph();
    double d = location_haversine_km(22.5726, 88.3639, 22.5760, 88.3520);
    assert(d > 1.0 && d < 2.0);

    DijkstraRoute route;
    assert(location_dijkstra_route(22.5760, 88.3520, 22.5435, 88.3688, &route));
    assert(route.found == 1);
    assert(route.path_point_count >= 3);
    assert(route.road_distance_km >= route.direct_distance_km);
    assert(route.eta_minutes >= 1.5);
}

static void test_end_to_end_dispatch_and_reassignment(void) {
    printf("Testing SQLite, Greedy Assignment, Decline/Reassign, and Status lifecycle...\n");
    remove("test_sos.db");
    assert(db_init("test_sos.db"));

    UserRecord citizen;
    assert(auth_login("9000000101", "1234", &citizen));
    assert(strcmp(citizen.role, "citizen") == 0);

    EmergencyRecord em;
    assert(sos_create_emergency(citizen.user_id, "Medical", 5, 22.5726, 88.3639,
                                "Test cardiac emergency", &em));
    assert(em.emergency_id > 0);
    assert(strcmp(em.status, "Pending") == 0);

    /* Greedy + Dijkstra should pick Ambulance Alpha-1 (closer to 22.5726, 88.3639 than Bravo-2) */
    AssignmentRecord asn;
    char err[128] = {0};
    assert(assignment_auto_assign_emergency(em.emergency_id, 0, &asn, err, sizeof(err)));
    assert(asn.responder_id == 1);

    /* Responder 1 declines -> should automatically reassign to Ambulance Bravo-2 (responder_id 2) */
    AssignmentRecord reasn;
    assert(assignment_handle_action(asn.assignment_id, 201, "responder", "decline", &reasn, err, sizeof(err)));
    assert(reasn.responder_id == 2);

    /* Responder 2 accepts */
    AssignmentRecord acc;
    assert(assignment_handle_action(reasn.assignment_id, 202, "responder", "accept", &acc, err, sizeof(err)));
    assert(strcmp(acc.status, "Accepted") == 0);

    /* Progress through En Route -> On Scene -> Resolved */
    assert(status_update_emergency(em.emergency_id, "En Route", 202, "responder", "Leaving station", err, sizeof(err)));
    assert(status_update_emergency(em.emergency_id, "On Scene", 202, "responder", "Arrived", err, sizeof(err)));
    assert(status_update_emergency(em.emergency_id, "Resolved", 202, "responder", "Patient stabilized", err, sizeof(err)));

    /* Responder 2 must be Available again */
    ResponderRecord r2;
    assert(responder_get_by_id(2, &r2));
    assert(strcmp(r2.availability, "Available") == 0);

    db_close();
    remove("test_sos.db");
}

int main(void) {
    test_priority_queue();
    test_fifo_queue();
    test_haversine_and_dijkstra();
    test_end_to_end_dispatch_and_reassignment();
    printf("ALL C BACKEND TESTS PASSED!\n");
    return 0;
}
