const STORAGE_KEY = 'sos_demo_db_v1';

const ROAD_NODES = [
  { id: 0, name: 'Esplanade Hub', latitude: 22.5665, longitude: 88.3520 },
  { id: 1, name: 'BBD Bagh / Dalhousie', latitude: 22.5726, longitude: 88.3485 },
  { id: 2, name: 'College Street', latitude: 22.5762, longitude: 88.3622 },
  { id: 3, name: 'Bowbazar Crossing', latitude: 22.5702, longitude: 88.3610 },
  { id: 4, name: 'Sealdah Junction', latitude: 22.5648, longitude: 88.3712 },
  { id: 5, name: 'Maidan Central', latitude: 22.5558, longitude: 88.3490 },
  { id: 6, name: 'Park Street Crossing', latitude: 22.5535, longitude: 88.3532 },
  { id: 7, name: 'Mullick Bazar', latitude: 22.5538, longitude: 88.3665 },
  { id: 8, name: 'Park Circus 7-Point', latitude: 22.5435, longitude: 88.3688 },
  { id: 9, name: 'Entally Market', latitude: 22.5582, longitude: 88.3765 },
  { id: 10, name: 'Maniktala Crossing', latitude: 22.5865, longitude: 88.3748 },
  { id: 11, name: 'Shyambazar 5-Point', latitude: 22.6012, longitude: 88.3735 },
  { id: 12, name: 'Girish Park', latitude: 22.5862, longitude: 88.3630 },
  { id: 13, name: 'Howrah Bridge East', latitude: 22.5835, longitude: 88.3478 },
  { id: 14, name: 'Rabindra Sadan', latitude: 22.5418, longitude: 88.3475 },
  { id: 15, name: 'Ballygunge Phari', latitude: 22.5290, longitude: 88.3655 },
  { id: 16, name: 'Salt Lake Bypass', latitude: 22.5775, longitude: 88.3965 },
  { id: 17, name: 'Kalighat Crossing', latitude: 22.5210, longitude: 88.3460 },
];

const RAW_EDGES = [
  [0, 1, 1.18], [0, 3, 1.18], [0, 5, 1.15], [0, 6, 1.20],
  [1, 13, 1.20], [1, 2, 1.22], [1, 3, 1.18], [2, 3, 1.15],
  [2, 12, 1.18], [2, 10, 1.22], [3, 4, 1.16], [3, 7, 1.22],
  [4, 9, 1.15], [4, 10, 1.20], [4, 16, 1.25], [5, 6, 1.15],
  [5, 14, 1.18], [6, 7, 1.18], [6, 14, 1.20], [7, 8, 1.16],
  [7, 9, 1.18], [8, 9, 1.20], [8, 15, 1.18], [9, 16, 1.24],
  [10, 11, 1.18], [10, 12, 1.16], [10, 16, 1.22], [11, 12, 1.18],
  [12, 13, 1.22], [14, 15, 1.22], [14, 17, 1.18], [15, 17, 1.20],
];

function haversineKm(lat1, lon1, lat2, lon2) {
  const R = 6371;
  const dLat = ((lat2 - lat1) * Math.PI) / 180;
  const dLon = ((lon2 - lon1) * Math.PI) / 180;
  const a =
    Math.sin(dLat / 2) ** 2 +
    Math.cos((lat1 * Math.PI) / 180) *
      Math.cos((lat2 * Math.PI) / 180) *
      Math.sin(dLon / 2) ** 2;
  return R * 2 * Math.atan2(Math.sqrt(a), Math.sqrt(Math.max(0, 1 - a)));
}

const ROAD_EDGES = RAW_EDGES.map(([u, v, factor]) => ({
  from: u,
  to: v,
  distance_km: Number(
    (
      haversineKm(
        ROAD_NODES[u].latitude,
        ROAD_NODES[u].longitude,
        ROAD_NODES[v].latitude,
        ROAD_NODES[v].longitude
      ) * factor
    ).toFixed(3)
  ),
}));

