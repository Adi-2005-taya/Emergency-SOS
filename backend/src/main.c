#include "database.h"
#include "location.h"
#include "server.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

int main(int argc, char **argv) {
    int port = 8080;
    const char *db_path = "emergency_sos.db";

    for (int i = 1; i < argc; ++i) {
        if (strcmp(argv[i], "--port") == 0 && i + 1 < argc) {
            port = (int)strtol(argv[++i], NULL, 10);
        } else if (strcmp(argv[i], "--db") == 0 && i + 1 < argc) {
            db_path = argv[++i];
        }
    }

    location_init_road_graph();
    if (!db_init(db_path)) {
        fprintf(stderr, "Failed to initialize SQLite database at %s\n", db_path);
        return 1;
    }

    printf("[DB] SQLite initialized at %s\n", db_path);
    int rc = server_start(port);
    db_close();
    return rc;
}
