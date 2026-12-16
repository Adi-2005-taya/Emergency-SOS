import React, { useState, useEffect, useCallback } from 'react';
import {
  Activity,
  Zap,
  MapPin,
  Download,
  BarChart3,
  Shield,
  Users,
  FileText,
  MessageSquare,
  Printer,
  Trash2,
} from 'lucide-react';
import { api } from '../api';
import OsmMap from './OsmMap';
import IncidentChat from './IncidentChat';
import IncidentReportModal from './IncidentReportModal';

export default function AdminDashboard({ session, roadNetwork }) {
  const [dashboard, setDashboard] = useState(null);
  const [emergencies, setEmergencies] = useState([]);
  const [responders, setResponders] = useState([]);
  const [notifications, setNotifications] = useState([]);
  const [showRoadGraph, setShowRoadGraph] = useState(true);
  const [period, setPeriod] = useState('all');
  const [manualRespBySos, setManualRespBySos] = useState({});
  const [chatSosId, setChatSosId] = useState(null);
  const [reportSosId, setReportSosId] = useState(null);
  const [banner, setBanner] = useState(null);
  const [busy, setBusy] = useState(false);

  const loadAll = useCallback(async () => {
    try {
      const [dash, ems, resps, notifs] = await Promise.all([
        api.getDashboard(session.token),
        api.listSos(session.token),
        api.listResponders(session.token),
        api.getNotifications(session.token),
      ]);
      setDashboard(dash);
      setEmergencies(ems);
      setResponders(resps);
      setNotifications(notifs);
    } catch (err) {
      setBanner({ type: 'error', text: err.message });
    }
  }, [session.token]);

  useEffect(() => {
    loadAll();
    const timer = setInterval(loadAll, 4000);
    return () => clearInterval(timer);
  }, [loadAll]);

  const handleAutoDispatchAll = async () => {
    setBusy(true);
    setBanner(null);
    try {
      const res = await api.autoDispatchAll(session.token);
      setBanner({
        type: 'success',
        text: `Priority Queue + Greedy + Dijkstra dispatched ${res.dispatched_count} pending incident(s).`,
      });
      await loadAll();
    } catch (err) {
      setBanner({ type: 'error', text: err.message });
    } finally {
      setBusy(false);
    }
  };

  const handleAssignOne = async (emergencyId, responderId = 0) => {
    setBusy(true);
    setBanner(null);
    try {
      const payload = responderId > 0 ? { emergency_id: emergencyId, responder_id: responderId } : { emergency_id: emergencyId };
      const res = await api.createAssignment(session.token, payload);
      setBanner({
        type: 'success',
        text: `Assigned ${res.assignment.responder_name} to SOS #${emergencyId} (${res.assignment.distance_km} km, ETA ${res.assignment.eta_minutes} min).`,
      });
      await loadAll();
    } catch (err) {
      setBanner({ type: 'error', text: err.message });
    } finally {
      setBusy(false);
    }
  };

  const handleStatusChange = async (emergencyId, newStatus) => {
    setBusy(true);
    setBanner(null);
    try {
      await api.updateSosStatus(session.token, emergencyId, newStatus, `Updated to ${newStatus} by Command Admin`);
      setBanner({ type: 'success', text: `SOS #${emergencyId} updated to '${newStatus}'.` });
      await loadAll();
    } catch (err) {
      setBanner({ type: 'error', text: err.message });
    } finally {
      setBusy(false);
    }
  };

  const handleAssignmentAction = async (assignmentId, action, emergencyId) => {
    setBusy(true);
    setBanner(null);
    try {
      await api.actOnAssignment(session.token, assignmentId, action);
      setBanner({
        type: 'success',
        text:
          action === 'accept'
            ? `SOS #${emergencyId} dispatch accepted by Command Admin.`
            : `SOS #${emergencyId} reassigned to next available responder.`,
      });
      await loadAll();
    } catch (err) {
      setBanner({ type: 'error', text: err.message });
    } finally {
      setBusy(false);
    }
  };

  const handleDeleteSos = async (emergencyId) => {
    if (!window.confirm(`Delete SOS #${emergencyId} permanently? This removes its history, messages, and releases any assigned unit.`)) {
      return;
    }
    setBusy(true);
    setBanner(null);
    try {
      await api.deleteSos(session.token, emergencyId);
      if (chatSosId === emergencyId) setChatSosId(null);
      if (reportSosId === emergencyId) setReportSosId(null);
      setBanner({ type: 'success', text: `SOS #${emergencyId} deleted.` });
      await loadAll();
    } catch (err) {
      setBanner({ type: 'error', text: err.message });
    } finally {
      setBusy(false);
    }
  };

  const handleExportReport = async (format) => {
    try {
      const data = await api.getReport(session.token, period, format);
      const blob = new Blob(
        [format === 'csv' ? data : JSON.stringify(data, null, 2)],
        { type: format === 'csv' ? 'text/csv;charset=utf-8' : 'application/json' }
      );
      const url = URL.createObjectURL(blob);
      const a = document.createElement('a');
      a.href = url;
      a.download = `emergency-sos-report-${period}.${format}`;
      a.click();
      URL.revokeObjectURL(url);
      setBanner({ type: 'success', text: `Exported ${period} report as ${format.toUpperCase()}.` });
    } catch (err) {
      setBanner({ type: 'error', text: err.message });
    }
  };

  const m = dashboard?.metrics || {};
  const pq = dashboard?.priority_queue || [];
  const categories = dashboard?.categories || [];
  const maxCat = Math.max(1, ...categories.map((c) => c.count));
  const availableResponders = responders.filter((r) => r.availability === 'Available');

  return (
    <div>
      {banner && (
        <div className={`alert-banner ${banner.type === 'error' ? 'alert-error' : 'alert-success'}`}>
          <span>{banner.text}</span>
          <button className="btn btn-sm" onClick={() => setBanner(null)}>Dismiss</button>
        </div>
      )}

      {/* KPI Metrics Row */}
      <div className="kpi-grid">
        <div className="kpi-card">
          <div className="kpi-label">Total SOS</div>
          <div className="kpi-value">{m.total_emergencies ?? 0}</div>
        </div>
        <div className="kpi-card">
          <div className="kpi-label">Pending Queue</div>
          <div className="kpi-value" style={{ color: '#f87171' }}>{m.pending_emergencies ?? 0}</div>
        </div>
        <div className="kpi-card">
          <div className="kpi-label">Active Response</div>
          <div className="kpi-value" style={{ color: '#fbbf24' }}>{m.active_emergencies ?? 0}</div>
        </div>
        <div className="kpi-card">
          <div className="kpi-label">Resolved</div>
          <div className="kpi-value" style={{ color: '#34d399' }}>{m.resolved_emergencies ?? 0}</div>
        </div>
        <div className="kpi-card">
          <div className="kpi-label">Avg Resolution</div>
          <div className="kpi-value">{m.avg_response_time_min ?? 0}m</div>
        </div>
        <div className="kpi-card">
          <div className="kpi-label">Unit Utilization</div>
          <div className="kpi-value" style={{ color: '#38bdf8' }}>{m.responder_utilization_pct ?? 0}%</div>
        </div>
      </div>

      <div className="grid-2" style={{ marginBottom: 20 }}>
        {/* Left: Live Map */}
        <div className="card">
          <div className="card-header">
            <h2 className="card-title">
              <MapPin size={18} color="#22d3ee" />
              Command Operations Map (OSM + Dijkstra Network)
            </h2>
            <label style={{ fontSize: '0.8rem', color: 'var(--muted)', display: 'flex', alignItems: 'center', gap: 6 }}>
              <input
                type="checkbox"
                checked={showRoadGraph}
                onChange={(e) => setShowRoadGraph(e.target.checked)}
              />
              Show Road Graph
            </label>
          </div>
          <OsmMap
            emergencies={emergencies}
            responders={responders}
            roadNetwork={roadNetwork}
            showRoadGraph={showRoadGraph}
            height="430px"
          />
        </div>

        {/* Right: Priority Queue Engine & Analytics */}
        <div style={{ display: 'flex', flexDirection: 'column', gap: 18 }}>
          <div className="card">
            <div className="card-header">
              <h2 className="card-title">
                <Zap size={18} color="#f59e0b" />
                C Priority Queue Engine
              </h2>
              <button
                className="btn btn-warning btn-sm"
                disabled={busy || pq.length === 0}
                onClick={handleAutoDispatchAll}
              >
                <Zap size={14} /> Run Auto-Dispatch ({pq.length})
              </button>
            </div>
            <div style={{ fontSize: '0.78rem', color: 'var(--muted)', marginBottom: 10 }}>
              Max-Heap scoring: <code>P = (S &times; 0.5) + (U &times; 0.3) + (W &times; 0.2)</code> &bull; FIFO Intake Depth: {m.fifo_queue_depth ?? 0}
            </div>
            {pq.length === 0 ? (
              <div style={{ color: 'var(--muted)', fontSize: '0.88rem' }}>
                Priority queue is empty — all incidents have been dispatched or resolved.
              </div>
            ) : (
              <div className="table-wrap">
                <table>
                  <thead>
                    <tr>
                      <th>Rank</th>
                      <th>SOS #</th>
                      <th>Type</th>
                      <th>S / U / W</th>
                      <th>Priority P</th>
                      <th>Action</th>
                    </tr>
                  </thead>
                  <tbody>
                    {pq.map((item, idx) => (
                      <tr key={item.emergency_id}>
                        <td>#{idx + 1}</td>
                        <td><strong>#{item.emergency_id}</strong></td>
                        <td>{item.type}</td>
                        <td>{item.severity} / {item.urgency} / {item.waiting_score}</td>
                        <td><strong>{item.priority_score}</strong></td>
                        <td>
                          <button
                            className="btn btn-primary btn-sm"
                            disabled={busy}
                            onClick={() => handleAssignOne(item.emergency_id, 0)}
                          >
                            Greedy Assign
                          </button>
                        </td>
                      </tr>
                    ))}
                  </tbody>
                </table>
              </div>
            )}
          </div>

          {/* Analytics & Reports */}
          <div className="card">
            <div className="card-header">
              <h2 className="card-title">
                <BarChart3 size={18} color="#3b82f6" />
                Analytics &amp; Report Export
              </h2>
              <div style={{ display: 'flex', gap: 6, alignItems: 'center' }}>
                <select
                  className="select"
                  style={{ width: 'auto', padding: '5px 10px', fontSize: '0.8rem' }}
                  value={period}
                  onChange={(e) => setPeriod(e.target.value)}
                >
                  <option value="all">All Time</option>
                  <option value="daily">Daily (24h)</option>
                  <option value="weekly">Weekly (7d)</option>
                  <option value="monthly">Monthly (30d)</option>
                </select>
                <button className="btn btn-sm" onClick={() => handleExportReport('csv')}>
                  <Download size={14} /> CSV
                </button>
                <button className="btn btn-sm" onClick={() => handleExportReport('json')}>
                  <Download size={14} /> JSON
                </button>
              </div>
            </div>

            {categories.map((c) => (
              <div key={c.category} className="bar-row">
                <span style={{ width: 90 }}>{c.category}</span>
                <div className="bar-track">
                  <div className="bar-fill" style={{ width: `${(c.count / maxCat) * 100}%` }} />
                </div>
                <strong style={{ width: 28, textAlign: 'right' }}>{c.count}</strong>
              </div>
            ))}
          </div>
        </div>
      </div>

      {/* Emergencies Management Table */}
      <div className="card" style={{ marginBottom: 20 }}>
        <div className="card-header">
          <h2 className="card-title">
            <Activity size={18} color="#ef4444" />
            All Emergencies &amp; Dispatch Coordination ({emergencies.length})
          </h2>
        </div>
        <div className="table-wrap">
          <table>
            <thead>
              <tr>
                <th>ID</th>
                <th>Citizen</th>
                <th>Type / Sev</th>
                <th>Priority</th>
                <th>Status</th>
                <th>Assigned Unit &amp; Dijkstra ETA</th>
                <th>Manual / Quick Action</th>
              </tr>
            </thead>
            <tbody>
              {emergencies.map((em) => (
                <tr key={em.emergency_id}>
                  <td><strong>#{em.emergency_id}</strong></td>
                  <td>{em.user_name}</td>
                  <td>{em.type} (S{em.severity})</td>
                  <td><strong>{em.priority_score}</strong></td>
                  <td>
                    <span className={`status-badge st-${em.status.replace(' ', '-')}`}>
                      {em.status}
                    </span>
                  </td>
                  <td>
                    {em.assignment
                      ? `${em.assignment.responder_name} (${em.assignment.distance_km} km / ${em.assignment.eta_minutes}m)`
                      : 'Unassigned'}
                  </td>
                  <td>
                    <div style={{ display: 'flex', gap: 6, flexWrap: 'wrap' }}>
                      {em.status === 'Pending' && (
                        <>
                          <select
                            className="select"
                            style={{ width: 155, padding: '4px 8px', fontSize: '0.78rem' }}
                            value={manualRespBySos[em.emergency_id] || ''}
                            onChange={(e) =>
                              setManualRespBySos({
                                ...manualRespBySos,
                                [em.emergency_id]: Number(e.target.value),
                              })
                            }
                          >
                            <option value="">Nearest (Greedy)</option>
                            {availableResponders.map((r) => (
                              <option key={r.responder_id} value={r.responder_id}>
                                {r.name} ({r.type})
                              </option>
                            ))}
                          </select>
                          <button
                            className="btn btn-primary btn-sm"
                            disabled={busy}
                            onClick={() =>
                              handleAssignOne(em.emergency_id, manualRespBySos[em.emergency_id] || 0)
                            }
                          >
                            Assign
                          </button>
                        </>
                      )}
                      {em.status === 'Assigned' && em.assignment && (
                        <>
                          <button
                            className="btn btn-success btn-sm"
                            disabled={busy}
                            onClick={() =>
                              handleAssignmentAction(em.assignment.assignment_id, 'accept', em.emergency_id)
                            }
                          >
                            Accept
                          </button>
                          <button
                            className="btn btn-danger btn-sm"
                            disabled={busy}
                            onClick={() =>
                              handleAssignmentAction(em.assignment.assignment_id, 'decline', em.emergency_id)
                            }
                          >
                            Reassign
                          </button>
                        </>
                      )}
                      {em.status === 'Accepted' && (
                        <button
                          className="btn btn-primary btn-sm"
                          disabled={busy}
                          onClick={() => handleStatusChange(em.emergency_id, 'En Route')}
                        >
                          En Route
                        </button>
                      )}
                      {(em.status === 'Accepted' || em.status === 'En Route') && (
                        <button
                          className="btn btn-warning btn-sm"
                          disabled={busy}
                          onClick={() => handleStatusChange(em.emergency_id, 'On Scene')}
                        >
                          On Scene
                        </button>
                      )}
                      {em.status !== 'Resolved' && (
                        <button
                          className="btn btn-success btn-sm"
                          disabled={busy}
                          onClick={() => handleStatusChange(em.emergency_id, 'Resolved')}
                        >
                          Resolve
                        </button>
                      )}
                      <button
                        className="btn btn-sm"
                        onClick={() =>
                          setChatSosId(chatSosId === em.emergency_id ? null : em.emergency_id)
                        }
                      >
                        <MessageSquare size={13} /> Chat
                      </button>
                      <button
                        className="btn btn-sm"
                        onClick={() => setReportSosId(em.emergency_id)}
                      >
                        <Printer size={13} /> Dossier
                      </button>
                      <button
                        className="btn btn-danger btn-sm"
                        title={`Delete SOS #${em.emergency_id}`}
                        disabled={busy}
                        onClick={() => handleDeleteSos(em.emergency_id)}
                      >
                        <Trash2 size={13} />
                      </button>
                    </div>
                  </td>
                </tr>
              ))}
            </tbody>
          </table>
        </div>
        {chatSosId && (
          <IncidentChat
            session={session}
            emergencyId={chatSosId}
            title="Command Center Incident Chat & Photos"
          />
        )}
        {reportSosId && (
          <IncidentReportModal
            session={session}
            emergencyId={reportSosId}
            onClose={() => setReportSosId(null)}
          />
        )}
      </div>

      {/* Bottom: Responders + Logs & Notifications */}
      <div className="grid-2">
        <div className="card">
          <div className="card-header">
            <h2 className="card-title">
              <Users size={18} color="#10b981" />
              Responder Fleet &amp; Resources ({responders.length})
            </h2>
          </div>
          <div className="table-wrap">
            <table>
              <thead>
                <tr>
                  <th>Unit</th>
                  <th>Type</th>
                  <th>Status</th>
                  <th>Resources</th>
                  <th>Coordinates</th>
                </tr>
              </thead>
              <tbody>
                {responders.map((r) => (
                  <tr key={r.responder_id}>
                    <td><strong>{r.name}</strong></td>
                    <td>{r.type}</td>
                    <td>
                      <span className={`status-badge st-${r.availability}`}>{r.availability}</span>
                    </td>
                    <td>
                      {(r.resources || []).map((res) => `${res.resource_type} (${res.status})`).join(', ')}
                    </td>
                    <td>{r.latitude.toFixed(4)}, {r.longitude.toFixed(4)}</td>
                  </tr>
                ))}
              </tbody>
            </table>
          </div>
        </div>

        <div className="card">
          <div className="card-header">
            <h2 className="card-title">
              <FileText size={18} color="#38bdf8" />
              Admin Audit Logs &amp; System Alerts
            </h2>
            <Shield size={16} color="#94a3b8" />
          </div>
          <div className="list-scroll" style={{ maxHeight: 260 }}>
            {(dashboard?.admin_logs || []).map((log) => (
              <div key={log.log_id} style={{ fontSize: '0.82rem', borderBottom: '1px solid var(--border)', paddingBottom: 6 }}>
                <strong>[Log #{log.log_id}]</strong> {log.action}{' '}
                <small style={{ color: 'var(--muted)' }}>({log.timestamp})</small>
              </div>
            ))}
            {notifications.slice(0, 6).map((n) => (
              <div key={`n-${n.notification_id}`} style={{ fontSize: '0.8rem', color: 'var(--muted)' }}>
                Alert &rarr; User #{n.user_id}: {n.message}
              </div>
            ))}
          </div>
        </div>
      </div>
    </div>
  );
}