function dijkstraRoute(startLat, startLon, endLat, endLon) {
  const nearestNode = (lat, lon) => {
    let best = 0;
    let bestD = Infinity;
    for (const n of ROAD_NODES) {
      const d = haversineKm(lat, lon, n.latitude, n.longitude);
      if (d < bestD) {
        bestD = d;
        best = n.id;
      }
    }
    return best;
  };

  const adj = Array.from({ length: ROAD_NODES.length }, () => []);
  for (const e of ROAD_EDGES) {
    adj[e.from].push({ to: e.to, w: e.distance_km });
    adj[e.to].push({ to: e.from, w: e.distance_km });
  }

  const src = nearestNode(startLat, startLon);
  const dst = nearestNode(endLat, endLon);
  const dist = Array(ROAD_NODES.length).fill(Infinity);
  const prev = Array(ROAD_NODES.length).fill(-1);
  const visited = Array(ROAD_NODES.length).fill(false);
  dist[src] = 0;

  for (let i = 0; i < ROAD_NODES.length; i++) {
    let u = -1;
    let minD = Infinity;
    for (let j = 0; j < ROAD_NODES.length; j++) {
      if (!visited[j] && dist[j] < minD) {
        minD = dist[j];
        u = j;
      }
    }
    if (u === -1 || u === dst) break;
    visited[u] = true;
    for (const edge of adj[u]) {
      if (!visited[edge.to] && dist[u] + edge.w < dist[edge.to]) {
        dist[edge.to] = dist[u] + edge.w;
        prev[edge.to] = u;
      }
    }
  }

  const directKm = haversineKm(startLat, startLon, endLat, endLon);
  const path = [[startLat, startLon]];
  const chain = [];
  for (let cur = dst; cur !== -1; cur = prev[cur]) chain.push(cur);
  chain.reverse();
  for (const id of chain) {
    path.push([ROAD_NODES[id].latitude, ROAD_NODES[id].longitude]);
  }
  path.push([endLat, endLon]);

  const sConn = haversineKm(startLat, startLon, ROAD_NODES[src].latitude, ROAD_NODES[src].longitude) * 1.15;
  const eConn = haversineKm(ROAD_NODES[dst].latitude, ROAD_NODES[dst].longitude, endLat, endLon) * 1.15;
  let roadKm = sConn + dist[dst] + eConn;
  if (directKm < 0.5 && roadKm > directKm * 2.2) {
    roadKm = directKm * 1.25;
  }
  const eta = Math.max(1.5, (roadKm / 32.0) * 60.0);
  return {
    distance_km: Number(roadKm.toFixed(3)),
    eta_minutes: Number(eta.toFixed(1)),
    route: path,
  };
}

function nowIso() {
  return new Date().toISOString().replace(/\.\d{3}Z$/, 'Z');
}

function calcPriority(type, severity, createdEpoch) {
  const baseUrg = type === 'Medical' || type === 'Fire' ? Math.min(5, severity + 1) : severity;
  const elapsed = Math.max(0, Math.floor(Date.now() / 1000) - createdEpoch);
  const w = elapsed < 60 ? 1 : elapsed < 180 ? 2 : elapsed < 360 ? 3 : elapsed < 600 ? 4 : 5;
  return {
    urgency: baseUrg,
    waiting_score: w,
    priority_score: Number((severity * 0.5 + baseUrg * 0.3 + w * 0.2).toFixed(2)),
  };
}

function requiredResponderType(emType) {
  if (emType === 'Medical' || emType === 'Accident') return 'Ambulance';
  if (emType === 'Fire') return 'Fire';
  return 'Rescue';
}

