#include "location.h"

#include <math.h>
#include <stdio.h>
#include <string.h>

#ifndef M_PI
#define M_PI 3.14159265358979323846
#endif

static RoadGraph g_road;
static int g_road_initialized = 0;

int location_validate_coords(double lat, double lon) {
    if (isnan(lat) || isnan(lon)) return 0;
    return lat >= -90.0 && lat <= 90.0 && lon >= -180.0 && lon <= 180.0;
}

double location_haversine_km(double lat1, double lon1, double lat2, double lon2) {
    const double R = 6371.0;
    double dlat = (lat2 - lat1) * M_PI / 180.0;
    double dlon = (lon2 - lon1) * M_PI / 180.0;
    double rlat1 = lat1 * M_PI / 180.0;
    double rlat2 = lat2 * M_PI / 180.0;

    double a = sin(dlat / 2.0) * sin(dlat / 2.0) +
               cos(rlat1) * cos(rlat2) * sin(dlon / 2.0) * sin(dlon / 2.0);
    if (a < 0.0) a = 0.0;
    if (a > 1.0) a = 1.0;
    double c = 2.0 * atan2(sqrt(a), sqrt(1.0 - a));
    return R * c;
}

static void add_node(int id, const char *name, double lat, double lon) {
    if (id < 0 || id >= ROAD_MAX_NODES) return;
    g_road.nodes[id].id = id;
    sos_safe_strcpy(g_road.nodes[id].name, sizeof(g_road.nodes[id].name), name);
    g_road.nodes[id].lat = lat;
    g_road.nodes[id].lon = lon;
    if (id + 1 > g_road.node_count) {
        g_road.node_count = id + 1;
    }
}

static void add_road_edge(int u, int v, double traffic_factor) {
    if (u < 0 || v < 0 || u >= g_road.node_count || v >= g_road.node_count) return;
    double d = location_haversine_km(g_road.nodes[u].lat, g_road.nodes[u].lon,
                                     g_road.nodes[v].lat, g_road.nodes[v].lon) * traffic_factor;
    if (g_road.adj_count[u] < ROAD_MAX_NODES) {
        g_road.adj[u][g_road.adj_count[u]].to = v;
        g_road.adj[u][g_road.adj_count[u]].distance_km = d;
        g_road.adj_count[u]++;
    }
    if (g_road.adj_count[v] < ROAD_MAX_NODES) {
        g_road.adj[v][g_road.adj_count[v]].to = u;
        g_road.adj[v][g_road.adj_count[v]].distance_km = d;
        g_road.adj_count[v]++;
    }
}

