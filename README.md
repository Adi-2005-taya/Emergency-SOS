# Emergency SOS & Resource Coordination Platform

Full-stack prototype implementing the three-tier architecture:
- **Presentation Layer**: React.js + Vite + Leaflet (OpenStreetMap)
- **Application Layer**: Modular C HTTP/REST Backend (`backend/src/*.c`)
- **Data Layer**: SQLite C API (`backend/third_party/sqlite/sqlite3.c`)

## Core C Algorithms
- **Priority Queue (`backend/src/priority.c`)**: Binary Max-Heap ranking pending incidents by `P = (S * 0.5) + (U * 0.3) + (W * 0.2)`.
- **FIFO Queue (`backend/src/sos.c`)**: Circular buffer queue for incoming emergency intake.
- **Dijkstra's Algorithm & Haversine (`backend/src/location.c`)**: Shortest road-network path and ETA calculation across city intersections.
- **Greedy Algorithm (`backend/src/assignment.c`)**: Capability-matched, resource-checked nearest-responder allocation inside SQLite transactions, with automatic reassignment if a responder declines.

## Quick Start (Windows)

### 1. Build & Test C Backend
```powershell
cd "d:\AWS\Emergency SOS\backend"
mingw32-make all test
```

### 2. Start Backend & Frontend Together
```powershell
cd "d:\AWS\Emergency SOS"
.\start.ps1
```
- C Backend API: `http://localhost:8080`
- React.js Frontend: `http://localhost:5173`

## Demo Accounts (PIN: `1234`)
- **Citizen**: `9000000101` (Aarav Sen) / `9000000102` (Meera Roy)
- **Responders**:
  - `9000000201` (Ambulance Alpha-1)
  - `9000000202` (Ambulance Bravo-2)
  - `9000000203` (Fire Engine F-10)
  - `9000000204` (Fire Engine F-12)
  - `9000000205` (Rescue Squad R-01)
- **Admin**: `9000000999` (Command Admin)