function createInitialDb() {
  const nowEp = Math.floor(Date.now() / 1000);
  const iso = nowIso();
  return {
    nextIds: { user: 902, emergency: 1003, assignment: 1, history: 5, notification: 1, log: 2, message: 1, contact: 1 },
    users: [
      { user_id: 101, name: 'Aarav Sen', phone: '9000000101', role: 'citizen', pin: '1234', token: 'tok-citizen-101' },
      { user_id: 102, name: 'Meera Roy', phone: '9000000102', role: 'citizen', pin: '1234', token: 'tok-citizen-102' },
      { user_id: 201, name: 'Ambulance Alpha-1', phone: '9000000201', role: 'responder', pin: '1234', token: 'tok-resp-201' },
      { user_id: 202, name: 'Ambulance Bravo-2', phone: '9000000202', role: 'responder', pin: '1234', token: 'tok-resp-202' },
      { user_id: 203, name: 'Fire Engine F-10', phone: '9000000203', role: 'responder', pin: '1234', token: 'tok-resp-203' },
      { user_id: 204, name: 'Fire Engine F-12', phone: '9000000204', role: 'responder', pin: '1234', token: 'tok-resp-204' },
      { user_id: 205, name: 'Rescue Squad R-01', phone: '9000000205', role: 'responder', pin: '1234', token: 'tok-resp-205' },
      { user_id: 901, name: 'Command Admin', phone: '9000000999', role: 'admin', pin: '1234', token: 'tok-admin-901' },
    ],
    responders: [
      { responder_id: 1, user_id: 201, name: 'Ambulance Alpha-1', type: 'Ambulance', latitude: 22.5760, longitude: 88.3520, availability: 'Available', resources: [{ resource_id: 1, resource_type: 'ALS Defibrillator & Oxygen Kit', status: 'Available' }, { resource_id: 2, resource_type: 'Trauma Stretcher', status: 'Available' }] },
      { responder_id: 2, user_id: 202, name: 'Ambulance Bravo-2', type: 'Ambulance', latitude: 22.5535, longitude: 88.3510, availability: 'Available', resources: [{ resource_id: 3, resource_type: 'Paramedic Trauma Kit', status: 'Available' }] },
      { responder_id: 3, user_id: 203, name: 'Fire Engine F-10', type: 'Fire', latitude: 22.5675, longitude: 88.3785, availability: 'Available', resources: [{ resource_id: 4, resource_type: 'High-Pressure Water Tender', status: 'Available' }] },
      { responder_id: 4, user_id: 204, name: 'Fire Engine F-12', type: 'Fire', latitude: 22.5890, longitude: 88.3670, availability: 'Available', resources: [{ resource_id: 5, resource_type: 'Aerial Ladder & Foam Unit', status: 'Available' }] },
      { responder_id: 5, user_id: 205, name: 'Rescue Squad R-01', type: 'Rescue', latitude: 22.5610, longitude: 88.3660, availability: 'Available', resources: [{ resource_id: 6, resource_type: 'Hydraulic Extrication Cutter', status: 'Available' }] },
    ],
    emergencies: [
      { emergency_id: 1001, user_id: 101, type: 'Medical', severity: 5, urgency: 5, latitude: 22.5726, longitude: 88.3639, description: 'Cardiac distress near Esplanade Metro', priority_score: 4.4, status: 'Pending', created_at: iso, created_epoch: nowEp - 180, resolved_at: '', resolved_epoch: 0 },
      { emergency_id: 1002, user_id: 102, type: 'Fire', severity: 4, urgency: 5, latitude: 22.5812, longitude: 88.3710, description: 'Electrical transformer sparks near Sealdah', priority_score: 3.9, status: 'Pending', created_at: iso, created_epoch: nowEp - 90, resolved_at: '', resolved_epoch: 0 },
      { emergency_id: 1000, user_id: 102, type: 'Accident', severity: 3, urgency: 3, latitude: 22.5620, longitude: 88.3550, description: 'Minor two-wheeler collision near Park Street (Drill)', priority_score: 2.6, status: 'Resolved', created_at: iso, created_epoch: nowEp - 600, resolved_at: iso, resolved_epoch: nowEp - 240 },
    ],
    assignments: [],
    status_history: [
      { history_id: 1, emergency_id: 1001, status: 'Pending', updated_at: iso, note: 'SOS registered by citizen' },
      { history_id: 2, emergency_id: 1002, status: 'Pending', updated_at: iso, note: 'SOS registered by citizen' },
      { history_id: 3, emergency_id: 1000, status: 'Pending', updated_at: iso, note: 'SOS registered by citizen' },
      { history_id: 4, emergency_id: 1000, status: 'Resolved', updated_at: iso, note: 'Completed initial drill' },
    ],
    notifications: [],
    admin_logs: [{ log_id: 1, admin_id: 901, action: 'Initialized standalone browser demo database', timestamp: iso }],
    messages: [],
    contacts: [],
  };
}

