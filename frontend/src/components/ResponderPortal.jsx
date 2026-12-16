import React, { useState, useEffect, useCallback } from 'react';
import { Truck, Check, X, Navigation, MapPin, ShieldCheck } from 'lucide-react';
import { api } from '../api';
import OsmMap from './OsmMap';
import IncidentChat from './IncidentChat';

export default function ResponderPortal({ session, roadNetwork }) {
  const [assignments, setAssignments] = useState([]);
  const [responders, setResponders] = useState([]);
  const [emergencies, setEmergencies] = useState([]);
  const [banner, setBanner] = useState(null);
  const [loadingAction, setLoadingAction] = useState(false);

  const myResponder = responders.find((r) => r.user_id === session.user.user_id) || null;

  const loadData = useCallback(async () => {
    try {
      const [asns, resps, ems] = await Promise.all([
        api.listAssignments(session.token),
        api.listResponders(session.token),
        api.listSos(session.token),
      ]);
      setAssignments(asns);
      setResponders(resps);
      setEmergencies(ems);
    } catch (err) {
      setBanner({ type: 'error', text: err.message });
    }
  }, [session.token]);

  useEffect(() => {
    loadData();
    const timer = setInterval(loadData, 4000);
    return () => clearInterval(timer);
  }, [loadData]);

  const handleAssignmentAction = async (assignmentId, action) => {
    setLoadingAction(true);
    setBanner(null);
    try {
      const res = await api.actOnAssignment(session.token, assignmentId, action);
      setBanner({
        type: 'success',
        text:
          action === 'accept'
            ? `Assignment #${assignmentId} accepted! Proceed En Route.`
            : `Assignment #${assignmentId} declined — automatic reassignment triggered (${res.status}).`,
      });
      await loadData();
    } catch (err) {
      setBanner({ type: 'error', text: err.message });
    } finally {
      setLoadingAction(false);
    }
  };

  const handleStatusUpdate = async (emergencyId, newStatus) => {
    setLoadingAction(true);
    setBanner(null);
    try {
      await api.updateSosStatus(
        session.token,
        emergencyId,
        newStatus,
        `Updated by ${session.user.name}`
      );
      setBanner({ type: 'success', text: `SOS #${emergencyId} updated to '${newStatus}'.` });
      await loadData();
    } catch (err) {
      setBanner({ type: 'error', text: err.message });
    } finally {
      setLoadingAction(false);
    }
  };

  const handleLocationUpdate = async (lat, lon) => {
    if (!myResponder) return;
    try {
      await api.updateResponderLocation(session.token, {
        responder_id: myResponder.responder_id,
        latitude: lat,
        longitude: lon,
      });
      setBanner({ type: 'success', text: `Unit GPS updated to (${lat}, ${lon}).` });
      await loadData();
    } catch (err) {
      setBanner({ type: 'error', text: err.message });
    }
  };

  const activeAssignments = assignments.filter(
    (a) => a.status !== 'Declined' && a.emergency?.status !== 'Resolved'
  );

  const visibleEmergencies = emergencies.filter((e) =>
    activeAssignments.some((a) => a.emergency_id === e.emergency_id)
  );

  return (
    <div>
      {banner && (
        <div className={`alert-banner ${banner.type === 'error' ? 'alert-error' : 'alert-success'}`}>
          <span>{banner.text}</span>
          <button className="btn btn-sm" onClick={() => setBanner(null)}>Dismiss</button>
        </div>
      )}

      <div className="grid-2">
        {/* Left: Unit status & Assignments */}
        <div style={{ display: 'flex', flexDirection: 'column', gap: 18 }}>
          <div className="card">
            <div className="card-header">
              <h2 className="card-title">
                <Truck size={18} color="#f59e0b" />
                Responder Unit Console
              </h2>
              {myResponder && (
                <span className={`status-badge st-${myResponder.availability}`}>
                  {myResponder.availability}
                </span>
              )}
            </div>

            {myResponder ? (
              <div>
                <div style={{ display: 'flex', justifyContent: 'space-between', flexWrap: 'wrap', gap: 10, marginBottom: 12 }}>
                  <div>
                    <div style={{ fontWeight: 700, fontSize: '1.05rem' }}>{myResponder.name}</div>
                    <div style={{ fontSize: '0.84rem', color: 'var(--muted)' }}>
                      Unit #{myResponder.responder_id} &bull; Specialty: {myResponder.type} &bull; GPS:{' '}
                      {myResponder.latitude}, {myResponder.longitude}
                    </div>
                  </div>
                  <button
                    className="btn btn-primary btn-sm"
                    onClick={() => {
                      if (!navigator.geolocation) return;
                      navigator.geolocation.getCurrentPosition((pos) => {
                        handleLocationUpdate(
                          Number(pos.coords.latitude.toFixed(6)),
                          Number(pos.coords.longitude.toFixed(6))
                        );
                      });
                    }}
                  >
                    <Navigation size={14} /> Sync Device GPS
                  </button>
                </div>

                <div style={{ fontSize: '0.82rem', color: 'var(--muted)', marginBottom: 6 }}>
                  <ShieldCheck size={14} style={{ verticalAlign: 'middle' }} /> Assigned Equipment / Resources:
                </div>
                <div style={{ display: 'flex', gap: 8, flexWrap: 'wrap' }}>
                  {(myResponder.resources || []).map((res) => (
                    <span key={res.resource_id} className="pill">
                      {res.resource_type}: <strong>{res.status}</strong>
                    </span>
                  ))}
                </div>
              </div>
            ) : (
              <div style={{ color: 'var(--muted)' }}>Loading responder profile...</div>
            )}
          </div>

          <div className="card">
            <div className="card-header">
              <h2 className="card-title">Active &amp; Pending Dispatches ({activeAssignments.length})</h2>
            </div>

            {activeAssignments.length === 0 ? (
              <div style={{ color: 'var(--muted)', fontSize: '0.9rem' }}>
                No active emergency dispatches assigned to your unit right now.
              </div>
            ) : (
              <div style={{ display: 'flex', flexDirection: 'column', gap: 14 }}>
                {activeAssignments.map((a) => {
                  const emStatus = a.emergency?.status || 'Assigned';
                  return (
                    <div
                      key={a.assignment_id}
                      style={{
                        padding: 14,
                        borderRadius: 12,
                        background: '#0f172a',
                        border: '1px solid var(--border)',
                      }}
                    >
                      <div style={{ display: 'flex', justifyContent: 'space-between', alignItems: 'center', marginBottom: 8 }}>
                        <div>
                          <strong>SOS #{a.emergency_id}</strong> &bull; {a.emergency?.type} (Severity{' '}
                          {a.emergency?.severity}/5)
                        </div>
                        <span className={`status-badge st-${emStatus.replace(' ', '-')}`}>
                          {emStatus}
                        </span>
                      </div>

                      <div style={{ fontSize: '0.85rem', color: 'var(--muted)', marginBottom: 8 }}>
                        {a.emergency?.description}
                      </div>
                      <div style={{ fontSize: '0.83rem', color: '#67e8f9', marginBottom: 12 }}>
                        Dijkstra Road Distance: <strong>{a.distance_km} km</strong> &bull; ETA:{' '}
                        <strong>{a.eta_minutes} min</strong> &bull; Priority Score:{' '}
                        <strong>{a.emergency?.priority_score}</strong>
                      </div>

                      <div style={{ display: 'flex', gap: 8, flexWrap: 'wrap' }}>
                        {a.status === 'Pending' && (
                          <>
                            <button
                              className="btn btn-success btn-sm"
                              disabled={loadingAction}
                              onClick={() => handleAssignmentAction(a.assignment_id, 'accept')}
                            >
                              <Check size={14} /> Accept Dispatch
                            </button>
                            <button
                              className="btn btn-danger btn-sm"
                              disabled={loadingAction}
                              onClick={() => handleAssignmentAction(a.assignment_id, 'decline')}
                            >
                              <X size={14} /> Decline (Auto-Reassign)
                            </button>
                          </>
                        )}

                        {a.status === 'Accepted' && emStatus === 'Accepted' && (
                          <button
                            className="btn btn-primary btn-sm"
                            disabled={loadingAction}
                            onClick={() => handleStatusUpdate(a.emergency_id, 'En Route')}
                          >
                            Mark En Route
                          </button>
                        )}
                        {(emStatus === 'Accepted' || emStatus === 'En Route') && (
                          <button
                            className="btn btn-warning btn-sm"
                            disabled={loadingAction}
                            onClick={() => handleStatusUpdate(a.emergency_id, 'On Scene')}
                          >
                            Mark On Scene
                          </button>
                        )}
                        {emStatus !== 'Resolved' && a.status === 'Accepted' && (
                          <button
                            className="btn btn-success btn-sm"
                            disabled={loadingAction}
                            onClick={() => handleStatusUpdate(a.emergency_id, 'Resolved')}
                          >
                            Mark Resolved
                          </button>
                        )}
                      </div>

                      <IncidentChat session={session} emergencyId={a.emergency_id} />
                    </div>
                  );
                })}
              </div>
            )}
          </div>
        </div>

        {/* Right: Map & Recent History */}
        <div style={{ display: 'flex', flexDirection: 'column', gap: 18 }}>
          <div className="card">
            <div className="card-header">
              <h2 className="card-title">
                <MapPin size={18} color="#22d3ee" />
                Navigation Map (Dijkstra Shortest Path)
              </h2>
              <small style={{ color: 'var(--muted)' }}>Click map to simulate moving your unit GPS</small>
            </div>
            <OsmMap
              emergencies={visibleEmergencies.length ? visibleEmergencies : emergencies}
              responders={responders}
              roadNetwork={roadNetwork}
              onMapClick={handleLocationUpdate}
              height="420px"
            />
          </div>

          <div className="card">
            <div className="card-header">
              <h2 className="card-title">Assignment History</h2>
            </div>
            <div className="table-wrap">
              <table>
                <thead>
                  <tr>
                    <th>Assign #</th>
                    <th>SOS #</th>
                    <th>Type</th>
                    <th>Dist / ETA</th>
                    <th>Assignment</th>
                    <th>Incident</th>
                  </tr>
                </thead>
                <tbody>
                  {assignments.map((a) => (
                    <tr key={a.assignment_id}>
                      <td>#{a.assignment_id}</td>
                      <td>#{a.emergency_id}</td>
                      <td>{a.emergency?.type}</td>
                      <td>{a.distance_km} km / {a.eta_minutes}m</td>
                      <td>{a.status}</td>
                      <td>{a.emergency?.status}</td>
                    </tr>
                  ))}
                </tbody>
              </table>
            </div>
          </div>
        </div>
      </div>
    </div>
  );
}
