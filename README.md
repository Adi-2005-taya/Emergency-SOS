# Emergency SOS & Resource Coordination Platform

A full-stack emergency response and resource coordination system built with a **React.js + OpenStreetMap** frontend, a **C HTTP/REST** backend, and an **SQLite** database.

---

## Architecture Overview

| Layer | Technology | Responsibility |
|---|---|---|
| **Presentation** | React.js, Vite, Leaflet (OpenStreetMap) | Citizen, Responder, and Command Admin interfaces with live maps and routing overlays |
| **Application** | C (Winsock2 / POSIX sockets) | REST API, authentication, priority scoring, route calculation, and responder dispatch |
| **Data** | SQLite (C API amalgamation) | Persistent storage for users, emergencies, responders, resources, assignments, chat, contacts, and audit logs |

> **Note for Static Hosting (Vercel):** When no C backend is attached at `/api`, the frontend automatically switches to an in-browser `localStorage` demo engine (`frontend/src/mockBackend.js`) implementing the same Priority Queue, Greedy, and Dijkstra logic.

---

## Core C Algorithms

- **Priority Queue (`backend/src/priority.c`)**: Binary Max-Heap ranking pending emergencies using:
  $$P = (S \times 0.5) + (U \times 0.3) + (W \times 0.2)$$
  where $S$ = Severity (1–5), $U$ = Urgency (1–5), and $W$ = Waiting-time score (1–5).
- **FIFO Queue (`backend/src/sos.c`)**: Circular buffer queue (`SosQueue`) for incoming SOS intake before priority evaluation.
- **Dijkstra's Algorithm & Haversine (`backend/src/location.c`)**: Computes great-circle distance and shortest road-network paths + ETAs across an 18-node city intersection graph.
- **Greedy Allocation (`backend/src/assignment.c`)**: Matches incident type to responder capability (`Medical`/`Accident` → `Ambulance`, `Fire` → `Fire`, `Rescue`/`Disaster` → `Rescue`), verifies free resources, and assigns the nearest unit inside an SQLite transaction (with automatic reassignment on decline).

---

## Key Features

- **Citizen Portal**:
  - One-click SOS submission with emergency type, severity slider (1–5), and optional scene photo.
  - Browser GPS capture, click-on-map pin placement, or landmark presets.
  - Live status lifecycle tracker (`Pending` → `Assigned` → `Accepted` → `En Route` → `On Scene` → `Resolved`).
  - **Emergency Contacts** manager (saved contacts are automatically alerted when an SOS is submitted).
  - Live incident chat & photo attachments.
- **Responder Console**:
  - Real-time dispatch cards with Dijkstra road distance and ETA.
  - **Accept** or **Decline** (triggers automatic reassignment to the next nearest unit).
  - One-click status updates (`En Route` → `On Scene` → `Resolved`), GPS sync, and live chat.
- **Command Admin Dashboard**:
  - Live KPI cards, interactive OpenStreetMap with road-graph overlay, and Priority Queue inspector.
  - Batch auto-dispatch or manual responder assignment.
  - Full lifecycle controls per incident (`Assign`, `Accept`, `Reassign`, `En Route`, `On Scene`, `Resolve`, `Chat`, **Printable/PDF Dossier**, and **Delete**).
  - Daily / Weekly / Monthly / All-Time analytics with **CSV** and **JSON** report export.

---

## Project Structure

```text
Emergency SOS/
├── backend/
│   ├── include/               # C headers (common, sos, priority, location, assignment, etc.)
│   ├── src/                   # C backend modules + HTTP server
│   ├── tests/                 # C unit & integration tests (test_algorithms.c)
│   ├── third_party/sqlite/    # Official SQLite3 amalgamation
│   └── Makefile               # Build & test targets (MinGW GCC)
├── frontend/
│   ├── src/
│   │   ├── components/        # CitizenPortal, ResponderPortal, AdminDashboard, OsmMap, IncidentChat, IncidentReportModal
│   │   ├── api.js             # REST client with automatic Vercel/demo fallback
│   │   └── mockBackend.js     # Standalone browser demo engine
│   ├── package.json
│   └── vite.config.js
└── start.ps1                  # One-command Windows launcher (C backend + React frontend)
```

---

## Quick Start (Windows)

### Prerequisites
- **MinGW GCC** (`gcc`, `mingw32-make`)
- **Node.js & npm**

### 1. Build & Run C Backend Tests
```powershell
cd "d:\AWS\Emergency SOS\backend"
mingw32-make all test
```

### 2. Start Both Backend & Frontend
```powershell
cd "d:\AWS\Emergency SOS"
.\start.ps1
```
- **Frontend UI**: `http://localhost:5173` (or `http://localhost:5174` if 5173 is in use)
- **C Backend API**: `http://localhost:8080`

---

## Demo Accounts (PIN: `1234`)

| Role | Name | Phone |
|---|---|---|
| **Citizen** | Aarav Sen | `9000000101` |
| **Citizen** | Meera Roy | `9000000102` |
| **Responder (Ambulance)** | Ambulance Alpha-1 | `9000000201` |
| **Responder (Ambulance)** | Ambulance Bravo-2 | `9000000202` |
| **Responder (Fire)** | Fire Engine F-10 | `9000000203` |
| **Responder (Fire)** | Fire Engine F-12 | `9000000204` |
| **Responder (Rescue)** | Rescue Squad R-01 | `9000000205` |
| **Admin** | Command Admin | `9000000999` |

---

## Main REST API Endpoints

| Method | Endpoint | Purpose |
|---|---|---|
| `POST` | `/api/auth/login` | Sign in and receive Bearer token |
| `POST` | `/api/sos` | Submit SOS emergency (with optional photo & auto-assign) |
| `GET` | `/api/sos` | List emergencies ordered by priority |
| `GET` / `DELETE` | `/api/sos/{id}` | Get incident details or delete (Admin) |
| `PATCH` | `/api/sos/{id}/status` | Update incident status |
| `GET` / `POST` | `/api/sos/{id}/messages` | List or post incident chat messages & photos |
| `GET` / `POST` / `DELETE` | `/api/contacts` | Manage citizen emergency contacts |
| `GET` | `/api/responders` | List responders and resource availability |
| `POST` | `/api/assignments/auto` | Run Priority Queue + Greedy + Dijkstra batch dispatch |
| `PATCH` | `/api/assignments/{id}` | Accept or decline (auto-reassign) dispatch |
| `GET` | `/api/admin/dashboard` | Live metrics, Priority Queue snapshot, and audit logs |
| `GET` | `/api/admin/reports` | Export analytics report (`?format=json` or `csv`) |
