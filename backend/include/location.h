#ifndef SOS_LOCATION_H
#define SOS_LOCATION_H

#include "common.h"

#define ROAD_MAX_NODES 32
#define ROAD_MAX_EDGES 128

typedef struct {
    int id;
    char name[64];
    double lat;
    double lon;
} RoadNode;

typedef struct {
    int to;
    double distance_km;
} RoadAdjEdge;

typedef struct {
    RoadNode nodes[ROAD_MAX_NODES];
    int node_count;
    RoadAdjEdge adj[ROAD_MAX_NODES][ROAD_MAX_NODES];
    int adj_count[ROAD_MAX_NODES];
} RoadGraph;

typedef struct {
    int found;
    double road_distance_km;
    double direct_distance_km;
    double eta_minutes;
    int path_node_ids[ROAD_MAX_NODES];
    double path_lats[ROAD_MAX_NODES + 2];
    double path_lons[ROAD_MAX_NODES + 2];
    int path_point_count;
} DijkstraRoute;

int location_validate_coords(double lat, double lon);
double location_haversine_km(double lat1, double lon1, double lat2, double lon2);

/* Road network graph & Dijkstra's shortest-path algorithm */
void location_init_road_graph(void);
const RoadGraph *location_get_road_graph(void);
int location_nearest_node(double lat, double lon);
int location_dijkstra_route(double start_lat, double start_lon,
                            double end_lat, double end_lon,
                            DijkstraRoute *out_route);
void location_route_to_json(const DijkstraRoute *route, StrBuf *sb);
void location_road_network_to_json(StrBuf *sb);

#endif