void location_init_road_graph(void) {
    if (g_road_initialized) return;
    memset(&g_road, 0, sizeof(g_road));

    /* Central Kolkata arterial road-network intersections */
    add_node(0,  "Esplanade Hub",        22.5665, 88.3520);
    add_node(1,  "BBD Bagh / Dalhousie", 22.5726, 88.3485);
    add_node(2,  "College Street",       22.5762, 88.3622);
    add_node(3,  "Bowbazar Crossing",    22.5702, 88.3610);
    add_node(4,  "Sealdah Junction",     22.5648, 88.3712);
    add_node(5,  "Maidan Central",       22.5558, 88.3490);
    add_node(6,  "Park Street Crossing", 22.5535, 88.3532);
    add_node(7,  "Mullick Bazar",        22.5538, 88.3665);
    add_node(8,  "Park Circus 7-Point",  22.5435, 88.3688);
    add_node(9,  "Entally Market",       22.5582, 88.3765);
    add_node(10, "Maniktala Crossing",   22.5865, 88.3748);
    add_node(11, "Shyambazar 5-Point",   22.6012, 88.3735);
    add_node(12, "Girish Park",          22.5862, 88.3630);
    add_node(13, "Howrah Bridge East",   22.5835, 88.3478);
    add_node(14, "Rabindra Sadan",       22.5418, 88.3475);
    add_node(15, "Ballygunge Phari",     22.5290, 88.3655);
    add_node(16, "Salt Lake Bypass",     22.5775, 88.3965);
    add_node(17, "Kalighat Crossing",    22.5210, 88.3460);

    /* Road segments (realistic road-winding factor 1.15 - 1.30) */
    add_road_edge(0, 1, 1.18);
    add_road_edge(0, 3, 1.18);
    add_road_edge(0, 5, 1.15);
    add_road_edge(0, 6, 1.20);
    add_road_edge(1, 13, 1.20);
    add_road_edge(1, 2, 1.22);
    add_road_edge(1, 3, 1.18);
    add_road_edge(2, 3, 1.15);
    add_road_edge(2, 12, 1.18);
    add_road_edge(2, 10, 1.22);
    add_road_edge(3, 4, 1.16);
    add_road_edge(3, 7, 1.22);
    add_road_edge(4, 9, 1.15);
    add_road_edge(4, 10, 1.20);
    add_road_edge(4, 16, 1.25);
    add_road_edge(5, 6, 1.15);
    add_road_edge(5, 14, 1.18);
    add_road_edge(6, 7, 1.18);
    add_road_edge(6, 14, 1.20);
    add_road_edge(7, 8, 1.16);
    add_road_edge(7, 9, 1.18);
    add_road_edge(8, 9, 1.20);
    add_road_edge(8, 15, 1.18);
    add_road_edge(9, 16, 1.24);
    add_road_edge(10, 11, 1.18);
    add_road_edge(10, 12, 1.16);
    add_road_edge(10, 16, 1.22);
    add_road_edge(11, 12, 1.18);
    add_road_edge(12, 13, 1.22);
    add_road_edge(14, 15, 1.22);
    add_road_edge(14, 17, 1.18);
    add_road_edge(15, 17, 1.20);

    g_road_initialized = 1;
}

const RoadGraph *location_get_road_graph(void) {
    if (!g_road_initialized) location_init_road_graph();
    return &g_road;
}

int location_nearest_node(double lat, double lon) {
    if (!g_road_initialized) location_init_road_graph();
    int best = 0;
    double best_d = 1e18;
    for (int i = 0; i < g_road.node_count; ++i) {
        double d = location_haversine_km(lat, lon, g_road.nodes[i].lat, g_road.nodes[i].lon);
        if (d < best_d) {
            best_d = d;
            best = i;
        }
    }
    return best;
}