function loadDb() {
  try {
    const raw = localStorage.getItem(STORAGE_KEY);
    if (raw) return JSON.parse(raw);
  } catch {}
  const init = createInitialDb();
  localStorage.setItem(STORAGE_KEY, JSON.stringify(init));
  return init;
}

function saveDb(db) {
  localStorage.setItem(STORAGE_KEY, JSON.stringify(db));
}

function authUser(db, token) {
  const u = db.users.find((x) => x.token === token);
  if (!u) throw new Error('Unauthorized: please sign in');
  return u;
}

function notify(db, userId, emergencyId, message) {
  db.notifications.unshift({
    notification_id: db.nextIds.notification++,
    user_id: userId,
    emergency_id: emergencyId,
    message,
    delivery_status: 'Delivered',
    created_at: nowIso(),
  });
}

function notifyAdmins(db, emergencyId, message) {
  for (const u of db.users.filter((x) => x.role === 'admin')) {
    notify(db, u.user_id, emergencyId, message);
  }
}

function enrichEmergency(db, e) {
  const user = db.users.find((u) => u.user_id === e.user_id);
  const asn = [...db.assignments]
    .reverse()
    .find((a) => a.emergency_id === e.emergency_id && a.status !== 'Declined');
  const resp = asn ? db.responders.find((r) => r.responder_id === asn.responder_id) : null;
  if (e.status === 'Pending') {
    const p = calcPriority(e.type, e.severity, e.created_epoch);
    e.urgency = p.urgency;
    e.priority_score = p.priority_score;
  }
  return {
    ...e,
    user_name: user?.name || 'Citizen',
    user_phone: user?.phone || '',
    assignment: asn
      ? {
          assignment_id: asn.assignment_id,
          responder_id: asn.responder_id,
          responder_name: resp?.name || 'Unit',
          distance_km: asn.distance_km,
          eta_minutes: asn.eta_minutes,
          status: asn.status,
          route: asn.route,
        }
      : null,
  };
}

function autoAssign(db, emergencyId, excludeResponderId = 0) {
  const em = db.emergencies.find((x) => x.emergency_id === emergencyId);
  if (!em) throw new Error('Emergency not found');
  const reqType = requiredResponderType(em.type);

  const candidates = db.responders.filter((r) => {
    if (r.availability !== 'Available' || r.responder_id === excludeResponderId) return false;
    const freeRes = r.resources.filter((res) => res.status === 'Available').length;
    if (freeRes === 0) return false;
    const declined = db.assignments.some(
      (a) => a.emergency_id === emergencyId && a.responder_id === r.responder_id && a.status === 'Declined'
    );
    return !declined;
  });
  if (candidates.length === 0) return null;

  let best = null;
  for (const r of candidates) {
    const typeMatch = r.type === reqType ? 1 : 0;
    const route = dijkstraRoute(r.latitude, r.longitude, em.latitude, em.longitude);
    if (
      !best ||
      typeMatch > best.typeMatch ||
      (typeMatch === best.typeMatch && route.distance_km < best.route.distance_km)
    ) {
      best = { r, typeMatch, route };
    }
  }

  return createAssignmentRecord(db, em, best.r, best.route);
}

