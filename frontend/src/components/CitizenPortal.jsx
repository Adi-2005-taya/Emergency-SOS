import React, { useState, useEffect, useCallback } from 'react';
import { AlertTriangle, MapPin, Navigation, Bell, Clock, CheckCircle2, ImagePlus, X, Users, Trash2, UserPlus } from 'lucide-react';
import { api } from '../api';
import OsmMap from './OsmMap';
import IncidentChat, { compressImageFile } from './IncidentChat';

const LIFECYCLE = ['Pending', 'Assigned', 'Accepted', 'En Route', 'On Scene', 'Resolved'];

const LANDMARKS = [
  { label: 'Esplanade (22.5726, 88.3639)', lat: 22.5726, lon: 88.3639 },
  { label: 'Park Street (22.5535, 88.3532)', lat: 22.5535, lon: 88.3532 },
  { label: 'Sealdah Station (22.5648, 88.3712)', lat: 22.5648, lon: 88.3712 },
  { label: 'Howrah Bridge East (22.5835, 88.3478)', lat: 22.5835, lon: 88.3478 },
  { label: 'Ballygunge Phari (22.5290, 88.3655)', lat: 22.5290, lon: 88.3655 },
];

export default function CitizenPortal({ session, roadNetwork }) {
  const [emergencyType, setEmergencyType] = useState('Medical');
  const [severity, setSeverity] = useState(5);
  const [description, setDescription] = useState('Immediate emergency assistance needed');
  const [sosPhoto, setSosPhoto] = useState('');
  const [lat, setLat] = useState(22.5726);
  const [lon, setLon] = useState(88.3639);
  const [autoAssign, setAutoAssign] = useState(true);

  const [myEmergencies, setMyEmergencies] = useState([]);
  const [selectedDetail, setSelectedDetail] = useState(null);
  const [responders, setResponders] = useState([]);
  const [notifications, setNotifications] = useState([]);
  const [contacts, setContacts] = useState([]);
  const [contactName, setContactName] = useState('');
  const [contactPhone, setContactPhone] = useState('');
  const [contactRel, setContactRel] = useState('Family');
  const [gpsStatus, setGpsStatus] = useState('Click map or use browser GPS');
  const [submitting, setSubmitting] = useState(false);
  const [banner, setBanner] = useState(null);

  const loadData = useCallback(async () => {
    try {
      const [ems, resps, notifs, ctList] = await Promise.all([
        api.listSos(session.token, 'mine=1'),
        api.listResponders(session.token),
        api.getNotifications(session.token),
        api.listContacts(session.token),
      ]);
      setMyEmergencies(ems);
      setResponders(resps);
      setNotifications(notifs);
      setContacts(ctList);
      if (ems.length > 0) {
        const targetId = selectedDetail?.emergency_id || ems[0].emergency_id;
        const found = ems.find((e) => e.emergency_id === targetId) || ems[0];
        const detail = await api.getSosDetail(session.token, found.emergency_id);
        setSelectedDetail(detail);
      }
    } catch (err) {
      setBanner({ type: 'error', text: err.message });
    }
  }, [session.token, selectedDetail?.emergency_id]);

  useEffect(() => {
    loadData();
    const timer = setInterval(loadData, 4000);
    return () => clearInterval(timer);
  }, [loadData]);

  const captureBrowserGps = () => {
    if (!navigator.geolocation) {
      setGpsStatus('Browser geolocation unavailable; pick a point on the map.');
      return;
    }
    setGpsStatus('Requesting GPS fix...');
    navigator.geolocation.getCurrentPosition(
      (pos) => {
        setLat(Number(pos.coords.latitude.toFixed(6)));
        setLon(Number(pos.coords.longitude.toFixed(6)));
        setGpsStatus(`GPS locked (±${Math.round(pos.coords.accuracy)}m)`);
      },
      () => {
        setGpsStatus('GPS permission denied or unavailable — click map to set coordinates.');
      },
      { enableHighAccuracy: true, timeout: 6000 }
    );
  };

  const handleSubmitSos = async (e) => {
    e.preventDefault();
    setSubmitting(true);
    setBanner(null);
    try {
      const res = await api.submitSos(session.token, {
        emergency_type: emergencyType,
        severity: Number(severity),
        latitude: Number(lat),
        longitude: Number(lon),
        description,
        image_data: sosPhoto,
        auto_assign: autoAssign,
      });
      setSosPhoto('');
      setBanner({
        type: 'success',
        text: `SOS #${res.emergency_id} registered (Priority ${res.priority_score}) — Status: ${res.status}${
          res.assignment ? ` (${res.assignment.responder_name}, ETA ${res.assignment.eta_minutes} min)` : ''
        }`,
      });
      const detail = await api.getSosDetail(session.token, res.emergency_id);
      setSelectedDetail(detail);
      await loadData();
    } catch (err) {
      setBanner({ type: 'error', text: err.message });
    } finally {
      setSubmitting(false);
    }
  };

  const activeStepIdx = selectedDetail ? LIFECYCLE.indexOf(selectedDetail.status) : -1;

  return (
    <div>
      {banner && (
        <div className={`alert-banner ${banner.type === 'error' ? 'alert-error' : 'alert-success'}`}>
          <span>{banner.text}</span>
          <button className="btn btn-sm" onClick={() => setBanner(null)}>Dismiss</button>
        </div>
      )}

      <div className="grid-2">
        {/* Left: SOS Submission + GPS Location */}
        <div style={{ display: 'flex', flexDirection: 'column', gap: 18 }}>
          <form className="card" onSubmit={handleSubmitSos}>
            <div className="card-header">
              <h2 className="card-title">
                <AlertTriangle size={18} color="#ef4444" />
                One-Click SOS Emergency Reporting
              </h2>
              <span className="pill citizen">Citizen: {session.user.name}</span>
            </div>

            <div className="grid-2" style={{ gap: 12 }}>
              <div className="field">
                <label>Emergency Type</label>
                <select
                  className="select"
                  value={emergencyType}
                  onChange={(e) => setEmergencyType(e.target.value)}
                >
                  <option value="Medical">Medical (Ambulance)</option>
                  <option value="Fire">Fire (Fire Engine)</option>
                  <option value="Accident">Accident (Ambulance / Trauma)</option>
                  <option value="Rescue">Rescue (Rescue Squad)</option>
                  <option value="Disaster">Disaster (Rescue Squad)</option>
                </select>
              </div>

              <div className="field">
                <label>Severity Level: {severity} / 5</label>
                <input
                  type="range"
                  min="1"
                  max="5"
                  value={severity}
                  onChange={(e) => setSeverity(Number(e.target.value))}
                  style={{ width: '100%', marginTop: 8 }}
                />
              </div>
            </div>

            <div className="field">
              <label>GPS Coordinates (Click map or capture browser GPS)</label>
              <div style={{ display: 'flex', gap: 8, marginBottom: 8, flexWrap: 'wrap' }}>
                <button type="button" className="btn btn-primary btn-sm" onClick={captureBrowserGps}>
                  <Navigation size={14} /> Use Device GPS
                </button>
                <select
                  className="select"
                  style={{ flex: 1, minWidth: 180 }}
                  value=""
                  onChange={(e) => {
                    const lm = LANDMARKS[Number(e.target.value)];
                    if (lm) {
                      setLat(lm.lat);
                      setLon(lm.lon);
                      setGpsStatus(`Pin moved to ${lm.label}`);
                    }
                  }}
                >
                  <option value="">Jump to sample landmark...</option>
                  {LANDMARKS.map((lm, idx) => (
                    <option key={lm.label} value={idx}>{lm.label}</option>
                  ))}
                </select>
              </div>
              <div style={{ display: 'grid', gridTemplateColumns: '1fr 1fr', gap: 8 }}>
                <input
                  className="input"
                  type="number"
                  step="0.000001"
                  value={lat}
                  onChange={(e) => setLat(Number(e.target.value))}
                  placeholder="Latitude"
                />
                <input
                  className="input"
                  type="number"
                  step="0.000001"
                  value={lon}
                  onChange={(e) => setLon(Number(e.target.value))}
                  placeholder="Longitude"
                />
              </div>
              <small style={{ color: 'var(--muted)' }}>{gpsStatus}</small>
            </div>

            <div className="field">
              <label>Emergency Details</label>
              <textarea
                className="textarea"
                rows={2}
                value={description}
                onChange={(e) => setDescription(e.target.value)}
                placeholder="Describe injuries, hazards, floor/landmark..."
              />
            </div>

            <div className="field">
              <label>Attach Scene Photo (Optional)</label>
              <div style={{ display: 'flex', alignItems: 'center', gap: 8, flexWrap: 'wrap' }}>
                <input
                  id="sos-photo-input"
                  type="file"
                  accept="image/*"
                  style={{ display: 'none' }}
                  onChange={async (e) => {
                    const f = e.target.files?.[0];
                    if (f) {
                      try {
                        setSosPhoto(await compressImageFile(f));
                      } catch (err) {
                        setBanner({ type: 'error', text: err.message });
                      }
                    }
                  }}
                />
                <label htmlFor="sos-photo-input" className="btn btn-sm" style={{ cursor: 'pointer', margin: 0 }}>
                  <ImagePlus size={14} /> {sosPhoto ? 'Change Photo' : 'Add Scene Photo'}
                </label>
                {sosPhoto && (
                  <>
                    <img
                      src={sosPhoto}
                      alt="SOS preview"
                      style={{ width: 42, height: 42, objectFit: 'cover', borderRadius: 6, border: '1px solid var(--border)' }}
                    />
                    <button type="button" className="btn btn-sm" onClick={() => setSosPhoto('')}>
                      <X size={13} /> Remove
                    </button>
                  </>
                )}
              </div>
            </div>

            <label style={{ display: 'flex', alignItems: 'center', gap: 8, fontSize: '0.84rem', color: 'var(--muted)', marginBottom: 14 }}>
              <input
                type="checkbox"
                checked={autoAssign}
                onChange={(e) => setAutoAssign(e.target.checked)}
              />
              Automatically run Priority Queue + Greedy + Dijkstra responder dispatch immediately
            </label>

            <button type="submit" className="sos-trigger-btn" disabled={submitting}>
              <AlertTriangle size={22} />
              {submitting ? 'DISPATCHING SOS...' : 'SEND SOS ALERT NOW'}
            </button>
          </form>

          {/* Emergency Tracking Component */}
          <div className="card">
            <div className="card-header">
              <h2 className="card-title">
                <Clock size={18} color="#3b82f6" />
                Emergency Tracking &amp; Status History
              </h2>
              {selectedDetail && (
                <span className={`status-badge st-${selectedDetail.status.replace(' ', '-')}`}>
                  {selectedDetail.status}
                </span>
              )}
            </div>

            {selectedDetail ? (
              <div>
                <div style={{ fontSize: '0.9rem', marginBottom: 8 }}>
                  <strong>SOS #{selectedDetail.emergency_id}</strong> — {selectedDetail.type} (Severity{' '}
                  {selectedDetail.severity}/5, Priority Score <strong>{selectedDetail.priority_score}</strong>)
                </div>

                <div className="stepper">
                  {LIFECYCLE.map((st, idx) => (
                    <span
                      key={st}
                      className={`step-chip ${
                        idx < activeStepIdx ? 'done' : idx === activeStepIdx ? 'active' : ''
                      }`}
                    >
                      {st}
                    </span>
                  ))}
                </div>

                {selectedDetail.assignment ? (
                  <div style={{ padding: 12, borderRadius: 10, background: '#0f172a', border: '1px solid var(--border)', marginBottom: 10 }}>
                    <div style={{ fontWeight: 700, color: '#67e8f9' }}>
                      Assigned Unit: {selectedDetail.assignment.responder_name}
                    </div>
                    <div style={{ fontSize: '0.84rem', color: 'var(--muted)' }}>
                      Road Distance (Dijkstra): <strong>{selectedDetail.assignment.distance_km} km</strong> &bull;
                      ETA: <strong>{selectedDetail.assignment.eta_minutes} min</strong> &bull;
                      Unit Status: <strong>{selectedDetail.assignment.status}</strong>
                    </div>
                  </div>
                ) : (
                  <div style={{ fontSize: '0.84rem', color: 'var(--muted)', marginBottom: 10 }}>
                    Awaiting responder allocation from Priority Queue...
                  </div>
                )}

                <div className="list-scroll" style={{ maxHeight: 160 }}>
                  {(selectedDetail.status_history || []).map((h) => (
                    <div key={h.history_id} style={{ fontSize: '0.82rem', display: 'flex', gap: 8 }}>
                      <CheckCircle2 size={14} color="#10b981" style={{ marginTop: 3, flexShrink: 0 }} />
                      <div>
                        <strong>{h.status}</strong> — {h.note}{' '}
                        <span style={{ color: 'var(--muted)' }}>({h.updated_at})</span>
                      </div>
                    </div>
                  ))}
                </div>

                <IncidentChat session={session} emergencyId={selectedDetail.emergency_id} />
              </div>
            ) : (
              <div style={{ color: 'var(--muted)', fontSize: '0.88rem' }}>
                No SOS requests submitted yet. Click &ldquo;SEND SOS ALERT NOW&rdquo; to submit one.
              </div>
            )}
          </div>
        </div>

        {/* Right: Map + My Incidents + Notifications */}
        <div style={{ display: 'flex', flexDirection: 'column', gap: 18 }}>
          <div className="card">
            <div className="card-header">
              <h2 className="card-title">
                <MapPin size={18} color="#22d3ee" />
                Live OpenStreetMap &amp; Responder Tracking
              </h2>
              <small style={{ color: 'var(--muted)' }}>Click map to move your GPS pin</small>
            </div>
            <OsmMap
              emergencies={myEmergencies}
              responders={responders}
              roadNetwork={roadNetwork}
              selectedPin={{ lat, lon }}
              onMapClick={(newLat, newLon) => {
                setLat(newLat);
                setLon(newLon);
                setGpsStatus(`Map pin selected: ${newLat}, ${newLon}`);
              }}
              height="380px"
            />
          </div>

          <div className="card">
            <div className="card-header">
              <h2 className="card-title">My SOS History ({myEmergencies.length})</h2>
            </div>
            <div className="table-wrap">
              <table>
                <thead>
                  <tr>
                    <th>ID</th>
                    <th>Type</th>
                    <th>Priority</th>
                    <th>Status</th>
                    <th>Responder</th>
                  </tr>
                </thead>
                <tbody>
                  {myEmergencies.map((em) => (
                    <tr
                      key={em.emergency_id}
                      onClick={async () => {
                        const d = await api.getSosDetail(session.token, em.emergency_id);
                        setSelectedDetail(d);
                      }}
                      style={{
                        cursor: 'pointer',
                        background:
                          selectedDetail?.emergency_id === em.emergency_id
                            ? 'rgba(59,130,246,0.12)'
                            : 'transparent',
                      }}
                    >
                      <td>#{em.emergency_id}</td>
                      <td>{em.type} (S{em.severity})</td>
                      <td>{em.priority_score}</td>
                      <td>
                        <span className={`status-badge st-${em.status.replace(' ', '-')}`}>
                          {em.status}
                        </span>
                      </td>
                      <td>{em.assignment ? em.assignment.responder_name : 'Queued'}</td>
                    </tr>
                  ))}
                </tbody>
              </table>
            </div>
          </div>

          <div className="card">
            <div className="card-header">
              <h2 className="card-title">
                <Bell size={16} color="#f59e0b" />
                Notifications
              </h2>
            </div>
            <div className="list-scroll" style={{ maxHeight: 150 }}>
              {notifications.length === 0 ? (
                <div style={{ color: 'var(--muted)', fontSize: '0.85rem' }}>No alerts yet.</div>
              ) : (
                notifications.slice(0, 8).map((n) => (
                  <div key={n.notification_id} style={{ fontSize: '0.83rem', borderBottom: '1px solid var(--border)', paddingBottom: 6 }}>
                    <div>{n.message}</div>
                    <small style={{ color: 'var(--muted)' }}>{n.created_at}</small>
                  </div>
                ))
              )}
            </div>
          </div>

          <div className="card">
            <div className="card-header">
              <h2 className="card-title">
                <Users size={16} color="#10b981" />
                Emergency Contacts ({contacts.length})
              </h2>
              <small style={{ color: 'var(--muted)' }}>Auto-alerted on SOS</small>
            </div>

            <form
              onSubmit={async (e) => {
                e.preventDefault();
                if (!contactName.trim() || !contactPhone.trim()) return;
                try {
                  const updated = await api.addContact(session.token, {
                    name: contactName.trim(),
                    phone: contactPhone.trim(),
                    relation: contactRel,
                  });
                  setContacts(updated);
                  setContactName('');
                  setContactPhone('');
                  setBanner({ type: 'success', text: 'Emergency contact saved.' });
                } catch (err) {
                  setBanner({ type: 'error', text: err.message });
                }
              }}
              style={{ display: 'flex', gap: 6, flexWrap: 'wrap', marginBottom: 10 }}
            >
              <input
                className="input"
                style={{ flex: 1, minWidth: 120, padding: '6px 10px', fontSize: '0.82rem' }}
                placeholder="Contact name"
                value={contactName}
                onChange={(e) => setContactName(e.target.value)}
                required
              />
              <input
                className="input"
                style={{ flex: 1, minWidth: 110, padding: '6px 10px', fontSize: '0.82rem' }}
                placeholder="Phone"
                value={contactPhone}
                onChange={(e) => setContactPhone(e.target.value)}
                required
              />
              <select
                className="select"
                style={{ width: 98, padding: '6px 8px', fontSize: '0.82rem' }}
                value={contactRel}
                onChange={(e) => setContactRel(e.target.value)}
              >
                <option value="Family">Family</option>
                <option value="Spouse">Spouse</option>
                <option value="Friend">Friend</option>
                <option value="Doctor">Doctor</option>
              </select>
              <button type="submit" className="btn btn-success btn-sm">
                <UserPlus size={13} /> Add
              </button>
            </form>

            {contacts.length === 0 ? (
              <div style={{ color: 'var(--muted)', fontSize: '0.83rem' }}>
                No emergency contacts added yet.
              </div>
            ) : (
              <div style={{ display: 'flex', flexDirection: 'column', gap: 6 }}>
                {contacts.map((c) => (
                  <div
                    key={c.contact_id}
                    style={{
                      display: 'flex',
                      alignItems: 'center',
                      justifyContent: 'space-between',
                      padding: '6px 10px',
                      borderRadius: 8,
                      background: '#0f172a',
                      border: '1px solid var(--border)',
                      fontSize: '0.83rem',
                    }}
                  >
                    <div>
                      <strong>{c.name}</strong> ({c.relation}) &bull; {c.phone}
                    </div>
                    <button
                      type="button"
                      className="btn btn-sm"
                      onClick={async () => {
                        const updated = await api.deleteContact(session.token, c.contact_id);
                        setContacts(updated);
                      }}
                    >
                      <Trash2 size={13} />
                    </button>
                  </div>
                ))}
              </div>
            )}
          </div>
        </div>
      </div>
    </div>
  );
}