int location_dijkstra_route(double start_lat, double start_lon,
                            double end_lat, double end_lon,
                            DijkstraRoute *out_route) {
    if (!out_route) return 0;
    memset(out_route, 0, sizeof(*out_route));
    if (!g_road_initialized) location_init_road_graph();

    out_route->direct_distance_km = location_haversine_km(start_lat, start_lon, end_lat, end_lon);

    int src = location_nearest_node(start_lat, start_lon);
    int dst = location_nearest_node(end_lat, end_lon);

    double dist[ROAD_MAX_NODES];
    int prev[ROAD_MAX_NODES];
    int visited[ROAD_MAX_NODES];

    for (int i = 0; i < g_road.node_count; ++i) {
        dist[i] = 1e18;
        prev[i] = -1;
        visited[i] = 0;
    }
    dist[src] = 0.0;

    /* Standard Dijkstra's Algorithm */
    for (int iter = 0; iter < g_road.node_count; ++iter) {
        int u = -1;
        double min_d = 1e18;
        for (int i = 0; i < g_road.node_count; ++i) {
            if (!visited[i] && dist[i] < min_d) {
                min_d = dist[i];
                u = i;
            }
        }
        if (u == -1 || u == dst) break;
        visited[u] = 1;

        for (int e = 0; e < g_road.adj_count[u]; ++e) {
            int v = g_road.adj[u][e].to;
            double w = g_road.adj[u][e].distance_km;
            if (!visited[v] && dist[u] + w < dist[v]) {
                dist[v] = dist[u] + w;
                prev[v] = u;
            }
        }
    }

    if (dist[dst] >= 1e17) {
        /* Fallback direct segment if disconnected */
        out_route->found = 1;
        out_route->road_distance_km = out_route->direct_distance_km * 1.25;
        out_route->eta_minutes = (out_route->road_distance_km / 32.0) * 60.0;
        if (out_route->eta_minutes < 1.5) out_route->eta_minutes = 1.5;
        out_route->path_lats[0] = start_lat;
        out_route->path_lons[0] = start_lon;
        out_route->path_lats[1] = end_lat;
        out_route->path_lons[1] = end_lon;
        out_route->path_point_count = 2;
        return 1;
    }

    /* Reconstruct node path */
    int rev_nodes[ROAD_MAX_NODES];
    int rev_len = 0;
    for (int cur = dst; cur != -1 && rev_len < ROAD_MAX_NODES; cur = prev[cur]) {
        rev_nodes[rev_len++] = cur;
    }

    int pts = 0;
    out_route->path_lats[pts] = start_lat;
    out_route->path_lons[pts] = start_lon;
    pts++;

    for (int i = rev_len - 1; i >= 0; --i) {
        int nid = rev_nodes[i];
        out_route->path_node_ids[rev_len - 1 - i] = nid;
        out_route->path_lats[pts] = g_road.nodes[nid].lat;
        out_route->path_lons[pts] = g_road.nodes[nid].lon;
        pts++;
    }

    out_route->path_lats[pts] = end_lat;
    out_route->path_lons[pts] = end_lon;
    pts++;

    double start_conn = location_haversine_km(start_lat, start_lon, g_road.nodes[src].lat, g_road.nodes[src].lon) * 1.15;
    double end_conn = location_haversine_km(g_road.nodes[dst].lat, g_road.nodes[dst].lon, end_lat, end_lon) * 1.15;

    out_route->found = 1;
    out_route->road_distance_km = start_conn + dist[dst] + end_conn;
    /* If direct distance is shorter than snapping round-trip for very close points, keep realistic road bound */
    if (out_route->direct_distance_km < 0.5 && out_route->road_distance_km > out_route->direct_distance_km * 2.2) {
        out_route->road_distance_km = out_route->direct_distance_km * 1.25;
        out_route->path_lats[0] = start_lat;
        out_route->path_lons[0] = start_lon;
        out_route->path_lats[1] = end_lat;
        out_route->path_lons[1] = end_lon;
        pts = 2;
    }
    out_route->path_point_count = pts;
    out_route->eta_minutes = (out_route->road_distance_km / 32.0) * 60.0;
    if (out_route->eta_minutes < 1.5) out_route->eta_minutes = 1.5;
    return 1;
}

void location_route_to_json(const DijkstraRoute *route, StrBuf *sb) {
    if (!route || !sb) return;
    sb_append(sb, "[");
    for (int i = 0; i < route->path_point_count; ++i) {
        if (i > 0) sb_append(sb, ",");
        sb_appendf(sb, "[%.6f,%.6f]", route->path_lats[i], route->path_lons[i]);
    }
    sb_append(sb, "]");
}

void location_road_network_to_json(StrBuf *sb) {
    if (!g_road_initialized) location_init_road_graph();
    sb_append(sb, "{\"nodes\":[");
    for (int i = 0; i < g_road.node_count; ++i) {
        if (i > 0) sb_append(sb, ",");
        sb_appendf(sb, "{\"id\":%d,\"name\":", g_road.nodes[i].id);
        sb_append_json_str(sb, g_road.nodes[i].name);
        sb_appendf(sb, ",\"latitude\":%.6f,\"longitude\":%.6f}",
                   g_road.nodes[i].lat, g_road.nodes[i].lon);
    }
    sb_append(sb, "],\"edges\":[");
    int first = 1;
    for (int u = 0; u < g_road.node_count; ++u) {
        for (int e = 0; e < g_road.adj_count[u]; ++e) {
            int v = g_road.adj[u][e].to;
            if (u < v) {
                if (!first) sb_append(sb, ",");
                first = 0;
                sb_appendf(sb, "{\"from\":%d,\"to\":%d,\"distance_km\":%.3f}",
                           u, v, g_road.adj[u][e].distance_km);
            }
        }
    }
    sb_append(sb, "]}");
}