function createAssignmentRecord(db, em, resp, route) {
  const asn = {
    assignment_id: db.nextIds.assignment++,
    emergency_id: em.emergency_id,
    responder_id: resp.responder_id,
    distance_km: route.distance_km,
    eta_minutes: route.eta_minutes,
    route: route.route,
    assigned_at: nowIso(),
    accepted_at: '',
    status: 'Pending',
  };
  db.assignments.push(asn);
  resp.availability = 'Busy';
  const freeRes = resp.resources.find((x) => x.status === 'Available');
  if (freeRes) freeRes.status = 'Allocated';
  em.status = 'Assigned';
  const note = `Assigned ${resp.name} (${resp.type}), road distance ${route.distance_km} km, ETA ${route.eta_minutes} min`;
  db.status_history.push({
    history_id: db.nextIds.history++,
    emergency_id: em.emergency_id,
    status: 'Assigned',
    updated_at: nowIso(),
    note,
  });
  notify(db, resp.user_id, em.emergency_id, `New Assignment #${asn.assignment_id}: ${em.type} SOS #${em.emergency_id}`);
  notify(db, em.user_id, em.emergency_id, `${resp.name} has been assigned to your SOS #${em.emergency_id}.`);
  notifyAdmins(db, em.emergency_id, note);
  return { ...asn, responder_name: resp.name };
}

export async function handleMockRequest(path, options = {}, token = '') {
  const method = (options.method || 'GET').toUpperCase();
  const body = options.body ? JSON.parse(options.body) : {};
  const [cleanPath, queryStr = ''] = path.split('?');
  const params = new URLSearchParams(queryStr);
  const db = loadDb();

  if (method === 'GET' && cleanPath === '/health') {
    return { ok: true, mode: 'demo', service: 'Emergency SOS Browser Demo' };
  }

  if (method === 'GET' && cleanPath === '/road-network') {
    return { nodes: ROAD_NODES, edges: ROAD_EDGES };
  }

  if (method === 'POST' && cleanPath === '/auth/login') {
    const u = db.users.find((x) => x.phone === body.phone && x.pin === (body.pin || '1234'));
    if (!u) throw new Error('Invalid phone or PIN');
    const resp = db.responders.find((r) => r.user_id === u.user_id);
    return { success: true, user: u, responder_id: resp?.responder_id || null };
  }

  if (method === 'POST' && cleanPath === '/auth/register') {
    if (db.users.some((x) => x.phone === body.phone)) {
      throw new Error('Phone number already registered');
    }
    const u = {
      user_id: db.nextIds.user++,
      name: body.name,
      phone: body.phone,
      role: 'citizen',
      pin: body.pin || '1234',
      token: `tok-citizen-${Date.now()}`,
    };
    db.users.push(u);
    saveDb(db);
    return { success: true, user: u };
  }

  const user = authUser(db, token);

  if (method === 'GET' && cleanPath === '/sos') {
    const mine = params.get('mine') === '1';
    const list = db.emergencies
      .filter((e) => !mine || e.user_id === user.user_id)
      .map((e) => enrichEmergency(db, e))
      .sort((a, b) => (a.status === 'Resolved') - (b.status === 'Resolved') || b.priority_score - a.priority_score);
    saveDb(db);
    return list;
  }

  if (method === 'POST' && cleanPath === '/sos') {
    const nowEp = Math.floor(Date.now() / 1000);
    const p = calcPriority(body.emergency_type, body.severity, nowEp);
    const em = {
      emergency_id: db.nextIds.emergency++,
      user_id: user.user_id,
      type: body.emergency_type,
      severity: Number(body.severity),
      urgency: p.urgency,
      latitude: Number(body.latitude),
      longitude: Number(body.longitude),
      description: body.description || '',
      priority_score: p.priority_score,
      status: 'Pending',
      created_at: nowIso(),
      created_epoch: nowEp,
      resolved_at: '',
      resolved_epoch: 0,
    };
    db.emergencies.push(em);
    db.status_history.push({
      history_id: db.nextIds.history++,
      emergency_id: em.emergency_id,
      status: 'Pending',
      updated_at: nowIso(),
      note: 'SOS request received and queued',
    });
    if (body.image_data) {
      db.messages.push({
        message_id: db.nextIds.message++,
        emergency_id: em.emergency_id,
        sender_id: user.user_id,
        sender_name: user.name,
        sender_role: user.role,
        message: 'Initial SOS photo attachment',
        image_data: body.image_data,
        created_at: nowIso(),
      });
    }
    notify(db, user.user_id, em.emergency_id, 'Your SOS alert has been registered and prioritized.');
    notifyAdmins(db, em.emergency_id, `New ${em.type} SOS #${em.emergency_id} registered.`);
    for (const ct of db.contacts.filter((c) => c.user_id === user.user_id)) {
      const cmsg = `Alerted Emergency Contact ${ct.name} (${ct.relation}, ${ct.phone}) about ${em.type} SOS #${em.emergency_id}.`;
      notify(db, user.user_id, em.emergency_id, cmsg);
      notifyAdmins(db, em.emergency_id, cmsg);
    }

    let asn = null;
    if (body.auto_assign !== false) {
      asn = autoAssign(db, em.emergency_id, 0);
    }
    saveDb(db);
    return { success: true, emergency_id: em.emergency_id, priority_score: em.priority_score, status: em.status, assignment: asn };
  }

  let m = cleanPath.match(/^\/sos\/(\d+)$/);
  if (m && method === 'GET') {
    const eid = Number(m[1]);
    const em = db.emergencies.find((x) => x.emergency_id === eid);
    if (!em) throw new Error('Emergency not found');
    const detail = enrichEmergency(db, em);
    detail.status_history = db.status_history.filter((h) => h.emergency_id === eid);
    return detail;
  }

  if (m && method === 'DELETE') {
    const eid = Number(m[1]);
    for (const a of db.assignments.filter((x) => x.emergency_id === eid && (x.status === 'Pending' || x.status === 'Accepted'))) {
      const resp = db.responders.find((r) => r.responder_id === a.responder_id);
      if (resp) {
        resp.availability = 'Available';
        resp.resources.forEach((res) => (res.status = 'Available'));
      }
    }
    db.emergencies = db.emergencies.filter((x) => x.emergency_id !== eid);
    db.assignments = db.assignments.filter((x) => x.emergency_id !== eid);
    db.status_history = db.status_history.filter((x) => x.emergency_id !== eid);
    db.messages = db.messages.filter((x) => x.emergency_id !== eid);
    db.notifications = db.notifications.filter((x) => x.emergency_id !== eid);
    db.admin_logs.unshift({ log_id: db.nextIds.log++, admin_id: user.user_id, action: `Deleted SOS #${eid}`, timestamp: nowIso() });
    saveDb(db);
    return { success: true };
  }

  m = cleanPath.match(/^\/sos\/(\d+)\/status$/);
  if (m && method === 'PATCH') {
    const eid = Number(m[1]);
    const em = db.emergencies.find((x) => x.emergency_id === eid);
    if (!em) throw new Error('Emergency not found');
    em.status = body.status;
    if (body.status === 'Resolved') {
      em.resolved_at = nowIso();
      em.resolved_epoch = Math.floor(Date.now() / 1000);
      for (const a of db.assignments.filter((x) => x.emergency_id === eid && (x.status === 'Pending' || x.status === 'Accepted'))) {
        a.status = 'Completed';
        const resp = db.responders.find((r) => r.responder_id === a.responder_id);
        if (resp) {
          resp.availability = 'Available';
          resp.resources.forEach((res) => (res.status = 'Available'));
        }
      }
    }
    db.status_history.push({
      history_id: db.nextIds.history++,
      emergency_id: eid,
      status: body.status,
      updated_at: nowIso(),
      note: body.note || `Updated to ${body.status}`,
    });
    notify(db, em.user_id, eid, `Emergency #${eid} is now '${body.status}'.`);
    saveDb(db);
    return enrichEmergency(db, em);
  }

  m = cleanPath.match(/^\/sos\/(\d+)\/messages$/);
  if (m && method === 'GET') {
    const eid = Number(m[1]);
    return db.messages.filter((x) => x.emergency_id === eid);
  }
  if (m && method === 'POST') {
    const eid = Number(m[1]);
    db.messages.push({
      message_id: db.nextIds.message++,
      emergency_id: eid,
      sender_id: user.user_id,
      sender_name: user.name,
      sender_role: user.role,
      message: body.message || '',
      image_data: body.image_data || '',
      created_at: nowIso(),
    });
    saveDb(db);
    return db.messages.filter((x) => x.emergency_id === eid);
  }

  if (method === 'GET' && cleanPath === '/responders') {
    return db.responders.map((r) => ({
      ...r,
      available_resources: r.resources.filter((x) => x.status === 'Available').length,
    }));
  }

  if (method === 'POST' && cleanPath === '/responders/location') {
    const resp = db.responders.find((r) => r.responder_id === body.responder_id || r.user_id === user.user_id);
    if (resp) {
      resp.latitude = Number(body.latitude);
      resp.longitude = Number(body.longitude);
      saveDb(db);
    }
    return { success: true };
  }

  if (method === 'GET' && cleanPath === '/assignments') {
    const myResp = db.responders.find((r) => r.user_id === user.user_id);
    return [...db.assignments]
      .reverse()
      .filter((a) => user.role !== 'responder' || a.responder_id === myResp?.responder_id)
      .map((a) => {
        const resp = db.responders.find((r) => r.responder_id === a.responder_id);
        const em = db.emergencies.find((e) => e.emergency_id === a.emergency_id);
        return { ...a, responder_name: resp?.name || '', responder_type: resp?.type || '', emergency: em || {} };
      });
  }

  if (method === 'POST' && cleanPath === '/assignments/auto') {
    let dispatched = 0;
    const pending = db.emergencies
      .filter((e) => e.status === 'Pending')
      .sort((a, b) => b.priority_score - a.priority_score);
    for (const em of pending) {
      if (autoAssign(db, em.emergency_id, 0)) dispatched++;
    }
    saveDb(db);
    return { success: true, dispatched_count: dispatched };
  }

  if (method === 'POST' && cleanPath === '/assignments') {
    let asn = null;
    if (body.responder_id) {
      const em = db.emergencies.find((e) => e.emergency_id === body.emergency_id);
      const resp = db.responders.find((r) => r.responder_id === body.responder_id);
      if (!em || !resp) throw new Error('Emergency or responder not found');
      const route = dijkstraRoute(resp.latitude, resp.longitude, em.latitude, em.longitude);
      asn = createAssignmentRecord(db, em, resp, route);
    } else {
      asn = autoAssign(db, body.emergency_id, 0);
      if (!asn) throw new Error('No available responders');
    }
    saveDb(db);
    return { success: true, assignment: asn };
  }

  m = cleanPath.match(/^\/assignments\/(\d+)$/);
  if (m && method === 'PATCH') {
    const aid = Number(m[1]);
    const asn = db.assignments.find((a) => a.assignment_id === aid);
    if (!asn) throw new Error('Assignment not found');
    const em = db.emergencies.find((e) => e.emergency_id === asn.emergency_id);
    const resp = db.responders.find((r) => r.responder_id === asn.responder_id);
    if (body.action === 'accept') {
      asn.status = 'Accepted';
      asn.accepted_at = nowIso();
      if (em) em.status = 'Accepted';
      db.status_history.push({ history_id: db.nextIds.history++, emergency_id: asn.emergency_id, status: 'Accepted', updated_at: nowIso(), note: `${resp?.name} accepted` });
    } else if (body.action === 'decline') {
      asn.status = 'Declined';
      if (resp) {
        resp.availability = 'Available';
        resp.resources.forEach((x) => (x.status = 'Available'));
      }
      if (em) em.status = 'Pending';
      autoAssign(db, asn.emergency_id, asn.responder_id);
    }
    saveDb(db);
    return { success: true, assignment_id: aid, emergency_id: asn.emergency_id, status: asn.status };
  }

  if (method === 'GET' && cleanPath === '/admin/dashboard') {
    const total = db.emergencies.length;
    const resolved = db.emergencies.filter((e) => e.status === 'Resolved').length;
    const pendingList = db.emergencies.filter((e) => e.status === 'Pending');
    const active = total - resolved - pendingList.length;
    const busyResp = db.responders.filter((r) => r.availability === 'Busy').length;
    const catMap = {};
    for (const e of db.emergencies) catMap[e.type] = (catMap[e.type] || 0) + 1;
    const categories = Object.entries(catMap).map(([category, count]) => ({ category, count }));
    const pq = pendingList
      .map((e) => ({ ...e, ...calcPriority(e.type, e.severity, e.created_epoch) }))
      .sort((a, b) => b.priority_score - a.priority_score);
    return {
      metrics: {
        total_emergencies: total,
        resolved_emergencies: resolved,
        pending_emergencies: pendingList.length,
        active_emergencies: active,
        avg_response_time_min: 6.0,
        total_responders: db.responders.length,
        busy_responders: busyResp,
        responder_utilization_pct: Number(((busyResp / db.responders.length) * 100).toFixed(1)),
        fifo_queue_depth: 0,
      },
      categories,
      priority_queue: pq,
      admin_logs: db.admin_logs,
    };
  }

  if (method === 'GET' && cleanPath === '/admin/reports') {
    const fmt = params.get('format') || 'json';
    if (fmt === 'csv') {
      const header = 'emergency_id,type,severity,urgency,priority_score,status,latitude,longitude,created_at,resolved_at';
      const rows = db.emergencies.map((e) =>
        `${e.emergency_id},${e.type},${e.severity},${e.urgency},${e.priority_score},${e.status},${e.latitude},${e.longitude},${e.created_at},${e.resolved_at}`
      );
      return [header, ...rows].join('\n');
    }
    return { period: params.get('period') || 'all', generated_at: nowIso(), records: db.emergencies };
  }

  if (method === 'GET' && cleanPath === '/notifications') {
    return db.notifications.filter((n) => user.role === 'admin' || n.user_id === user.user_id).slice(0, 30);
  }

  if (method === 'GET' && cleanPath === '/contacts') {
    return db.contacts.filter((c) => c.user_id === user.user_id);
  }

  if (method === 'POST' && cleanPath === '/contacts') {
    db.contacts.unshift({
      contact_id: db.nextIds.contact++,
      user_id: user.user_id,
      name: body.name,
      phone: body.phone,
      relation: body.relation || 'Family',
      created_at: nowIso(),
    });
    saveDb(db);
    return db.contacts.filter((c) => c.user_id === user.user_id);
  }

  m = cleanPath.match(/^\/contacts\/(\d+)$/);
  if (m && method === 'DELETE') {
    const cid = Number(m[1]);
    db.contacts = db.contacts.filter((c) => !(c.contact_id === cid && c.user_id === user.user_id));
    saveDb(db);
    return db.contacts.filter((c) => c.user_id === user.user_id);
  }

  throw new Error(`Endpoint not found: ${cleanPath}`);
}
